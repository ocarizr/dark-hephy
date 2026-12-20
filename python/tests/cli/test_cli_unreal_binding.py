"""Cli unreal binding."""

import json
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import SCENE_ENGINE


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
