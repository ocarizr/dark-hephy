"""Cli environment execution."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tarfile
import pytest
from cli_support.cli_environment_fixtures import (
    environment_plan_worker as environment_plan_worker,
    environment_runtime_worker as environment_runtime_worker,
)
from cli_support.cli_fixtures import run as run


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


@pytest.mark.parametrize("changed", ["changed_grant", "missing_grant", "payload"])
def test_run_rechecks_read_only_preview(
    tmp_path, run, environment_plan_worker, changed
):
    root, staged, profile, payload, grants = environment_plan_worker
    grants()
    payload(staged, "sdk", "console", "7")
    payload(staged, "tool", "formatter", "1")
    if sys.platform != "win32":
        pytest.skip("Provisioning preview requires Windows x64")

    preview = json.loads(run("plan", "prepare", "--json"))
    assert len(preview["steps"][0]["setup"]["actions"]) == 2
    assert not (root / "sdk/id-console").exists()
    assert not (root / "tool/id-formatter").exists()

    message = "does not authorize"
    if changed == "changed_grant":
        grants(console="8")
    elif changed == "missing_grant":
        profile.write_text('{"schema": 1}', encoding="utf-8")
    else:
        payload(staged, "sdk", "console", "8")
        message = "A matching staged dependency is unavailable"

    assert message in run("run", "prepare", "--out", "changed", code=3)
    assert not (root / "sdk/id-console").exists()
    assert not (root / "tool/id-formatter").exists()
    assert not (tmp_path / "changed").exists()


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
