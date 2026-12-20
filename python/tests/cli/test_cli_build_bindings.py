"""Cli build bindings."""

import os
from pathlib import Path
import subprocess
import sys
import pytest
from cli_support.cli_fixtures import run as run


def test_build_requests_check_offline_and_keep_unrelated_workflows(
    tmp_path, run, monkeypatch
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    platform = {"win32": "windows", "darwin": "macos", "linux": "linux"}[sys.platform]
    (tmp_path / "Build.dh").write_text(
        'format 1 engine unreal { project = "missing.uproject" }\n'
        'pipeline typed { build build {} build { role = "editor" }\n'
        '  build { role = "client" configuration = "debuggame" }\n'
        f'  build {{ role = "game" configuration = "debug" platform = "{platform}" }}\n'
        '  build { role = "program" target = "HarborTool" }\n'
        '  package { target = "HarborAlternate" configuration = "shipping" }\n'
        '  package { role = "server" configuration = "development" }\n'
        '  package { role = "client" configuration = "test" } }\n'
        "pipeline build { package {} validate }\n",
        encoding="utf-8",
    )
    assert run("check") == "Definition valid\n"
    assert "build_editor" in run("plan", "preflight", "--json")
    assert "package" in run("plan", "build", "--json")


@pytest.mark.parametrize(
    ("step", "token", "diagnostic"),
    [
        ('build { role = "worker" }', '"worker"', "unknown build role"),
        (
            'package { configuration = "release" }',
            '"release"',
            "unknown build configuration",
        ),
        ('build { platform = "console" }', '"console"', "unknown build platform"),
        ("build { role = true }", "true", "expected a string"),
        ('package { platform = ["windows"] }', "[", "expected a string"),
        (
            'build { role = "game" role = "server" }',
            'role = "server"',
            "duplicate field: role",
        ),
        ('build { target = "" }', '""', "invalid build target name"),
        ('build { target = "3Tool" }', '"3Tool"', "invalid build target name"),
        ('build { target = "-option" }', '"-option"', "invalid build target name"),
        (
            'package { target = "../Marina" }',
            '"../Marina"',
            "invalid build target name",
        ),
        ("package { target = Marina }", "Marina", "expected a string"),
        (
            'package { target = "Marina" target = "Other" }',
            'target = "Other"',
            "duplicate field: target",
        ),
        (
            'package { role = "program" }',
            '"program"',
            "program role cannot be packaged",
        ),
        ('build { scenes = ["harbor"] }', "scenes", "unknown field: scenes"),
        ('validate { role = "editor" }', "{ role", "expected"),
        ('package { role = "editor" }', '"editor"', "editor role cannot be packaged"),
        (
            'build { role = "editor" configuration = "test" }',
            '"test"',
            "does not support test",
        ),
        (
            'build { role = "editor" configuration = "shipping" }',
            '"shipping"',
            "does not support shipping",
        ),
    ],
)
def test_build_request_diagnostics(tmp_path, run, step, token, diagnostic):
    source = f'format 1 engine unreal {{ project = "missing.uproject" }} pipeline qa {{ {step} }}'
    (tmp_path / "Build.dh").write_text(source, encoding="utf-8")
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    result = subprocess.run(
        [binary, "check"], cwd=tmp_path, capture_output=True, text=True, timeout=15
    )
    assert result.returncode == 2
    assert f"byte {source.index(token) + 1}:" in result.stderr
    assert diagnostic in result.stderr


def test_build_request_rejects_non_native_platform(tmp_path, run):
    host, foreign = {
        "win32": ("windows", "linux"),
        "linux": ("linux", "macos"),
        "darwin": ("macos", "windows"),
    }[sys.platform]
    source = (
        'format 1 engine unreal { project = "missing.uproject" } '
        f'pipeline qa {{ package {{ platform = "{foreign}" }} }}'
    )
    (tmp_path / "Build.dh").write_text(source, encoding="utf-8")
    byte = source.index(f'"{foreign}"') + 1
    diagnostic = (
        f"byte {byte}: "
        f"Target '{foreign}' requires a native host (supplied host is '{host}')\n"
    )
    run("check", code=2, stderr=diagnostic)
