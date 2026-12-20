"""Cli plan."""

import json
import sys
from cli_support.cli_fixtures import project as project, run as run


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
