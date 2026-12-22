"""Cli unreal build."""

import json
import os
from pathlib import Path
import sys
import pytest
from python.qualification.unreal.qualification_fixture import (
    Variant,
    materialize,
)
from cli_support.fixtures import run as run
from cli_support.unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


@pytest.mark.parametrize(
    ("mode", "code", "outcome"),
    [
        ("", 0, "succeeded"),
        ("engine-launch", 0, "succeeded"),
        ("wrong-role", 3, "evidence_unavailable"),
        ("wrong-name", 3, "evidence_unavailable"),
        ("wrong-launch", 3, "evidence_unavailable"),
    ],
)
def test_program_build_uses_ubt_and_launch_receipt(
    tmp_path, run, runtime_build_fixture, monkeypatch, mode, code, outcome
):
    engine, _, write, _, _, (editor, automation, _) = runtime_build_fixture
    editor.unlink()
    automation.unlink()
    materialize(tmp_path / "program", Variant.PROGRAM)
    write(
        tmp_path / "Build.dh",
        'format 1 engine unreal { project = "program/HarborTool.uproject" } '
        'environment inspection {} pipeline qa { environment = "inspection" setup '
        'build { role = "program" target = "HarborTool" } }',
    )
    monkeypatch.setenv("BUILD_FIXTURE_MODE", mode)
    plan = json.loads(run("doctor", "qa", "--json"))
    assert plan["steps"][1]["build"]["target"] == "HarborTool"
    run("run", "qa", "--out", "compiled", code=code)
    step = tmp_path / "compiled/step-2"
    report = json.loads((step / "build-result.json").read_text())
    assert (
        report["identity"]["role"],
        report["identity"]["target"],
        report["outcome"],
    ) == (
        "program",
        "HarborTool",
        outcome,
    )
    assert Path(report["command"][1]).name == "UnrealBuildTool.dll"
    assert report["command"][2:5] == [
        "HarborTool",
        os.environ["BUILD_FIXTURE_PLATFORM"],
        "Development",
    ]
    if code == 0:
        receipt = json.loads((step / report["receipt"]).read_text())
        assert receipt["TargetType"] == "Program"
        binary = Path(report["binaries"][0]["path"])
        assert binary.read_bytes() == b"HarborTool"
        assert binary.is_relative_to(
            engine if mode == "engine-launch" else tmp_path / "program"
        )
    else:
        assert "receipt" not in report


def install_source_setup_standins(engine, write, editor, automation, failure):
    build_tool = automation.parent.parent / "UnrealBuildTool/UnrealBuildTool.dll"
    for product in (build_tool, editor, automation):
        product.rename(product.with_suffix(".backup"))

    for helper in (
        "UnrealPak.exe",
        "ShaderCompileWorker.exe",
        "BootstrapPackagedGame-Win64-Shipping.exe",
    ):
        (editor.parent / helper).unlink()

    batch = engine / "Engine/Build/BatchFiles"
    marker = engine / "setup-order.txt"
    write(
        batch / "BuildUBT.bat",
        "@echo off\n"
        ">>setup-order.txt echo BuildUBT\n"
        "copy /y Engine\\Binaries\\DotNET\\UnrealBuildTool\\UnrealBuildTool.backup "
        "Engine\\Binaries\\DotNET\\UnrealBuildTool\\UnrealBuildTool.dll >nul\n"
        + (
            '>Engine\\Build\\Build.version echo {"MajorVersion":5,"MinorVersion":9,'
            '"PatchVersion":1,"Changelist":123}\n'
            if failure == "identity-changed"
            else ""
        ),
    )
    write(
        batch / "Build.bat",
        "@echo off\n"
        ">>setup-order.txt echo %1 %2 %3\n"
        'if "%1"=="UnrealEditor" (\n'
        "  copy /y Engine\\Binaries\\Win64\\UnrealEditor-Cmd.backup "
        "Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe >nul\n"
        ') else if "%1"=="BootstrapPackagedGame" (\n'
        "  >Engine\\Binaries\\Win64\\BootstrapPackagedGame-Win64-Shipping.exe echo tool\n"
        ") else (\n"
        "  >Engine\\Binaries\\Win64\\%1.exe echo tool\n"
        ")\n",
    )
    write(
        batch / "RunUAT.bat",
        "@echo off\n"
        ">>setup-order.txt echo RunUAT %1\n"
        + (
            "exit /b 17\n"
            if failure == "uat-fails"
            else "exit /b 0\n"
            if failure == "uat-omits-product"
            else "copy /y Engine\\Binaries\\DotNET\\AutomationTool\\AutomationTool.backup "
            "Engine\\Binaries\\DotNET\\AutomationTool\\AutomationTool.dll >nul\n"
        ),
    )
    return marker


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 source setup")
@pytest.mark.parametrize(
    "failure", ["", "uat-fails", "uat-omits-product", "identity-changed"]
)
def test_source_package_setup_prepares_tools_before_running(
    tmp_path, run, runtime_build_fixture, failure
):
    engine, _, write, _, _, (editor, automation, _) = runtime_build_fixture
    marker = install_source_setup_standins(engine, write, editor, automation, failure)
    write(
        tmp_path / "Build.dh",
        'format 2 engine unreal { project = "Native & Project/Harbor.uproject" }\n'
        "environment inspection {}\n"
        'pipeline qa { environment = @inspection setup package { role = client target = "Breakwater" } }\n'
        'pipeline no_setup { environment = @inspection package { role = client target = "Breakwater" } }\n',
    )
    for command in ("plan", "doctor"):
        report = json.loads(run(command, "qa", "--engine", engine, "--json"))
        assert report["environment"]["status"] == "preparable"
        actions = report["steps"][0]["setup"]["actions"]
        assert [(entry["action"], entry["name"]) for entry in actions][:2] == [
            ("source_engine", "unreal_build_tool"),
            ("source_engine", "unreal_automation_tool"),
        ]
        assert report["steps"][1]["build"]["target"] == "Breakwater"

    assert not marker.exists()
    run("run", "no_setup", "--out", "blocked", code=2)
    assert not (tmp_path / "blocked").exists()

    run("run", "qa", "--engine", engine, "--out", "products", code=3 if failure else 0)
    products = tmp_path / "products"
    evidence = json.loads((products / "environment.json").read_text(encoding="utf-8"))
    if failure:
        assert evidence["status"] == "failed"
        assert not (products / "step-2").exists()
        if failure == "identity-changed":
            assert marker.read_text().splitlines() == ["BuildUBT"]

        return

    assert evidence["status"] == "verified"
    assert marker.read_text().splitlines() == [
        "BuildUBT",
        "RunUAT -List",
        "UnrealEditor Win64 Development",
        "ShaderCompileWorker Win64 Development",
        "UnrealPak Win64 Development",
        "BootstrapPackagedGame Win64 Shipping",
    ]
    assert (products / "step-2/package-result.json").is_file()
    count = marker.stat().st_size
    run("run", "qa", "--engine", engine, "--out", "replay")
    assert marker.stat().st_size == count
