"""Black-box checks against the native executable selected by DARKHEPHY_BINARY."""

import os
from pathlib import Path
import subprocess
import sys

import pytest

from release_version import declared_version


@pytest.fixture
def run(tmp_path):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)

    def invoke(*args, code=0, stderr=None):
        result = subprocess.run(
            [binary, *args], cwd=tmp_path, capture_output=True, text=True, timeout=15
        )
        assert result.returncode == code, (args, result.stdout, result.stderr)
        if stderr is not None:
            assert result.stderr == stderr

        return result.stdout

    return invoke


@pytest.fixture
def project(tmp_path, run):
    (tmp_path / "First Game.uproject").write_text("{}", encoding="utf-8")
    run("init")
    return tmp_path / "Build.dh"


def test_binary_reports_checked_in_version(run):
    header = Path(__file__).resolve().parents[2] / "src/version.hpp"
    assert (
        run("--version").strip() == f"darkhephy {declared_version(header.read_text())}"
    )


def test_init_requires_a_project(run):
    run("init", code=2)


def test_existing_definition_is_preserved(project, run):
    original = project.read_bytes()
    run("init", code=2)
    assert project.read_bytes() == original


def test_local_plan(project, run):
    with project.open("a", encoding="utf-8") as definition:
        definition.write("pipeline qa { validate package }\n")

    run("check")
    assert run("plan", "qa").splitlines() == ["validate", "package"]
    assert run("plan", "preflight").splitlines() == ["build_editor", "validate", "test"]


def test_missing_engine_is_an_infrastructure_error(project, run):
    run("run", "package", "--engine", str(project.parent / "missing"), code=3)


def test_unknown_workflow_is_a_definition_error(project, run):
    run("plan", "absent", code=2)


@pytest.mark.parametrize(
    "declaration",
    ["pipeline qa { publish }", "pipeline qa {}", "pipeline test { validate }"],
)
def test_invalid_pipeline_is_rejected(project, run, declaration):
    with project.open("a", encoding="utf-8") as definition:
        definition.write(declaration)

    run("check", code=2)


def test_help_text(run):
    assert run("--help").splitlines() == [
        "darkhephy init [--project PATH] | check | doctor | plan NAME | run NAME [--out NEW_DIR]",
        "Use --file PATH to select a definition. doctor/run accept --engine UE_ROOT.",
        "Built-in workflows: preflight, validate, test, package",
    ]


@pytest.mark.parametrize(
    ("args", "diagnostic"),
    [
        (("plan",), "Expected workflow name"),
        (("run",), "Expected workflow name"),
        (("check", "--file"), "Missing value or repeated option: --file"),
        (("check", "--unknown"), "Missing value or repeated option: --unknown"),
        (
            ("check", "--file", "one.dh", "--file", "two.dh"),
            "Missing value or repeated option: --file",
        ),
        (("check", "--FILE", "one.dh"), "Unsupported option: --FILE"),
        (("plan", "package", "--engine", "UE"), "Unsupported option: --engine"),
        (("doctor", "--out", "results"), "Unsupported option: --out"),
        (
            ("run", "package", "--project", "game.uproject"),
            "Unsupported option: --project",
        ),
        (("unknown", "--file", "test.dh"), "Unknown command. Run darkhephy --help"),
        (("unknown", "--engine", "UE"), "Unsupported option: --engine"),
        (("--help", "--file", "test.dh"), "Unknown command. Run darkhephy --help"),
        (("--version", "extra"), "Missing value or repeated option: extra"),
        ((), "Unknown command. Run darkhephy --help"),
    ],
)
def test_argument_diagnostics(run, args, diagnostic):
    assert run(*args, code=2, stderr=diagnostic + "\n") == ""


def test_explicit_relative_paths_with_spaces(tmp_path, run):
    directory = tmp_path / "Project Folder"
    directory.mkdir()
    (directory / "My Game.uproject").write_text("{}", encoding="utf-8")
    definition = "Project Folder/Custom Build.dh"

    run("init", "--file", definition, "--project", "Project Folder/My Game.uproject")
    assert (tmp_path / definition).read_text(encoding="utf-8") == (
        'format 1\nengine unreal { project = "My Game.uproject" }\n'
    )
    assert run("check", "--file", definition) == "Definition valid\n"
    assert run("plan", "package", "--file", definition) == "package\n"
    editor, runtime = {
        "win32": ("Win64/UnrealEditor-Cmd.exe", "win-x64/dotnet.exe"),
        "darwin": ("Mac/UnrealEditor-Cmd", "mac-arm64/dotnet"),
        "linux": ("Linux/UnrealEditor-Cmd", "linux-x64/dotnet"),
    }[sys.platform]
    binaries = tmp_path / "Engine Folder" / "Engine" / "Binaries"
    for tool in [
        editor,
        "DotNET/AutomationTool/AutomationTool.dll",
        f"ThirdParty/DotNet/{runtime}",
    ]:
        path = binaries / tool
        path.parent.mkdir(parents=True, exist_ok=True)
        path.touch()

    doctor = run("doctor", "--file", definition, "--engine", "Engine Folder")
    assert [line.split(maxsplit=1)[0] for line in doctor.splitlines()] == [
        "Project",
        "Editor",
        "UAT",
    ]
    output = tmp_path / "Run Output"
    output.mkdir()
    run(
        "run",
        "package",
        "--out",
        "Run Output",
        "--engine",
        "Engine Folder",
        "--file",
        definition,
        code=3,
        stderr=f"Output directory already exists: {output}\n",
    )
