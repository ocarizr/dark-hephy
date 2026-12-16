"""Opt-in qualification of the installed Unreal build through the native CLI."""

from contextlib import ExitStack
import ctypes
import hashlib
import json
import os
import re
import shutil
from pathlib import Path, PureWindowsPath
import subprocess
import sys
import tempfile
import time
from typing import NamedTuple
from zipfile import ZIP_STORED, ZipFile

import pytest

from unreal_package_evidence import (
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


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def source_digests(directory):
    return {
        path.relative_to(directory).as_posix(): sha256(path)
        for path in directory.rglob("*")
        if path.is_file()
    }


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def qualification_share():
    value = os.environ.get("DARKHEPHY_QA_TEST_SHARE")
    if sys.platform != "win32" or not value:
        pytest.skip("Set DARKHEPHY_QA_TEST_SHARE to an authorized mounted QA test root")

    share = Path(value)
    assert share.is_absolute() and share.is_dir(), (
        "Use an existing absolute QA test root"
    )
    get_drive_type = ctypes.windll.kernel32.GetDriveTypeW
    get_drive_type.argtypes = [ctypes.c_wchar_p]
    get_drive_type.restype = ctypes.c_uint
    assert (
        get_drive_type(share.anchor)
        == get_drive_type(share.resolve(strict=True).anchor)
        == 4
    ), "DARKHEPHY_QA_TEST_SHARE must be a mapped remote drive or UNC share"
    return share


def committed_drop(store, staged_digests, product_type, identity=None):
    (drop,) = [path for path in store.iterdir() if (path / "receipt.json").is_file()]

    verify_committed_drop(drop, staged_digests, product_type, identity)
    return drop


def verify_committed_drop(drop, staged_digests, product_type, identity=None):
    receipt = read_json(drop / "receipt.json")
    manifest = receipt["manifest"]
    key = hashlib.sha256(
        json.dumps(manifest, separators=(",", ":"), ensure_ascii=False).encode()
    ).hexdigest()
    assert receipt == {"key": key, "manifest": manifest}
    assert drop.name == key
    assert manifest["schema"] == (2 if identity else 1)
    assert manifest.get("identity") == identity
    assert manifest["type"] == product_type
    assert manifest["store"] == "qa"
    entries = manifest["files"]
    files = {entry["path"]: entry for entry in entries}
    assert [entry["path"] for entry in entries] == sorted(files)
    assert {name: entry["sha256"] for name, entry in files.items()} == staged_digests
    assert source_digests(drop / "files") == staged_digests
    assert all(
        (drop / "files" / name).stat().st_size == entry["bytes"]
        for name, entry in files.items()
    )
    return receipt


@pytest.mark.parametrize("destination", ["local", "mounted"])
def test_directory_store_interruption_and_competing_publishers(destination):
    share = qualification_share() if destination == "mounted" else None
    runner = os.environ.get("DARKHEPHY_QUALIFY_VSTEST")
    if sys.platform != "win32" or not runner:
        pytest.skip("Set DARKHEPHY_QUALIFY_VSTEST to the native MSTest console")

    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    suite = binary.with_name("artifacts_test.dll").resolve(strict=True)
    scratch = Path(os.environ["DARKHEPHY_QUALIFICATION_OUT"]).resolve(strict=True)
    work = Path(tempfile.mkdtemp(prefix="provider-", dir=scratch))
    target = (
        Path(tempfile.mkdtemp(prefix="darkhephy-qa-", dir=share)) if share else work
    )
    store = target / "qa"
    print(f"QA provider evidence at {work}, store at {store}", flush=True)
    file = work / "stage" / "artifact.pak"
    file.parent.mkdir()
    chunk = 1024 * 1024
    file.write_bytes(b"x" * (3 * chunk))
    staged = source_digests(file.parent)
    staging = store / ".darkhephy-staging-v1"

    def start(role, stack):
        control = work / role
        control.mkdir()
        log = stack.enter_context((control / "mstest.log").open("wb"))
        process = subprocess.Popen(
            [
                runner,
                str(suite),
                "/Tests:QualificationPublisherWorker",
                "/Platform:x64",
                f"/ResultsDirectory:{control}",
            ],
            env={
                **os.environ,
                "DARKHEPHY_TEST_PUBLISH_WORKER": str(control),
                "DARKHEPHY_TEST_PUBLISH_ROOT": str(target),
            },
            stdout=log,
            stderr=subprocess.STDOUT,
        )
        stack.callback(stop, control, process)
        return control, process

    def stop(control, process):
        # Let the worker leave its checkpoint even if a parent assertion fails.
        (control / "release").mkdir(exist_ok=True)
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=10)

    def wait_for_checkpoint(control, process):
        deadline = time.monotonic() + 60
        while not (control / "ready").is_dir():
            assert process.poll() is None, (control / "mstest.log").read_text(
                encoding="utf-8", errors="replace"
            )
            assert time.monotonic() < deadline, (
                f"No checkpoint reached in {control.name}"
            )
            time.sleep(0.05)

    def private_copy():
        assert all(path.name.startswith(".") for path in store.iterdir())
        (private,) = [
            directory for directory in staging.iterdir() if directory.is_dir()
        ]
        return private

    def incomplete_copy():
        partial = private_copy()
        assert (partial / "files" / file.name).stat().st_size == chunk
        assert not (partial / "receipt.json").exists()
        return partial

    with ExitStack() as stack:
        interrupted, process = start("interrupt", stack)
        wait_for_checkpoint(interrupted, process)
        orphan = private_copy()
        (interrupted / "release").mkdir()
        interrupted_status = process.wait(timeout=60)
        assert interrupted_status != 0
        assert not (interrupted / "key").exists()
        assert incomplete_copy() == orphan
        (orphan / "interrupted.marker").touch()

        retry, publisher = start("retry", stack)
        wait_for_checkpoint(retry, publisher)
        assert private_copy() == orphan
        assert not (orphan / "interrupted.marker").exists()
        identity = {
            "engine": "unreal",
            "role": "game",
            "configuration": "development",
            "platform": "windows",
            "architecture": "x64",
            "target": "Harbor",
            "engine_build": "fixture-engine-build",
        }
        prepared = committed_drop(
            staging, staged, "unreal-selected-scene-pak", identity
        )
        prepared_digests = source_digests(prepared)
        contender, competitor = start("contender", stack)
        wait_for_checkpoint(contender, competitor)
        assert private_copy() == prepared
        assert source_digests(prepared) == prepared_digests
        assert competitor.poll() is None

        (retry / "release").mkdir()
        for control, process in ((retry, publisher), (contender, competitor)):
            assert process.wait(timeout=60) == 0, (control / "mstest.log").read_text(
                encoding="utf-8", errors="replace"
            )

    drop = committed_drop(store, staged, "unreal-selected-scene-pak", identity)
    assert drop.name == orphan.name
    assert source_digests(drop) == prepared_digests
    assert not orphan.exists()
    assert [path.name for path in staging.iterdir()] == [".owner-v1"]
    workers = [interrupted, retry, contender]
    process_ids = [int((worker / "pid").read_text()) for worker in workers]
    assert len(set(process_ids)) == len(workers)
    assert all((worker / "key").read_text() == drop.name for worker in workers[1:])
    write_json(
        work / "provider-result.json",
        {
            "destination": destination,
            "client_hosts": 1,
            "worker_process_ids": process_ids,
            "partial_bytes": chunk,
            "interrupted_runner_status": interrupted_status,
            "committed_key": drop.name,
            "receipt_sha256": sha256(drop / "receipt.json"),
        },
    )


WINDOWS_SDK = "10.0.26100.0"


class LauncherBuild(NamedTuple):
    variable: str
    version: tuple[int, int, int, int]
    build_id: str
    label: str
    msvc_family: str
    fixture_commandlet: bool = False


def launcher_release(
    minor: int, patch: int, cl: int, build_id: str, msvc_family: str
) -> LauncherBuild:
    return LauncherBuild(
        f"DARKHEPHY_QUALIFY_UE5{minor}",
        (5, minor, patch, cl),
        build_id,
        f"Epic Launcher Unreal 5.{minor}.{patch} CL {cl} / BuildId {build_id}",
        msvc_family,
        fixture_commandlet=5 <= minor < 8,
    )


UE58 = launcher_release(8, 4, 58902052, "55116800", "14.50.35717")
UE59 = launcher_release(9, 0, 61469031, "61469031", "14.50.35717")


def build_tool_preflight(build: LauncherBuild) -> None:
    import winreg

    vswhere = (
        Path(os.environ["ProgramFiles(x86)"])
        / "Microsoft Visual Studio/Installer/vswhere.exe"
    )
    assert vswhere.is_file(), (
        "Visual Studio Installer discovery tool (vswhere.exe) is required"
    )
    installs = subprocess.check_output(
        [
            str(vswhere),
            "-all",
            "-prerelease",
            "-products",
            "*",
            "-property",
            "installationPath",
        ],
        encoding="utf-8",
        timeout=30,
    ).splitlines()
    toolsets = [
        Path(install) / "VC/Tools/MSVC" / build.msvc_family
        for install in installs
        if install
    ]
    assert any(
        (toolset / "bin/Hostx64/x64/cl.exe").is_file()
        and (toolset / "bin/Hostx64/x64/link.exe").is_file()
        and (toolset / "lib/x64/libcmt.lib").is_file()
        for toolset in toolsets
    ), f"{build.label} requires the tested MSVC x64 toolset family {build.msvc_family}"

    with winreg.OpenKey(
        winreg.HKEY_LOCAL_MACHINE,
        r"SOFTWARE\Microsoft\Windows Kits\Installed Roots",
        0,
        winreg.KEY_READ | winreg.KEY_WOW64_32KEY,
    ) as key:
        sdk_root = Path(winreg.QueryValueEx(key, "KitsRoot10")[0])

    sdk_files = (
        f"Include/{WINDOWS_SDK}/um/Windows.h",
        f"Lib/{WINDOWS_SDK}/um/x64/Kernel32.Lib",
        f"Lib/{WINDOWS_SDK}/ucrt/x64/libucrt.lib",
        f"bin/{WINDOWS_SDK}/x64/rc.exe",
    )
    assert all((sdk_root / tool).is_file() for tool in sdk_files), (
        f"{build.label} requires the complete Windows x64 SDK {WINDOWS_SDK}"
    )


LAUNCHER_BUILDS = (
    launcher_release(3, 2, 29314046, "27405482", "14.36.32532"),
    launcher_release(4, 4, 35576357, "33043543", "14.38.33130"),
    launcher_release(5, 4, 40574608, "37670630", "14.52.36815"),
    launcher_release(6, 1, 44394996, "43139311", "14.52.36815"),
    launcher_release(7, 4, 51494982, "47537391", "14.44.35207"),
    UE58,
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


def release_id(build: LauncherBuild) -> str:
    return ".".join(map(str, build.version[:3]))


def write_environment_definition(work):
    sample = Path(__file__).resolve().parents[2] / "examples/ci/Build.dh"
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


@pytest.mark.parametrize("build", (*LAUNCHER_BUILDS, UE59), ids=release_id)
def test_win64_environment_through_cli(build: LauncherBuild):
    engine_root = os.environ.get(build.variable)
    if sys.platform != "win32" or not engine_root:
        pytest.skip(f"Set {build.variable} to the exact Launcher install")

    engine = Path(engine_root).resolve(strict=True)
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

    root = Path(os.environ["DARKHEPHY_QUALIFICATION_OUT"]).resolve(strict=True)
    work = Path(tempfile.mkdtemp(prefix="env-", dir=root))
    print(f"{build.label} environment evidence at {work}", flush=True)
    write_json(work / "engine.json", {"root": str(engine), "label": build.label})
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
    share = qualification_share() if destination == "mounted" else None

    engine_root = os.environ.get(build.variable)
    if sys.platform != "win32" or not engine_root:
        pytest.skip(f"Set {build.variable} to the exact Launcher install")

    engine = Path(engine_root).resolve(strict=True)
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
    root = Path(os.environ["DARKHEPHY_QUALIFICATION_OUT"]).resolve(strict=True)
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
    script = Path(__file__).resolve().parents[1] / "unreal_package_fixture.py"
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

    def package_case(name, workflow, status, result, *, include_second=False):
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
                    json.dumps(
                        content, separators=(",", ":"), ensure_ascii=False
                    ).encode()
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

        return inventory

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
