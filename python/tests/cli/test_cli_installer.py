"""Cli installer."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import time
import pytest
from cli_support.cli_environment_fixtures import (
    environment_plan_worker as environment_plan_worker,
    installer_workspace as installer_workspace,
    make_environment_runtime_worker,
)
from cli_support.cli_fixtures import run as run


def prepare_installer_failure(tmp_path, monkeypatch, failure):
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

    return binary, marker, second, root, profile, grants, ready


def invoke_installer_failure(binary, tmp_path, failure, root, profile, grants, ready):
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

    return process.returncode, stdout, stderr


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
    binary, marker, second, root, profile, grants, ready = prepare_installer_failure(
        tmp_path, monkeypatch, failure
    )

    status, stdout, stderr = invoke_installer_failure(
        binary, tmp_path, failure, root, profile, grants, ready
    )

    assert status == 3, (stdout, stderr)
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
