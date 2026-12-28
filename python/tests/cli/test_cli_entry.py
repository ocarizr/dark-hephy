"""Cli entry."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import pytest
from classify_version import declared_version
from cli_support.fixtures import project as project, run as run


def test_binary_reports_checked_in_version(run):
    header = Path(__file__).resolve().parents[3] / "src/models/public/version.hpp"
    assert (
        run("--version").strip() == f"darkhephy {declared_version(header.read_text())}"
    )


@pytest.mark.skipif(not Path("/dev/full").is_char_device(), reason="requires /dev/full")
def test_version_reports_a_failed_standard_output_flush(tmp_path):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    with Path("/dev/full").open("wb") as output:
        result = subprocess.run(
            [binary, "--version"],
            cwd=tmp_path,
            stdout=output,
            stderr=subprocess.PIPE,
            text=True,
            timeout=15,
        )

    assert result.returncode == 3
    assert result.stderr == "Cannot write command output\n"


def test_init_writes_a_format_two_definition(project, run):
    assert project.read_text(encoding="utf-8").splitlines()[0] == "format 2"
    assert run("check") == "Definition valid\n"


def test_init_escapes_literal_interpolation_openers(tmp_path, run):
    project = Path("Literal ${one}/Harbor ${two}.uproject")
    (tmp_path / project.parent).mkdir()
    (tmp_path / project).write_text("{}", encoding="utf-8")
    run("init", "--project", project)
    source = (tmp_path / "Build.dh").read_text(encoding="utf-8")
    assert r'project = "Literal \${one}/Harbor \${two}.uproject"' in source
    assert run("check") == "Definition valid\n"


@pytest.mark.parametrize(
    ("sample", "workflow"), [("project", "qa_build"), ("ci", "studio_validate")]
)
def test_shipped_format_two_definitions(sample, workflow, tmp_path, run, monkeypatch):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    path = Path(__file__).resolve().parents[3] / "examples" / sample / "Build.dh"
    definition = tmp_path / "Sample Build.dh"
    shutil.copyfile(path, definition)
    assert definition.read_text(encoding="utf-8").splitlines()[0] == "format 2"
    assert run("check", "--file", definition) == "Definition valid\n"
    if sample == "project":
        assert run("plan", workflow, "--file", definition) == "validate\npackage\n"
    else:
        run("run", workflow, "--file", definition, "--engine", "missing", code=3)
        assert not (tmp_path / ".darkhephy").exists()


def test_init_requires_a_project(run):
    run("init", code=2)


def test_existing_definition_is_preserved(project, run):
    original = project.read_bytes()
    run("init", code=2)
    assert project.read_bytes() == original


def test_unknown_workflow_is_a_definition_error(project, run):
    run("plan", "absent", code=2)


@pytest.mark.parametrize("command", ["plan", "run"])
def test_unavailable_provider_is_rejected_before_runtime_setup(tmp_path, run, command):
    (tmp_path / "Build.dh").write_text(
        'format 1\nengine unregistered { project = "Absent" }\n', encoding="utf-8"
    )
    args = ["--json"] if command == "plan" else ["--out", "results"]
    assert (
        run(
            command,
            "preflight",
            *args,
            code=2,
            stderr="Engine adapter unavailable: unregistered\n",
        )
        == ""
    )
    assert not (tmp_path / "results").exists()


@pytest.mark.parametrize(
    "declaration",
    [
        "pipeline qa { publish }",
        "pipeline qa { build_editor }",
        "pipeline qa {}",
        "pipeline test { validate }",
    ],
)
def test_invalid_pipeline_is_rejected(project, run, declaration):
    with project.open("a", encoding="utf-8") as definition:
        definition.write(declaration)

    run("check", code=2)


def test_help_text(run):
    assert run("--help").splitlines() == [
        "darkhephy init [--project PATH] | check [--input NAME=VALUE]..."
        " | doctor [NAME] [--json] [--input NAME=VALUE]..."
        " | plan NAME [--json] [--input NAME=VALUE]..."
        " | run NAME [--out NEW_DIR] [--input NAME=VALUE]... [--managed-setup-only]"
        " | ugs-config --depot-project DEPOT_UPROJECT --editor-archive DEPOT_ZIP"
        " [--config INI] [--out NEW_FILE] [--modern]",
        "Use --file PATH to select a definition. doctor/plan/run accept --engine UE_ROOT.",
        "Built-in workflows: preflight, validate, test, package, build",
    ]


@pytest.mark.parametrize(
    ("args", "diagnostic"),
    [
        (("plan",), "Expected workflow name"),
        (("plan", "--json"), "Expected workflow name"),
        (
            ("plan", "package", "--json", "--json"),
            "Missing value or repeated option: --json",
        ),
        (
            ("plan", "package", "--json", "true"),
            "Missing value or repeated option: true",
        ),
        (
            ("plan", "package", "--file", "--json"),
            "Missing value or repeated option: --file",
        ),
        (("run", "package", "--json"), "Unsupported option: --json"),
        (("check", "--json"), "Unsupported option: --json"),
        (("run",), "Expected workflow name"),
        (("check", "--file"), "Missing value or repeated option: --file"),
        (("check", "--unknown"), "Missing value or repeated option: --unknown"),
        (
            ("check", "--file", "one.dh", "--file", "two.dh"),
            "Missing value or repeated option: --file",
        ),
        (("check", "--FILE", "one.dh"), "Unsupported option: --FILE"),
        (("check", "--engine", "UE"), "Unsupported option: --engine"),
        (("doctor", "--json"), "Expected workflow name for doctor --json"),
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
        'format 2\nengine unreal { project = "My Game.uproject" }\n'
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

    build = binaries.parent / "Build"
    build.mkdir()
    (build / "Build.version").write_text('{"MajorVersion":5,"Changelist":123}')
    (build / "InstalledBuild.txt").touch()
    doctor = run("doctor", "--file", definition, "--engine", "Engine Folder")
    assert "Engine installed editor_available" in doctor
    assert "editor_command" in doctor and "automation_tool" in doctor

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
