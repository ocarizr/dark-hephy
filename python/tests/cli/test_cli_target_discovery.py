"""Cli target discovery."""

import json
import os
from pathlib import Path
import subprocess
import sys
import pytest
from python.qualification.unreal.qualification_fixture import (
    Variant,
    materialize,
)
from cli_support.fixtures import run as run
from cli_support.unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
)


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
