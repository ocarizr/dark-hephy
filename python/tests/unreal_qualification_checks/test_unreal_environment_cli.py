"""Unreal environment cli."""

import json
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
import pytest
from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from python.qualification.unreal.package_evidence import (
    write_json,
)
from qualification_support.qualification_publication_evidence import read_json, sha256
from unreal_qualification_checks.launcher_builds import (
    LAUNCHER_BUILDS,
    LauncherBuild,
    UE58,
    UE59,
    WINDOWS_SDK,
    release_id,
)


EDITOR_REQUIREMENTS = {"unreal_editor", "unreal_automation_tool", "unreal_dotnet"}


BUILD_REQUIREMENTS = EDITOR_REQUIREMENTS | {"msvc", "windows_sdk"}


PACKAGE_REQUIREMENTS = BUILD_REQUIREMENTS | {"unreal_pak"}


STUDIO_SDK_VERSION = "2.4.0"


DOTNET_PINS = {
    3: "6.0.302",
    4: "6.0.302",
    5: "8.0.300",
    6: "8.0.300",
    7: "8.0.412",
    9: "10.0.203",
}


def write_environment_definition(work):
    sample = Path(__file__).resolve().parents[3] / "examples/ci/Build.dh"
    (work / "Build.dh").write_text(
        sample.read_text(encoding="utf-8").replace(
            'project = "Harbor/Harbor.uproject"',
            'project = "Fixture.uproject" scenes = { quay = "/Game/Maps/Quay" }',
        )
        + "\npipeline empty_setup { setup }\n"
        + "pipeline selected_package { package { scenes = [@quay] strict = true } }\n",
        encoding="utf-8",
    )


def test_generated_environment_definition_uses_format_two(tmp_path):
    write_environment_definition(tmp_path)
    source = (tmp_path / "Build.dh").read_text(encoding="utf-8")
    assert source.startswith("format 2\n")
    assert 'project = "Fixture.uproject"' in source
    assert 'quay = "/Game/Maps/Quay"' in source
    assert "pipeline empty_setup { setup }" in source
    assert "scenes = [@quay] strict = true" in source

    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    env = os.environ.copy()
    env.pop("DARKHEPHY_PROFILE", None)
    subprocess.run([binary, "check"], cwd=tmp_path, env=env, check=True, timeout=15)


def stage_launcher_environment(build, engine, work):
    descriptor = work / "Fixture.uproject"
    plugins = [{"Name": "DataValidation", "Enabled": True}]
    if (engine / "Engine/Plugins/FX/Cascade/Cascade.uplugin").is_file():
        plugins.append({"Name": "Cascade", "Enabled": True})

    write_json(
        descriptor,
        {
            "FileVersion": 3,
            "DisableEnginePluginsByDefault": True,
            "Plugins": plugins,
        },
    )
    (work / "Content").mkdir()
    (work / "Config").mkdir()
    (work / "Config/DefaultEngine.ini").write_text(
        "[Analytics]\nbSuppressCommandletAnalytics=true\n",
        encoding="ascii",
    )
    (work / "temp").mkdir()
    write_environment_definition(work)
    dependencies = work / "worker"
    dependencies.mkdir()
    staging = work / "staging"
    sdk = staging / "sdk/id-studio_sdk"
    (sdk / "include").mkdir(parents=True)
    (sdk / "include/fixture.h").write_text(
        "// Qualification fixture\n", encoding="ascii"
    )
    (sdk / "version.txt").write_text(f"{STUDIO_SDK_VERSION}\n", encoding="ascii")
    installed = dependencies / "sdk/id-studio_sdk"
    installed.parent.mkdir()

    profile = work / "profile.json"
    write_json(
        profile,
        {
            "schema": 1,
            "prepare": {
                "sdk": {
                    "studio_sdk": {
                        "version": STUDIO_SDK_VERSION,
                        "sourceRoot": staging.as_posix(),
                    }
                }
            },
        },
    )
    return sdk, installed, profile, dependencies


def prepare_launcher_environment(build):
    require_request(
        os.environ.get(build.variable),
        f"Set {build.variable} to the exact Launcher install",
    )
    require(sys.platform == "win32", "The Launcher qualification requires Windows")
    engine = require_path(build.variable, "the exact Launcher install", directory=True)
    require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    version = read_json(engine / "Engine/Build/Build.version")
    assert (
        tuple(
            version[key]
            for key in ("MajorVersion", "MinorVersion", "PatchVersion", "Changelist")
        )
        == build.version
    )
    modules = read_json(engine / "Engine/Binaries/Win64/UnrealEditor.modules")
    assert modules["BuildId"] == build.build_id
    assert (engine / "Engine/Build/InstalledBuild.txt").is_file()

    root = require_path(
        "DARKHEPHY_QUALIFICATION_OUT", "a disposable root", directory=True
    )
    work = Path(tempfile.mkdtemp(prefix="env-", dir=root))
    print(f"{build.label} environment evidence at {work}", flush=True)
    write_json(work / "engine.json", {"root": str(engine), "label": build.label})
    sdk, installed, profile, dependencies = stage_launcher_environment(
        build, engine, work
    )
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    env = {
        **os.environ,
        "DARKHEPHY_ENGINE_ROOT": str(engine),
        "DARKHEPHY_DEPENDENCY_ROOT": str(dependencies),
        "DARKHEPHY_PROFILE": str(profile),
        "TEMP": str(work / "temp"),
        "TMP": str(work / "temp"),
        "UE-LocalDataCachePath": str(work / "ddc"),
        "UE-SharedDataCachePath": "None",
        "UE-ZenDataPath": str(work / "zen"),
    }
    evidence = work / "cli"
    evidence.mkdir()

    def cli(*args, status=0, timeout=30):
        argv = [str(binary), *args]
        result = subprocess.run(
            argv,
            cwd=work,
            env=env,
            capture_output=True,
            text=True,
            errors="replace",
            timeout=timeout,
        )
        key = f"{args[0]}-{args[1]}-{len(list(evidence.glob('*.json'))):02}"
        write_json(
            evidence / f"{key}.json",
            {
                "argv": argv,
                "exit": result.returncode,
                "stdout": result.stdout,
                "stderr": result.stderr,
            },
        )
        assert result.returncode == status, (argv, result.stdout, result.stderr)
        return result.stdout

    def snapshot():
        return {
            path.relative_to(work): (path.stat().st_mtime_ns, sha256(path))
            if path.is_file()
            else None
            for path in work.rglob("*")
            if path != evidence and evidence not in path.parents
        }

    return work, sdk, installed, cli, snapshot


@pytest.mark.parametrize("build", (*LAUNCHER_BUILDS, UE59), ids=release_id)
def test_win64_environment_through_cli(build: LauncherBuild):
    work, sdk, installed, cli, snapshot = prepare_launcher_environment(build)

    before = snapshot()
    cli("check", "--file", "Build.dh")
    for workflow, names in (
        ("validate", EDITOR_REQUIREMENTS),
        ("test", EDITOR_REQUIREMENTS),
        ("preflight", BUILD_REQUIREMENTS),
        ("package", PACKAGE_REQUIREMENTS),
        ("selected_package", PACKAGE_REQUIREMENTS),
        ("empty_setup", set()),
    ):
        plan = json.loads(cli("plan", workflow, "--json"))
        if names:
            lifecycle = plan["engine_lifecycle"]
            assert lifecycle["distribution"] == "installed"
            assert lifecycle["state"] == "editor_available"
            assert lifecycle["changelist"] == build.version[-1]
            assert lifecycle["editor_build_id"] == build.build_id

        report = plan["environment"]
        assert report["status"] == "ready", report
        assert report["recipe"] == "engine.default"
        rows = {item["name"]: item for item in report["requirements"]}
        assert rows.keys() == names
        assert all(item["inspection"] == "satisfied" for item in rows.values())
        if "msvc" in names:
            assert rows["msvc"]["required_version"] == build.msvc_family
            assert rows["windows_sdk"]["required_version"] == WINDOWS_SDK.removesuffix(
                ".0"
            )
            dotnet = rows["unreal_dotnet"]
            pin = DOTNET_PINS.get(build.version[1])
            assert dotnet["required_version"] == (pin or "any version")
            assert dotnet["detected_version"]
            if pin:
                assert dotnet["detected_version"] == pin

        doctor = cli("doctor", workflow)
        assert all(name in doctor for name in names)

    if build == UE59:
        assert snapshot() == before
        return

    missing = json.loads(cli("plan", "studio_validate", "--json", status=3))
    assert missing["environment"]["status"] == "blocked"
    assert (
        cli("doctor", "studio_validate", status=3).count("missing sdk studio_sdk") == 1
    )
    setup = json.loads(cli("plan", "studio_setup", "--json"))
    assert setup["environment"]["status"] == "preparable"
    assert [action["action"] for action in setup["steps"][0]["setup"]["actions"]] == [
        "activate_staged_dependency"
    ]
    assert snapshot() == before

    if build == UE58:
        cli("run", "studio_setup", "--out", "reports/setup", timeout=300)
        receipt = read_json(work / "reports/setup/environment.json")
        assert receipt["status"] == "verified"
        assert [row["outcome"] for row in receipt["preparation"]] == ["installed"]
        cli("run", "studio_setup", "--out", "reports/repeat", timeout=300)
        repeat = read_json(work / "reports/repeat/environment.json")
        assert repeat["status"] == "verified" and repeat["preparation"] == []
    else:
        shutil.copytree(sdk, installed)

    run = cli("run", "studio_validate", "--out", "reports/run", timeout=300)
    assert "Execution of commandlet took:" in run
    receipt = read_json(work / "reports/run/environment.json")
    assert receipt["status"] == "verified"
    assert receipt["preparation"] == []
    assert {row["name"] for row in receipt["requirements"]} == EDITOR_REQUIREMENTS | {
        "studio_sdk"
    }
