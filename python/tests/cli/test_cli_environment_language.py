"""Cli environment language."""

import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import SCENE_ENGINE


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
