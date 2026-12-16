"""Black-box checks against the native executable selected by DARKHEPHY_BINARY."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tarfile
import time
from uuid import uuid4

import pytest

from release_version import declared_version
from unreal_qualification_fixture import Variant, materialize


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
    path = Path(__file__).resolve().parents[2] / "examples" / sample / "Build.dh"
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
    native = {"win32": "Win64", "linux": "Linux", "darwin": "Mac"}[sys.platform]
    assert preview["steps"] == [
        {"operation": "validate", "required_capabilities": ["asset_validation"]},
        {
            "operation": "package",
            "required_capabilities": ["development_package"],
            "package": {"name": f"First Game-{native}-Development"},
        },
        {"operation": "validate", "required_capabilities": ["asset_validation"]},
    ]


def test_missing_engine_is_an_infrastructure_error(project, run):
    run("run", "package", "--engine", str(project.parent / "missing"), code=3)


SCENE_ENGINE = (
    'engine unreal { scenes = { harbor = "/Game/Maps/Harbor" night = "/Game/Maps/Night" }'
    ' project = "Absent.uproject" }\n'
)


@pytest.fixture
def harbor_definitions():
    spec = Path(__file__).resolve().parents[2] / "docs/language-format-2.md"
    examples = spec.read_text(encoding="utf-8").split(
        "## Equivalent Harbor definitions", 1
    )[1]
    return [block.split("\n```", 1)[0] for block in examples.split("```text\n")[1:]]


def test_documented_harbor_definitions_pass_binding(
    tmp_path, run, monkeypatch, harbor_definitions
):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    first, second = harbor_definitions
    assert first.startswith("format 1\n") and second.startswith("format 2\n")
    for source in (first, second):
        (tmp_path / "Build.dh").write_text(source, encoding="utf-8")
        assert run("check") == "Definition valid\n"


@pytest.mark.parametrize(
    ("original", "replacement"),
    [
        ("environment = @studio", "environment = @engine.default"),
        ("environment = @studio", ""),
        ('path = "artifacts/qa"', r'path = "artifacts/\${build}"'),
        ("harbor", "qa"),
        ("format 2", "\ufeff# comment\r\nformat\t2# edition"),
    ],
)
def test_format_two_accepts_documented_variants(
    tmp_path, run, monkeypatch, harbor_definitions, original, replacement
):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    source = harbor_definitions[1].replace(original, replacement)
    (tmp_path / "Build.dh").write_bytes(source.encode())
    assert run("check") == "Definition valid\n"


@pytest.mark.parametrize(
    ("original", "replacement", "anchor", "diagnostic"),
    [
        ("to = @qa", 'to = "qa"', '"qa"', "expected a store reference, got a string"),
        (
            "to = @qa",
            "to = qa",
            "qa }",
            "expected a store reference, got an identifier",
        ),
        (
            "provider = directory",
            'provider = "directory"',
            '"directory"',
            "expected a bare store provider ID, got a string",
        ),
        (
            "provider = directory",
            "provider = @directory",
            "@directory",
            "expected a bare store provider ID, got a reference",
        ),
        (
            "provider = directory",
            "provider = unreal",
            "unreal path",
            "unsupported store provider",
        ),
        (
            "engine unreal",
            'engine "unreal"',
            '"unreal"',
            "expected a bare engine provider ID, got a string",
        ),
        (
            "engine unreal",
            "engine directory",
            "directory {",
            "Engine adapter unavailable: directory",
        ),
        (
            "role = editor",
            'role = "editor"',
            '"editor"',
            "expected a bare role member, got a string",
        ),
        (
            "configuration = development",
            "configuration = @development",
            "@development",
            "expected a bare configuration member, got a reference",
        ),
        (
            'target = "HarborGame"',
            "target = HarborGame",
            "HarborGame\n",
            "expected a string, got an identifier",
        ),
        (
            'target = "HarborGame"',
            'target = "Harbor/Game"',
            '"Harbor/Game"',
            "invalid build target name",
        ),
        (
            'version = "3.13.2"',
            "version = 3",
            "3 }",
            "expected a string, got an integer",
        ),
        (
            "strict = true",
            'strict = "true"',
            '"true"',
            "expected a boolean, got a string",
        ),
        ("strict = true", "strict = 1", "1\n", "expected a boolean, got an integer"),
        ("strict = true", "strict = 01", "01", "invalid integer literal"),
        (
            "strict = true",
            "strict = 9223372036854775808",
            "9223372036854775808",
            "invalid integer literal",
        ),
        (
            "strict = true",
            "strict = true_1",
            "true_1",
            "expected a boolean, got an identifier",
        ),
        (
            "scenes = [@night, @harbor]",
            'scenes = [@night, "harbor"]',
            '"harbor"',
            "expected a scene reference, got a string",
        ),
        (
            "scenes = [@night, @harbor]",
            "scenes = []",
            "[]",
            "scene list must be nonempty",
        ),
        (
            "scenes = [@night, @harbor]",
            "scenes = [@harbor, @harbor]",
            "@harbor]",
            "duplicate scene",
        ),
        (
            "scenes = [@night, @harbor]",
            "scenes = [@night,]",
            "]",
            "expected a scene reference",
        ),
        (
            "scenes = [@night, @harbor]",
            "scenes = [@night, @qa]",
            "@qa]",
            "expected a scene reference, but 'qa' is declared as store",
        ),
        (
            "scenes = [@night, @harbor]",
            "scenes = [@night]",
            "@harbor",
            "boot scene is outside",
        ),
        ("to = @qa", "to = @# separator\nqa", "@#", "invalid reference"),
        ("to = @qa", "to = @ qa", "@ qa", "invalid reference"),
        ("to = @qa", "to = @QA", "@QA", "invalid reference"),
        ("to = @qa", "to = @qa.other", "@qa.other", "invalid reference"),
        (
            "to = @qa",
            "to = @engine.default_suffix",
            "@engine.default_suffix",
            "invalid reference",
        ),
        (
            "to = @qa",
            "to = @engine.default",
            "@engine.default }",
            "expected a store reference, but 'engine.default' is a built-in environment",
        ),
        ("to = @qa", "to = @qa to = @qa", "to = @qa }", "duplicate field"),
        ("to = @qa", "", "}\n}", "missing required field: to"),
        (
            "to = @qa",
            "to = @missing",
            "@missing",
            "unknown store 'missing'; available stores: @qa",
        ),
        (
            "extends = @engine.default",
            "extends = @studio",
            "@studio\n    tool",
            "studio -> studio",
        ),
        (
            "publish { to = @qa }",
            "package publish { to = @qa }",
            "@qa",
            "nearest preceding package",
        ),
    ],
)
def test_format_two_reports_invalid_token(
    tmp_path, harbor_definitions, original, replacement, anchor, diagnostic
):
    source = harbor_definitions[1].replace(original, replacement, 1)
    source = ("\ufeff# Québec\r\n" + source.replace("\n", "\r\n")).encode()
    (tmp_path / "Build.dh").write_bytes(source)
    byte = source.index(anchor.replace("\n", "\r\n").encode()) + 1
    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert result.returncode == 2
    assert result.stderr.startswith(f"byte {byte}: ")
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    "command", [("check",), ("plan", "qa"), ("doctor", "qa"), ("run", "qa")]
)
def test_format_two_rejects_wrong_kind_parent_before_work(tmp_path, run, command):
    prefix = (
        "\ufeff# Québec 🗺\r\nformat 2\r\n"
        'engine unreal { project = "Absent.uproject" }\r\n'
        "environment selected { extends = "
    )
    (tmp_path / "Build.dh").write_bytes(
        (
            prefix + "@qa }\r\n"
            "pipeline qa { environment = @selected setup build { role = editor } }\r\n"
            'store qa { provider = directory path = "artifacts" }\r\n'
        ).encode()
    )
    run(
        *command,
        code=2,
        stderr=(
            f"byte {len(prefix.encode()) + 1}: expected an environment reference, "
            "but 'qa' is declared as store, pipeline; "
            "available environments: @engine.default, @selected\n"
        ),
    )
    assert list(tmp_path.iterdir()) == [tmp_path / "Build.dh"]


@pytest.mark.parametrize(
    ("extra", "anchor", "diagnostic"),
    [
        (
            'engine unreal { project = "other" }',
            "engine",
            "duplicate engine declaration",
        ),
        (
            'store qa { provider = directory path = "other" }',
            "qa",
            "duplicate store: qa",
        ),
    ],
)
def test_format_two_duplicate_declaration_locations(
    tmp_path, run, harbor_definitions, extra, anchor, diagnostic
):
    prefix = harbor_definitions[1] + "\n"
    (tmp_path / "Build.dh").write_bytes((prefix + extra).encode())
    byte = len(prefix.encode()) + extra.index(anchor) + 1
    run("check", code=2, stderr=f"byte {byte}: {diagnostic}\n")


@pytest.mark.parametrize(
    ("before", "after", "diagnostic"),
    [
        (
            "environment entry { extends = @outer }\n"
            "environment outer { extends = @inner }\n"
            "environment inner { extends = ",
            "@outer }",
            "environment inheritance cycle: outer -> inner -> outer",
        ),
        (
            "environment achild { extends = @zbase tool python { version = ",
            '"2" } }\nenvironment zbase { tool python { version = "1" } }',
            "conflicting versions for tool 'python' in environments 'zbase' and 'achild'",
        ),
        (
            "pipeline qa { environment = ",
            '@harbor validate }\nstore harbor { provider = directory path = "qa" }',
            "expected an environment reference, but 'harbor' is declared as scene, store; "
            "available environments: @engine.default",
        ),
        (
            "environment child { extends = ",
            "@missing }\nenvironment parent { }\npipeline missing_hint { validate }",
            "unknown environment 'missing'; available environments: @engine.default, @child, @parent",
        ),
        ("store qa { provider = directory ", "}", "missing required field: path"),
        ('store qa { path = "artifacts" ', "}", "missing required field: provider"),
        (
            "environment tooling { tool python { ",
            "} }",
            "missing required field: version",
        ),
        (
            "pipeline qa { validate }\npipeline ",
            "qa { test }",
            "duplicate or reserved workflow name",
        ),
        (
            "environment base {}\nenvironment ",
            "base {}",
            "duplicate environment 'base'",
        ),
        (
            'environment base { sdk kit { version = "1" } sdk ',
            'kit { version = "1.0" } }',
            "duplicate sdk requirement 'kit'",
        ),
        (
            "pipeline qa { package { ",
            "unlisted = @harbor } }",
            "unknown field: unlisted",
        ),
        ("pipeline qa { build { ", "scenes } }", "unknown field: scenes"),
    ],
)
def test_format_two_declaration_and_reference_anchors(
    tmp_path, run, before, after, diagnostic
):
    prefix = ("\ufeffformat 2\r\n# Québec 🗺\r\n" + SCENE_ENGINE + before).encode()
    (tmp_path / "Build.dh").write_bytes(prefix + after.encode())
    run("check", code=2, stderr=f"byte {len(prefix) + 1}: {diagnostic}\n")


def test_format_two_accepts_forward_parent_and_normalized_inherited_pins(tmp_path, run):
    (tmp_path / "Build.dh").write_text(
        "format 2\npipeline harbor { validate environment = @harbor }\n"
        'environment harbor { extends = @parent tool toolchain { version = "1" } '
        'sdk toolchain { version = "2" } }\n'
        'environment parent { extends = @engine.default tool toolchain { version = "1.0.0" } }\n'
        + SCENE_ENGINE
        + 'store harbor { provider = directory path = "qa" }\n',
        encoding="utf-8",
    )
    assert run("check") == "Definition valid\n"


@pytest.mark.parametrize(
    "number", ["02", "2_0", "2.0", "2Engine", "1editor", "99", "+2", "-2"]
)
def test_malformed_and_unsupported_headers_fail_before_declarations(
    tmp_path, run, number
):
    prefix = "\ufeff# Québec\r\nformat "
    source = prefix + number + "\nengine unknown {"
    (tmp_path / "Build.dh").write_bytes(source.encode())
    run(
        "check",
        code=2,
        stderr=f"byte {len(prefix.encode()) + 1}: expected format 1 or format 2\n",
    )


@pytest.mark.parametrize(
    ("header", "byte", "diagnostic"),
    [
        ("", 1, "expected format"),
        ("engine unreal {", 1, "expected format"),
        ("format", 7, "expected format 1 or format 2"),
        ("format 2", 9, "missing engine declaration"),
        (
            'format 2 engine unreal { project = "Game" ',
            43,
            "expected an identifier, got end of input",
        ),
    ],
)
def test_definition_header_and_eof_locations(tmp_path, run, header, byte, diagnostic):
    (tmp_path / "Build.dh").write_bytes(header.encode())
    run("check", code=2, stderr=f"byte {byte}: {diagnostic}\n")


@pytest.mark.parametrize(
    "invalid", [b"\x80", b"\xc0\xaf", b"\xed\xa0\x80", b"\xf4\x90\x80\x80", b"\xe2\x82"]
)
def test_format_two_rejects_invalid_utf8_even_in_comments(tmp_path, run, invalid):
    prefix = '\ufeffformat 2\r\nengine unreal { project = "Québec 🗺" }\r\n# '.encode()
    (tmp_path / "Build.dh").write_bytes(prefix + invalid)
    run("check", code=2, stderr=f"byte {len(prefix) + 1}: invalid UTF-8\n")


@pytest.mark.parametrize(
    ("original", "replacement"),
    [
        ('to = "qa"', "to = @qa"),
        ('configuration = "development"', "configuration = development"),
    ],
)
def test_format_one_rejects_format_two_spellings(
    tmp_path, run, harbor_definitions, original, replacement
):
    (tmp_path / "Build.dh").write_text(
        harbor_definitions[0].replace(original, replacement), encoding="utf-8"
    )
    run("check", code=2)


def test_environment_declarations_preserve_legacy_offline_preview(
    tmp_path, run, monkeypatch
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    (tmp_path / "Build.dh").write_text(
        "format 1\n"
        + SCENE_ENGINE
        + 'environment studio { tool compiler { version = "3.2" } }\n'
        'pipeline qa { environment = "engine.default" validate }\n',
        encoding="utf-8",
    )
    assert run("check") == "Definition valid\n"
    assert run("plan", "qa") == "validate\n"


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
        ("configuration = false", "false", "expected a string"),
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


@pytest.fixture
def build_variant_fixture(tmp_path, monkeypatch):
    platform, engine_platform, platform_dir, rid, extension = {
        "win32": ("windows", "Win64", "Windows", "win-x64", ".exe"),
        "linux": ("linux", "Linux", "Linux", "linux-x64", ""),
        "darwin": ("macos", "Mac", "Mac", "mac-arm64", ""),
    }[sys.platform]
    engine = tmp_path / "Fixture Engine"
    project_root = tmp_path / "Native & Project"
    binaries = engine / "Engine/Binaries"

    def write(path, content="fixture"):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def target(name, role):
        return write(
            project_root / "Source" / f"{name}.Target.cs",
            f"using UnrealBuildTool; public class {name}Target : TargetRules {{ "
            f"public {name}Target(TargetInfo Target) : base(Target) {{ Type = "
            f'TargetType.{role}; ExtraModuleNames.Add("Harbor"); }} }}',
        )

    def define(steps, recipe='environment = "inspection"'):
        write(
            tmp_path / "Build.dh",
            'format 1 engine unreal { project = "Native & Project/Harbor.uproject" } '
            f"environment inspection {{}} pipeline qa {{ {recipe} {steps} }}",
        )

    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(engine))
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(tmp_path / "worker"))
    write(engine / "Engine/Build/Build.version", '{"MajorVersion":5,"Changelist":123}')
    write(binaries / "DotNET/UnrealBuildTool/UnrealBuildTool.dll")
    automation = write(binaries / "DotNET/AutomationTool/AutomationTool.dll")
    editor = write(binaries / engine_platform / f"UnrealEditor-Cmd{extension}")
    if platform == "windows":
        for helper in (
            "ShaderCompileWorker.exe",
            "UnrealPak.exe",
            "BootstrapPackagedGame-Win64-Shipping.exe",
        ):
            write(editor.parent / helper)

        scripts = automation.parent / "AutomationScripts"
        write(scripts / "Scripts/net10.0/AutomationScripts.Automation.dll")
        write(scripts / "Platforms/Windows/net10.0/Win.Automation.dll")

    dotnet = write(binaries / "ThirdParty/DotNet/10.0" / rid / f"dotnet{extension}")
    write(dotnet.parent / "sdk/10.0.107/dotnet.dll")
    ubt = engine / "Engine/Source/Programs/UnrealBuildTool"
    write(ubt / "UnrealBuildTool.csproj", "<Project/>")
    write(ubt / "Platform" / platform_dir / f"UEBuild{platform_dir}.cs")
    write(
        project_root / "Harbor.uproject",
        '{"FileVersion":3,"Modules":[{"Name":"Harbor","Type":"Runtime"}]}',
    )
    for name, role in (
        ("Marina", "Game"),
        ("HarborClient", "Editor"),
        ("Breakwater", "Client"),
        ("Lighthouse", "Server"),
    ):
        target(name, role)

    return engine, platform, write, target, define, (editor, automation, dotnet)


def test_plan_and_doctor_keep_exact_build_variants(
    tmp_path, run, build_variant_fixture
):
    engine, platform, _, _, define, _ = build_variant_fixture
    define(
        'setup build { role = "editor" configuration = "debug" } '
        'build { role = "client" configuration = "test" } '
        'validate package { role = "server" configuration = "shipping" } '
        'package { configuration = "debuggame" }'
    )
    before = {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}
    run("check", stderr="")
    plan = json.loads(run("plan", "qa", "--engine", engine, "--json", stderr=""))
    doctor = json.loads(run("doctor", "qa", "--engine", engine, "--json", stderr=""))
    assert plan["host_target"] == doctor["host_target"] == platform
    expected = [
        ("editor", "debug", "HarborClient"),
        ("client", "test", "Breakwater"),
        ("server", "shipping", "Lighthouse"),
        ("game", "debuggame", "Marina"),
    ]
    for report in (plan, doctor):
        assert report["environment"]["status"] == "ready"
        assert [step["operation"] for step in report["steps"]] == [
            "setup",
            "build",
            "build",
            "validate",
            "package",
            "package",
        ]
        assert [step["build"] for step in report["steps"] if "build" in step] == [
            {
                "role": role,
                "configuration": configuration,
                "platform": platform,
                "target": target_name,
            }
            for role, configuration, target_name in expected
        ]

    for command in ("plan", "doctor"):
        console = run(command, "qa", stderr="")
        for role, configuration, target_name in expected:
            assert f"{role} {configuration} for {platform} -> {target_name}" in console

    assert before == {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}


@pytest.mark.parametrize("eligibility", ["unsupported", "unknown", "ambiguous"])
def test_variant_diagnostics_are_shared_and_read_only(
    tmp_path, run, build_variant_fixture, eligibility
):
    engine, platform, write, target, define, _ = build_variant_fixture
    define('setup build { role = "client" configuration = "test" }')
    if eligibility == "ambiguous":
        target("SecondClient", "Client")
    elif eligibility == "unknown":
        write(engine / "Engine/Build/Build.version", "{}")
    else:
        platform_name, architecture = {
            "windows": ("Win64", "x64"),
            "linux": ("Linux", "x64"),
            "macos": ("Mac", "arm64"),
        }[platform]
        write(engine / "Engine/Build/InstalledBuild.txt")
        write(
            engine / "Engine/Config/BaseEngine.ini",
            "[InstalledPlatforms]\nHasInstalledPlatformInfo=true\n"
            f'+InstalledPlatformConfigurations=(PlatformName="{platform_name}",'
            'Configuration="Development",PlatformType="Game",'
            f'Architecture="{architecture}",ProjectType="Any")\n',
        )

    before = {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    diagnostics = []
    for command in ("plan", "doctor"):
        for form in ((), ("--json",)):
            result = subprocess.run(
                [binary, command, "qa", *form],
                cwd=tmp_path,
                capture_output=True,
                text=True,
                timeout=15,
            )
            assert result.returncode == 2
            assert not result.stdout
            assert eligibility in result.stderr and "client test" in result.stderr
            assert "alternatives" in result.stderr.lower()
            diagnostics.append(result.stderr)

    run("run", "qa", "--out", "blocked", code=2, stderr=diagnostics[0])
    assert len(set(diagnostics)) == 1
    assert before == {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}


@pytest.mark.parametrize(
    ("variant", "steps", "expected", "diagnostic"),
    [
        (
            Variant.NATIVE,
            'build build { role = "editor" } build { role = "client" } build { role = "server" }',
            ["HarborGame", "HarborGameEditor", "HarborGameClient", "HarborGameServer"],
            None,
        ),
        (
            Variant.NAMED,
            'build build { role = "client" }',
            ["Marina", "Breakwater"],
            None,
        ),
        (Variant.MISSING, 'build { role = "server" }', [], "target unsupported"),
        (Variant.AMBIGUOUS, "build", [], "target ambiguous"),
        (Variant.AMBIGUOUS, "package", [], "target ambiguous"),
        (
            Variant.AMBIGUOUS,
            'package { configuration = "development" }',
            [],
            "target ambiguous",
        ),
        (Variant.INVALID, 'build { role = "server" }', [], "target unknown"),
        (
            Variant.AMBIGUOUS,
            'build { target = "HarborAlternate" } package { role = "game" target = "HarborGame" }',
            ["HarborAlternate", "HarborGame"],
            None,
        ),
        (
            Variant.PROGRAM,
            'build { role = "program" target = "HarborTool" }',
            ["HarborTool"],
            None,
        ),
        (Variant.PROGRAM, 'build { role = "program" }', ["HarborTool"], None),
        (Variant.PROGRAM, 'package { role = "program" }', [], "cannot be packaged"),
        (Variant.NATIVE, 'build { target = "HarborGameEditor" }', [], "role"),
        (Variant.NAMED, 'build { target = "marina" }', [], "target unsupported"),
        (Variant.INVALID, 'build { target = "HarborGame" }', [], "target unknown"),
    ],
)
def test_qualification_targets_use_production_discovery(
    tmp_path, run, build_variant_fixture, variant, steps, expected, diagnostic
):
    descriptor = materialize(tmp_path / "qualification", variant)
    (tmp_path / "Build.dh").write_text(
        f'format 1 engine unreal {{ project = "qualification/{descriptor.name}" }} '
        f'environment inspection {{}} pipeline qa {{ environment = "inspection" {steps} }}',
        encoding="utf-8",
    )
    before = {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}
    if diagnostic:
        binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
        for args in (
            ("plan", "qa", "--json"),
            ("doctor", "qa"),
            ("run", "qa", "--out", "blocked"),
        ):
            result = subprocess.run(
                [binary, *args],
                cwd=tmp_path,
                capture_output=True,
                text=True,
                timeout=15,
            )
            assert result.returncode == 2
            assert diagnostic in result.stderr.lower()
            if diagnostic == "target ambiguous":
                assert "HarborGame" in result.stderr
                assert "HarborAlternate" in result.stderr

            assert not result.stdout
    else:
        engine_platform = {"win32": "windows", "linux": "linux", "darwin": "macos"}[
            sys.platform
        ]
        for command in ("plan", "doctor"):
            report = json.loads(run(command, "qa", "--json", stderr=""))
            assert [step["build"]["target"] for step in report["steps"]] == expected
            console = run(command, "qa", stderr="")
            for name in expected:
                assert f"for {engine_platform} -> {name}" in console

    assert before == {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}


@pytest.mark.parametrize(
    "failure",
    ["installed", "unknown", "dotnet", "duplicate", "configuration", "platform"],
)
def test_named_program_blocks_unqualified_requests_before_setup(
    tmp_path, run, build_variant_fixture, failure
):
    engine, platform, write, _, _, (_, _, dotnet) = build_variant_fixture
    descriptor = materialize(tmp_path / "program", Variant.PROGRAM)
    rule = descriptor.parent / "Source/HarborTool.Target.cs"
    original = rule.read_text(encoding="utf-8")
    if failure == "installed":
        write(engine / "Engine/Build/InstalledBuild.txt")
        native, architecture = {
            "windows": ("Win64", "x64"),
            "linux": ("Linux", "x64"),
            "macos": ("Mac", "arm64"),
        }[platform]
        write(
            engine / "Engine/Config/BaseEngine.ini",
            "[InstalledPlatforms]\nHasInstalledPlatformInfo=true\n"
            f'+InstalledPlatformConfigurations=(PlatformName="{native}",'
            'Configuration="Development",PlatformType="Program",'
            f'Architecture="{architecture}",ProjectType="Code")\n',
        )
        expected = "requires a source-built engine"
    elif failure == "unknown":
        (
            engine / "Engine/Source/Programs/UnrealBuildTool/UnrealBuildTool.csproj"
        ).unlink()
        expected = "target unknown"
    elif failure == "dotnet":
        dotnet.unlink()
        expected = (
            "Restore the Unreal source setup entry point"
            if platform == "windows"
            else "verify the bundled .NET host for this platform"
        )
    elif failure == "duplicate":
        write(rule.parent / "duplicate/HarborTool.Target.cs", original)
        expected = "target ambiguous"
    elif failure == "configuration":
        write(
            rule,
            original.replace(
                "public class",
                "[SupportedConfigurations(UnrealTargetConfiguration.Shipping)]\npublic class",
            ),
        )
        expected = "excludes this configuration or platform"
    else:
        foreign = "Linux" if platform == "windows" else "Win64"
        write(
            rule,
            original.replace(
                "UnrealPlatformClass.Desktop", f"UnrealTargetPlatform.{foreign}"
            ),
        )
        expected = "excludes this configuration or platform"

    write(
        tmp_path / "Build.dh",
        'format 1 engine unreal { project = "program/HarborTool.uproject" } '
        'environment inspection {} pipeline qa { environment = "inspection" setup '
        'build { role = "program" target = "HarborTool" } }',
    )
    before = {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}
    assert run("check") == "Definition valid\n"
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    for args in (
        ("plan", "qa"),
        ("doctor", "qa", "--json"),
        ("run", "qa", "--out", "blocked"),
    ):
        result = subprocess.run(
            [binary, *args], cwd=tmp_path, capture_output=True, text=True, timeout=15
        )
        if failure == "dotnet" and platform == "windows":
            assert result.returncode == 3
            assert expected in result.stdout
        else:
            assert result.returncode == 2
            assert expected in result.stderr
            assert not result.stdout

    assert before == {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}


def install_python_fixture(destination, monkeypatch):
    interpreter = Path(sys._base_executable).resolve(strict=True)
    if sys.platform == "win32":
        shutil.copyfile(interpreter, destination)
        for library in interpreter.parent.glob("*.dll"):
            if library.name.startswith(("python", "vcruntime")):
                shutil.copyfile(library, destination.parent / library.name)

        monkeypatch.setenv("PYTHONHOME", sys.base_prefix)
    else:
        destination.unlink()
        destination.symlink_to(interpreter)


@pytest.fixture
def runtime_build_fixture(build_variant_fixture, monkeypatch):
    _, platform, _, _, _, tools = build_variant_fixture
    editor, automation, dotnet = tools
    install_python_fixture(dotnet, monkeypatch)
    fixture = Path(__file__).with_name("unreal_build_tool.py")
    shutil.copyfile(fixture, automation)
    shutil.copyfile(
        fixture, automation.parent.parent / "UnrealBuildTool/UnrealBuildTool.dll"
    )
    native = {"windows": "Win64", "linux": "Linux", "macos": "Mac"}[platform]
    monkeypatch.setenv("BUILD_FIXTURE_PLATFORM", native)
    monkeypatch.delenv("BUILD_FIXTURE_MODE", raising=False)
    return build_variant_fixture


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


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 source setup")
@pytest.mark.parametrize(
    "failure", ["", "uat-fails", "uat-omits-product", "identity-changed"]
)
def test_source_package_setup_prepares_tools_before_running(
    tmp_path, run, runtime_build_fixture, failure
):
    engine, _, write, _, _, (editor, automation, _) = runtime_build_fixture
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


@pytest.mark.parametrize(
    ("role", "target"), [("client", "Breakwater"), ("server", "Lighthouse")]
)
def test_named_role_package_rejects_game_receipt(
    tmp_path, run, runtime_build_fixture, monkeypatch, role, target
):
    _, _, _, _, define, _ = runtime_build_fixture
    define(f'package {{ role = "{role}" target = "{target}" }}')
    monkeypatch.setenv("PACKAGE_FIXTURE_MODE", "wrong-role")
    run("run", "qa", "--out", "wrong-role", code=1)
    path = tmp_path / "wrong-role/step-1/package-result.json"
    report = json.loads(path.read_text())
    assert report["exit_code"] == 0
    assert report["identity"]["role"] == role
    assert report["identity"]["target"] == target
    assert report["outcome"] == "evidence_unavailable"
    assert "does not match the qualified target" in report["reason"]


@pytest.mark.parametrize("mode", ["", "wrong-target"])
def test_named_packages_verify_each_target_receipt(
    tmp_path, run, runtime_build_fixture, monkeypatch, mode
):
    _, _, _, target, define, _ = runtime_build_fixture
    target("HarborAlternate", "Game")
    define('package { target = "Marina" } package { target = "HarborAlternate" }')
    monkeypatch.setenv("PACKAGE_FIXTURE_MODE", mode)
    run("run", "qa", "--out", "named", code=1 if mode else 0)
    for index, target_name in enumerate(("Marina", "HarborAlternate"), start=1):
        step = tmp_path / "named" / f"step-{index}"
        report = json.loads((step / "package-result.json").read_text())
        assert report["identity"]["target"] == target_name
        assert f"-target={target_name}" in report["command"]
        if mode:
            assert report["outcome"] == "evidence_unavailable"
            assert "does not match the qualified target" in report["reason"]
            assert not (step.parent / "step-2").exists()
            break

        assert report["outcome"] == "succeeded"
        assert (
            json.loads(Path(report["source_receipt"]).read_text())["TargetName"]
            == target_name
        )


def test_standalone_builds_use_exact_targets_and_report_repeat_outputs(
    tmp_path, run, runtime_build_fixture
):
    _, platform, write, _, define, _ = runtime_build_fixture
    define(
        'setup build build { configuration = "debuggame" } '
        'build { role = "editor" } build { role = "client" configuration = "test" } '
        'build { role = "server" configuration = "shipping" } package'
    )
    definition = tmp_path / "Build.dh"
    definition.write_text(
        definition.read_text(encoding="utf-8").replace(
            "environment inspection {}",
            'environment inspection { sdk console { version = "7" } }',
        ),
        encoding="utf-8",
    )
    sdk = tmp_path / "worker/sdk/id-console"
    write(sdk / "include/console.h")
    write(sdk / "version.txt", "7")
    project = tmp_path / "Native & Project/Harbor.uproject"
    unrelated = write(project.parent / "Binaries/stale-other-binary.exe")
    expected = [
        ("game", "development", "Marina", "Development"),
        ("game", "debuggame", "Marina", "DebugGame"),
        ("editor", "development", "HarborClient", "Development"),
        ("client", "test", "Breakwater", "Test"),
        ("server", "shipping", "Lighthouse", "Shipping"),
    ]
    timestamps = {}
    for output in ("compiled", "repeat"):
        assert "Succeeded:" in run("run", "qa", "--out", output, stderr="")
        root = tmp_path / output
        assert (root / "step-7/packaged.bin").read_bytes() == b"package"
        assert (
            json.loads((root / "environment.json").read_text())["status"] == "verified"
        )
        for index, (role, config, target, ue_config) in enumerate(expected, start=2):
            step = root / f"step-{index}"
            report = json.loads((step / "build-result.json").read_text())
            assert (report["role"], report["configuration"], report["target"]) == (
                role,
                config,
                target,
            )
            assert report["platform"] == platform
            assert Path(report["project"]) == project
            assert report["outcome"] == "succeeded" and report["exit_code"] == 0
            native = os.environ["BUILD_FIXTURE_PLATFORM"]
            log = json.loads((step / "child.json").read_text())
            assert log["args"][:3] == [target, native, ue_config]
            assert Path(log["sdk"]) == sdk
            assert (step / report["manifest"]).is_file()
            receipt = step / report["receipt"]
            assert receipt.read_bytes() == Path(report["source_receipt"]).read_bytes()
            assert json.loads(receipt.read_text())["TargetName"] == target
            binary = project.parent / "Binaries" / native / f"{target}-{ue_config}.bin"
            assert report["binaries"] == [{"path": str(binary), "size": len(target)}]
            assert (
                timestamps.setdefault(binary, binary.stat().st_mtime_ns)
                == binary.stat().st_mtime_ns
            )

    assert unrelated.is_file()


@pytest.mark.parametrize("edition", [1, 2])
def test_exact_packages_keep_variant_commands_and_outputs_separate(
    tmp_path, run, runtime_build_fixture, edition
):
    _, platform, _, _, define, _ = runtime_build_fixture
    define(
        'package { configuration = "development" } '
        'package { configuration = "shipping" } '
        'package { configuration = "debuggame" } '
        'package { role = "client" configuration = "development" } '
        'package { role = "server" configuration = "shipping" }'
    )
    if edition == 2:
        definition = tmp_path / "Build.dh"
        source = definition.read_text(encoding="utf-8").replace(
            "format 1", "format 2", 1
        )
        source = source.replace(
            'environment = "inspection"', "environment = @inspection"
        )
        for value in ("development", "shipping", "debuggame", "client", "server"):
            source = source.replace(f'"{value}"', value)

        definition.write_text(source, encoding="utf-8")

    run("run", "qa", "--out", "packages", stderr="")
    expected = [
        ("game", "development", "Marina", "Development", []),
        ("game", "shipping", "Marina", "Shipping", []),
        ("game", "debuggame", "Marina", "DebugGame", []),
        ("client", "development", "Breakwater", "Development", ["-client"]),
        ("server", "shipping", "Lighthouse", "Shipping", ["-server", "-noclient"]),
    ]
    native = os.environ["BUILD_FIXTURE_PLATFORM"]
    for index, (role, config, target, spelling, flags) in enumerate(expected, start=1):
        step = tmp_path / "packages" / f"step-{index}"
        result = json.loads((step / "package-result.json").read_text())
        assert (result["role"], result["configuration"], result["target"]) == (
            role,
            config,
            target,
        )
        assert result["platform"] == platform and result["outcome"] == "succeeded"
        args = json.loads((step / "archive/child.json").read_text())
        assert f"-target={target}" in args
        config_flag = "serverconfig" if role == "server" else "clientconfig"
        platform_flag = "serverplatform" if role == "server" else "platform"
        assert f"-{config_flag}={spelling}" in args
        assert f"-{platform_flag}={native}" in args
        assert [
            arg for arg in args if arg in ("-client", "-server", "-noclient")
        ] == flags
        assert f"-stagingdirectory={step / 'stage'}" in args
        assert f"-archivedirectory={step / 'archive'}" in args
        assert (step / "archive/packaged.bin").read_bytes() == b"package"


@pytest.mark.parametrize(
    ("mode", "cli_code", "exit_code", "outcome"),
    [
        ("fail", 1, 47, "failed"),
        ("no-manifest", 3, 0, "evidence_unavailable"),
        ("wrong-receipt", 3, 0, "evidence_unavailable"),
        ("missing-binary", 3, 0, "evidence_unavailable"),
        ("unlisted-binary", 3, 0, "evidence_unavailable"),
    ],
)
def test_failed_build_stops_pipeline_and_keeps_step_result(
    tmp_path,
    run,
    runtime_build_fixture,
    monkeypatch,
    mode,
    cli_code,
    exit_code,
    outcome,
):
    _, _, _, _, define, _ = runtime_build_fixture
    define("build package")
    run("run", "qa", "--out", "prior")
    monkeypatch.setenv("BUILD_FIXTURE_MODE", mode)
    run("run", "qa", "--out", "failure", code=cli_code)
    directory = tmp_path / "failure"
    report = json.loads((directory / "step-1/build-result.json").read_text())
    assert report["outcome"] == outcome and report["exit_code"] == exit_code
    assert report["target"] == "Marina" and "binaries" not in report
    assert not (directory / "step-2").exists()


def test_preflight_compiles_then_validates_then_tests(
    tmp_path, run, runtime_build_fixture, monkeypatch
):
    _, _, write, _, define, (editor, _, _) = runtime_build_fixture
    define("validate")
    install_python_fixture(editor, monkeypatch)
    write(
        tmp_path / "Native & Project/Harbor.uproject",
        """import sys
from pathlib import Path
root = Path(sys.argv[0]).parent
marker = root / "validation"
if "-run=DataValidation" in sys.argv:
    assert (root / "Binaries").is_dir()
    marker.touch()
else:
    assert marker.is_file()
    for arg in sys.argv[1:]:
        if arg.startswith("-ReportExportPath="):
            (Path(arg.split("=", 1)[1]) / "index.json").touch()
        if arg.startswith("-abslog="):
            Path(arg.split("=", 1)[1]).write_text(
                "LogAutomationCommandLine: Display: Running 1 Automation Tests", encoding="utf-8"
            )
""",
    )
    run("run", "preflight", "--out", "preflight", stderr="")
    report = json.loads((tmp_path / "preflight/step-1/build-result.json").read_text())
    assert report["target"] == "HarborClient"
    assert report["outcome"] == "succeeded"
    assert (tmp_path / "preflight/step-3/index.json").is_file()


@pytest.mark.parametrize(
    ("step", "fixture_option", "report"),
    [
        ("build", "BUILD_FIXTURE_MODE", "build-result.json"),
        (
            'package { configuration = "shipping" }',
            "PACKAGE_FIXTURE_MODE",
            "package-result.json",
        ),
    ],
)
def test_cancelled_unreal_step_stops_before_packaging(
    tmp_path, runtime_build_fixture, monkeypatch, step, fixture_option, report
):
    if sys.platform == "win32":
        import ctypes

        if not ctypes.windll.kernel32.GetConsoleCP():
            pytest.skip("Console required to deliver CTRL_BREAK_EVENT")

    _, _, _, _, define, _ = runtime_build_fixture
    define(f"{step} package")
    monkeypatch.setenv(fixture_option, "cancel")
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    output = tmp_path / "cancelled"
    flags = subprocess.CREATE_NEW_PROCESS_GROUP if sys.platform == "win32" else 0
    with subprocess.Popen(
        [binary, "run", "qa", "--out", output],
        cwd=tmp_path,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        creationflags=flags,
    ) as process:
        try:
            deadline = time.monotonic() + 8
            while not (output / "step-1/child.json").exists():
                assert process.poll() is None and time.monotonic() < deadline
                time.sleep(0.02)

            cancellation = (
                signal.CTRL_BREAK_EVENT if sys.platform == "win32" else signal.SIGTERM
            )
            process.send_signal(cancellation)
            (tmp_path / "Native & Project/release").touch()
            stdout, stderr = process.communicate(timeout=12)
        finally:
            if process.poll() is None:
                process.kill()

    assert process.returncode == 3, (stdout, stderr)
    result = json.loads((output / "step-1" / report).read_text())
    assert result["outcome"] == "cancelled"
    assert not (output / "step-2").exists()


@pytest.fixture
def launcher_variant_fixture(build_variant_fixture):
    launcher_root = os.environ.get("DARKHEPHY_QUALIFY_TARGETS_ROOT")
    if not launcher_root:
        pytest.skip(
            "Set DARKHEPHY_QUALIFY_TARGETS_ROOT for exact Launcher identity fixtures"
        )

    launcher = Path(launcher_root) / "UE_5.8/UE_5.8"
    engine, _, write, _, _, _ = build_variant_fixture
    for metadata in (
        "Engine/Build/Build.version",
        "Engine/Build/InstalledBuild.txt",
        "Engine/Binaries/Win64/UnrealEditor.modules",
    ):
        target = engine / metadata
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(launcher / metadata, target)

    rows = "".join(
        '+InstalledPlatformConfigurations=(PlatformName="Win64",'
        f'Configuration="{configuration}",PlatformType="{role}",'
        'Architecture="x64",ProjectType="Any")\n'
        for role, configuration in (
            ("Editor", "Development"),
            ("Game", "Development"),
            ("Game", "Shipping"),
        )
    )
    write(
        engine / "Engine/Config/BaseEngine.ini",
        "[InstalledPlatforms]\nHasInstalledPlatformInfo=true\n" + rows,
    )
    return build_variant_fixture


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


def test_check_accepts_multiple_strict_package_publications(tmp_path, run):
    definition = tmp_path / "Build.dh"
    workflow = (
        'format 1 engine unreal { project = "Harbor.uproject" '
        'scenes = { quay = "/Game/Quay" } } '
        'pipeline qa { package { scenes = ["quay"] strict = true } '
        'publish { to = "qa" } package { configuration = "shipping" '
        'scenes = ["quay"] strict = true } publish { to = "qa" } } '
        'store qa { provider = "directory" path = "artifacts/qa" }'
    )
    definition.write_text(workflow, encoding="utf-8")
    run("check")

    definition.write_text(
        workflow.replace(
            'configuration = "shipping" scenes = ["quay"] strict = true',
            'configuration = "shipping" scenes = ["quay"] strict = false',
        ),
        encoding="utf-8",
    )
    rejected = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True), "check"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert rejected.returncode == 2
    assert "nearest preceding package to use strict = true" in rejected.stderr
    assert not (tmp_path / "artifacts").exists()


def test_publish_binds_to_the_nearest_package_after_runtime_strict_resolution(
    tmp_path, run
):
    (tmp_path / "Build.dh").write_text(
        """format 2
parameter verify { type = boolean default = true }
engine unreal { project = "Harbor.uproject" scenes = { quay = "/Game/Quay" } }
store qa { provider = directory path = "artifacts/qa" }
pipeline qa {
    package { scenes = [@quay] strict = true }
    package { scenes = [@quay] strict = $verify }
    publish { to = @qa }
}
""",
        encoding="utf-8",
    )
    run("check", "--input", "verify=true")
    rejected = subprocess.run(
        [
            Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True),
            "check",
            "--input",
            "verify=false",
        ],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert rejected.returncode == 2
    assert "nearest preceding package to use strict = true" in rejected.stderr
    assert not (tmp_path / "artifacts").exists()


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
        " | run NAME [--out NEW_DIR] [--input NAME=VALUE]... [--managed-setup-only]",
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
    (build / "Build.version").write_text(
        '{"MajorVersion":5,"Changelist":123}', encoding="utf-8"
    )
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

    run("run", "prepare", "--out", "noop", stderr="")
    result = json.loads(
        (tmp_path / "noop/environment.json").read_text(encoding="utf-8")
    )
    assert result["status"] == "verified"
    assert result["preparation"] == []
    assert result["requirements"] == []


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


def test_run_blocks_missing_dependencies_without_setup(
    tmp_path, run, environment_plan_worker
):
    root, staged, _, payload, grants = environment_plan_worker
    grants()
    payload(staged, "sdk", "console", "7")
    payload(staged, "tool", "formatter", "1")

    output = run("run", "inspect", "--out", "blocked", code=3)
    assert "The workflow has no setup step" in output
    assert not (root / "sdk/id-console").exists()
    assert not (root / "tool/id-formatter").exists()
    assert not (tmp_path / "blocked").exists()


def test_run_setup_only_prepares_in_plan_order_and_reuses(
    tmp_path, run, environment_plan_worker
):
    root, staged, profile, payload, grants = environment_plan_worker
    grants()
    payload(staged, "sdk", "console", "7")
    payload(staged, "tool", "formatter", "1")

    if sys.platform != "win32":
        assert "Preparing dependencies requires Windows x64" in run(
            "run", "prepare", "--out", "unsupported", code=3
        )
        assert not (tmp_path / "unsupported").exists()
        assert not (root / "sdk/id-console").exists()
        return

    preview = json.loads(run("plan", "prepare", "--json"))
    run("run", "prepare", "--out", "first", stderr="")
    result = json.loads(
        (tmp_path / "first/environment.json").read_text(encoding="utf-8")
    )
    assert result["status"] == "verified"
    assert [(row["kind"], row["name"]) for row in result["preparation"]] == [
        (action["kind"], action["name"])
        for action in preview["steps"][0]["setup"]["actions"]
    ]
    assert [row["outcome"] for row in result["preparation"]] == [
        "installed",
        "installed",
    ]
    assert all(row["inspection"] == "satisfied" for row in result["requirements"])

    profile.unlink()
    run("run", "prepare", "--out", "repeat", stderr="")
    result = json.loads(
        (tmp_path / "repeat/environment.json").read_text(encoding="utf-8")
    )
    assert result["status"] == "verified"
    assert result["preparation"] == []
    assert all(row["inspection"] == "satisfied" for row in result["requirements"])


def test_run_denied_plan_does_not_prepare_any_dependency(
    tmp_path, run, environment_plan_worker
):
    root, staged, _, payload, grants = environment_plan_worker
    grants(console="8")
    payload(staged, "sdk", "console", "7")
    payload(staged, "tool", "formatter", "1")

    output = run("run", "prepare", "--out", "denied", code=3)
    assert "does not authorize" in output
    assert not (root / "tool/id-formatter").exists()
    assert not (root / "sdk/id-console").exists()
    assert not (tmp_path / "denied").exists()


def make_environment_runtime_worker(tmp_path, monkeypatch):
    (tmp_path / "Game.uproject").write_text("{}", encoding="utf-8")
    engine = tmp_path / "Fixture Engine"
    platform = {"win32": "Win64", "linux": "Linux", "darwin": "Mac"}[sys.platform]
    rid = {"win32": "win-x64", "linux": "linux-x64", "darwin": "mac-arm64"}[
        sys.platform
    ]
    binaries = engine / "Engine/Binaries"
    ext = ".exe" if sys.platform == "win32" else ""
    editor = binaries / platform / f"UnrealEditor-Cmd{ext}"
    runtime = binaries / "ThirdParty/DotNet/fixture" / rid / f"dotnet{ext}"
    editor.parent.mkdir(parents=True)
    runtime.parent.mkdir(parents=True)
    runtime.touch()
    automation = binaries / "DotNET/AutomationTool/AutomationTool.dll"
    automation.parent.mkdir(parents=True)
    automation.touch()
    if sys.platform == "win32":
        binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
        shutil.copyfile(binary.with_name("provisioning_fixture.exe"), editor)
    else:
        editor.write_text(
            '#!/bin/sh\nprintf "%s\\n" "$DARKHEPHY_TOOL_COMPILER" "$DARKHEPHY_SDK_CONSOLE" '
            '"$DARKHEPHY_SDK_UNRELATED" "$ENV07_INHERITED" > "$(dirname "$1")/engine-visited.txt"\n',
            encoding="utf-8",
        )
        editor.chmod(0o755)

    root = tmp_path / "Worker Dépendencies"
    staged = tmp_path / "Operator Staging"
    profile = tmp_path / "operator.json"
    root.mkdir()
    staged.mkdir()
    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(engine))
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(root))
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    monkeypatch.setenv("ENV07_INHERITED", "inherited")
    monkeypatch.setenv(
        "darkhephy_tool_compiler"
        if sys.platform == "win32"
        else "DARKHEPHY_TOOL_COMPILER",
        "parent",
    )
    monkeypatch.delenv("DARKHEPHY_SDK_UNRELATED", raising=False)
    monkeypatch.delenv("DARKHEPHY_SDK_CONSOLE", raising=False)

    def define(*, sdk_version="7", tool=True, extra="", steps="setup validate"):
        (tmp_path / "Build.dh").write_text(
            'format 1\nengine unreal { project = "Game.uproject" }\n'
            f'environment studio {{ sdk console {{ version = "{sdk_version}" }} {extra}'
            + ('tool compiler { version = "3.2" } ' if tool else "")
            + '}\nenvironment other { sdk unrelated { version = "9" } }\n'
            f'pipeline qa {{ environment = "studio" {steps} }}\n',
            encoding="utf-8",
        )

    return root, staged, profile, tmp_path / "engine-visited.txt", define


@pytest.fixture
def environment_runtime_worker(tmp_path, monkeypatch):
    return make_environment_runtime_worker(tmp_path, monkeypatch)


@pytest.fixture
def installer_workspace():
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    # Recent Python versions give pytest temp roots a private Windows ACL.
    # Use the normal worker ACL so the restricted installer can traverse the fixture.
    directory = binary.parent / f"installer-test-{uuid4().hex[:12]}"
    directory.mkdir()
    try:
        yield directory
    finally:
        shutil.rmtree(directory)


@pytest.mark.parametrize("prepared", [True, False])
def test_run_uses_same_child_environment_for_prepared_and_missing_worker(
    tmp_path, run, environment_runtime_worker, prepared
):
    root, staged, profile, marker, define = environment_runtime_worker
    define()
    if not prepared and sys.platform != "win32":
        pytest.skip("Provisioning writes require Windows x64")

    ext = ".exe" if sys.platform == "win32" else ""
    tool = (root if prepared else staged) / "tool/id-compiler/bin" / f"tool{ext}"
    tool.parent.mkdir(parents=True)
    shutil.copyfile(sys.executable, tool)
    tool.chmod(0o755)
    (tool.parent.parent / "version.txt").write_text("3.2\n", encoding="ascii")

    sdk = (root if prepared else staged) / "sdk/id-console"
    (sdk / "include").mkdir(parents=True)
    (sdk / "include/fixture.h").write_text("// SDK\n", encoding="ascii")
    (sdk / "version.txt").write_text("7\n", encoding="ascii")
    if not prepared:
        archive = tmp_path / "console.tar"
        with tarfile.open(archive, "w", format=tarfile.USTAR_FORMAT) as package:
            package.add(sdk / "version.txt", arcname="version.txt")
            package.add(sdk / "include", arcname="include")

        profile.write_text(
            json.dumps(
                {
                    "schema": 1,
                    "prepare": {
                        "tool": {
                            "compiler": {
                                "version": "3.2",
                                "sourceRoot": staged.as_posix(),
                            }
                        },
                        "sdk": {
                            "console": {
                                "version": "7",
                                "provider": "archive",
                                "payload": archive.as_posix(),
                                "sha256": hashlib.sha256(
                                    archive.read_bytes()
                                ).hexdigest(),
                            }
                        },
                    },
                }
            ),
            encoding="utf-8",
        )

    for output in ("first", "repeat", "verify_only"):
        if output == "verify_only":
            define(steps="validate")

        run("run", "qa", "--out", output, stderr="")
        child_tool, child_sdk, unrelated, inherited = marker.read_text(
            encoding="utf-8"
        ).splitlines()
        assert Path(child_tool) == root / "tool/id-compiler/bin" / f"tool{ext}"
        assert Path(child_sdk) == root / "sdk/id-console"
        assert unrelated == ""
        assert inherited == "inherited"
        marker.unlink()
        result = json.loads(
            (tmp_path / output / "environment.json").read_text(encoding="utf-8")
        )
        assert result["status"] == "verified"
        assert [row["inspection"] for row in result["requirements"]] == [
            "satisfied",
            "satisfied",
        ]
        if not prepared and output == "first":
            assert [
                (row["action"], row["outcome"]) for row in result["preparation"]
            ] == [
                ("activate_staged_dependency", "installed"),
                ("extract_managed_archive", "installed"),
            ]
        else:
            assert result["preparation"] == []

    run("run", "validate", "--out", "legacy", stderr="")
    assert marker.read_text(encoding="utf-8").splitlines() == [
        "parent",
        "",
        "",
        "inherited",
    ]
    assert not (tmp_path / "legacy/environment.json").exists()
    assert os.environ.get("DARKHEPHY_TOOL_COMPILER") == "parent"
    assert "DARKHEPHY_SDK_CONSOLE" not in os.environ


@pytest.mark.skipif(
    sys.platform != "win32", reason="Unattended installer requires Windows x64"
)
@pytest.mark.parametrize(
    "failure", ["denied", "verification", "installer", "cancelled"]
)
def test_runtime_stops_after_preparation_failure(
    installer_workspace, failure, monkeypatch
):
    import ctypes

    if ctypes.windll.shell32.IsUserAnAdmin():
        pytest.skip("Unattended installer requires a non-elevated worker")

    if failure == "cancelled" and not ctypes.windll.kernel32.GetConsoleCP():
        pytest.skip("Console required to deliver CTRL_BREAK_EVENT")

    tmp_path = installer_workspace
    root, staged, profile, marker, define = make_environment_runtime_worker(
        tmp_path, monkeypatch
    )
    define(
        sdk_version="3.2",
        tool=False,
        extra='sdk ready { version = "1" } sdk second { version = "2" }',
    )
    ready = root / "sdk/id-ready"
    second = staged / "sdk/id-second"
    for directory, version in [(ready, "1"), (second, "2")]:
        (directory / "include").mkdir(parents=True)
        (directory / "include/fixture.h").write_text("// fixture\n", encoding="ascii")
        (directory / "version.txt").write_text(version, encoding="ascii")

    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    installer = tmp_path / "fixture.exe"
    shutil.copyfile(binary.with_name("provisioning_fixture.exe"), installer)
    grants = {
        "schema": 1,
        "prepare": {
            "sdk": {
                "console": {
                    "version": "3.2",
                    "provider": "installer",
                    "payload": installer.as_posix(),
                    "sha256": hashlib.sha256(installer.read_bytes()).hexdigest(),
                },
                "second": {"version": "2", "sourceRoot": staged.as_posix()},
            }
        },
    }
    profile.write_text(json.dumps(grants), encoding="utf-8")
    if failure == "installer":
        (tmp_path / "fail-installer").touch()
    else:
        (tmp_path / "gate-installer").touch()

    flags = subprocess.CREATE_NEW_PROCESS_GROUP if failure == "cancelled" else 0
    command = [binary, "run", "qa", "--out", "failed"]
    with subprocess.Popen(
        command,
        cwd=tmp_path,
        creationflags=flags,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    ) as process:
        try:
            if failure != "installer":
                header = (
                    root
                    / "sdk/.darkhephy-prepare-id-console.stage/io/installation/include/fixture.h"
                )
                deadline = time.monotonic() + 10
                while (
                    not header.exists()
                    and process.poll() is None
                    and time.monotonic() < deadline
                ):
                    time.sleep(0.02)

                assert header.exists(), (
                    process.communicate()
                    if process.poll() is not None
                    else "installer did not reach the gate"
                )
                if failure == "denied":
                    del grants["prepare"]["sdk"]["second"]
                    changed_profile = profile.with_suffix(".new")
                    changed_profile.write_text(json.dumps(grants), encoding="utf-8")
                    changed_profile.replace(profile)
                elif failure == "verification":
                    (ready / "version.txt").write_text("9", encoding="ascii")
                else:
                    process.send_signal(signal.CTRL_BREAK_EVENT)

                if failure != "cancelled":
                    (tmp_path / "release-installer").touch()

            stdout, stderr = process.communicate(timeout=20)
        finally:
            if process.poll() is None:
                process.kill()

    assert process.returncode == 3, (stdout, stderr)
    assert not marker.exists()
    assert not (tmp_path / "unexpected-write.txt").exists()
    report = json.loads(
        (tmp_path / "failed/environment.json").read_text(encoding="utf-8")
    )
    assert report["status"] == ("cancelled" if failure == "cancelled" else "failed")
    if failure == "denied":
        assert report["preparation"][-1]["failure"] == "denied"
        assert not (root / "sdk/id-second").exists()
    elif failure == "verification":
        assert [item["inspection"] for item in report["requirements"]] == [
            "satisfied",
            "incompatible",
            "satisfied",
        ]
        assert "Could not verify sdk ready" in report["reason"]
    else:
        assert report["preparation"][0]["outcome"] == "failed"
        assert not (root / "sdk/id-console").exists()
        if failure == "installer":
            assert "exit code 3010" in report["reason"]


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
    assert run("run", "strict_drop", "--out", "strict", code=2) == ""
    assert report["environment"]["reason"] in run(
        "run", "prepare_validate", "--out", "unqualified", code=3
    )
    assert not (tmp_path / "strict").exists()
    assert not (tmp_path / "unqualified").exists()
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
    binding["sourceRoot"] = staged.as_posix()
    set_binding()
    run("plan", "prepare", code=2)
    del binding["sourceRoot"]
    binding["args"] = "--arbitrary"
    set_binding()
    run("plan", "prepare", code=2)
    assert before == sorted(root.rglob("*"))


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


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 source recipe")
def test_source_recipe_inspects_selected_operations_before_editor_exists(
    tmp_path, run, monkeypatch, build_variant_fixture
):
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


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 managed source recipes")
def test_managed_source_install_policy_is_scoped_and_read_only(
    tmp_path, run, monkeypatch, build_variant_fixture
):
    from ctypes import windll

    from microsoft_toolchain_layout import layout_identity, operator_profile

    elevated = bool(windll.shell32.IsUserAnAdmin())
    authority = "administrator_available" if elevated else "administrator_required"
    engine, _, write, _, define, (editor, automation, dotnet) = build_variant_fixture
    version = engine / "Engine/Build/Build.version"
    write(
        version, '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}'
    )
    write(engine / ".git/HEAD", "3eff67728f3af055923319b71972e86b39cc77bd")
    write(engine / "Engine/Source/ThirdParty/zlib/1.3/lib/Win64/Release/zlibstatic.lib")
    for filename in ("coreclr.dll", "hostpolicy.dll", "System.Private.CoreLib.dll"):
        write(dotnet.parent / "shared/Microsoft.NETCore.App/10.0.7" / filename)

    for filename in ("vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll"):
        write(editor.parent / filename)

    (automation.parent.parent / "UnrealBuildTool/UnrealBuildTool.dll").unlink()
    write(
        engine / "Engine/Build/BatchFiles/BuildUBT.bat",
        "@echo off\n> checkout-side-effect.txt echo ran\n",
    )
    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", str(tmp_path / "missing-msvc"))
    monkeypatch.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(tmp_path / "missing-sdk"))
    payload = tmp_path / "operator" / "layout" / "fixture.exe"
    payload.parent.mkdir(parents=True)
    shutil.copyfile(
        Path(os.environ["DARKHEPHY_BINARY"])
        .resolve()
        .with_name("provisioning_fixture.exe"),
        payload,
    )
    pin = hashlib.sha256(payload.read_bytes()).hexdigest()
    recipe_scope = {"revision": "1", "platform": "Win64"}
    recipes = {}
    grants = {}
    for name, component, version in (
        ("worker-compiler", "msvc", "14.50.35739"),
        ("worker-sdk", "windows_sdk", "10.0.26100"),
    ):
        grant = {**recipe_scope, "component": component}
        recipes[name] = {
            **grant,
            "version": version,
            "payload": payload.as_posix(),
            "sha256": pin,
            "arguments": ["--quiet", "--norestart"],
        }
        grants[name] = grant

    policy = {"recipes": recipes, "grants": grants}
    profile = tmp_path / "operator" / "profile.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))

    def save_profile(managed=policy):
        write(
            profile,
            json.dumps(
                {"schema": 1}
                if managed is None
                else {"schema": 1, "managedInstall": managed}
            ),
        )

    def inspect(command="plan", code=0, json_output=True):
        flags = ["--json"] if json_output else []
        snapshot = {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
        result = run(command, "qa", *flags, code=code)
        assert snapshot == {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
        return json.loads(result) if json_output and code != 2 else result

    def rows(report):
        return {row["name"]: row for row in report["environment"]["requirements"]}

    define('setup build { role = "game" }', recipe="")
    save_profile()
    plan = inspect()
    assert plan["environment"] == inspect("doctor")["environment"]
    assert plan["steps"] == inspect("doctor")["steps"]
    assert plan["environment"]["status"] == "preparable"
    assert rows(plan)["windows_sdk"]["scope"] == "machine"
    assert rows(plan)["unreal_build_tool"]["scope"] == "checkout"
    assert rows(plan)["unreal_build_tool"]["disposition"] == "preparable"
    actions = plan["steps"][0]["setup"]["actions"]
    assert actions[0]["action"] == "source_engine"
    (sdk,) = (action for action in actions if action.get("recipe") == "worker-sdk")
    assert sdk["action"] == "install_machine_prerequisite"
    assert sdk["components"] == ["windows_sdk"]
    assert sdk["scope"] == "machine"
    assert sdk["revision"] == "1"
    assert sdk["platform"] == "Win64"
    assert sdk["permissions"] == ["administrator"]
    assert sdk["restart_possible"] is True
    assert sdk["execution_authority"] == authority
    for command in ("plan", "doctor"):
        result = inspect(command, json_output=False)
        for phrase in (
            "worker-sdk",
            "windows_sdk",
            "machine",
            "administrator",
            "restart",
            authority,
        ):
            assert phrase in result

    sdk_root = tmp_path / "partial-sdk"
    for component in (
        "Include/10.0.26100.0/um/Windows.h",
        "Include/10.0.26100.0/ucrt/corecrt.h",
        "Include/10.0.26100.0/shared/sdkddkver.h",
        "Lib/10.0.26100.0/um/x64/kernel32.lib",
        "Lib/10.0.26100.0/ucrt/x64/libucrt.lib",
        "bin/10.0.26100.0/x64/rc.exe",
    ):
        write(sdk_root / component)

    with monkeypatch.context() as partial:
        partial.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(sdk_root))
        prepared = inspect()
        assert rows(prepared)["windows_sdk"]["disposition"] == "reused"
        assert [
            action["recipe"]
            for action in prepared["steps"][0]["setup"]["actions"]
            if action["action"] == "install_machine_prerequisite"
        ] == ["worker-compiler"]

    package = payload.with_name("sample package.cab")
    package.write_bytes(b"component")
    digest = layout_identity(payload.parent)
    approved = operator_profile(payload, digest, tmp_path / "build-tools")[
        "managedInstall"
    ]
    save_profile(approved)
    installs = [
        action
        for action in inspect()["steps"][0]["setup"]["actions"]
        if action["action"] == "install_machine_prerequisite"
    ]
    assert {action["recipe"] for action in installs} == {
        "ue59-msvc",
        "ue59-windows_sdk",
    }
    assert all(action["layout_sha256"] == digest for action in installs)
    package.write_bytes(b"changed")
    assert "layout SHA-256" in rows(inspect(code=3))["windows_sdk"]["reason"]
    package.unlink()
    assert "layout SHA-256" in rows(inspect(code=3))["windows_sdk"]["reason"]
    save_profile()

    snapshot = {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
    denied = "requires an already elevated administrator worker"
    expected = "Use --managed-setup-only to isolate" if elevated else denied
    assert expected in run("run", "qa", "--out", "blocked", code=3)
    if not elevated:
        assert denied in run(
            "run", "qa", "--managed-setup-only", "--out", "blocked", code=3
        )

    assert snapshot == {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}

    assert not (tmp_path / "blocked").exists()
    assert not (tmp_path / "Native & Project" / "engine-visited.txt").exists()
    assert not list(tmp_path.rglob("checkout-side-effect.txt"))

    for replacement, reason in (
        (None, "grant"),
        ({**grants["worker-sdk"], "revision": "2"}, "grant"),
        ({**grants["worker-sdk"], "platform": "WinArm64"}, "grant"),
        ({**grants["worker-sdk"], "component": "msvc"}, "grant"),
    ):
        altered = {**grants}
        if replacement is None:
            altered.pop("worker-sdk")
        else:
            altered["worker-sdk"] = replacement

        save_profile({**policy, "grants": altered})
        sdk_row = rows(inspect(code=3))["windows_sdk"]
        assert sdk_row["disposition"] == "denied"
        assert reason in sdk_row["reason"]

    for overrides, reason in (
        ({"payload": (tmp_path / "absent.exe").as_posix()}, "payload"),
        ({"sha256": "0" * 64}, "SHA-256"),
        ({"version": "10.0.22000"}, "compatible"),
        ({"revision": "2"}, "revision"),
        ({"platform": "WinArm64"}, "Win64"),
    ):
        save_profile(
            {
                **policy,
                "recipes": {
                    **recipes,
                    "worker-sdk": {**recipes["worker-sdk"], **overrides},
                },
            }
        )
        sdk_row = rows(inspect(code=3))["windows_sdk"]
        assert sdk_row["disposition"] == "blocked"
        assert reason in sdk_row["reason"]

    save_profile({**policy, "recipes": {"worker-compiler": recipes["worker-compiler"]}})
    assert "recipe" in rows(inspect(code=3))["windows_sdk"]["reason"]
    save_profile(
        {
            **policy,
            "recipes": {
                **recipes,
                "worker-sdk": {**recipes["worker-sdk"], "arguments": "bad"},
            },
        }
    )
    inspect(code=2)
    save_profile()
    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", "relative-path")
    assert rows(inspect(code=3))["msvc"]["disposition"] == "unknown"
    define('build { role = "game" }', recipe="")
    assert "no setup" in rows(inspect(code=3))["windows_sdk"]["reason"]
    define("setup validate", recipe="")
    save_profile(None)
    ready = inspect()
    assert ready["environment"] == inspect("doctor")["environment"]
    assert ready["environment"]["status"] == "ready"
    assert set(rows(ready)) == {
        "unreal_editor",
        "unreal_shader_compile_worker",
        "unreal_vc_runtime",
    }
    assert ready["steps"][0]["setup"]["actions"] == []
    shutil.copyfile(payload, editor)
    assert "already satisfied" in run(
        "run", "qa", "--managed-setup-only", "--out", "setup-products", stderr=""
    )
    assert not (tmp_path / "setup-products").exists()
    assert not (tmp_path / "Native & Project" / "engine-visited.txt").exists()
    if elevated:
        run("run", "qa", "--out", "ready-products", code=3)
        assert not (tmp_path / "ready-products").exists()
        assert not (tmp_path / "Native & Project" / "engine-visited.txt").exists()
    else:
        run("run", "qa", "--out", "ready-products", stderr="")
        assert (tmp_path / "Native & Project" / "engine-visited.txt").is_file()
        define("validate", recipe="")
        run("run", "qa", "--engine", engine, "--out", "external-products", stderr="")
        assert not (tmp_path / "external-products/source-setup").exists()
        define("setup validate", recipe="")

    head = engine / ".git/HEAD"
    write(head, "f" * 40)
    for command in ("doctor", "plan"):
        rejected = inspect(command, code=3)
        assert "revision" in rejected["environment"]["reason"]
        assert "standalone" in rejected["environment"]["reason"]

    run("run", "qa", "--engine", engine, "--out", "wrong-revision", code=3)
    assert not (tmp_path / "wrong-revision").exists()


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

    assert run("check", stderr="") == "Definition valid\n"
    assert json.loads(descriptor.read_text())["EngineAssociation"] == "5.9"
    assert before == {path: path.stat().st_mtime_ns for path in tmp_path.rglob("*")}


def test_variable_modules_and_scopes_are_checked_offline(tmp_path, run):
    modules = tmp_path / "settings"
    modules.mkdir()
    (modules / "base.dh").write_text(
        'format 2\nexport let public = $helper\nlet helper = "base"\n',
        encoding="utf-8",
    )
    (modules / "override.dh").write_text(
        'format 2\nimport "base.dh" as base\n'
        'export let public = $base.public\nlet helper = "override"\n',
        encoding="utf-8",
    )
    entry = tmp_path / "project"
    entry.mkdir()
    (entry / "Build.dh").write_text(
        """format 2
let global = $shared.public
let copy = $again.public
import "../settings/override.dh" as shared
import "../settings/./override.dh" as again
engine unreal { project = "Game.uproject" }
pipeline qa { let chosen = $global let global = true validate }
pipeline prod { let chosen = $global let global = -1 validate }
""",
        encoding="utf-8",
    )
    assert run("check", "--file", "project/Build.dh") == "Definition valid\n"


def test_nested_module_aliases_are_private_and_cycles_point_to_the_closing_import(
    tmp_path, run
):
    entry = (
        b'format 2\nimport "outer.dh" as outer\nlet a = $inner.value\n'
        b'engine unreal { project = "Game.uproject" }\n'
    )
    (tmp_path / "Build.dh").write_bytes(entry)
    modules = tmp_path / "settings"
    modules.mkdir()
    (tmp_path / "outer.dh").write_bytes(
        b'format 2\nimport "settings/inner.dh" as inner\n'
    )
    inner = modules / "inner.dh"
    inner.write_bytes(b"format 2\nexport let value = true\n")
    alias_byte = entry.index(b"$inner") + 1
    run(
        "check",
        code=2,
        stderr=f"{tmp_path.resolve() / 'Build.dh'}: byte {alias_byte}: "
        "unknown module alias 'inner'\n",
    )

    content = b'format 2\nimport "../outer.dh" as outer\n'
    inner.write_bytes(content)
    closing_byte = content.index(b'"') + 1
    run(
        "check",
        code=2,
        stderr=(
            f"{inner.resolve()}: byte {closing_byte}: "
            f"cyclic module import '{(tmp_path / 'outer.dh').resolve()}'\n"
        ),
    )


@pytest.mark.parametrize(
    "entry,module,anchor,diagnostic,in_module",
    [
        ("let a = 1 let a = 2", None, "a = 2", "duplicate variable 'a'", False),
        (
            "pipeline qa { let a = 1 let a = 2 validate }",
            None,
            "a = 2",
            "duplicate variable 'a'",
            False,
        ),
        ("let a = $missing", None, "$missing", "unknown variable 'missing'", False),
        (
            "let a = $missing.name",
            None,
            "$missing.name",
            "unknown module alias 'missing'",
            False,
        ),
        ("let a = $b let b = $a", None, "$a", "a -> b -> a", False),
        (
            "let outer = $local pipeline qa { let local = 1 validate }",
            None,
            "$local",
            "unknown variable 'local'",
            False,
        ),
        (
            "pipeline qa { let local = 1 validate } pipeline prod { let a = $local validate }",
            None,
            "$local",
            "unknown variable 'local'",
            False,
        ),
        (
            'import "values.dh" as config let a = $config.helper',
            "let helper = 1",
            "$config.helper",
            "variable 'helper' is private",
            False,
        ),
        (
            'import "values.dh" as config let a = $config.absent',
            "export let helper = 1",
            "$config.absent",
            "unknown variable 'absent'",
            False,
        ),
        (
            'import "values.dh" as config let a = $helper',
            "export let helper = 1",
            "$helper",
            "unknown variable 'helper'",
            False,
        ),
        (
            'import "values.dh" as config let helper = 1',
            "# Québec\r\nexport let a = $helper",
            "$helper",
            "unknown variable 'helper'",
            True,
        ),
        (
            'import "values.dh" as config',
            'import "./Build.dh" as entry',
            '"./Build.dh"',
            "cyclic module import",
            True,
        ),
        (
            'import "values.dh" as config',
            'import "missing.dh" as absent',
            '"missing.dh"',
            "cannot open module",
            True,
        ),
        (
            'import "values.dh" as config',
            "pipeline hidden { validate }",
            "pipeline",
            "module declaration",
            True,
        ),
        (
            'import "values.dh" as config',
            "# Québec\r\nexport let a = 01",
            "01",
            "invalid integer literal",
            True,
        ),
        (
            'import "values.dh" as config',
            None,
            '"values.dh"',
            "cannot open module",
            False,
        ),
        (
            'import "values.dh" as config import "again.dh" as config',
            "let a = 1",
            "config",
            "duplicate module alias 'config'",
            False,
        ),
        ("export let a = 1", None, "export", "module declaration", False),
        (
            "let a = $config.name.extra",
            None,
            "$config.name.extra",
            "invalid variable reference",
            False,
        ),
        (
            "let a = 9223372036854775808",
            None,
            "9223372036854775808",
            "invalid integer literal",
            False,
        ),
        (
            'import "values.dh" as config',
            "let a = $b let b = $a",
            "$a",
            "a -> b -> a",
            True,
        ),
        (
            'import "values.dh" as config',
            "export let a = 1 let a = 2",
            "a = 2",
            "duplicate variable 'a'",
            True,
        ),
    ],
)
def test_variable_diagnostics(tmp_path, entry, module, anchor, diagnostic, in_module):
    source = f'format 2\n{entry}\nengine unreal {{ project = "Game.uproject" }}\n'
    entry_path = tmp_path / "Build.dh"
    entry_path.write_bytes(source.encode())
    module_path = tmp_path / "values.dh"
    if module is not None:
        module = "\ufeffformat 2\r\n" + module
        module_path.write_bytes(module.encode())

    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check"],
        cwd=tmp_path,
        capture_output=True,
        encoding="utf-8",
        timeout=15,
    )
    origin = module_path if in_module else entry_path
    text = module if in_module else source
    byte = text.encode().rindex(anchor.encode()) + 1
    assert result.returncode == 2, result
    assert f"{origin.name}: byte {byte}: " in result.stderr
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    "source,anchor,diagnostic",
    [
        ("format 1\nlet a = 1", " a", "unknown or duplicate declaration: let"),
        (
            "format 1\nparameter a { type = boolean default = true }",
            " a",
            "unknown or duplicate declaration: parameter",
        ),
        ("format 2\npipeline qa { let local = 1 }", "}", "empty pipeline"),
    ],
)
def test_variables_require_format_two_and_a_real_pipeline_step(
    tmp_path, run, source, anchor, diagnostic
):
    entry = f'{source}\nengine unreal {{ project = "Game.uproject" }}\n'
    (tmp_path / "Build.dh").write_bytes(entry.encode())
    expected_byte = entry.index(anchor) + 1
    run("check", code=2, stderr=f"byte {expected_byte}: {diagnostic}\n")


@pytest.mark.parametrize(
    ("declarations", "anchor", "diagnostic"),
    [
        (
            'parameter p { type = configuration default = "development" }',
            '"development"',
            "expected configuration, got string",
        ),
        (
            "parameter p { type = configuration default = editor }",
            "editor",
            "expected configuration, got bare identifier 'editor'",
        ),
        (
            "parameter p { type = integer default = 9223372036854775808 }",
            "9223372036854775808",
            "invalid integer literal",
        ),
        (
            "parameter p { type = boolean default = 1 }",
            "1 }",
            "expected boolean, got integer",
        ),
        ("parameter p { default = true }", "}", "missing required field: type"),
        (
            "parameter p { type = other default = true }",
            "other",
            "unknown parameter type 'other'",
        ),
        (
            "parameter p { type = boolean default = true default = false }",
            "default = false",
            "duplicate field: default",
        ),
        (
            "parameter p { type = store default = @missing }",
            "@missing",
            "unknown store 'missing'",
        ),
        (
            "parameter p { type = store default = @night }",
            "@night",
            "'night' is declared as scene",
        ),
        (
            "parameter p { type = scene default = @engine.default }",
            "@engine.default",
            "environment",
        ),
        (
            "parameter p { type = string default = @qa }",
            "@qa",
            "expected string, got resource reference",
        ),
        (
            "parameter p { type = store default = $q } let q = @night",
            "$q",
            "expected store, got scene reference '@night'",
        ),
        (
            "parameter p { type = store default = $q } let q = @qa",
            "@qa",
            "ambiguous resource initializer '@qa' names scene, store",
        ),
        (
            "parameter p { type = boolean default = $q } let q = $p",
            "$p",
            "cyclic variable binding: p -> q -> p",
        ),
        (
            "let p = true parameter p { type = boolean default = true }",
            "p {",
            "duplicate variable 'p'",
        ),
        (
            "parameter p { type = boolean default = true } let p = true",
            "p = true",
            "duplicate variable 'p'",
        ),
        (
            "pipeline drop { parameter p { type = boolean default = true } validate }",
            "parameter",
            "parameter declarations are only allowed in the entry file",
        ),
        (
            "let wrong = @night pipeline drop { publish { to = $wrong } }",
            "$wrong",
            "expected store, got scene reference '@night'",
        ),
        (
            "pipeline drop { build { target = $name } }",
            "$name",
            "unknown variable 'name'",
        ),
        (
            'parameter p { type = store default = "qa" }',
            '"qa"',
            "expected store, got string",
        ),
        (
            "let wrong = development pipeline drop { build { target = $wrong } }",
            "$wrong",
            "expected string, got configuration",
        ),
        (
            'let wrong = "9Invalid" pipeline drop { build { target = $wrong } }',
            "$wrong",
            "invalid build target name",
        ),
        (
            'let path = "" pipeline drop { package } store other { provider = directory path = $path }',
            "$path",
            "expected a nonempty store field",
        ),
        (
            'let pin = "invalid" environment custom { tool kit { version = $pin } }',
            "$pin",
            "expected a version with one to four unsigned 32-bit decimal components",
        ),
        (
            "let strict = true pipeline drop { package { scenes = [$strict] } }",
            "$strict",
            "expected scene, got boolean",
        ),
        (
            "let list = @night pipeline drop { package { scenes = $list } }",
            "$list",
            "expected an array of scene references, got a variable reference",
        ),
        (
            "let same = @night pipeline drop { package { scenes = [@night, $same] } }",
            "$same",
            "duplicate scene",
        ),
    ],
)
def test_typed_parameter_diagnostics(tmp_path, declarations, anchor, diagnostic):
    suffix = (
        '\r\nengine unreal { project = "Game.uproject" scenes = { '
        'qa = "/Game/Maps/QA" night = "/Game/Maps/Night" } }\r\n'
        'store qa { provider = directory path = "out/qa" }\r\n'
    )
    source = ("\ufeff# Québec\r\nformat 2\r\n" + declarations + suffix).encode()
    definition = tmp_path / "original.dh"
    definition.write_bytes(source)
    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check", "--file", definition],
        cwd=tmp_path,
        capture_output=True,
        encoding="utf-8",
        timeout=15,
    )
    byte = source.index(anchor.encode()) + 1
    assert result.returncode == 2, result
    assert f"byte {byte}: " in result.stderr
    assert diagnostic in result.stderr
    if diagnostic != "duplicate scene":
        assert f"original.dh: byte {byte}: " in result.stderr


@pytest.mark.parametrize(
    ("module_body", "default", "source_name", "anchor", "diagnostic"),
    [
        (
            "let hidden = development",
            "$defaults.hidden",
            "Build.dh",
            "$defaults.hidden",
            "variable 'hidden' is private",
        ),
        (
            "export let choice = @qa",
            "$defaults.choice",
            "defaults.dh",
            "@qa",
            "ambiguous resource initializer",
        ),
        (
            "parameter hidden { type = boolean default = true }",
            "development",
            "defaults.dh",
            "parameter",
            "module declaration",
        ),
    ],
)
def test_typed_defaults_report_original_module_or_use_site(
    tmp_path, module_body, default, source_name, anchor, diagnostic
):
    header = "\ufeff# Québec\r\nformat 2\r\n"
    entry = (
        header + 'import "defaults.dh" as defaults\r\n'
        f"parameter flavor {{ type = configuration default = {default} }}\r\n"
        'engine unreal { project = "Game.uproject" scenes = { qa = "/Game/QA" } }\r\n'
        'store qa { provider = directory path = "out/qa" }\r\n'
    )
    (tmp_path / "Build.dh").write_bytes(entry.encode())
    (tmp_path / "defaults.dh").write_bytes((header + module_body).encode())
    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check"],
        cwd=tmp_path,
        capture_output=True,
        encoding="utf-8",
        timeout=15,
    )
    byte = (tmp_path / source_name).read_bytes().index(anchor.encode()) + 1
    assert result.returncode == 2, result
    assert f"{source_name}: byte {byte}: " in result.stderr
    assert diagnostic in result.stderr


def test_typed_workflow_matches_literal_plan_and_runtime_evidence(
    tmp_path, run, runtime_build_fixture, monkeypatch
):
    _, platform, write, _, _, _ = runtime_build_fixture
    monkeypatch.delenv("PACKAGE_FIXTURE_MODE", raising=False)
    shared = """
format 2
engine unreal { project = "Native & Project/Harbor.uproject" }
environment inspection {}
"""
    literal = (
        shared
        + f"""
pipeline qa {{
    environment = @inspection
    package {{ role = game configuration = development platform = {platform} target = "Marina" }}
}}
"""
    )
    write(
        tmp_path / "defaults.dh",
        "format 2\nexport let flavor = $default_configuration\nlet default_configuration = development\n",
    )
    typed = (
        shared
        + f"""
import "defaults.dh" as defaults
parameter flavor {{ type = configuration default = $defaults.flavor }}
parameter recipe {{ type = environment default = @inspection }}
parameter host {{ type = platform default = {platform} }}
pipeline qa {{
    environment = $recipe
    package {{ role = $kind configuration = $flavor platform = $host target = $selected }}
    let kind = game
    let selected = "Marina"
}}
"""
    )
    for label, source in (("literal", literal), ("typed", typed)):
        write(tmp_path / "Build.dh", source)
        assert run("check", stderr="") == "Definition valid\n"
        reports = [
            json.loads(run(command, "qa", "--json", stderr=""))
            for command in ("plan", "doctor")
        ]
        run("run", "qa", "--out", label, stderr="")
        step = tmp_path / label / "step-1"
        result = json.loads((step / "package-result.json").read_text(encoding="utf-8"))
        assert result["outcome"] == "succeeded"
        assert (step / "archive/packaged.bin").read_bytes() == b"package"
        if label == "literal":
            literal_reports = reports
            literal_identity = result["identity"]
        else:
            assert reports == literal_reports
            assert result["identity"] == literal_identity

    assert literal_identity["configuration"] == "development"
    assert literal_identity["target"] == "Marina"


@pytest.mark.parametrize(
    ("environment_value", "override", "target"),
    [
        (None, None, "Marina"),
        ("Harbor", None, "Harbor"),
        ("Missing", "Marina", "Marina"),
    ],
)
def test_interpolated_package_matches_literal_plan_and_run(
    tmp_path,
    run,
    runtime_build_fixture,
    monkeypatch,
    environment_value,
    override,
    target,
):
    _, platform, write, add_target, _, _ = runtime_build_fixture
    add_target("Harbor", "Game")
    monkeypatch.delenv("PACKAGE_FIXTURE_MODE", raising=False)
    monkeypatch.delenv("FIXTURE_PACKAGE_TARGET", raising=False)
    if environment_value is not None:
        monkeypatch.setenv("FIXTURE_PACKAGE_TARGET", environment_value)

    write(
        tmp_path / "defaults.dh",
        'format 2\nexport let target = "${helper}"\nlet helper = "Marina"\n',
    )
    literal = f"""format 2
engine unreal {{ project = "Native & Project/Harbor.uproject" }}
environment inspection {{}}
pipeline qa {{
    environment = @inspection
    package {{ role = game configuration = development platform = {platform} target = "{target}" }}
}}
"""
    interpolated = f"""format 2
import "defaults.dh" as defaults
parameter target {{ type = string source = env("FIXTURE_PACKAGE_TARGET") default = "${{defaults.target}}" }}
let project = "${{directory}}/Harbor.uproject"
let directory = "Native & Project"
let workspace = "${{project}}"
let global_target = "${{target}}"
let tail = "WrongGlobalTail"
engine unreal {{ project = "${{workspace}}" }}
environment inspection {{}}
pipeline qa {{
    environment = @inspection
    package {{ role = game configuration = development platform = {platform} target = "${{prefix}}${{tail}}" }}
    let prefix = "${{global_target}}"
    let tail = ""
    let target = "WrongLocalTarget"
}}
"""
    results = []
    for label, source in (("literal", literal), ("template", interpolated)):
        write(tmp_path / "Build.dh", source)
        inputs = (
            ("--input", f"target={override}")
            if label == "template" and override
            else ()
        )
        assert run("check", *inputs, stderr="") == "Definition valid\n"
        reports = [
            json.loads(run(command, "qa", "--json", *inputs, stderr=""))
            for command in ("plan", "doctor")
        ]
        run("run", "qa", "--out", label, *inputs, stderr="")
        step = tmp_path / label / "step-1"
        packaged = json.loads(
            (step / "package-result.json").read_text(encoding="utf-8")
        )
        assert packaged["outcome"] == "succeeded"
        assert (step / "archive/packaged.bin").read_bytes() == b"package"
        results.append((reports, packaged["identity"]))

    assert results[0] == results[1]
    assert results[0][1]["target"] == target


@pytest.mark.parametrize(
    ("environment_value", "override", "number"),
    [(None, None, 42), ("7", None, 7), ("7", "90", 90)],
)
def test_configurable_package_names_follow_product_context_and_inputs(
    tmp_path,
    run,
    runtime_build_fixture,
    monkeypatch,
    environment_value,
    override,
    number,
):
    engine, platform, write, _, _, _ = runtime_build_fixture
    native = {"windows": "Win64", "linux": "Linux", "macos": "Mac"}[platform]
    write(
        engine / "Engine/Build/Build.version",
        '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":123}',
    )
    project_revision = "abcdef0123456789" * 2 + "abcdef01"
    write(tmp_path / ".git/HEAD", "ref: refs/heads/main\n")
    write(tmp_path / ".git/refs/heads/main", project_revision + "\n")
    write(engine / ".git/HEAD", "b" * 40 + "\n")
    monkeypatch.delenv("PACKAGE_FIXTURE_MODE", raising=False)
    monkeypatch.delenv("FIXTURE_BUILD_NUMBER", raising=False)
    if environment_value is not None:
        monkeypatch.setenv("FIXTURE_BUILD_NUMBER", environment_value)

    write(tmp_path / "defaults.dh", 'format 2\nexport let prefix = "QA"\n')
    write(
        tmp_path / "Build.dh",
        """format 2
import "defaults.dh" as labels
parameter build_number { type = integer source = env("FIXTURE_BUILD_NUMBER") default = 42 }
let project = "Native & Project/Harbor.uproject"
engine unreal { project = $project }
environment inspection {}
pipeline qa {
    environment = @inspection
    let suffix = "ordinary"
    package {
        target = "Marina"
        name = "${labels.prefix}-${target}-${role}-${engine}-${engine_version}-${platform}-${configuration}-${revision}-${build_number}"
    }
    package { role = client }
    package { name = $suffix }
}
""",
    )
    inputs = ("--input", f"build_number={override}") if override else ()
    assert run("check", *inputs, stderr="") == "Definition valid\n"
    expected = [
        f"QA-Marina-Game-Unreal-5.9.0-{native}-Development-{project_revision}-{number}",
        f"Breakwater-{native}-Development",
        "ordinary",
    ]
    for command in ("plan", "doctor"):
        reports = json.loads(run(command, "qa", "--json", *inputs, stderr=""))
        assert [step["package"]["name"] for step in reports["steps"]] == expected

    run("run", "qa", "--out", "named", *inputs, stderr="")
    for index, name in enumerate(expected, start=1):
        step = tmp_path / "named" / f"step-{index}"
        report = json.loads((step / "package-result.json").read_text(encoding="utf-8"))
        assert report["name"] == name
        assert report["outcome"] == "succeeded"
        assert (step / report["archive"] / "packaged.bin").read_bytes() == b"package"


@pytest.mark.parametrize(
    ("field", "definition", "diagnostic", "structural"),
    [
        (
            '"${build_number}-drop"',
            "parameter build_number { type = integer }",
            "missing required input 'build_number'",
            True,
        ),
        (
            "$build_number",
            "parameter build_number { type = integer default = 42 }",
            "expected string, got integer",
            False,
        ),
        (
            '"${project}"',
            'let project = "existing"',
            "ambiguous build-context variable 'project'",
            False,
        ),
        ('"${engine_version}"', "", "variable 'engine_version' is unavailable", True),
        ('"${revision}"', "", "variable 'revision' is unavailable", True),
        ('"${changelist}"', "", "variable 'changelist' is unavailable", True),
        ("$target", "", "variable 'target' is unavailable", True),
        ('"${unknown}"', "", "unknown variable 'unknown'", False),
        (
            "$token",
            "secret_store vault { provider = azure_key_vault } secret token { store = @vault }",
            "cannot use secret input 'token'",
            False,
        ),
        (
            "$alias",
            'secret_store vault { provider = azure_key_vault } secret token { store = @vault } let alias = "${token}"',
            "cannot interpolate secret input 'token'",
            False,
        ),
    ],
)
def test_package_name_binding_errors_precede_run_effects(
    tmp_path, run, monkeypatch, field, definition, diagnostic, structural
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 2\nengine unreal { project = "Absent.uproject" }\n'
        f"{definition}\npipeline qa {{ package {{ name = {field} }} }}\n",
        encoding="utf-8",
    )
    if structural:
        assert run("check") == "Definition valid\n"

    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    for args in [("run", "qa", "--out", "absent"), ("plan", "qa", "--json")]:
        result = subprocess.run(
            [binary, *args],
            cwd=tmp_path,
            capture_output=True,
            encoding="utf-8",
            timeout=15,
        )
        assert result.returncode == 2, result.stderr
        assert "byte " in result.stderr and diagnostic in result.stderr
        assert not result.stdout

    assert not (tmp_path / "absent").exists()


@pytest.mark.parametrize(
    "unsafe",
    [
        "",
        ".",
        "..",
        "../folder",
        "foo\\bar",
        "CON",
        "lPt9.txt",
        "COM¹.zip",
        "trail. ",
        "name:stream",
        "invalid?",
        "bad\tname",
        "bad\u0085name",
        "${unexpanded}",
    ],
)
def test_unsafe_resolved_package_name_rejected_before_effects(
    tmp_path, monkeypatch, unsafe
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 2\nengine unreal { project = "Absent.uproject" }\n'
        'parameter label { type = string default = "valid" }\n'
        "pipeline qa { package { name = $label } }\n",
        encoding="utf-8",
    )
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    for args in [("check",), ("run", "qa", "--out", "absent")]:
        result = subprocess.run(
            [binary, *args, "--input", f"label={unsafe}"],
            cwd=tmp_path,
            capture_output=True,
            encoding="utf-8",
            timeout=15,
        )
        assert result.returncode == 2, result.stderr
        assert "byte " in result.stderr and "artifact name" in result.stderr
        assert not result.stdout

    assert not (tmp_path / "absent").exists()


def test_shipped_typed_drop_preserves_store_and_publish_checks(
    tmp_path, run, monkeypatch
):
    sample = Path(__file__).resolve().parents[2] / "examples" / "typed-parameters"
    definition = tmp_path / "Build.dh"
    shutil.copyfile(sample / "Build.dh", definition)
    shutil.copyfile(sample / "defaults.dh", tmp_path / "defaults.dh")
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    assert run("check", stderr="") == "Definition valid\n"
    profile = tmp_path / "profile.json"
    profile.write_text(
        json.dumps({"schema": 1, "effects": ["read"], "stores": {}}), encoding="utf-8"
    )
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    run("check", code=2)
    monkeypatch.delenv("DARKHEPHY_PROFILE")
    source = definition.read_text(encoding="utf-8")
    definition.write_text(
        source.replace("let verify = true", "let verify = false"), encoding="utf-8"
    )
    run("check", code=2)
    definition.write_text(
        source.replace('"artifacts/qa"', '"../outside"'), encoding="utf-8"
    )
    run("check", code=2)
    assert not (tmp_path / "artifacts").exists()


@pytest.mark.parametrize(
    ("definition", "diagnostic"),
    [
        (
            "format 2\npipeline qa { package { archive = zip } }",
            "archive = zip requires strict = true",
        ),
        ('format 2\npipeline qa { package { archive = "zip" } }', "expected"),
        ("format 2\npipeline qa { package { archive = tar } }", "unknown"),
        ("format 2\npipeline qa { build { archive = zip } }", "unknown field"),
        ("format 1\npipeline qa { package { archive = zip } }", "unknown field"),
    ],
)
def test_archive_selection_requires_format_two_and_strict_package(
    tmp_path, definition, diagnostic
):
    edition, pipeline = definition.split("\n", 1)
    (tmp_path / "Build.dh").write_text(
        f'{edition}\nengine unreal {{ project = "Harbor.uproject" }}\n{pipeline}\n',
        encoding="utf-8",
    )
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    result = subprocess.run(
        [binary, "check"], cwd=tmp_path, capture_output=True, text=True, timeout=15
    )
    assert result.returncode == 2
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    ("package", "publication", "options", "diagnostic"),
    [
        ("archive = zip", "archive = zip", "transfer = move latest = true", ""),
        ("archive = zip", "archive = zip", "transfer = copy latest = false", ""),
        (
            "",
            "archive = zip",
            "",
            "requires archive = zip on the nearest preceding package",
        ),
        ("archive = zip", "", "transfer = move", "requires archive publication"),
        ("archive = zip", "", "latest = true", "requires archive publication"),
        (
            "archive = zip",
            "archive = zip",
            "transfer = hardlink",
            "unknown directory transfer",
        ),
        ("archive = zip", "archive = zip", 'latest = "true"', "boolean"),
    ],
)
def test_directory_archive_publication_options(
    tmp_path, run, monkeypatch, package, publication, options, diagnostic
):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 2\nengine unreal { project = "Harbor.uproject" '
        'scenes = { quay = "/Game/Maps/Quay" } }\n'
        f'store qa {{ provider = directory path = "drops" {options} }}\n'
        f"pipeline qa {{ package {{ scenes = [@quay] strict = true {package} }} "
        f"publish {{ to = @qa {publication} }} }}\n",
        encoding="utf-8",
    )
    if diagnostic:
        binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
        result = subprocess.run(
            [binary, "check"], cwd=tmp_path, capture_output=True, text=True, timeout=15
        )
        assert result.returncode == 2
        assert diagnostic in result.stderr
    else:
        assert run("check", stderr="") == "Definition valid\n"
        profile = tmp_path / "profile.json"
        profile.write_text(json.dumps({"schema": 1, "effects": ["read"], "stores": {}}))
        monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
        run(
            "check", code=2, stderr="Operator profile denies publication to store: qa\n"
        )

    assert not (tmp_path / "drops").exists()


def test_smb_credential_binding_requires_an_exact_operator_grant(
    tmp_path, monkeypatch, run
):
    if sys.platform != "win32":
        pytest.skip("Explicit SMB credentials require Windows")

    definition = tmp_path / "Build.dh"
    source = (
        'format 2\nengine unreal { project = "Harbor.uproject" '
        'scenes = { quay = "/Game/Maps/Quay" } }\n'
        "secret_store release { provider = azure_key_vault }\n"
        "secret smb_login { store = @release }\n"
        'store qa { provider = directory path = "//invalid.example/qa/drops" '
        "credential = @smb_login }\n"
        "pipeline qa { package { scenes = [@quay] strict = true archive = zip } "
        "publish { to = @qa archive = zip } }\n"
    )
    definition.write_text(source, encoding="utf-8")
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    run("check", code=2)
    profile = tmp_path / "operator.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    settings = {
        "schema": 1,
        "effects": ["publish", "read_secret"],
        "stores": {
            "qa": {"allowedRoot": "//invalid.example/qa", "credential": "smb_login"}
        },
        "secretAccess": {
            "python": "C:/nonexistent/python.exe",
            "worker": "C:/nonexistent/secret_worker.py",
            "stores": {
                "release": {
                    "provider": "azure_key_vault",
                    "grants": {
                        "smb_login": {
                            "definition": definition.as_posix(),
                            "workflow": "qa",
                            "step": "2",
                            "scope": "fixture",
                            "identifier": "unused",
                            "version": "0123456789abcdef0123456789abcdef",
                            "consumer": "smb",
                        }
                    },
                }
            },
        },
    }
    profile.write_text(json.dumps(settings), encoding="utf-8")
    # Checking validates configuration without fetching a credential or contacting SMB.
    assert run("check", stderr="") == "Definition valid\n"
    definition.write_text(
        source.replace("//invalid.example/qa/drops", "X:/drops"), encoding="utf-8"
    )
    run("check", code=2)
    definition.write_text(source.replace("@smb_login", "@missing"), encoding="utf-8")
    run("check", code=2)
    definition.write_text(
        source.replace("/qa/drops", "/another/drops"), encoding="utf-8"
    )
    run("check", code=2)
    definition.write_text(
        source.replace("publish { to = @qa archive = zip }", "publish { to = @qa }"),
        encoding="utf-8",
    )
    run("check", code=2)


def test_content_policy_check_plan_and_execution_guard(tmp_path, run, monkeypatch):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    definition = tmp_path / "Build.dh"
    definition.write_text(
        """format 2
engine unreal { project = "Missing.uproject" }
content_policy prototype {
    editor_content = report
    restricted_content = block
    restricted_paths = ["/Game/Temporary/"]
    allowed_paths = ["/Game/Temporary/Keep"]
}
pipeline qa {
    package { content_policy = @prototype }
    package
}
pipeline with_setup {
    setup
    package { content_policy = @prototype }
}
""",
        encoding="utf-8",
    )
    assert "qa package step 1: content_policy @prototype" in run("check")
    assert "package content_policy @prototype" in run("plan", "qa")
    steps = json.loads(run("plan", "qa", "--json"))["steps"]
    assert steps[0]["package"]["content_policy"] == {
        "name": "prototype",
        "editor_content": "report",
        "restricted_content": "block",
        "restricted_paths": ["/game/temporary/"],
        "allowed_paths": ["/game/temporary/keep"],
        "enforcement": "unavailable",
    }
    assert "content_policy" not in steps[1]["package"]
    for workflow, flags in (
        ("qa", ()),
        ("with_setup", ()),
        ("with_setup", ("--managed-setup-only",)),
    ):
        source = definition.read_bytes()
        step = source.index(workflow.encode() + b" {")
        byte = source.index(b"@prototype", step) + 1
        run(
            "run",
            workflow,
            *flags,
            code=2,
            stderr=f"byte {byte}: package uses content_policy @prototype; "
            "content policy enforcement is unavailable for block rules\n",
        )

    assert set(tmp_path.iterdir()) == {definition}


def test_content_detection_preflight_guards_before_any_package_effect(tmp_path, run):
    definition = tmp_path / "Build.dh"
    definition.write_text(
        """format 2
engine unreal { project = "Missing.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
content_policy review { editor_content = report }
store qa { provider = directory path = "qa" }
pipeline ordinary { setup package { content_policy = @review } }
pipeline inspect { package { scenes = [@harbor] content_policy = @review } }
pipeline export_zip {
    setup
    package { scenes = [@harbor] strict = true content_policy = @review archive = zip }
}
pipeline publish_game {
    setup
    package { scenes = [@harbor] strict = true content_policy = @review }
    publish { to = @qa }
}
""",
        encoding="utf-8",
    )
    run("check")
    exports = "content policy detection requires a pipeline without publication or archive export"
    for workflow, message in (
        ("ordinary", "content policy detection requires explicit scenes"),
        ("export_zip", exports),
        ("publish_game", exports),
    ):
        source = definition.read_bytes()
        step = source.index(workflow.encode() + b" {")
        byte = source.index(b"@review", step) + 1
        run(
            "run",
            workflow,
            "--out",
            "results",
            code=2,
            stderr=f"byte {byte}: package uses content_policy @review; {message}\n",
        )

    assert set(tmp_path.iterdir()) == {definition}


@pytest.mark.parametrize(
    ("declaration", "field", "anchor", "diagnostic"),
    [
        ("", "@missing", "@missing", "unknown content_policy 'missing'"),
        ("", "@harbor", "@harbor", "expected a content_policy reference"),
        (
            "",
            '"prototype"',
            '"prototype"',
            "expected a content_policy reference, got a string",
        ),
        ("", "$missing", "$missing", "unknown variable"),
        (
            "content_policy prototype {}",
            None,
            "}",
            "requires at least one report or block rule",
        ),
        (
            "content_policy prototype { editor_content = warn }",
            None,
            "warn",
            "unknown content policy severity",
        ),
        (
            "content_policy prototype { editor_content = true }",
            None,
            "true",
            "expected a bare severity member",
        ),
        (
            "content_policy prototype { editor_content = report editor_content = block }",
            None,
            "editor_content = block",
            "duplicate field: editor_content",
        ),
        (
            "content_policy duplicate { editor_content = report }\ncontent_policy duplicate { editor_content = block }",
            None,
            "duplicate { editor_content = block",
            "duplicate content_policy",
        ),
        (
            "content_policy prototype { restricted_content = report restricted_paths = [] }",
            None,
            "[]",
            "path list must be nonempty",
        ),
        (
            'content_policy prototype { restricted_content = block restricted_paths = ["/Game/../Escape"] }',
            None,
            '"/Game/../Escape"',
            "expected an absolute Unreal virtual package",
        ),
        (
            'content_policy prototype { restricted_content = block restricted_paths = ["/Game/A/", "/game/a/"] }',
            None,
            '"/game/a/"',
            "duplicate content policy path",
        ),
        (
            'content_policy prototype { restricted_content = block restricted_paths = ["/Game/A/"] '
            'allowed_paths = ["/Game/Ab/"] }',
            None,
            '"/Game/Ab/"',
            "allowed path must be strictly within a restricted directory",
        ),
    ],
)
def test_invalid_content_policy_reports_source_byte(
    tmp_path, declaration, field, anchor, diagnostic
):
    definition = tmp_path / "Build.dh"
    prefix = 'format 2\nengine unreal { project = "Game.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }\n'
    package = (
        f"pipeline qa {{ package {{ content_policy = {field} }} }}" if field else ""
    )
    source = prefix + declaration + "\n" + package
    definition.write_bytes(source.encode("utf-8"))
    byte = source.index(anchor, len(prefix)) + 1
    # Variable binding diagnostics also include the definition file path.
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    result = subprocess.run(
        [binary, "check"],
        cwd=tmp_path,
        stdin=subprocess.DEVNULL,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert result.returncode == 2
    assert f"byte {byte}: " in result.stderr
    assert diagnostic in result.stderr


def test_content_policy_is_format_two_package_only(tmp_path, run):
    definition = tmp_path / "Build.dh"
    for edition, declaration in (
        (1, "content_policy review { editor_content = report }"),
        (1, 'pipeline qa { package { content_policy = "review" } }'),
        (2, "pipeline qa { build { content_policy = @review } }"),
    ):
        definition.write_text(
            f'format {edition}\nengine unreal {{ project = "Game.uproject" }}\n{declaration}\n',
            encoding="utf-8",
        )
        run("check", code=2)


def test_content_policy_context_and_runtime_binding(tmp_path, run):
    definition = tmp_path / "Build.dh"
    definition.write_text(
        """format 2
engine unreal { project = "Game.uproject" scenes = { shared = "/Game/Maps/Harbor" } }
content_policy shared { editor_content = report }
content_policy production { editor_content = block }
parameter selected { type = content_policy }
pipeline qa {
    package { content_policy = @shared }
    package { content_policy = $selected }
}
""",
        encoding="utf-8",
    )
    check = run("check")
    assert "qa package step 1: content_policy @shared" in check
    assert "qa package step 2: content_policy requires a runtime input" in check
    plan = run("plan", "qa", "--input", "selected=@production", "--json")
    packages = [step["package"] for step in json.loads(plan)["steps"]]
    assert packages[0]["content_policy"]["name"] == "shared"
    assert packages[1]["content_policy"]["name"] == "production"
