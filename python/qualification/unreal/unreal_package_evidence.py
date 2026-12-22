"""Opt-in Win64 package qualification. Uses a disposable content-only Unreal project."""

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
from time import perf_counter


REQUESTED = "/Game/Maps/Requested"
SECOND = "/Game/Maps/Second"
UNRELATED = "/Game/Maps/Contamination/Unrelated"
SHARED = "/Game/Materials/Shared"
ENTRY = re.compile(r'^LogPakFile: (?:Display: )?"([^"]+)" offset:', re.MULTILINE)
COUNT = re.compile(r"^LogPakFile: (?:Display: )?(\d+) files? \(", re.MULTILINE)
MOUNT = re.compile(
    r'^LogPakFile: (?:Display: )?Listing .+ with mount point "([^"]+)"$',
    re.MULTILINE,
)
PACKAGE_SUFFIXES = {".umap", ".uasset"}
SIDECAR_SUFFIXES = {".uexp", ".ubulk", ".uptnl"}


def package_name(path, entry, archive):
    roots = {"fixture": "game", "engine": "engine"}
    if (
        len(path.parts) < 3
        or path.parts[0].lower() not in roots
        or path.parts[1].lower() != "content"
        or ".." in path.parts
    ):
        raise ValueError(f"Unknown package mount for {entry} in {archive}")

    return f"/{roots[path.parts[0].lower()]}/{PurePosixPath(*path.parts[2:]).with_suffix('')}".lower()


def list_packages(log, archive):
    entries = ENTRY.findall(log)
    counts = COUNT.findall(log)
    mounts = MOUNT.findall(log)
    if (
        len(mounts) != 1
        or len(counts) != 1
        or not entries
        or len(entries) != int(counts[0])
    ):
        raise ValueError(f"Incomplete or unrecognized UnrealPak listing for {archive}")

    mount = mounts[0].strip().replace("\\", "/")
    if not mount.startswith("../../../") or ".." in PurePosixPath(mount[9:]).parts:
        raise ValueError(f"Unknown mount {mount} in {archive}")

    packages = {}
    sidecars = set()
    for entry in entries:
        relative = entry.replace("\\", "/")
        if relative.startswith("../../../"):
            relative = relative[9:]
        else:
            relative = mount[9:] + relative

        path = PurePosixPath(relative)
        suffix = path.suffix.lower()
        if suffix not in PACKAGE_SUFFIXES | SIDECAR_SUFFIXES:
            continue

        package = package_name(path, entry, archive)
        if suffix in PACKAGE_SUFFIXES:
            packages.setdefault(package, []).append(entry)
        else:
            sidecars.add(package)

    if sidecars - packages.keys():
        raise ValueError(
            f"Orphan package sidecars in {archive}: {sorted(sidecars - packages.keys())}"
        )

    return packages


def compare(expected, shipped, *, required=None):
    if required is None:
        required = expected

    return {
        "missing": sorted(required - shipped),
        "unexpected": sorted(shipped - expected),
    }


def world_started(log, package):
    obj = package.rsplit("/", 1)[-1]
    return bool(
        re.search(
            rf"Bringing World {re.escape(package)}\.{re.escape(obj)} up for play\b",
            log,
            re.I,
        )
    )


def write_json(path, value):
    path.write_text(
        json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )


def expected_packages(source):
    graph = {
        package.lower(): [dep.lower() for dep in deps]
        for package, deps in source["graph"].items()
    }
    requested, second, unrelated, shared = (
        p.lower() for p in (REQUESTED, SECOND, UNRELATED, SHARED)
    )
    if (
        shared not in graph[requested]
        or shared not in graph[second]
        or shared in graph[unrelated]
    ):
        raise ValueError(
            "Source registry does not establish the fixture's shared dependency"
        )

    expected = {}
    pending = [(requested, "requested root")]
    pending.extend((p.lower(), reason) for p, reason in source["startup"].items())
    while pending:
        package, reason = pending.pop(0)
        if package not in expected:
            expected[package] = reason
            pending.extend(
                (dep, f"source Asset Registry dependency of {package}")
                for dep in graph[package]
            )

    if second in expected or unrelated in expected:
        raise ValueError(
            "Source allowlist unexpectedly includes an unrequested fixture map"
        )

    return expected


def invoke(work, name, argv, *, env=None, timeout=3600):
    args = [str(arg) for arg in argv]
    write_json(work / f"{name}.argv.json", {"argv": args, "cwd": str(work)})
    started = perf_counter()
    with (work / f"{name}.stdout.log").open("wb") as stdout:
        result = subprocess.run(
            args,
            cwd=work,
            env=env,
            stdout=stdout,
            stderr=subprocess.STDOUT,
            timeout=timeout,
        )

    write_json(
        work / f"{name}.exit.json",
        {"returncode": result.returncode, "elapsed_seconds": perf_counter() - started},
    )
    result.check_returncode()


def project(directory, engine):
    directory.mkdir()
    descriptor = directory / "Fixture.uproject"
    plugins = [
        {"Name": "PythonScriptPlugin", "Enabled": True, "TargetAllowList": ["Editor"]},
        {
            "Name": "EditorScriptingUtilities",
            "Enabled": True,
            "TargetAllowList": ["Editor"],
        },
    ]
    # When modularized, Cascade registers the GPU simulation CVars imported by
    # RendererSettings during the cook commandlet's native initialization.
    if (
        engine is not None
        and (engine / "Engine/Plugins/FX/Cascade/Cascade.uplugin").is_file()
    ):
        plugins.append({"Name": "Cascade", "Enabled": True})

    write_json(
        descriptor,
        {
            "FileVersion": 3,
            "DisableEnginePluginsByDefault": True,
            "Plugins": plugins,
        },
    )
    config = directory / "Config"
    config.mkdir()
    (config / "DefaultEngine.ini").write_text(
        "[/Script/EngineSettings.GameMapsSettings]\n"
        f"GameDefaultMap={REQUESTED}\n"
        f"EditorStartupMap={REQUESTED}\n"
        "[/Script/Engine.Engine]\n"
        "bUseFixedFrameRate=True\nFixedFrameRate=30.0\n"
        "[/Script/WindowsTargetPlatform.WindowsTargetSettings]\n"
        "DefaultGraphicsRHI=DefaultGraphicsRHI_DX11\n"
        "[/Script/Engine.RendererSettings]\n"
        "r.AllowStaticLighting=False\n",
        encoding="utf-8",
    )
    (config / "DefaultGame.ini").write_text(
        "[/Script/UnrealEd.ProjectPackagingSettings]\n"
        "bUseIoStore=False\nbUseZenStore=False\nUsePakFile=True\nbCookAll=False\nbCookMapsOnly=False\n"
        "bSkipMovies=True\nbSkipEditorContent=True\nbShareMaterialShaderCode=False\n",
        encoding="utf-8",
    )
    return descriptor


def inventory(work, stage, pak_tool):
    for path in stage.rglob("*"):
        if (
            path.is_file()
            and path.suffix.lower()
            in {".utoc", ".ucas"} | PACKAGE_SUFFIXES | SIDECAR_SUFFIXES
        ):
            raise ValueError(f"Unexpected loose package or IoStore container: {path}")

    archives = sorted(stage.rglob("*.pak"))
    if not archives:
        raise ValueError("No staged Pak archives")

    shipped = {}
    for index, pak in enumerate(archives):
        name = f"pak-{index}"
        invoke(work, name, [pak_tool, pak, "-List"])
        listing = (work / f"{name}.stdout.log").read_text(
            encoding="utf-8-sig", errors="strict"
        )
        with pak.open("rb") as data:
            digest = hashlib.file_digest(data, "sha256").hexdigest()

        archive = pak.relative_to(stage).as_posix()
        write_json(
            work / f"{name}.archive.json",
            {"path": archive, "sha256": digest, "bytes": pak.stat().st_size},
        )
        for package, entries in list_packages(listing, archive).items():
            shipped.setdefault(package, []).extend(
                {"archive": archive, "entry": entry, "listing": f"{name}.stdout.log"}
                for entry in entries
            )

    write_json(work / "shipped.json", shipped)
    return shipped


def package_case(work, source_project, native, positive):
    descriptor = work / "Fixture" / "Fixture.uproject"
    for name in ("Config", "Content"):
        shutil.copytree(source_project.parent / name, descriptor.parent / name)

    shutil.copy2(source_project, descriptor)
    if not positive:
        config = descriptor.parent / "Config" / "DefaultEditor.ini"
        config.write_text(f"[AlwaysCookMaps]\n+Map={UNRELATED}\n", encoding="utf-8")

    stage = work / "stage"
    invoke(
        work,
        "uat",
        [
            native["uat"],
            "-WaitForUATMutex",
            "BuildCookRun",
            f"-project={descriptor}",
            "-noP4",
            "-unattended",
            "-platform=Win64",
            "-clientconfig=Development",
            "-build",
            f"-unrealexe={native['editor']}",
            "-cook",
            f"-map={REQUESTED}",
            "-stage",
            "-pak",
            "-skipiostore",
            "-package",
            f"-stagingdirectory={stage}",
        ],
    )
    return stage


def observe_boot(work, stage):
    games = list(stage.glob("*/Fixture/Binaries/Win64/Fixture.exe"))
    if len(games) != 1:
        raise ValueError(f"Expected one staged game executable, found {games}")

    boot_log = work / "boot.game.log"
    invoke(
        work,
        "boot",
        [
            games[0],
            "-nullrhi",
            "-nosound",
            "-NoSplash",
            "-unattended",
            "-stdout",
            "-FullStdOutLogOutput",
            f"-abslog={boot_log}",
            "-seconds=5",
        ],
        timeout=120,
    )
    return boot_log.read_text(encoding="utf-8-sig")


def qualify_package_case(name, case, source, native, expected, required):
    try:
        stage = package_case(case, source, native, name == "positive")
        result = {"status": "failed"}
        try:
            shipped = inventory(case, stage, native["pak"])
            result.update(compare(set(expected), set(shipped), required=set(required)))
            result["observed_package_count"] = len(shipped)
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            result["inventory_error"] = str(error)

        try:
            result["requested_world_started"] = world_started(
                observe_boot(case, stage), REQUESTED
            )
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            result["boot_error"] = str(error)

        deltas = [] if name == "positive" else [UNRELATED.lower()]
        if (
            result.get("missing") == []
            and result.get("unexpected") == deltas
            and result.get("requested_world_started")
        ):
            result["status"] = "passed"
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        result = {"package_error": str(error), "status": "failed"}

    return result


def qualify(engine, work, *, expect_cl=None):
    work.mkdir(parents=True)
    report = {"status": "failed", "engine": str(engine), "cases": {}}
    try:
        build = engine / "Engine/Build"
        version = json.loads((build / "Build.version").read_text(encoding="utf-8-sig"))
        (work / "Build.version").write_bytes((build / "Build.version").read_bytes())
        report["version"] = version
        if expect_cl is not None and version["Changelist"] != expect_cl:
            raise ValueError(
                f"Expected engine CL {expect_cl}, found {version['Changelist']}"
            )

        report["installed_build"] = (build / "InstalledBuild.txt").is_file()
        binaries = engine / "Engine/Binaries/Win64"
        modules = binaries / "UnrealEditor.modules"
        if modules.is_file():
            report["editor_build_id"] = json.loads(
                modules.read_text(encoding="utf-8-sig")
            )["BuildId"]

        native = {
            "editor": binaries / "UnrealEditor-Cmd.exe",
            "pak": binaries / "UnrealPak.exe",
            "uat": build / "BatchFiles/RunUAT.bat",
        }
        for tool in native.values():
            if not tool.is_file():
                raise ValueError(f"Missing required tool {tool}")

        source = project(work / "source", engine)
        script = Path(__file__).with_name("unreal_package_fixture.py").resolve()
        graph = work / "source-registry.json"
        base_engine = engine / "Engine/Config/BaseEngine.ini"
        report["base_engine_sha256"] = hashlib.sha256(
            base_engine.read_bytes()
        ).hexdigest()
        invoke(
            work,
            "generate",
            [
                native["editor"],
                source,
                f"-ExecutePythonScript={script}",
                "-unattended",
                "-nullrhi",
                "-nosplash",
                "-nosound",
                "-stdout",
                "-FullStdOutLogOutput",
                f"-abslog={work / 'editor.log'}",
            ],
            env={
                **os.environ,
                "DARKHEPHY_UE_SOURCE": str(graph),
                "DARKHEPHY_UE_BASE_ENGINE": str(base_engine),
            },
        )
        registry = json.loads(graph.read_text(encoding="utf-8"))
        expected = expected_packages(registry)
        required = expected_packages({**registry, "startup": {}})
        write_json(work / "expected.json", expected)
        write_json(work / "required.json", required)

        for name in ("positive", "contaminated"):
            case = work / name
            case.mkdir()
            result = qualify_package_case(
                name, case, source, native, expected, required
            )
            report["cases"][name] = result
            write_json(case / "result.json", result)

        if all(case["status"] == "passed" for case in report["cases"].values()):
            report["status"] = "passed"
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        report["error"] = str(error)
    finally:
        write_json(work / "result.json", report)

    return report["status"] == "passed"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument(
        "--expect-cl",
        type=int,
        help="Fail if Build.version identifies a different changelist",
    )
    parser.add_argument(
        "--output", type=Path, required=True, help="New disposable output directory"
    )
    args = parser.parse_args()
    if sys.platform != "win32":
        parser.error("The real-engine fixture requires Windows")

    if args.output.exists():
        parser.error("--output must be new to prevent stale evidence")

    print(args.output.resolve() / "result.json", flush=True)
    return (
        0
        if qualify(
            args.engine.resolve(), args.output.resolve(), expect_cl=args.expect_cl
        )
        else 1
    )


if __name__ == "__main__":
    raise SystemExit(main())
