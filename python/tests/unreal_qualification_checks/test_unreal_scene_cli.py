"""Unreal scene cli."""

from functools import partial
import hashlib
import json
import os
import re
import shutil
from pathlib import Path, PureWindowsPath
import subprocess
import sys
import tempfile
from zipfile import ZIP_STORED, ZipFile
import pytest
from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from python.qualification.unreal.package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    expected_packages,
    invoke,
    project,
    world_started,
    write_json,
)
from qualification_support.qualification_publication_evidence import (
    committed_drop,
    qualification_share,
    read_json,
    sha256,
    source_digests,
)
from unreal_qualification_checks.launcher_builds import (
    LAUNCHER_BUILDS,
    LauncherBuild,
    UE58,
    WINDOWS_SDK,
    build_tool_preflight,
    release_id,
)


def prepare_launcher_scene_project(build, destination):
    if destination == "mounted":
        require_request(
            os.environ.get("DARKHEPHY_QA_TEST_SHARE"),
            "Set DARKHEPHY_QA_TEST_SHARE for the mounted package case",
        )

    require_request(
        os.environ.get(build.variable) or destination == "mounted",
        f"Set {build.variable} to the exact Launcher install",
    )
    require(sys.platform == "win32", "The Launcher qualification requires Windows")
    engine = require_path(build.variable, "the exact Launcher install", directory=True)
    require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    version = read_json(engine / "Engine/Build/Build.version")
    assert (
        version["MajorVersion"],
        version["MinorVersion"],
        version["PatchVersion"],
        version["Changelist"],
    ) == build.version
    assert version["IsLicenseeVersion"] == 0
    modules = read_json(engine / "Engine/Binaries/Win64/UnrealEditor.modules")
    assert modules["BuildId"] == build.build_id
    assert (engine / "Engine/Build/InstalledBuild.txt").is_file()
    build_tool_preflight(build)
    root = require_path(
        "DARKHEPHY_QUALIFICATION_OUT", "a disposable root", directory=True
    )
    share = qualification_share() if destination == "mounted" else None
    work = Path(tempfile.mkdtemp(prefix="cli-", dir=root))
    print(f"Unreal qualification evidence at {work}", flush=True)
    write_json(
        work / "engine.json",
        {
            "root": str(engine),
            "label": build.label,
            "version": version,
            "build_id": build.build_id,
        },
    )
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    original = project(work / "fixture", engine)
    descriptor = original.with_name("Shore.uproject")
    original.rename(descriptor)
    startup_config = descriptor.parent / "Config/DefaultEngine.ini"
    config = startup_config.read_text(encoding="utf-8").replace(
        f"GameDefaultMap={REQUESTED}", f"GameDefaultMap={SECOND}"
    )
    startup_config.write_text(
        config.replace(
            "DefaultGraphicsRHI=DefaultGraphicsRHI_DX11",
            f"DefaultGraphicsRHI=DefaultGraphicsRHI_DX11\n"
            f"CompilerVersion={build.msvc_family}\nWindowsSDKVersion={WINDOWS_SDK}",
        ),
        encoding="utf-8",
    )
    source_graph = work / "fixture-registry.json"
    script = (
        Path(__file__).resolve().parents[2]
        / "qualification/unreal/unreal_package_fixture.py"
    )
    script_args = [f"-ExecutePythonScript={script}"]
    if build.fixture_commandlet:
        script_args = ["-run=pythonscript", f"-script={script}", "-nop4"]

    invoke(
        work,
        "generate",
        [
            engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe",
            descriptor,
            *script_args,
            "-unattended",
            "-nullrhi",
            "-nosplash",
            "-nosound",
            "-stdout",
            f"-abslog={work / 'generate.log'}",
        ],
        env={
            **os.environ,
            "DARKHEPHY_UE_SOURCE": str(source_graph),
            "DARKHEPHY_UE_BASE_ENGINE": str(engine / "Engine/Config/BaseEngine.ini"),
        },
    )
    registry = read_json(source_graph)
    generation_log = (work / "generate.log").read_text(encoding="utf-8-sig")
    release = ".".join(str(part) for part in build.version[:3])
    assert (
        f"LogInit: Engine Version: {release}-{build.version[3]}+{version['BranchName']}"
        in generation_log
    )
    for map_id in (REQUESTED, SECOND):
        assert SHARED in registry["graph"][map_id]

    required = set(expected_packages({**registry, "startup": {}}))
    assert SHARED.lower() in required
    assert not {SECOND.lower(), UNRELATED.lower()} & required
    return engine, share, work, descriptor, binary, required


def configure_scene_publication(work, share, destination, binary, engine):
    profile_env = {}
    if destination == "mounted":
        allowed = Path(tempfile.mkdtemp(prefix="darkhephy-qa-", dir=share))
        drop = allowed / "qa"
        profile = work / "operator-profile.json"
        write_json(
            profile,
            {
                "schema": 1,
                "effects": ["read", "write_scratch", "publish"],
                "stores": {
                    name: {"allowedRoot": allowed.as_posix()}
                    for name in ("qa", "archive")
                },
            },
        )
        profile_env["DARKHEPHY_PROFILE"] = str(profile)
        print(f"Mounted QA evidence at {allowed}", flush=True)
    else:
        drop = work / "qa"

    definition = work / "Build.dh"
    archive_store = drop.with_name("qa-archives")
    store_path = drop.as_posix() if destination == "mounted" else "qa"
    archive_path = (
        archive_store.as_posix() if destination == "mounted" else "qa-archives"
    )
    definition.write_text(
        'format 2\nengine unreal { project = "fixture/Shore.uproject" '
        f'scenes = {{ quay = "{REQUESTED}" farther = "{SECOND}" }} }}\n'
        "pipeline exact { package { scenes = [@quay] boot = @quay strict = true archive = zip } "
        "publish { to = @qa } publish { to = @qa } publish { to = @archive archive = zip } }\n"
        'pipeline verify { package { name = "Shore QA" scenes = [@quay] boot = @quay strict = true archive = zip } }\n'
        "pipeline selected { package { scenes = [@quay, @farther] boot = @quay strict = false } }\n"
        "pipeline edges { package package { scenes = [@quay] strict = true } validate publish { to = @qa } }\n"
        f'store qa {{ provider = directory path = "{store_path}" }}\n'
        f'store archive {{ provider = directory path = "{archive_path}" latest = true }}\n',
        encoding="utf-8",
    )

    cli_receipts = work / "cli"
    cli_receipts.mkdir()

    def cli(*args):
        receipt = cli_receipts / f"{len(list(cli_receipts.glob('*.argv.json'))):02}"
        argv = [str(binary), *(str(arg) for arg in args)]
        write_json(
            receipt.with_suffix(".argv.json"),
            {"argv": argv, "cwd": str(work), "engine_root": str(engine), **profile_env},
        )
        result = subprocess.run(
            argv,
            cwd=work,
            env={
                **{k: v for k, v in os.environ.items() if k != "DARKHEPHY_PROFILE"},
                "DARKHEPHY_ENGINE_ROOT": str(engine),
                **profile_env,
            },
            capture_output=True,
            text=True,
            timeout=1800,
        )

        write_json(receipt.with_suffix(".exit.json"), {"status": result.returncode})
        return result

    return drop, archive_store, cli


def verify_scene_cli_plan_and_guards(
    cli, archive_store, drop, work, engine, descriptor
):
    plan = cli("plan", "exact", "--json")
    assert plan.returncode == 0, plan.stderr
    assert json.loads(plan.stdout)["steps"][0]["package"] == {
        "scenes": [{"name": "quay", "asset_id": REQUESTED}],
        "boot": {"name": "quay", "asset_id": REQUESTED},
        "strict": True,
        "name": "Shore-Win64-Development",
        "archive": {"format": "zip", "path": "exports/Shore-Win64-Development.zip"},
    }
    assert "exports/Shore-Win64-Development.zip" in cli("plan", "exact").stdout
    custom = cli("plan", "verify", "--json")
    assert custom.returncode == 0, custom.stderr
    assert json.loads(custom.stdout)["steps"][0]["package"]["archive"] == {
        "format": "zip",
        "path": "exports/Shore QA.zip",
    }

    publish_steps = json.loads(plan.stdout)["steps"][1:]
    assert len(publish_steps) == 3
    archive_plan = publish_steps[-1]["publish"]
    assert Path(archive_plan["path"]).resolve() == archive_store.resolve()
    assert [archive_plan[name] for name in ("archive", "transfer", "latest")] == [
        "zip",
        "copy",
        True,
    ]
    for step in publish_steps[:2]:
        planned_path = Path(step["publish"].pop("path"))
        assert planned_path.resolve() == drop.resolve()
        assert step == {
            "operation": "publish",
            "required_capabilities": [],
            "publish": {
                "effect": "write",
                "provider": "directory",
                "to": "qa",
                "package_step": 1,
                "name": "Shore-Win64-Development",
                "identity": {
                    "engine": "unreal",
                    "role": "game",
                    "configuration": "development",
                    "platform": "windows",
                    "architecture": "x64",
                },
            },
        }

    assert "publish package step 1 -> qa" in cli("plan", "exact").stdout
    edges = cli("plan", "edges", "--json")
    assert edges.returncode == 0, edges.stderr
    assert json.loads(edges.stdout)["steps"][-1]["publish"]["package_step"] == 2
    assert not drop.exists()

    forged_engine = work / "wrong-build"
    (forged_engine / "Engine/Build").mkdir(parents=True)
    shutil.copy2(
        engine / "Engine/Build/Build.version",
        forged_engine / "Engine/Build/Build.version",
    )
    refused = cli("run", "exact", "--engine", forged_engine, "--out", "disabled")
    assert refused.returncode == 2
    assert "strict_package" in refused.stderr
    assert not (work / "disabled").exists()

    wrong_output = descriptor.parent / "Content/nested-output"
    refused = cli("run", "exact", "--out", wrong_output)
    assert refused.returncode == 3
    assert "inside a project input directory" in refused.stderr
    assert not wrong_output.exists()


def verify_published_scene(package_case, work, drop, archive_store):
    positive = package_case("positive", "exact", 0, "verified")
    assert positive["unexpected"] == []
    assert UNRELATED.lower() not in positive["observed"]
    staged_digests = {
        PureWindowsPath(name).as_posix(): digest
        for name, digest in positive["files"].items()
    }
    drop_dir = committed_drop(
        drop, staged_digests, "unreal-selected-scene-pak", positive["identity"]
    )
    log = (work / "positive.cli.log").read_text(encoding="utf-8")
    receipts = [line for line in log.splitlines() if line.startswith("publish -> ")]
    assert len(receipts) == 3 and receipts[0] == receipts[1]
    for step in (2, 3, 4):
        assert not (work / f"positive/step-{step}").exists()

    pointer = read_json(archive_store / "latest.json")
    archive_receipt_path = archive_store / pointer["receipt"]
    archive_receipt = read_json(archive_receipt_path)
    printed_receipt = Path(json.loads(receipts[2].removeprefix("publish -> ")))
    assert printed_receipt.resolve() == archive_receipt_path.resolve()
    assert archive_receipt_path.parent.name == pointer["key"] == archive_receipt["key"]
    expected_archive = (
        work / "positive/step-1/exports" / archive_receipt["archive"]["path"]
    )
    published_archive = archive_receipt_path.with_name(expected_archive.name)
    assert (
        sha256(published_archive)
        == sha256(expected_archive)
        == archive_receipt["archive"]["sha256"]
    )
    assert published_archive.stat().st_size == archive_receipt["archive"]["bytes"]
    archive_manifest = read_json(archive_receipt_path.with_name("manifest.json"))
    assert {
        item["path"]: item["sha256"] for item in archive_manifest["files"]
    } == staged_digests
    before_failure = source_digests(drop)
    archives_before_failure = source_digests(archive_store)
    return (
        positive,
        drop_dir,
        archive_receipt_path,
        before_failure,
        archives_before_failure,
        staged_digests,
    )


def verify_scene_export(workflow, status, step, inventory, native):
    if workflow in {"exact", "verify"} and status == 0:
        archive = step / "exports" / (inventory["name"] + ".zip")
        (report,) = (
            json.loads(line)
            for line in native.stdout.splitlines()
            if line.startswith('{"action":"export_zip"')
        )
        files = {
            PureWindowsPath(name).as_posix(): digest
            for name, digest in inventory["files"].items()
        }
        content = {
            "schema": 1,
            "product": "game-package",
            "role": "game",
            "files": [
                {
                    "path": name,
                    "bytes": (step / "stage" / name).stat().st_size,
                    "sha256": files[name],
                }
                for name in sorted(files)
            ],
        }
        assert report == {
            "action": "export_zip",
            "package_step": 1,
            "path": archive.as_posix(),
            "bytes": archive.stat().st_size,
            "sha256": sha256(archive),
            "content_sha256": hashlib.sha256(
                json.dumps(content, separators=(",", ":"), ensure_ascii=False).encode()
            ).hexdigest(),
        }
        with ZipFile(archive) as exported:
            assert exported.namelist() == sorted(files)
            for entry in exported.infolist():
                assert entry.compress_type == ZIP_STORED
                with exported.open(entry) as data:
                    assert (
                        hashlib.file_digest(data, "sha256").hexdigest()
                        == files[entry.filename]
                    )
    else:
        assert "export_zip" not in native.stdout
        assert not (step / "exports").exists()


def verify_scene_native_evidence(step, engine, inventory, build, include_second):
    for command in ("source-cook-list", "engine-startup"):
        receipt = read_json(step / f"{command}.argv.json")
        assert (
            Path(receipt["argv"][0])
            == engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
        )
        assert "-CookList" in receipt["argv"]
        assert read_json(step / f"{command}.exit.json")["status"] == 0

    for id_, evidence in inventory["expected"].items():
        if not evidence["required"]:
            assert id_.startswith("/engine/")
            assert evidence["evidence"] == "engine-startup.stdout.log"
            assert evidence["reason"]

    uat_log = (step / "uat.stdout.log").read_text(encoding="utf-8-sig")
    toolchains = re.findall(
        r"Using Visual Studio .*? toolchain \((.*?)\) and Windows ([0-9.]+) SDK",
        uat_log,
    )
    assert toolchains and all(
        PureWindowsPath(path).name == build.msvc_family and sdk == WINDOWS_SDK
        for path, sdk in toolchains
    ), toolchains

    assert inventory["boot_verified"]
    assert read_json(step / "boot.exit.json")["status"] == 0
    argv = read_json(step / "boot.argv.json")["argv"]
    assert all(arg.startswith("-") for arg in argv[1:])
    assert ("-sm5" in argv[1:]) == (build.version[1] == 5)
    assert all(
        not arg.startswith(("-map", "-ini:")) and "/Game/" not in arg
        for arg in argv[1:]
    )
    boot_log = (step / "boot.game.log").read_text(encoding="utf-8-sig")
    assert world_started(boot_log, REQUESTED)
    if build.version[1] == 5:
        assert "PCD3D_SM5" in boot_log

    assert "/Game/" not in next(
        line for line in boot_log.splitlines() if "LogInit: Command Line:" in line
    )
    assert (SECOND.lower() in inventory["observed"]) == include_second
    pak = inventory["observed"][REQUESTED.lower()]["archive"]
    assert sha256(step / "stage" / pak) == inventory["files"][pak]

    assert SHARED.lower() in inventory["observed"]


def verify_package_case(
    work,
    descriptor,
    cli,
    engine,
    build,
    required,
    name,
    workflow,
    status,
    result,
    *,
    include_second=False,
):
    before = source_digests(descriptor.parent)
    native = cli("run", workflow, "--engine", engine, "--out", name)
    (work / f"{name}.cli.log").write_text(
        native.stdout + native.stderr, encoding="utf-8"
    )
    step = work / name / "step-1"
    assert (step / "inventory.json").is_file(), native.stdout + native.stderr
    inventory = read_json(step / "inventory.json")
    assert inventory["engine"] == build.label
    assert inventory["name"] == (
        "Shore QA" if workflow == "verify" else "Shore-Win64-Development"
    )
    assert inventory["mode"] == "Windows x64 / Win64 Development legacy Pak"
    assert source_digests(descriptor.parent) == before
    assert (native.returncode, inventory["status"]) == (status, result), inventory
    assert inventory["errors"] == []
    assert inventory["missing"] == []
    required_ids = required | ({SECOND.lower()} if include_second else set())
    assert required_ids <= inventory["observed"].keys()
    assert required_ids == {
        key for key, value in inventory["expected"].items() if value["required"]
    }
    verify_scene_native_evidence(step, engine, inventory, build, include_second)
    verify_scene_export(workflow, status, step, inventory, native)

    return inventory


@pytest.mark.parametrize(
    ("build", "destination"),
    [
        *(
            pytest.param(build, "local", id=f"{release_id(build)}-local")
            for build in LAUNCHER_BUILDS
        ),
        pytest.param(UE58, "mounted", id="5.8.4-mounted"),
    ],
)
def test_win64_scene_inventory_through_cli(build: LauncherBuild, destination: str):
    engine, share, work, descriptor, binary, required = prepare_launcher_scene_project(
        build, destination
    )
    drop, archive_store, cli = configure_scene_publication(
        work, share, destination, binary, engine
    )

    verify_scene_cli_plan_and_guards(cli, archive_store, drop, work, engine, descriptor)

    package_case = partial(
        verify_package_case, work, descriptor, cli, engine, build, required
    )

    (
        positive,
        drop_dir,
        archive_receipt_path,
        before_failure,
        archives_before_failure,
        staged_digests,
    ) = verify_published_scene(package_case, work, drop, archive_store)
    if destination == "local":
        repeat = package_case("repeat", "verify", 0, "verified")
        assert repeat["observed"].keys() == positive["observed"].keys()
        differences = {
            path: {
                "positive": positive["files"].get(path),
                "repeat": repeat["files"].get(path),
            }
            for path in positive["files"].keys() | repeat["files"].keys()
            if positive["files"].get(path) != repeat["files"].get(path)
        }
        write_json(work / "repeat-differences.json", differences)

    selected = package_case(
        "selected", "selected", 0, "selection-checked", include_second=True
    )
    assert selected["unexpected"] == []

    (descriptor.parent / "Config/DefaultEditor.ini").write_text(
        f"[AlwaysCookMaps]\n+Map={UNRELATED}\n", encoding="utf-8"
    )
    contaminated = package_case("contaminated", "exact", 1, "failed")
    assert contaminated["unexpected"] == [UNRELATED.lower()]
    assert UNRELATED.lower() not in contaminated["expected"]
    assert (
        positive["observed"].keys() | {UNRELATED.lower()}
        == contaminated["observed"].keys()
    )

    assert source_digests(drop) == before_failure
    assert source_digests(archive_store) == archives_before_failure
    assert "publish ->" not in (work / "contaminated.cli.log").read_text(
        encoding="utf-8"
    )
    write_json(
        work / "qa-result.json",
        {
            "destination": destination,
            "key": drop_dir.name,
            "receipt_sha256": sha256(drop_dir / "receipt.json"),
            "files": len(staged_digests),
            "repeat_publication": True,
            "rejected_packages": contaminated["unexpected"],
        },
    )
