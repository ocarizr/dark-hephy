"""Cli unreal packages."""

import json
import os
from pathlib import Path
import pytest
from cli_support.cli_fixtures import project as project, run as run
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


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
