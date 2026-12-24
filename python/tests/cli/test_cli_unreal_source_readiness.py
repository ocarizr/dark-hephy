"""Cli unreal source readiness."""

import json
from pathlib import Path
import shutil
import sys
import pytest
from cli_support.fixtures import project as project, run as run
from cli_support.unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
)


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 source recipe")
def test_editor_reports_ubt_selected_netfx_sdk_before_effects(
    tmp_path, run, monkeypatch, build_variant_fixture
):
    engine, _, write, _, define, _ = build_variant_fixture
    write(
        engine / "Engine/Build/Build.version",
        '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}',
    )
    write(engine / ".git/HEAD", "3eff67728f3af055923319b71972e86b39cc77bd")
    for key in ("DARKHEPHY_MSVC_ROOT", "DARKHEPHY_WINDOWS_SDK_ROOT"):
        monkeypatch.setenv(key, str(tmp_path / "missing"))

    autosdk = tmp_path / "AutoSDK"
    monkeypatch.setenv("UE_SDKS_ROOT", str(autosdk))
    netfx = autosdk / "HostWin64/Win64/Windows Kits/NETFXSDK/4.6.2"
    write(netfx / "Include/um/mscoree.h")
    define('build { role = "editor" }', recipe="")

    def inspect(command):
        report = json.loads(run(command, "qa", "--json", code=3, stderr=""))
        return next(
            row
            for row in report["environment"]["requirements"]
            if row["name"] == "netfx_sdk"
        )

    incomplete = inspect("doctor")
    assert incomplete == inspect("plan")
    assert incomplete["scope"] == "machine"
    assert incomplete["inspection"] == "undetectable"
    assert "AutoSDK" in incomplete["detail"]
    output = tmp_path / "effects"
    run("run", "qa", "--out", output, code=3)
    assert not output.exists()

    write(netfx / "Include/um/metahost.h")
    write(netfx / "Lib/um/x64/mscoree.lib")
    ready = inspect("doctor")
    assert ready["detected_version"] == "4.6.2"
    assert ready["disposition"] == "reused"

    (engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe").unlink()
    write(engine / "Engine/Build/BatchFiles/Build.bat")
    define("setup validate", recipe="")
    assert inspect("doctor")["disposition"] == "reused"


def source_recipe_probe(build_variant_fixture, tmp_path, run, monkeypatch):
    engine, _, write, _, define, _ = build_variant_fixture
    revision = "3eff67728f3af055923319b71972e86b39cc77bd"
    write(
        engine / "Engine/Build/Build.version",
        '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}',
    )
    head = engine / ".git/HEAD"
    write(head, revision)
    for binaries in (engine / "Engine/Binaries", engine / "UE5.sln"):
        if binaries.is_dir():
            shutil.rmtree(binaries)
        elif binaries.exists():
            binaries.unlink()

    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", str(tmp_path / "missing-msvc"))
    monkeypatch.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(tmp_path / "missing-sdk"))
    define('build { role = "game" }', recipe="")

    def inspect(code, command="doctor"):
        snapshot = {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
        report = json.loads(run(command, "qa", "--json", code=code, stderr=""))
        assert snapshot == {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
        return report["engine_lifecycle"], report["environment"]

    def rows(report):
        return {row["name"]: row for row in report["requirements"]}

    return engine, write, define, head, revision, inspect, rows


def verify_source_recipe_sdk_range(tmp_path, monkeypatch, write, rows, inspect):
    sdk = tmp_path / "sdk"
    monkeypatch.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(sdk))
    for version, state in (
        ("10.0.22000.0", "incompatible"),
        ("10.0.26100.0", "satisfied"),
    ):
        for component in (
            f"Include/{version}/um/Windows.h",
            f"Include/{version}/ucrt/corecrt.h",
            f"Include/{version}/shared/sdkddkver.h",
            f"Lib/{version}/um/x64/kernel32.lib",
            f"Lib/{version}/ucrt/x64/libucrt.lib",
            f"bin/{version}/x64/rc.exe",
        ):
            write(sdk / component)

        windows_sdk = rows(inspect(3)[1])["windows_sdk"]
        assert windows_sdk["inspection"] == state
        assert windows_sdk["detected_version"] == version.removesuffix(".0")


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 source recipe")
def test_source_recipe_inspects_selected_operations_before_editor_exists(
    tmp_path, run, monkeypatch, build_variant_fixture
):
    engine, write, define, head, revision, inspect, rows = source_recipe_probe(
        build_variant_fixture, tmp_path, run, monkeypatch
    )

    lifecycle, fresh = inspect(3)
    assert lifecycle["state"] == "checkout"
    assert lifecycle["changelist"] == 0
    assert lifecycle["source_revision"] == revision
    assert fresh["recipe_version"] == 2
    assert fresh == inspect(3, "plan")[1]
    fresh_rows = rows(fresh)
    assert set(fresh_rows) == {
        "msvc",
        "windows_sdk",
        "unreal_build_tool",
        "unreal_dotnet",
        "unreal_dotnet_runtime",
        "unreal_source_dependencies",
        "unreal_win64_platform",
    }
    for name in ("msvc", "windows_sdk"):
        assert fresh_rows[name]["inspection"] == "missing"
        assert fresh_rows[name]["detail"].startswith("Machine prerequisite.")

    for name in ("unreal_build_tool", "unreal_source_dependencies"):
        assert fresh_rows[name]["inspection"] == "missing"
        assert fresh_rows[name]["detail"].startswith("Checkout prerequisite.")

    verify_source_recipe_sdk_range(tmp_path, monkeypatch, write, rows, inspect)

    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", "relative-msvc")
    assert rows(inspect(3)[1])["msvc"]["inspection"] == "undetectable"

    binaries = engine / "Engine/Binaries"
    write(binaries / "DotNET/UnrealBuildTool/UnrealBuildTool.dll")
    dotnet = binaries / "ThirdParty/DotNet/10.0/win-x64"
    write(dotnet / "dotnet.exe")
    write(dotnet / "sdk/9.0.100/dotnet.dll")
    lifecycle, partial = inspect(3)
    assert lifecycle["state"] == "partially_prepared"
    assert rows(partial)["unreal_build_tool"]["inspection"] == "satisfied"
    assert rows(partial)["unreal_dotnet"]["inspection"] == "incompatible"
    write(binaries / "ThirdParty/DotNet/8.0/win-x64/dotnet.exe")
    assert rows(inspect(3)[1])["unreal_dotnet"]["inspection"] == "undetectable"

    define("validate", recipe="")
    editor = binaries / "Win64"
    for name in (
        "UnrealEditor-Cmd.exe",
        "ShaderCompileWorker.exe",
        "vcruntime140.dll",
        "vcruntime140_1.dll",
        "msvcp140.dll",
    ):
        write(editor / name)

    lifecycle, prepared = inspect(0)
    assert lifecycle["state"] == "editor_available"
    assert set(rows(prepared)) == {
        "unreal_editor",
        "unreal_shader_compile_worker",
        "unreal_vc_runtime",
    }

    define('package { role = "client" }', recipe="")
    _, package = inspect(3)
    assert set(rows(package)) == set(fresh_rows) | set(rows(prepared)) | {
        "netfx_sdk",
        "unreal_automation_tool",
        "unreal_automation_scripts",
        "unreal_dotnet_desktop",
        "unreal_pak",
        "unreal_bootstrap_packaged_game",
    }

    for contents in ("", "f" * 40, "ref: refs/heads/release"):
        write(head, contents)
        if contents.startswith("ref:"):
            write(
                engine / ".git/packed-refs",
                f"{revision} refs/heads/release\n{'f' * 40} refs/heads/release\n",
            )

        _, unknown = inspect(3)
        assert unknown["status"] == "unknown"
        assert "revision" in unknown["reason"]
        assert revision in unknown["reason"]
        assert "standalone" in unknown["reason"]

    assert run("check", stderr="") == "Definition valid\n"


def test_source_override_reports_checkout_and_partial_tools(
    tmp_path, run, monkeypatch, build_variant_fixture
):
    fallback, platform, write, _, define, _ = build_variant_fixture
    define("validate")
    source = tmp_path / "Source Engine"
    version = source / "Engine/Build/Build.version"
    write(
        version, '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}'
    )
    write(source / "Engine/Source/Programs/UnrealBuildTool/UnrealBuildTool.csproj")
    revision = "3eff67728f3af055923319b71972e86b39cc77bd"
    write(source / ".git/HEAD", f"ref: refs/heads/release\n")
    write(source / ".git/packed-refs", f"{revision} refs/heads/release\n")
    descriptor = tmp_path / "Native & Project/Harbor.uproject"
    project = json.loads(descriptor.read_text())
    project["EngineAssociation"] = "5.9"
    write(descriptor, json.dumps(project))
    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(fallback))

    initial = run("doctor", "--engine", source, code=3, stderr="")
    assert "source checkout" in initial
    assert revision in initial
    project_files = {
        "windows": "UE5.sln",
        "linux": "Makefile",
        "macos": "UE5.xcworkspace",
    }[platform]
    if platform == "macos":
        (source / project_files).mkdir()
    else:
        write(source / project_files)

    write(source / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll")

    before = {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}
    for command in ("plan", "doctor"):
        report = json.loads(
            run(command, "qa", "--engine", source, "--json", code=3, stderr="")
        )
        engine = report["engine_lifecycle"]
        assert Path(engine["root"]) == source
        assert engine["distribution"] == "source"
        assert engine["state"] == "partially_prepared"
        assert engine["changelist"] == 0
        assert engine["source_revision"] == revision
        assert engine["build_tool"]
        assert Path(engine["project_files"]) == source / project_files
        assert not engine["editor_command"]
        assert not engine["automation_tool"]
        assert "UnrealEditor-Cmd" in report["environment"]["reason"]
        blockers = engine["blockers"]
        assert "UnrealEditor-Cmd" in blockers["editor command"]
        assert "AutomationTool.dll" not in blockers["editor command"]
        assert "UnrealEditor-Cmd" in blockers["package"]
        assert "AutomationTool.dll" in blockers["package"]

    assert run("check", stderr="") == "Definition valid\n"
    assert json.loads(descriptor.read_text())["EngineAssociation"] == "5.9"
    assert before == {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}
