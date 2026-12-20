"""Cli environment planning."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
from cli_support.cli_environment_fixtures import (
    environment_plan_worker as environment_plan_worker,
)
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import SCENE_ENGINE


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
