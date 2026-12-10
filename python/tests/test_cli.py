"""Black-box checks against the native executable selected by DARKHEPHY_BINARY."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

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
    assert run("plan", "qa") == "validate\npackage\n"
    assert run("plan", "preflight") == "build_editor\nvalidate\ntest\n"


def test_json_preflight_is_stable_and_offline(tmp_path, run, monkeypatch):
    (tmp_path / "Offline Build.dh").write_text(
        'format 1\nengine unreal { project = "Absent.uproject" }\n', encoding="utf-8"
    )
    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(tmp_path / "missing-engine"))
    first = run("plan", "preflight", "--json", "--file", "Offline Build.dh", stderr="")
    assert first == run("plan", "preflight", "--file", "Offline Build.dh", "--json")
    assert json.loads(first) == {
        "workflow": "preflight",
        "engine_provider": "unreal",
        "host_target": {"win32": "windows", "darwin": "macos", "linux": "linux"}[
            sys.platform
        ],
        "steps": [
            {"operation": "build_editor", "required_capabilities": ["editor_build"]},
            {"operation": "validate", "required_capabilities": ["asset_validation"]},
            {"operation": "test", "required_capabilities": ["automation_tests"]},
        ],
    }


def test_json_custom_workflow_preserves_repeated_operations(project, run):
    with project.open("a", encoding="utf-8") as definition:
        definition.write("pipeline qa_v2 { validate package validate }\n")

    preview = json.loads(run("plan", "qa_v2", "--json"))
    assert preview["workflow"] == "qa_v2"
    assert preview["steps"] == [
        {"operation": "validate", "required_capabilities": ["asset_validation"]},
        {"operation": "package", "required_capabilities": ["development_package"]},
        {"operation": "validate", "required_capabilities": ["asset_validation"]},
    ]


def test_missing_engine_is_an_infrastructure_error(project, run):
    run("run", "package", "--engine", str(project.parent / "missing"), code=3)


SCENE_ENGINE = (
    'engine unreal { scenes = { harbor = "/Game/Maps/Harbor" night = "/Game/Maps/Night" }'
    ' project = "Absent.uproject" }\n'
)


@pytest.mark.parametrize(
    ("selection", "steps", "blocked"),
    [
        ("", "validate", None),
        ('environment = "engine.default"', "validate", None),
        ("", "setup validate", "setup is recognized but cannot run in this release"),
        (
            'environment = "engine.default"',
            "setup validate",
            "setup is recognized but cannot run in this release",
        ),
        ("", "setup", "setup is recognized but cannot run in this release"),
        (
            'environment = "studio"',
            "validate",
            "custom environment 'studio' is recognized but cannot be used in this release",
        ),
        (
            'environment = "studio"',
            'setup validate package { scenes = ["harbor"] }',
            "setup is recognized but cannot run in this release",
        ),
    ],
)
def test_environment_check_and_runtime_boundary(
    tmp_path, run, selection, steps, blocked
):
    source = (
        "format 1\n"
        f"pipeline build {{ {selection} {steps} }}\n"
        'environment studio { extends = "base" sdk studio_sdk { version = "2.4.0" } }\n'
        'environment base { extends = "engine.default" tool python { version = "3.13.2" } }\n'
        + SCENE_ENGINE
    )
    (tmp_path / "Build.dh").write_bytes(source.encode("utf-8"))

    assert run("check") == "Definition valid\n"
    assert run("plan", "validate") == "validate\n"
    if blocked is None:
        assert run("plan", "build") == "validate\n"
    else:
        token = "setup" if steps.startswith("setup") else '"studio"'
        diagnostic = f"byte {source.index(token) + 1}: {blocked}\n"
        assert run("run", "build", "--out", "results", code=2, stderr=diagnostic) == ""
        assert not (tmp_path / "results").exists()


@pytest.mark.parametrize(
    ("declarations", "token", "diagnostic"),
    [
        (
            'pipeline qa { environment = "missing" validate }',
            '"missing"',
            "unknown environment 'missing'",
        ),
        (
            'environment child { extends = "missing" }',
            '"missing"',
            "unknown parent environment 'missing'",
        ),
        (
            'environment loop { extends = "loop" }',
            '"loop"',
            "environment inheritance cycle: loop -> loop",
        ),
        (
            'environment a { extends = "b" } environment b { extends = "a" }',
            '"a"',
            "environment inheritance cycle: a -> b -> a",
        ),
        (
            "environment base {} environment base { }",
            "base { }",
            "duplicate environment 'base'",
        ),
        (
            'environment base { tool python { version = "1" } tool python { version = "1.0" } }',
            'python { version = "1.0"',
            "duplicate tool requirement 'python'",
        ),
        (
            'environment base { extends = "engine.default" extends = "base" }',
            'extends = "base"',
            "duplicate field: extends",
        ),
        (
            'environment base { sdk kit { version = "1" version = "2" } }',
            'version = "2"',
            "duplicate field: version",
        ),
        (
            'pipeline qa { environment = "engine.default" environment = "engine.default" validate }',
            'environment = "engine.default" validate',
            "duplicate field: environment",
        ),
        (
            'environment base { tool python { version = "1" } } '
            'environment child { extends = "base" tool python { version = "2" } }',
            '"2"',
            "conflicting versions for tool 'python' in environments 'base' and 'child'",
        ),
        (
            "pipeline qa { validate setup }",
            "setup",
            "setup must be the first operation",
        ),
        ("pipeline qa { setup setup }", "setup }", "setup may appear only once"),
        ("pipeline qa { setup {} }", "{}", "setup is a bare operation"),
        (
            "environment base { tool python { } }",
            "} }",
            "missing required field: version",
        ),
        ('pipeline qa { environment = "engine.default" }', "}", "empty pipeline"),
    ],
)
def test_invalid_environment_definition_reports_source(
    tmp_path, run, declarations, token, diagnostic
):
    source = f"format 1\n{declarations}\n" + SCENE_ENGINE
    (tmp_path / "Build.dh").write_bytes(source.encode("utf-8"))
    run("check", code=2, stderr=f"byte {source.index(token) + 1}: {diagnostic}\n")


@pytest.mark.parametrize(
    "version", ["", ".1", "1.", "1..2", "1.2.3.4.5", "1.2-beta", "-1", "4294967296"]
)
def test_invalid_requirement_version_reports_literal(tmp_path, run, version):
    literal = f'"{version}"'
    source = (
        f"format 1\nenvironment base {{ sdk kit {{ version = {literal} }} }}\n"
        + SCENE_ENGINE
    )
    (tmp_path / "Build.dh").write_bytes(source.encode("utf-8"))
    message = "expected a version with one to four unsigned 32-bit decimal components"
    run("check", code=2, stderr=f"byte {source.index(literal) + 1}: {message}\n")


def test_scene_check_is_offline_and_accepts_forward_references(tmp_path, run):
    (tmp_path / "Build.dh").write_text(
        'format 1\npipeline qa { package { scenes = ["night", "harbor"] boot = "harbor" } '
        'package { strict = true scenes = ["night"] } }\n' + SCENE_ENGINE,
        encoding="utf-8",
    )
    assert run("check") == "Definition valid\n"
    assert run("plan", "package") == "package\n"


@pytest.mark.parametrize(
    ("extra", "capability", "value"),
    [
        ("", None, None),
        (' boot = "harbor"', "package_boot_scene", '"harbor"'),
        (" strict = true", "strict_package", "true"),
    ],
)
@pytest.mark.parametrize("command", ["plan", "run"])
def test_unreal_rejects_unsupported_package_before_runtime_setup(
    tmp_path, run, command, extra, capability, value
):
    prefix = 'format 1\npipeline qa { validate package { scenes = ["harbor"]'
    source = prefix + extra + " } }\n" + SCENE_ENGINE
    (tmp_path / "Build.dh").write_bytes(source.encode("utf-8"))
    args = ["--json"] if command == "plan" else ["--out", "results"]
    message = "Engine provider unreal cannot perform package: missing capability"
    diagnostic = (
        f"byte {source.index('scenes') + 1}: {message} package_scene_selection\n"
    )
    if capability:
        diagnostic += (
            f"byte {len(prefix) + extra.index(value) + 1}: {message} {capability}\n"
        )

    assert run(command, "qa", *args, code=2, stderr=diagnostic) == ""
    assert not (tmp_path / "results").exists()


@pytest.mark.parametrize(
    ("fields", "token", "diagnostic"),
    [
        ("scenes = []", "scenes", "scene list must be nonempty"),
        ('scenes = ["night", "night"]', '"night"]', "duplicate scene: night"),
        (
            'scenes = ["missing"]',
            '"missing"',
            "unknown scene: missing; available scenes: harbor, night",
        ),
        (
            'scenes = ["harbor"] boot = "missing"',
            '"missing"',
            "unknown scene: missing; available scenes: harbor, night",
        ),
        (
            'scenes = ["night"] boot = "harbor"',
            '"harbor"',
            "boot scene is outside the selected set: harbor; selected scenes: night",
        ),
        (
            'boot = "harbor"',
            '"harbor"',
            "boot scene is outside the selected set: harbor; selected scenes: (none)",
        ),
        ("strict = true", "true", "strict = true requires explicit scenes"),
        ("strict = false strict = true", "strict = true", "duplicate field: strict"),
        ("configuration = false", "configuration", "unknown field: configuration"),
        ('scenes = "harbor"', '"harbor"', "expected ["),
        ("scenes = [true]", "true", "expected a string"),
        ("boot = []", "[]", "expected a string"),
        ('strict = "false"', '"false"', "expected a boolean"),
    ],
)
def test_invalid_selection_reports_offending_token(
    tmp_path, run, fields, token, diagnostic
):
    source = f"format 1\npipeline qa {{ package {{ {fields} }} }}\n" + SCENE_ENGINE
    (tmp_path / "Build.dh").write_bytes(source.encode("utf-8"))
    stderr = f"byte {source.index(token) + 1}: {diagnostic}\n"
    run("check", code=2, stderr=stderr)
    run("plan", "qa", code=2, stderr=stderr)


@pytest.mark.parametrize(
    ("fields", "token", "diagnostic"),
    [
        (
            'project = "one" project = "two"',
            'project = "two"',
            "duplicate field: project",
        ),
        ("scenes = {} scenes = {}", "scenes = {} }", "duplicate field: scenes"),
        ("suites = {}", "suites", "unknown field: suites"),
        ("scenes = []", "[]", "expected {"),
        ("scenes = { harbor = false }", "false", "expected a string"),
        (
            'scenes = { harbor = "a" harbor = "b" }',
            'harbor = "b"',
            "duplicate scene alias: harbor",
        ),
    ],
)
def test_invalid_engine_fields_report_offending_token(
    tmp_path, run, fields, token, diagnostic
):
    source = f"format 1\nengine unreal {{ {fields} }}\n"
    (tmp_path / "Build.dh").write_bytes(source.encode("utf-8"))
    run("check", code=2, stderr=f"byte {source.index(token) + 1}: {diagnostic}\n")


def test_json_retains_explicit_non_strict_option(tmp_path, run):
    (tmp_path / "Build.dh").write_text(
        "format 1\npipeline qa { package { strict = false } package }\n" + SCENE_ENGINE,
        encoding="utf-8",
    )
    assert run("plan", "qa") == "package\npackage\n"
    assert json.loads(run("plan", "qa", "--json"))["steps"] == [
        {
            "operation": "package",
            "required_capabilities": ["development_package"],
            "package": {"strict": False},
        },
        {"operation": "package", "required_capabilities": ["development_package"]},
    ]


def test_scene_diagnostic_counts_bytes_including_bom_and_crlf(tmp_path, run):
    source = (
        '\ufeffformat 1\r\n# Québec\r\npipeline qa { package { scenes = ["missing"] } }\r\n'
        + SCENE_ENGINE.replace("\n", "\r\n")
    ).encode("utf-8")
    (tmp_path / "Build.dh").write_bytes(source)
    byte = source.index(b'"missing"') + 1
    run(
        "check",
        code=2,
        stderr=f"byte {byte}: unknown scene: missing; available scenes: harbor, night\n",
    )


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
        "darkhephy init [--project PATH] | check | doctor [NAME] | plan NAME [--json] | run NAME [--out NEW_DIR]",
        "Use --file PATH to select a definition. doctor/run accept --engine UE_ROOT.",
        "Built-in workflows: preflight, validate, test, package",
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


def test_nonpublishing_commands_need_no_store_grant(tmp_path, run, monkeypatch):
    (tmp_path / "Build.dh").write_text(
        'format 1\nengine unreal { project = "Absent.uproject" }\n'
        'store qa { provider = "directory" path = "artifacts/qa" }\n',
        encoding="utf-8",
    )
    profile = tmp_path / "profile.json"
    profile.write_text(
        json.dumps({"schema": 1, "effects": ["read", "write_scratch"], "stores": {}}),
        encoding="utf-8",
    )
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))

    assert run("plan", "preflight", stderr="") == "build_editor\nvalidate\ntest\n"
    preview = json.loads(run("plan", "preflight", "--json", stderr=""))
    assert preview["workflow"] == "preflight"
    assert [step["operation"] for step in preview["steps"]] == [
        "build_editor",
        "validate",
        "test",
    ]
    assert all("publish" not in step for step in preview["steps"])
    missing_project = f"Missing Unreal project: {tmp_path / 'Absent.uproject'}\n"
    run("run", "preflight", "--out", "results", code=3, stderr=missing_project)
    run("doctor", code=3, stderr=missing_project)
    run("check", code=2, stderr="Operator profile denies publication to store: qa\n")
    assert not (tmp_path / "results").exists()
    assert not (tmp_path / "artifacts").exists()


@pytest.mark.parametrize(
    ("pipeline", "stores", "code"),
    [
        (
            'package { scenes = ["harbor"] strict = true } validate publish { to = "qa" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            0,
        ),
        (
            'publish { to = "qa" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            2,
        ),
        (
            'package { scenes = ["harbor"] strict = true } package publish { to = "qa" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            2,
        ),
        (
            'package { scenes = ["harbor"] strict = true } publish { to = "unknown" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            2,
        ),
        ("validate", 'store qa { provider = "remote" path = "artifacts/qa" }', 2),
    ],
)
def test_directory_publication_binding_is_offline(
    tmp_path, run, pipeline, stores, code
):
    (tmp_path / "Build.dh").write_text(
        f"format 1\npipeline drop {{ {pipeline} }}\n{SCENE_ENGINE}{stores}\n",
        encoding="utf-8",
    )
    run("check", code=code)
    run("plan", "preflight", code=code)
    assert not (tmp_path / "artifacts").exists()


@pytest.mark.parametrize(
    "store_path",
    ["../escaped", "inside/../escaped", "inside/CON", "inside/ads:stream"],
)
def test_artifact_store_rejects_unsafe_paths_before_effects(tmp_path, run, store_path):
    (tmp_path / "Build.dh").write_text(
        f"format 1\n{SCENE_ENGINE}"
        f'store qa {{ provider = "directory" path = "{store_path}" }}\n'
        'pipeline drop { package { scenes = ["harbor"] strict = true } publish { to = "qa" } }\n',
        encoding="utf-8",
    )
    run("check", code=2)
    run("plan", "preflight")
    run("run", "drop", "--out", "results", code=2)
    assert not (tmp_path / "results").exists()
    assert not (tmp_path / "inside").exists()


def test_operator_profile_must_grant_publication_to_the_named_store(
    tmp_path, run, monkeypatch
):
    allowed = tmp_path.resolve() / "allowed"
    allowed.mkdir()
    definition = tmp_path / "Build.dh"
    definition.write_text(
        f"format 1\n{SCENE_ENGINE}"
        f'store qa {{ path = "{allowed.as_posix()}/new" provider = "directory" }}\n',
        encoding="utf-8",
    )
    profile = tmp_path / "profile.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    for effects, stores, code in [
        (["read"], {"qa": {"allowedRoot": allowed.as_posix()}}, 2),
        (["publish"], {"other": {"allowedRoot": allowed.as_posix()}}, 2),
        (["publish"], {"qa": {"allowedRoot": allowed.as_posix()}}, 0),
    ]:
        profile.write_text(
            json.dumps({"schema": 1, "effects": effects, "stores": stores}),
            encoding="utf-8",
        )
        run("check", code=code)
        assert not (allowed / "new").exists()


@pytest.mark.skipif(
    sys.platform != "win32", reason="Checks Windows junction containment"
)
def test_store_rejects_directory_junction(tmp_path, run):
    outside = tmp_path / "actual"
    outside.mkdir()
    subprocess.run(
        ["cmd", "/c", "mklink", "/J", "linked", str(outside)],
        cwd=tmp_path,
        check=True,
        capture_output=True,
    )
    (tmp_path / "Build.dh").write_text(
        f'format 1\n{SCENE_ENGINE}store qa {{ provider = "directory" path = "linked/qa" }}\n',
        encoding="utf-8",
    )
    run("check", code=2)
    assert not (outside / "qa").exists()


def test_workflow_doctor_inspects_only_selected_inherited_dependencies(
    tmp_path, run, monkeypatch
):
    definition = tmp_path / "Inspect Build.dh"
    definition.write_text(
        'format 1\nengine unreal { project = "Game.uproject" }\n'
        'environment base { tool compiler { version = "3.2" } }\n'
        'environment studio { extends = "base" sdk console { version = "7" } }\n'
        'environment other { tool unrelated { version = "9" } }\n'
        'pipeline inspect { environment = "studio" setup }\n'
        'pipeline validate_studio { environment = "studio" validate }\n'
        'pipeline another { environment = "other" setup }\n',
        encoding="utf-8",
    )
    (tmp_path / "Game.uproject").touch()
    root = tmp_path / "Worker Dependencies"
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(root))
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(tmp_path / "unreadable-profile"))
    compiler = root / "tool" / "id-compiler"
    console = root / "sdk" / "id-console"
    executable = compiler / "bin" / ("tool.exe" if sys.platform == "win32" else "tool")
    executable.parent.mkdir(parents=True)
    shutil.copyfile(sys.executable, executable)
    executable.chmod(0o755)
    compiler_version = compiler / "version.txt"
    compiler_version.write_text("3.2.0\n", encoding="ascii")
    (console / "include").mkdir(parents=True)
    (console / "include" / "sdk.h").write_text("// SDK payload\n", encoding="ascii")
    console_version = console / "version.txt"

    def inspect(workflow, code):
        return run("doctor", workflow, "--file", definition, code=code, stderr="")

    def snapshot():
        return {
            path.relative_to(tmp_path): (path.read_bytes(), path.stat().st_mtime_ns)
            if path.is_file()
            else None
            for path in tmp_path.rglob("*")
        }

    missing = inspect("inspect", 3)
    assert "undetectable sdk console" in missing
    assert "satisfied tool compiler" in missing
    assert "unrelated" not in missing

    console_version.write_text("8\n", encoding="ascii")
    incompatible = inspect("inspect", 3)
    assert "incompatible sdk console" in incompatible
    assert "required 7.0.0" in incompatible and "detected 8.0.0" in incompatible

    console_version.write_text("preview\n", encoding="ascii")
    assert "undetectable sdk console" in inspect("inspect", 3)

    console_version.write_text("7\n", encoding="ascii")
    before = snapshot()
    assert "satisfied sdk console" in inspect("inspect", 0)
    assert inspect("validate_studio", 0) == inspect("inspect", 0)
    assert snapshot() == before

    executable.unlink()
    assert "missing tool compiler" in inspect("inspect", 3)
    run(
        "doctor",
        "absent",
        "--file",
        definition,
        code=2,
        stderr="Unknown workflow: absent\n",
    )


def test_workflow_doctor_skips_unrelated_bindings_and_empty_engine_recipe(
    tmp_path, run, monkeypatch
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 1\nengine unreal { project = "Absent.uproject" }\n'
        'environment unrelated { extends = "absent" }\n'
        'store unused { provider = "unavailable" path = "Unused" }\n'
        "pipeline inspect { setup }\n"
        'pipeline other { environment = "unrelated" validate }\n',
        encoding="utf-8",
    )
    assert run("doctor", "inspect", stderr="") == "No dependency requirements\n"
    run(
        "doctor",
        "other",
        code=2,
        stderr="Unknown environment in: unrelated -> absent\n",
    )
    run("check", code=2)


def test_workflow_doctor_requires_qualified_installation_for_engine_recipe(
    tmp_path, run
):
    (tmp_path / "Build.dh").write_text(
        'format 1\nengine unreal { project = "Absent.uproject" }\n', encoding="utf-8"
    )
    root = tmp_path / "Unqualified Unreal"
    build = root / "Engine" / "Build"
    build.mkdir(parents=True)
    (build / "Build.version").write_text("{}", encoding="utf-8")
    (build / "InstalledBuild.txt").touch()
    modules = root / "Engine" / "Binaries" / "Win64" / "UnrealEditor.modules"
    modules.parent.mkdir(parents=True)
    modules.write_text("{}", encoding="utf-8")
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    result = subprocess.run(
        [binary, "doctor", "validate", "--engine", root],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert result.returncode == 3
    assert not result.stdout
    expected = (
        "has no qualified recipe"
        if sys.platform == "win32"
        else "requires a Windows x64 host"
    )
    assert expected in result.stderr


def test_plan_reports_ready_environment_and_noop_setup(tmp_path, run, monkeypatch):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(tmp_path / "unused-profile"))
    (tmp_path / "Build.dh").write_text(
        'format 1\nengine unreal { project = "Absent.uproject" }\n'
        "pipeline prepare { setup }\n",
        encoding="utf-8",
    )
    preview = json.loads(run("plan", "prepare", "--json", stderr=""))
    assert preview["environment"] == {
        "recipe": "engine.default",
        "status": "ready",
        "requirements": [],
    }
    assert preview["steps"] == [
        {"operation": "setup", "required_capabilities": [], "setup": {"actions": []}}
    ]
    assert run("plan", "prepare", stderr="") == (
        "environment engine.default (ready)\nsetup\n  No preparation needed\n"
    )


@pytest.fixture
def environment_plan_worker(tmp_path, monkeypatch):
    (tmp_path / "Build.dh").write_text(
        "format 1\n"
        + SCENE_ENGINE
        + 'environment base { tool compiler { version = "3.2" } }\n'
        'environment studio { extends = "base" sdk console { version = "7" } '
        'tool formatter { version = "1" } }\n'
        'environment other { sdk unrelated { version = "9" } }\n'
        'pipeline prepare { environment = "studio" setup }\n'
        'pipeline inspect { environment = "studio" validate }\n'
        'pipeline another { environment = "other" setup '
        'package { scenes = ["harbor"] strict = true } publish { to = "drop" } }\n'
        'store drop { provider = "directory" path = "Unused" }\n',
        encoding="utf-8",
    )
    root = tmp_path / "Worker Dependencies"
    staged = tmp_path / "Operator Staging"
    root.mkdir()
    staged.mkdir()
    profile = tmp_path / "profile.json"
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(root))
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)

    def payload(base, kind, name, version):
        package = base / kind / f"id-{name}"
        if kind == "tool":
            executable = (
                package / "bin" / ("tool.exe" if sys.platform == "win32" else "tool")
            )
            executable.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(sys.executable, executable)
            executable.chmod(0o755)
        else:
            include = package / "include"
            include.mkdir(parents=True, exist_ok=True)
            (include / "sdk.h").write_text("// SDK\n", encoding="ascii")

        (package / "version.txt").write_text(version, encoding="ascii")

    def grants(*, console="7", formatter="1"):
        profile.write_text(
            json.dumps(
                {
                    "schema": 1,
                    "prepare": {
                        "sdk": {
                            "console": {
                                "version": console,
                                "sourceRoot": staged.as_posix(),
                            }
                        },
                        "tool": {
                            "formatter": {
                                "version": formatter,
                                "sourceRoot": staged.as_posix(),
                            }
                        },
                    },
                }
            ),
            encoding="utf-8",
        )

    payload(root, "tool", "compiler", "3.2.0")
    return root, staged, profile, payload, grants


def test_plan_prepares_only_authorized_missing_dependencies(
    tmp_path, run, environment_plan_worker
):
    root, staged, _, payload, grants = environment_plan_worker
    grants()
    payload(staged, "sdk", "console", "7")
    payload(staged, "tool", "formatter", "1.0")

    def snapshot():
        return {
            path.relative_to(tmp_path): (path.read_bytes(), path.stat().st_mtime_ns)
            if path.is_file()
            else None
            for path in tmp_path.rglob("*")
        }

    before = snapshot()
    output = run("plan", "prepare", "--json", stderr="")
    assert output == run("plan", "prepare", "--json", stderr="")
    preview = json.loads(output)
    assert preview["environment"]["status"] == "preparable"
    requirements = preview["environment"]["requirements"]
    assert [(item["name"], item["disposition"]) for item in requirements] == [
        ("compiler", "reused"),
        ("formatter", "preparable"),
        ("console", "preparable"),
    ]
    assert (
        requirements[0]["required_version"]
        == requirements[0]["detected_version"]
        == "3.2.0"
    )
    text = run("plan", "prepare", stderr="")
    assert "environment studio (preparable)" in text
    assert "reused satisfied tool compiler (required 3.2.0, detected 3.2.0)" in text
    assert "unrelated" not in text
    actions = preview["steps"][0]["setup"]["actions"]
    assert [(item["kind"], item["name"]) for item in actions] == [
        ("tool", "formatter"),
        ("sdk", "console"),
    ]
    for action in actions:
        relpath = Path(action["kind"]) / f"id-{action['name']}"
        assert action["action"] == "activate_staged_dependency"
        assert action["effects"] == ["read", "write"]
        assert Path(action["source"]) == staged.resolve() / relpath
        assert Path(action["destination"]) == root.resolve() / relpath
        assert (
            f"{action['action']} {action['kind']} {action['name']} {action['version']} "
            f"(read {action['source']}, write {action['destination']})"
        ) in text

    no_setup = json.loads(run("plan", "inspect", "--json", code=3, stderr=""))
    assert no_setup["environment"]["status"] == "blocked"
    assert [
        item["disposition"] for item in no_setup["environment"]["requirements"]
    ] == [
        "reused",
        "blocked",
        "blocked",
    ]
    assert (
        no_setup["environment"]["requirements"][1]["reason"]
        == "The workflow has no setup step"
    )
    assert no_setup["steps"] == [
        {"operation": "validate", "required_capabilities": ["asset_validation"]}
    ]
    assert snapshot() == before

    payload(root, "sdk", "console", "7")
    payload(root, "tool", "formatter", "1")
    ready = json.loads(run("plan", "inspect", "--json", stderr=""))
    assert ready["environment"]["status"] == "ready"
    assert all(
        item["disposition"] == "reused" for item in ready["environment"]["requirements"]
    )
    noop = json.loads(run("plan", "prepare", "--json", stderr=""))
    assert noop["environment"] == ready["environment"]
    assert noop["steps"][0]["setup"]["actions"] == []


def test_plan_denies_unlisted_preparation_and_reports_unavailable_staging(
    run, environment_plan_worker
):
    _, staged, profile, payload, grants = environment_plan_worker

    def report():
        preview = json.loads(run("plan", "prepare", "--json", code=3, stderr=""))
        assert preview["environment"]["status"] == "blocked"
        assert preview["steps"][0]["setup"]["actions"] == []
        return {r["name"]: r for r in preview["environment"]["requirements"]}

    profile.write_text(
        '{"schema":1,"effects":["read","write_scratch"]}', encoding="utf-8"
    )
    assert report()["formatter"]["disposition"] == "denied"
    grants(formatter="9")
    payload(staged, "tool", "formatter", "1")
    assert report()["formatter"]["disposition"] == "denied"
    grants(formatter="1")
    payload(staged, "tool", "formatter", "8")
    entries = report()
    assert "staged version 8.0.0" in entries["formatter"]["reason"]
    assert entries["console"]["inspection"] == "missing"
    assert "matching staged dependency is unavailable" in entries["console"]["reason"]
    text = run("plan", "prepare", code=3, stderr="")
    assert entries["formatter"]["reason"] in text
    assert entries["console"]["reason"] in text


def test_plan_reports_unknown_and_incompatible_without_preparation(
    run, environment_plan_worker, monkeypatch
):
    root, staged, profile, payload, grants = environment_plan_worker
    grants()
    payload(staged, "tool", "formatter", "1")
    payload(staged, "sdk", "console", "7")
    payload(root, "tool", "formatter", "8")
    payload(root, "sdk", "console", "unknown")
    result = json.loads(run("plan", "prepare", "--json", code=3, stderr=""))
    formatter, console = result["environment"]["requirements"][1:]
    assert (formatter["inspection"], formatter["detected_version"]) == (
        "incompatible",
        "8.0.0",
    )
    assert (console["inspection"], console["disposition"]) == (
        "undetectable",
        "unknown",
    )
    assert result["steps"][0]["setup"]["actions"] == []

    monkeypatch.delenv("DARKHEPHY_DEPENDENCY_ROOT")
    profile.unlink()
    unknown = json.loads(run("plan", "prepare", "--json", code=3, stderr=""))
    assert unknown["environment"]["status"] == "unknown"
    assert all(
        item["disposition"] == "unknown"
        for item in unknown["environment"]["requirements"]
    )
    assert "environment studio (unknown)" in run("plan", "prepare", code=3, stderr="")


def test_setup_preserves_unreal_qualification(tmp_path, run, monkeypatch):
    (tmp_path / "Build.dh").write_text(
        "format 1\n" + SCENE_ENGINE + "pipeline prepare_validate { setup validate }\n"
        'pipeline strict_drop { setup package { scenes = ["harbor"] strict = true } }\n',
        encoding="utf-8",
    )
    engine = tmp_path / "Unqualified Engine"
    (engine / "Engine" / "Build").mkdir(parents=True)
    (engine / "Engine" / "Build" / "Build.version").write_text("{}", encoding="utf-8")
    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(engine))
    report = json.loads(run("plan", "prepare_validate", "--json", code=3, stderr=""))
    assert report["environment"]["status"] == "unknown"
    assert report["environment"]["reason"] in run(
        "plan", "prepare_validate", code=3, stderr=""
    )
    assert report["steps"][0]["setup"]["actions"] == []
    assert [step["operation"] for step in report["steps"]] == ["setup", "validate"]
    assert run("plan", "strict_drop", "--json", code=2) == ""
    assert run("plan", "validate", stderr="") == "validate\n"


def test_plan_previews_pinned_archive_without_touching_worker(
    tmp_path, run, environment_plan_worker
):
    root, staged, profile, payload, _ = environment_plan_worker
    payload(root, "tool", "formatter", "1")
    payload(staged, "sdk", "console", "7")
    archive = tmp_path / "Console SDK.tar"
    with tarfile.open(archive, "w", format=tarfile.USTAR_FORMAT) as package:
        for child in (staged / "sdk/id-console").iterdir():
            package.add(child, arcname=child.name)

    binding = {
        "version": "7",
        "provider": "archive",
        "payload": archive.as_posix(),
        "sha256": hashlib.sha256(archive.read_bytes()).hexdigest(),
    }
    profile.write_text(
        json.dumps({"schema": 1, "prepare": {"sdk": {"console": binding}}}),
        encoding="utf-8",
    )
    contents = sorted(root.rglob("*"))
    if sys.platform != "win32":
        report = json.loads(run("plan", "prepare", "--json", code=3, stderr=""))
        assert (
            "require Windows x64" in report["environment"]["requirements"][-1]["reason"]
        )
        assert report["steps"][0]["setup"]["actions"] == []
    else:
        report = json.loads(run("plan", "prepare", "--json", stderr=""))
        assert report["environment"]["status"] == "preparable"
        [action] = report["steps"][0]["setup"]["actions"]
        assert action["action"] == "extract_managed_archive"
        assert action["effects"] == ["read", "write"]
        assert action["sha256"] == binding["sha256"]
        assert Path(action["source"]) == archive
        assert Path(action["destination"]) == root / "sdk/id-console"
        archive.write_bytes(archive.read_bytes() + b"changed")
        blocked = json.loads(run("plan", "prepare", "--json", code=3, stderr=""))
        assert "SHA-256" in blocked["environment"]["requirements"][-1]["reason"]
        assert blocked["steps"][0]["setup"]["actions"] == []

    assert contents == sorted(root.rglob("*"))


@pytest.mark.skipif(sys.platform != "win32", reason="Windows x64 installer provider")
def test_installer_preview_requires_explicit_grant_and_never_launches(
    tmp_path, run, environment_plan_worker
):
    root, staged, profile, payload, grants = environment_plan_worker
    payload(root, "tool", "formatter", "1")
    payload(staged, "sdk", "console", "7")
    grants()
    before = sorted(root.rglob("*"))
    [legacy] = json.loads(run("plan", "prepare", "--json", stderr=""))["steps"][0][
        "setup"
    ]["actions"]
    assert legacy["action"] == "activate_staged_dependency"
    assert "execute" not in legacy["effects"]
    installer = tmp_path / "Pinned Installer.exe"
    shutil.copyfile(sys.executable, installer)
    binding = {
        "version": "7",
        "provider": "installer",
        "payload": installer.as_posix(),
        "sha256": hashlib.sha256(installer.read_bytes()).hexdigest(),
    }

    def set_binding():
        profile.write_text(
            json.dumps({"schema": 1, "prepare": {"sdk": {"console": binding}}}),
            encoding="utf-8",
        )

    set_binding()
    [action] = json.loads(run("plan", "prepare", "--json", stderr=""))["steps"][0][
        "setup"
    ]["actions"]
    assert action["action"] == "run_unattended_installer"
    assert action["effects"] == ["read", "write", "execute"]
    assert action["sha256"] == binding["sha256"]
    assert Path(action["source"]) == installer
    run("run", "prepare", code=2)
    binding["sourceRoot"] = staged.as_posix()
    set_binding()
    run("plan", "prepare", code=2)
    del binding["sourceRoot"]
    binding["args"] = "--arbitrary"
    set_binding()
    run("plan", "prepare", code=2)
    assert before == sorted(root.rglob("*"))
