"""Cli unreal readiness."""

import json
import os
from pathlib import Path
import subprocess
import sys
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    launcher_variant_fixture as launcher_variant_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


@pytest.mark.skipif(
    sys.platform != "win32", reason="Qualified Unreal recipe requires Win64"
)
def test_engine_recipe_scopes_exact_build_and_package_requirements(
    tmp_path, run, launcher_variant_fixture, monkeypatch
):
    _, _, _, _, define, _ = launcher_variant_fixture
    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", str(tmp_path / "missing-msvc"))
    monkeypatch.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(tmp_path / "missing-sdk"))
    common = {
        "unreal_editor",
        "unreal_automation_tool",
        "unreal_dotnet",
        "msvc",
        "windows_sdk",
    }
    for steps, expected in (
        ('setup build { configuration = "shipping" }', common),
        ('setup build package { configuration = "shipping" }', common | {"unreal_pak"}),
    ):
        define(steps, recipe="")
        report = json.loads(run("plan", "qa", "--json", code=3, stderr=""))
        assert report["environment"]["status"] == "blocked"
        assert {
            row["name"] for row in report["environment"]["requirements"]
        } == expected
        assert report["steps"][0]["setup"]["actions"] == []
        assert report["steps"][-1]["build"]["configuration"] == "shipping"

    assert not (tmp_path / "worker").exists()


@pytest.mark.skipif(
    sys.platform != "win32", reason="Qualified Unreal recipe requires Win64"
)
@pytest.mark.parametrize(
    "missing", ["unreal_editor", "unreal_automation_tool", "unreal_dotnet"]
)
def test_validation_readiness_checks_the_launch_tools(
    tmp_path, run, launcher_variant_fixture, missing
):
    _, _, _, _, define, tools = launcher_variant_fixture
    define("setup validate", recipe="")
    (tools[2].parent / "sdk/10.0.107/dotnet.dll").unlink()
    names = ["unreal_editor", "unreal_automation_tool", "unreal_dotnet"]
    for command in ("plan", "doctor"):
        report = json.loads(run(command, "qa", "--json", stderr=""))
        assert report["environment"]["status"] == "ready"

    tools[names.index(missing)].unlink()

    for command in ("plan", "doctor"):
        report = json.loads(run(command, "qa", "--json", code=3, stderr=""))
        assert report["environment"]["status"] == "blocked"
        rows = report["environment"]["requirements"]
        assert {row["name"] for row in rows} == set(names)
        assert (
            next(row for row in rows if row["name"] == missing)["inspection"]
            == "missing"
        )

    run("run", "qa", "--out", "forbidden", code=3)
    assert not (tmp_path / "forbidden").exists()
    assert not (tmp_path / "worker").exists()


@pytest.mark.parametrize(
    ("step", "diagnostic"),
    [
        ('package { configuration = "debug" }', "does not support debug"),
        ('package { configuration = "test" }', "does not support test"),
        ('package { configuration = "shipping" }', "target ambiguous"),
    ],
)
def test_invalid_or_ambiguous_package_stops_before_build_or_setup(
    tmp_path, runtime_build_fixture, step, diagnostic
):
    _, _, _, target, define, _ = runtime_build_fixture
    if diagnostic == "target ambiguous":
        target("AnotherGame", "Game")

    define(f'setup validate build {{ role = "editor" }} {step}')
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    for command in ("plan", "doctor", "run"):
        args = ("--out", "results") if command == "run" else ()
        result = subprocess.run(
            [binary, command, "qa", *args],
            cwd=tmp_path,
            capture_output=True,
            text=True,
            timeout=15,
        )
        assert result.returncode == 2
        assert not result.stdout
        assert diagnostic in result.stderr

    assert not (tmp_path / "worker").exists()
    assert not (tmp_path / "results").exists()
    assert not (tmp_path / "Native & Project/Binaries").exists()


@pytest.mark.parametrize(
    ("mode", "outcome", "exit_code"),
    [("fail", "failed", 47), ("no-output", "evidence_unavailable", 0)],
)
def test_exact_package_failure_keeps_evidence_and_stops_workflow(
    tmp_path, run, runtime_build_fixture, monkeypatch, mode, outcome, exit_code
):
    _, _, _, _, define, _ = runtime_build_fixture
    define('package { configuration = "shipping" } package')
    monkeypatch.setenv("PACKAGE_FIXTURE_MODE", mode)
    run("run", "qa", "--out", "results", code=1)
    step = tmp_path / "results/step-1"
    report = json.loads((step / "package-result.json").read_text())
    assert report["target"] == "Marina" and report["configuration"] == "shipping"
    assert report["outcome"] == outcome and report["exit_code"] == exit_code
    assert (step / "uat.stdout.log").is_file()
    assert not (tmp_path / "results/step-2").exists()
