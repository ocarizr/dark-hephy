"""Opt-in execution against provisioned Unreal engines and an external sample."""

import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

import pytest

from unreal_package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    invoke,
    world_started,
    write_json,
)
from unreal_qualification_fixture import Variant, generate_maps, materialize
from test_unreal_package_cli import (
    UE59,
    WINDOWS_SDK,
    build_tool_preflight,
    source_digests,
    verify_committed_drop,
)


def configured_path(name, description):
    value = os.environ.get(name)
    if not value:
        pytest.skip(f"Set {name} to {description}")

    return Path(value).resolve(strict=True)


def qualification_paths(engine_variable):
    engine = configured_path(engine_variable, "the provisioned Unreal engine root")
    if sys.platform != "win32":
        pytest.skip("The execution qualification is defined for Win64")

    scratch = configured_path("DARKHEPHY_QUALIFICATION_OUT", "a short disposable root")
    work = Path(tempfile.mkdtemp(prefix="h3-", dir=scratch))
    print(f"Unreal qualification evidence at {work}", flush=True)
    return engine, work


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def run_cli(engine, work, name, *args, timeout=7200, overrides=None):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    environment = os.environ.copy()
    environment.pop("DARKHEPHY_PROFILE", None)
    environment.update(overrides or {})
    invoke(
        work,
        name,
        [binary, *args, "--engine", engine],
        env=environment,
        timeout=timeout,
    )


def test_harbor_game_on_launcher():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_LAUNCHER")
    version = read_json(engine / "Engine/Build/Build.version")
    assert tuple(
        version[key]
        for key in ("MajorVersion", "MinorVersion", "PatchVersion", "Changelist")
    ) == (5, 8, 4, 58902052)
    modules = read_json(engine / "Engine/Binaries/Win64/UnrealEditor.modules")
    assert modules["BuildId"] == "55116800"
    assert (engine / "Engine/Build/InstalledBuild.txt").is_file()
    write_json(
        work / "engine.json", {"version": version, "build_id": modules["BuildId"]}
    )

    descriptor = materialize(work / "p", engine=engine)
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        "pipeline compile { build build { role = editor } }\n"
        "pipeline packages {\n"
        "  package { configuration = development scenes = [@quay] strict = true boot = @quay }\n"
        "  package { configuration = debuggame scenes = [@quay] strict = true boot = @quay }\n"
        "  package { configuration = shipping scenes = [@quay] strict = true }\n"
        "}\n",
        encoding="utf-8",
    )
    run_cli(engine, work, "compile", "run", "compile", "--out", "b")
    for index, (target, filenames) in enumerate(
        (
            ("HarborGame", {"HarborGame.exe"}),
            (
                "HarborGameEditor",
                {
                    "UnrealEditor-HarborGame.dll",
                    "UnrealEditor-HarborGameEditor.dll",
                    "UnrealEditor-HarborSignals.dll",
                },
            ),
        ),
        start=1,
    ):
        step = work / "b" / f"step-{index}"
        build = read_json(step / "build-result.json")
        assert (build["target"], build["outcome"], build["exit_code"]) == (
            target,
            "succeeded",
            0,
        )
        assert (step / build["manifest"]).is_file()
        assert (step / build["receipt"]).is_file()
        assert filenames <= {
            Path(item["path"]).name for item in build["binaries"] if item["size"]
        }

    generate_maps(descriptor, engine, work / "m")
    invoke(
        work,
        "automation",
        [
            engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe",
            descriptor,
            "-ExecCmds=Automation RunTests HarborGame",
            "-TestExit=Automation Test Queue Empty",
            f"-ReportExportPath={work / 'a'}",
            "-nop4",
            "-nullrhi",
            "-unattended",
            "-nosound",
            "-stdout",
        ],
    )
    report = read_json(work / "a/index.json")
    results = {item["fullTestPath"]: item["state"] for item in report["tests"]}
    assert results == {
        "HarborGame.Editor.Module": "Success",
        "HarborGame.Runtime.Channel": "Success",
    }

    run_cli(engine, work, "packages", "run", "packages", "--out", "q")
    for index, (configuration, spelling) in enumerate(
        (
            ("Development", ""),
            ("DebugGame", "-Win64-DebugGame"),
            ("Shipping", "-Win64-Shipping"),
        ),
        start=1,
    ):
        step = work / "q" / f"step-{index}"
        assert read_json(step / "uat.exit.json")["status"] == 0
        args = read_json(step / "uat.argv.json")["argv"]
        assert {
            f"-clientconfig={configuration}",
            "-target=HarborGame",
            f"-map={REQUESTED}",
        } <= set(args)

        executable = (
            Path("Windows/HarborGame/Binaries/Win64") / f"HarborGame{spelling}.exe"
        )
        staged = step / "stage" / executable
        assert staged.stat().st_size > 0
        inventory = read_json(step / "inventory.json")
        assert (inventory["role"], inventory["configuration"], inventory["target"]) == (
            "game",
            configuration.lower(),
            "HarborGame",
        )
        assert inventory["status"] == "verified"
        assert inventory["files"][str(executable)] == digest(staged)
        assert not (
            inventory["missing"] or inventory["unexpected"] or inventory["errors"]
        )
        assert {REQUESTED.lower(), SHARED.lower()} <= inventory["observed"].keys()
        assert {SECOND.lower(), UNRELATED.lower()}.isdisjoint(inventory["observed"])
        assert bool(inventory.get("boot_verified")) == (configuration != "Shipping")


def test_harbor_shipping_on_launcher_final():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_UE59")
    version = read_json(engine / "Engine/Build/Build.version")
    modules = read_json(engine / "Engine/Binaries/Win64/UnrealEditor.modules")
    assert tuple(version[key] for key in VERSION_KEYS) == (5, 9, 0, 61469031)
    assert modules["BuildId"] == "61469031"
    assert (engine / "Engine/Build/InstalledBuild.txt").is_file()
    write_json(
        work / "engine.json", {"version": version, "build_id": modules["BuildId"]}
    )

    descriptor = materialize(work / "p", engine=engine)
    (work / "Build.dh").write_text(
        f'format 2 engine unreal {{ project = "p/{descriptor.name}" }}\n'
        "pipeline editor { build { role = editor } }\n"
        'pipeline shipping { package { configuration = shipping target = "HarborGame" } }\n',
        encoding="utf-8",
    )
    run_cli(engine, work, "editor", "run", "editor", "--out", "b")
    generate_maps(descriptor, engine, work / "m")
    run_cli(engine, work, "plan", "plan", "shipping", "--json")
    run_cli(engine, work, "doctor", "doctor", "shipping", "--json")
    run_cli(engine, work, "shipping", "run", "shipping", "--out", "q")

    step = work / "q/step-1"
    result = read_json(step / "package-result.json")
    assert (result["outcome"], result["exit_code"]) == ("succeeded", 0)
    assert result["identity"] == {
        "engine": "unreal",
        "role": "game",
        "configuration": "shipping",
        "platform": "windows",
        "architecture": "x64",
        "target": "HarborGame",
    }
    assert {"-clientconfig=Shipping", "-target=HarborGame", "-archive"} <= set(
        result["command"]
    )
    executable = Path("Windows/HarborGame/Binaries/Win64/HarborGame-Win64-Shipping.exe")
    staged = step / result["stage"] / executable
    archived = step / result["archive"] / executable
    receipt = read_json(Path(result["source_receipt"]))
    assert (receipt["TargetName"], receipt["TargetType"]) == ("HarborGame", "Game")
    assert (receipt["Platform"], receipt["Configuration"]) == ("Win64", "Shipping")
    assert tuple(receipt["Version"][key] for key in VERSION_KEYS) == (5, 9, 0, 61469031)
    for report_name in ("plan", "doctor"):
        lifecycle = read_json(work / f"{report_name}.stdout.log")["engine_lifecycle"]
        assert lifecycle["distribution"] == "installed"
        assert lifecycle["changelist"] == 61469031
        assert lifecycle["editor_build_id"] == modules["BuildId"]

    assert staged.stat().st_size > 0
    assert staged.stat().st_size == archived.stat().st_size
    assert digest(staged) == digest(archived)
    write_json(
        work / "shipping-evidence.json",
        {
            "identity": result["identity"],
            "bytes": staged.stat().st_size,
            "sha256": digest(staged),
        },
    )


UE59_FINGERPRINTS = (
    "Build/Build.version",
    "Build/InstalledBuild.txt",
    "Binaries/Win64/UnrealEditor.modules",
    "Binaries/Win64/UnrealEditor-Cmd.exe",
    "Binaries/Win64/UnrealEditor-UnrealEd.dll",
    "Binaries/Win64/UnrealPak.exe",
    "Binaries/DotNET/AutomationTool/AutomationTool.dll",
    "Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/net10.0/AutomationScripts.Automation.dll",
    "Config/BaseEngine.ini",
    "Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe",
    "Plugins/FX/Cascade/Cascade.uplugin",
    "Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeRuntime.dll",
    "Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeVertexFactories.dll",
    "Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll",
)
UE59_CONFIGURATIONS = ("development", "debuggame", "shipping")
UE59_EXECUTABLES = (
    "HarborGame.exe",
    "HarborGame-Win64-DebugGame.exe",
    "HarborGame-Win64-Shipping.exe",
)
UE59_BUILD_ROOT = "Engine/Build"
UE59_EDITOR = "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
UE59_UAT = "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll"
UE59_DOTNET = "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"
UE59_PAK = "Engine/Binaries/Win64/UnrealPak.exe"


def verify_launcher_final(engine, work):
    version = read_json(engine / UE59_BUILD_ROOT / "Build.version")
    assert tuple(version[key] for key in VERSION_KEYS) == UE59.version
    modules = read_json(engine / "Engine/Binaries/Win64/UnrealEditor.modules")
    assert modules["BuildId"] == UE59.build_id
    assert (engine / UE59_BUILD_ROOT / "InstalledBuild.txt").is_file()
    write_json(
        work / "engine.json",
        {
            "root": str(engine),
            "version": version,
            "build_id": modules["BuildId"],
            "sha256": {
                name: digest(engine / "Engine" / name) for name in UE59_FINGERPRINTS
            },
        },
    )


def strict_harbor_steps(configuration, *, boot=True):
    boot_option = " boot = @quay" if boot else ""
    return (
        f'package {{ configuration = {configuration} target = "HarborGame" '
        f"scenes = [@quay] strict = true{boot_option} }}\n"
        "publish { to = @qa } publish { to = @qa }\n"
    )


def verify_ue59_tools(engine, step, inventory, configuration):
    for name in ("source-cook-list", "engine-startup"):
        args = read_json(step / f"{name}.argv.json")["argv"]
        assert Path(args[0]) == engine / UE59_EDITOR
        assert "-CookList" in args
        assert read_json(step / f"{name}.exit.json")["status"] == 0

    uat = read_json(step / "uat.argv.json")["argv"]
    assert [Path(arg) for arg in uat[:2]] == [engine / UE59_DOTNET, engine / UE59_UAT]
    label = "DebugGame" if configuration == "debuggame" else configuration.title()
    assert {
        f"-clientconfig={label}",
        "-target=HarborGame",
        f"-map={REQUESTED}",
        "-pak",
        "-skipiostore",
        "-SkipCookingEditorContent",
    } <= set(uat)

    (cooker,) = (
        arg.removeprefix("-unrealexe=") for arg in uat if arg.startswith("-unrealexe=")
    )
    assert Path(cooker) == engine / UE59_EDITOR
    assert read_json(step / "uat.exit.json")["status"] == 0
    uat_log = (step / "uat.stdout.log").read_text(encoding="utf-8-sig")
    toolchains = re.findall(
        r"Using Visual Studio .*? toolchain \((.*?)\) and Windows ([0-9.]+) SDK",
        uat_log,
    )
    assert toolchains and all(
        Path(path).name == UE59.msvc_family and sdk == WINDOWS_SDK
        for path, sdk in toolchains
    )
    package = inventory["observed"][REQUESTED.lower()]
    listing = step / package["listing"]
    args = read_json(
        listing.with_name(listing.name.replace(".stdout.log", ".argv.json"))
    )["argv"]
    assert Path(args[0]) == engine / UE59_PAK
    assert Path(args[1]) == step / "stage" / package["archive"]
    assert (
        read_json(listing.with_name(listing.name.replace(".stdout.log", ".exit.json")))[
            "status"
        ]
        == 0
    )
    assert "-List" in args


def verify_ue59_inventory(engine, step, configuration, *, contaminated=False):
    inventory = read_json(step / "inventory.json")
    assert inventory["engine"] == UE59.label
    expected = [UNRELATED.lower()] if contaminated else []
    assert inventory["status"] == ("failed" if contaminated else "verified")
    assert not (inventory["errors"] or inventory["missing"])
    assert inventory["unexpected"] == expected
    assert {REQUESTED.lower(), SHARED.lower(), *expected} <= inventory[
        "observed"
    ].keys()
    assert SECOND.lower() not in inventory["observed"]
    assert UNRELATED.lower() not in inventory["expected"]
    assert inventory["mode"].endswith("legacy Pak")
    verify_ue59_tools(engine, step, inventory, configuration)

    executable = UE59_EXECUTABLES[UE59_CONFIGURATIONS.index(configuration)]
    receipt = read_json(
        step / "project/Binaries/Win64" / Path(executable).with_suffix(".target")
    )
    assert (
        receipt["TargetName"],
        receipt["TargetType"],
        receipt["Platform"],
        receipt["Architecture"],
    ) == ("HarborGame", "Game", "Win64", "x64")
    assert receipt["Configuration"].lower() == configuration
    assert tuple(receipt["Version"][key] for key in VERSION_KEYS) == UE59.version
    assert receipt["Version"]["BuildId"] == UE59.build_id

    shipping = configuration == "shipping"
    assert inventory["boot_verified"] is (None if shipping else True)
    if shipping:
        assert not (step / "boot.argv.json").exists()
    else:
        assert read_json(step / "boot.exit.json")["status"] == 0
        args = read_json(step / "boot.argv.json")["argv"]
        assert Path(args[0]) == step / "stage" / inventory["boot_executable"]
        assert all(
            arg.startswith("-")
            and not arg.lower().startswith(("-map", "-ini:"))
            and "/game/" not in arg.lower()
            for arg in args[1:]
        )
        log = (step / "boot.game.log").read_text(encoding="utf-8-sig")
        command = next(
            line for line in log.splitlines() if "LogInit: Command Line:" in line
        )
        assert "/game/" not in command.lower()
        first_world = next(
            line for line in log.splitlines() if "Bringing World " in line
        )
        assert world_started(first_world, REQUESTED)

    return inventory


@pytest.mark.parametrize("distribution", ["launcher", "source"])
@pytest.mark.parametrize("mode", ["pak", "iostore"])
def test_ue59_selected_container_inventory(distribution, mode):
    # Project-default IoStore is deliberately enabled in the fixture. The Pak
    # cell exercises the explicit override against that same setting.
    engine, work = qualification_paths(
        f"DARKHEPHY_QUALIFY_UE59_{distribution.upper()}_CONTAINERS"
    )
    descriptor = materialize(work / "p", engine=engine)
    settings = descriptor.parent / "Config/DefaultGame.ini"
    settings.write_text(
        settings.read_text(encoding="utf-8").replace(
            "bUseIoStore=False", "bUseIoStore=True"
        ),
        encoding="utf-8",
    )
    container = "project_default" if mode == "iostore" else "pak"
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        "pipeline editor { build { role = editor } }\n"
        "pipeline selected {\n"
        '  package { target = "HarborGame" scenes = [@quay] boot = @quay strict = true '
        f"container = {container} archive = zip }}\n"
        "  publish { to = @qa }\n"
        '}\nstore qa { provider = directory path = "qa" }\n',
        encoding="utf-8",
    )
    run_cli(engine, work, "editor", "run", "editor", "--out", "editor")
    generate_maps(descriptor, engine, work / "maps")
    run_cli(engine, work, "selected", "run", "selected", "--out", "ok")
    step = work / "ok/step-1"
    inventory = read_json(step / "inventory.json")
    assert inventory["status"] == "verified"
    assert inventory["container"] == mode
    assert inventory["requested_container"] == container
    assert inventory["boot_verified"] is True
    assert inventory["missing"] == inventory["unexpected"] == inventory["errors"] == []
    assert {REQUESTED.lower(), SHARED.lower()} <= inventory["observed"].keys()
    assert not {SECOND.lower(), UNRELATED.lower()} & inventory["observed"].keys()
    observed = inventory["observed"][REQUESTED.lower()]
    assert Path(observed["archive"]).suffix == (
        ".utoc" if mode == "iostore" else ".pak"
    )
    assert (step / observed["listing"]).is_file()
    stage = source_digests(step / "stage")
    assert stage == {
        name.replace("\\", "/"): value for name, value in inventory["files"].items()
    }
    (archive,) = step.rglob("*.zip")
    with zipfile.ZipFile(archive) as zipped:
        assert set(zipped.namelist()) == stage.keys()

        for path, digest in stage.items():
            with zipped.open(path) as entry:
                assert hashlib.file_digest(entry, "sha256").hexdigest() == digest

    (receipt,) = (work / "qa").rglob("receipt.json")
    verify_committed_drop(
        receipt.parent, stage, f"unreal-selected-scene-{mode}", inventory["identity"]
    )
    config = descriptor.parent / "Config/DefaultEditor.ini"
    with config.open("a", encoding="utf-8") as file:
        file.write(f"\n[AlwaysCookMaps]\n+Map={UNRELATED}\n")

    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(engine, work, "contaminated", "run", "selected", "--out", "bad")

    assert error.value.returncode == 1
    rejected = read_json(work / "bad/step-1/inventory.json")
    assert rejected["status"] == "failed"
    assert rejected["unexpected"] == [UNRELATED.lower()]
    assert "publish ->" not in (work / "contaminated.stdout.log").read_text(
        encoding="utf-8"
    )
    assert not list((work / "bad").rglob("*.zip"))


@pytest.mark.parametrize("mode", ["pak", "iostore"])
def test_ue59_packaged_content_enforcement(mode):
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_UE59_CONTENT_DETECTION")
    descriptor = materialize(work / "p", engine=engine)
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" clean = "{UNRELATED}" missing = "/Game/Maps/Missing" }} }}\n'
        "content_policy review {\n"
        "  editor_content = report restricted_content = report unlisted_maps = report\n"
        '  restricted_paths = ["/Engine/BasicShapes/", "/Game/Maps/", "/GAME/Materials/Shared"]\n'
        '  allowed_paths = ["/Engine/BasicShapes/CUBE", "/Game/Maps/Requested"]\n'
        "}\n"
        "content_policy maps_only { unlisted_maps = block }\n"
        "content_policy release {\n"
        "  editor_content = block restricted_content = report unlisted_maps = block\n"
        '  restricted_paths = ["/Game/Materials/Shared"]\n'
        "}\n"
        "parameter selected { type = content_policy default = @review }\n"
        'store qa { provider = directory path = "qa" }\n'
        "pipeline deliver {\n"
        f'  package {{ target = "HarborGame" scenes = [@quay] container = {mode} '
        "strict = true archive = zip content_policy = $selected }\n"
        "  publish { to = @qa }\n"
        "}\n"
        "pipeline clean {\n"
        f'  package {{ target = "HarborGame" configuration = shipping scenes = [@clean] container = {mode} '
        "strict = true content_policy = @release }\n"
        "}\n"
        "pipeline editor { build { role = editor } }\n"
        "pipeline guard {\n"
        f'  package {{ target = "HarborGame" scenes = [@quay] container = {mode} '
        "content_policy = @maps_only }\n"
        "}\n"
        "pipeline missing {\n"
        f'  package {{ target = "HarborGame" scenes = [@missing] container = {mode} '
        "content_policy = @review }\n"
        "}\n",
        encoding="utf-8",
    )
    run_cli(engine, work, "editor", "run", "editor", "--out", "editor")
    generate_maps(descriptor, engine, work / "maps")
    with (descriptor.parent / "Config/DefaultEditor.ini").open(
        "a", encoding="utf-8"
    ) as config:
        config.write(f"\n[AlwaysCookMaps]\n+Map={UNRELATED}\n")

    run_cli(engine, work, "inspect", "run", "deliver", "--out", "diagnostic")
    step = work / "diagnostic/step-1"
    inventory = read_json(step / "inventory.json")
    report = read_json(step / "content-report.json")
    assert inventory["status"] == "verified"
    assert report["mode"] == "enforcement" and report["status"] == "complete"
    assert report["decision"] == "warnings"
    assert (
        inventory["unexpected"]
        == inventory["explained_unexpected"]
        == [UNRELATED.lower()]
    )
    assert inventory["unexplained_unexpected"] == []
    assert report["container"] == inventory["container"] == mode
    assert report["inventory"] == "inventory.json"
    assert report["selected_scenes"] == [REQUESTED.lower()]
    assert report["identity"] == inventory["identity"]
    assert report["policy"] == {
        "name": "review",
        "editor_content": "report",
        "restricted_content": "report",
        "unlisted_maps": "report",
        "restricted_paths": [
            "/engine/basicshapes/",
            "/game/maps/",
            "/game/materials/shared",
        ],
        "allowed_paths": ["/engine/basicshapes/cube", REQUESTED.lower()],
    }
    findings = {(row["package_id"], row["kind"]): row for row in report["findings"]}
    assert list(findings) == sorted(findings)
    cube = "/engine/basicshapes/cube"
    assert (cube, "restricted_content") not in findings
    assert (REQUESTED.lower(), "restricted_content") not in findings
    assert findings[cube, "editor_content"]["matched_path"] == "/engine/basicshapes/"
    assert findings[cube, "editor_content"]["expected"] is True
    assert findings[SHARED.lower(), "restricted_content"]["expected"] is True
    assert findings[UNRELATED.lower(), "restricted_content"]["expected"] is False
    assert findings[UNRELATED.lower(), "unlisted_maps"]["expected"] is False
    assert (REQUESTED.lower(), "unlisted_maps") not in findings
    assert ("/engine/maps/entry", "unlisted_maps") not in findings
    for (package, _), row in findings.items():
        assert row["reason"] and row["severity"] == "report"
        assert row["evidence"] == inventory["observed"][package]
        assert (step / row["evidence"]["listing"]).is_file()
        assert (step / "stage" / row["evidence"]["archive"]).is_file()

    assert report["counts"] == {
        "packages_scanned": len(inventory["observed"]),
        "editor_content": sum(kind == "editor_content" for _, kind in findings),
        "restricted_content": sum(kind == "restricted_content" for _, kind in findings),
        "unlisted_maps": 1,
        "findings": len(report["findings"]),
        "warnings": len(report["findings"]),
        "blocking": 0,
    }
    assert "complete, warnings" in (work / "inspect.stdout.log").read_text(
        encoding="utf-8"
    )
    (exported,) = (step / "exports").glob("*.zip")
    with zipfile.ZipFile(exported) as zipped:
        assert sorted(zipped.namelist()) == sorted(
            path.replace("\\", "/") for path in inventory["files"]
        )

    (receipt,) = (work / "qa").rglob("receipt.json")
    staged_files = {
        Path(path).as_posix(): digest for path, digest in inventory["files"].items()
    }
    published = verify_committed_drop(
        receipt.parent,
        staged_files,
        f"unreal-selected-scene-{mode}",
        inventory["identity"],
    )
    assert published["manifest"]["content_policy"] == {
        "report_sha256": hashlib.sha256(
            (step / "content-report.json").read_bytes()
        ).hexdigest(),
        "warnings": len(findings),
        "explained_unexpected": 1,
    }
    committed = source_digests(work / "qa")
    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(
            engine,
            work,
            "production",
            "run",
            "deliver",
            "--input",
            "selected=@release",
            "--out",
            "rejected",
        )

    assert error.value.returncode == 1
    rejected = work / "rejected/step-1"
    assert (
        read_json(rejected / "inventory.json")["observed"].keys()
        == inventory["observed"].keys()
    )
    release = read_json(rejected / "content-report.json")
    assert release["decision"] == "blocked"
    assert {(row["kind"], row["severity"]) for row in release["findings"]} == {
        ("editor_content", "block"),
        ("restricted_content", "report"),
        ("unlisted_maps", "block"),
    }
    assert not list(rejected.rglob("*.zip"))
    assert source_digests(work / "qa") == committed

    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(engine, work, "missing", "run", "missing", "--out", "missing")

    assert error.value.returncode == 1
    incomplete = read_json(work / "missing/step-1/content-report.json")
    assert incomplete["status"] == "incomplete"
    assert read_json(work / "missing/step-1/inventory.json")["status"] == "failed"

    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(engine, work, "guard", "run", "guard", "--out", "blocked")

    assert error.value.returncode == 1
    blocked = work / "blocked/step-1"
    guarded = read_json(blocked / "content-report.json")
    assert (guarded["mode"], guarded["status"], guarded["decision"]) == (
        "enforcement",
        "complete",
        "blocked",
    )
    assert [row["package_id"] for row in guarded["findings"]] == [UNRELATED.lower()]
    assert guarded["findings"][0]["severity"] == "block"
    assert read_json(blocked / "inventory.json")["status"] == "failed"

    editor = descriptor.parent / "Config/DefaultEditor.ini"
    editor.write_text(
        editor.read_text(encoding="utf-8").replace(
            f"\n[AlwaysCookMaps]\n+Map={UNRELATED}\n", ""
        ),
        encoding="utf-8",
    )
    defaults = descriptor.parent / "Config/DefaultEngine.ini"
    defaults.write_text(
        defaults.read_text(encoding="utf-8").replace(
            f"GameDefaultMap={REQUESTED}", f"GameDefaultMap={UNRELATED}"
        ),
        encoding="utf-8",
    )
    # The clean map has no graybox references. The stock game cook still includes
    # the BasicShapes startup packages unless the project's cook settings exclude them.
    with (descriptor.parent / "Config/DefaultGame.ini").open(
        "a", encoding="utf-8"
    ) as config:
        config.write('\n+DirectoriesToNeverCook=(Path="/Engine/BasicShapes")\n')

    run_cli(engine, work, "clean", "run", "clean", "--out", "clean")
    assert read_json(work / "clean/step-1/inventory.json")["status"] == "verified"
    assert read_json(work / "clean/step-1/content-report.json")["decision"] == "clean"


def test_harbor_strict_ue59_final():
    engine, work = qualification_paths(UE59.variable)
    verify_launcher_final(engine, work)
    build_tool_preflight(UE59)
    descriptor = materialize(work / "p", engine=engine)
    config = descriptor.parent / "Config/DefaultEngine.ini"
    original = config.read_text(encoding="utf-8")
    alternate_default = original.replace(
        f"GameDefaultMap={REQUESTED}", f"GameDefaultMap={SECOND}"
    )
    assert original != alternate_default
    config.write_text(alternate_default, encoding="utf-8")
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        'store qa { provider = directory path = "qa" }\n'
        "pipeline editor { build { role = editor } }\n"
        "pipeline qa {\n"
        + "".join(
            strict_harbor_steps(configuration)
            for configuration in ("development", "debuggame")
        )
        + "}\npipeline shipping { "
        + strict_harbor_steps("shipping", boot=False)
        + "}\npipeline shipping_boot { setup "
        + strict_harbor_steps("shipping")
        + "}\n",
        encoding="utf-8",
    )
    run_cli(engine, work, "editor", "run", "editor", "--out", "b")
    generate_maps(descriptor, engine, work / "m")
    version = (work / "m/maps.editor.log").read_text(encoding="utf-8-sig")
    assert "Engine Version: 5.9.0-61469031+" in version

    profile = work / "profile.json"
    grant = {
        "schema": 1,
        "effects": ["read", "write_scratch", "publish"],
        "stores": {"qa": {"allowedRoot": work.as_posix()}},
    }
    write_json(profile, grant)
    overrides = {"DARKHEPHY_PROFILE": str(profile)}
    for workflow, package_steps in (("qa", [1, 1, 4, 4]), ("shipping", [1, 1])):
        for command in ("plan", "doctor"):
            name = f"{workflow}-{command}"
            run_cli(
                engine, work, name, command, workflow, "--json", overrides=overrides
            )
            report = read_json(work / f"{name}.stdout.log")
            lifecycle = report["engine_lifecycle"]
            assert lifecycle["distribution"] == "installed"
            assert lifecycle["changelist"] == UE59.version[-1]
            assert lifecycle["editor_build_id"] == UE59.build_id
            assert report["environment"]["status"] == "ready"
            assert [
                step["publish"]["package_step"]
                for step in report["steps"]
                if "publish" in step
            ] == package_steps

    assert not (work / "qa").exists()
    for pipeline, name, diagnostic in (
        ("shipping_boot", "shipping-boot", "shipping boot verification is unsupported"),
        ("qa", "denied", "denies publication to store: qa"),
    ):
        if pipeline == "qa":
            write_json(profile, {**grant, "stores": {}})

        with pytest.raises(subprocess.CalledProcessError) as error:
            run_cli(
                engine, work, name, "run", pipeline, "--out", name, overrides=overrides
            )

        assert error.value.returncode == 2
        assert (
            diagnostic
            in (work / f"{name}.stdout.log").read_text(encoding="utf-8").lower()
        )
        assert not (work / name).exists()
        assert not (work / "qa").exists()

    write_json(profile, grant)
    run_cli(engine, work, "qa", "run", "qa", "--out", "q", overrides=overrides)
    assert config.read_text(encoding="utf-8") == alternate_default
    # Shipping uses the project's default map because this workflow has no boot request.
    config.write_text(original, encoding="utf-8")
    run_cli(
        engine, work, "shipping", "run", "shipping", "--out", "s", overrides=overrides
    )
    published = [
        Path(json.loads(line.removeprefix("publish -> "))).parent
        for workflow in ("qa", "shipping")
        for line in (work / f"{workflow}.stdout.log")
        .read_text(encoding="utf-8-sig")
        .splitlines()
        if line.startswith("publish -> ")
    ]
    assert len(published) == len(UE59_CONFIGURATIONS) * 2
    results = {}
    for index, (configuration, executable) in enumerate(
        zip(UE59_CONFIGURATIONS, UE59_EXECUTABLES, strict=True)
    ):
        step = work / (
            "s/step-1" if configuration == "shipping" else f"q/step-{3 * index + 1}"
        )
        inventory = verify_ue59_inventory(engine, step, configuration)
        identity = {
            "engine": "unreal",
            "engine_build": UE59.label,
            "role": "game",
            "configuration": configuration,
            "platform": "windows",
            "architecture": "x64",
            "target": "HarborGame",
        }
        assert inventory["identity"] == identity
        (first, replay) = published[2 * index : 2 * index + 2]
        assert first == replay
        assert first.parent == work / "qa"
        staged = source_digests(step / "stage")
        assert staged == {
            Path(name).as_posix(): sha for name, sha in inventory["files"].items()
        }
        receipt = verify_committed_drop(
            first, staged, "unreal-selected-scene-pak", identity
        )
        launch = f"Windows/HarborGame/Binaries/Win64/{executable}"
        packages = inventory["observed"]
        results[configuration] = {
            "key": receipt["key"],
            "receipt_sha256": digest(first / "receipt.json"),
            "executable": launch,
            "executable_sha256": staged[launch],
            "executable_bytes": (step / "stage" / launch).stat().st_size,
            "package_count": len(packages),
            "file_count": len(staged),
            "boot_verified": inventory["boot_verified"],
            "replayed": first == replay,
        }

    assert len({result["key"] for result in results.values()}) == len(results)
    assert {
        path.name
        for path in (work / "qa").iterdir()
        if (path / "receipt.json").is_file()
    } == {result["key"] for result in results.values()}
    before = source_digests(work / "qa")
    before_paths = set((work / "qa").rglob("*"))
    config.write_text(alternate_default, encoding="utf-8")
    (descriptor.parent / "Config/DefaultEditor.ini").write_text(
        f"[AlwaysCookMaps]\n+Map={UNRELATED}\n", encoding="utf-8"
    )
    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(
            engine,
            work,
            "contaminated",
            "run",
            "qa",
            "--out",
            "bad",
            overrides=overrides,
        )

    assert error.value.returncode == 1
    contaminated = verify_ue59_inventory(
        engine, work / "bad/step-1", "development", contaminated=True
    )
    clean = read_json(work / "q/step-1/inventory.json")
    assert contaminated["observed"].keys() == clean["observed"].keys() | {
        UNRELATED.lower()
    }
    assert "publish ->" not in (work / "contaminated.stdout.log").read_text(
        encoding="utf-8"
    )
    assert source_digests(work / "qa") == before
    assert set((work / "qa").rglob("*")) == before_paths
    write_json(
        work / "ue01-result.json",
        {"cases": results, "rejected": contaminated["unexpected"]},
    )


def test_ue59_final_rejects_mixed_tools_and_unsupported_identity():
    engine, work = qualification_paths(UE59.variable)
    verify_launcher_final(engine, work)
    descriptor = materialize(work / "p")
    (work / "Build.dh").write_text(
        f'format 2 engine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        'store qa { provider = directory path = "qa" }\n'
        "pipeline qa { setup " + strict_harbor_steps("development") + "}\n",
        encoding="utf-8",
    )
    mirror = work / "mirror"
    sdk_payload = "Binaries/ThirdParty/DotNet/10.0/win-x64/sdk/10.0.203/dotnet.dll"
    stock_receipt = "Binaries/Win64/UnrealGame.target"
    for name in (*UE59_FINGERPRINTS, sdk_payload, stock_receipt):
        relative = Path("Engine") / name
        copy = mirror / relative
        copy.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(engine / relative, copy)

    run_cli(mirror, work, "exact-plan", "plan", "qa", "--json")
    assert read_json(work / "exact-plan.stdout.log")["environment"]["status"] == "ready"

    def reject(name):
        for command, flags in (
            ("plan", ("--json",)),
            ("doctor", ("--json",)),
            ("run", ("--out", name)),
        ):
            receipt = f"{name}-{command}"
            with pytest.raises(subprocess.CalledProcessError) as error:
                run_cli(mirror, work, receipt, command, "qa", *flags)

            assert error.value.returncode == 2
            log = (work / f"{receipt}.stdout.log").read_text(encoding="utf-8")
            assert "missing capability strict_package" in log

        assert not (work / name).exists()
        assert not (work / "qa").exists()
        assert not (descriptor.parent / "Binaries").exists()

    tools = {
        "editor": (UE59_EDITOR, "Engine/Binaries/Win64/UnrealEditor.exe"),
        "cooker": (
            "Engine/Binaries/Win64/UnrealEditor-UnrealEd.dll",
            "Engine/Binaries/Win64/UnrealEditor-Core.dll",
        ),
        "uat": (
            UE59_UAT,
            "Engine/Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/net10.0/AutomationScripts.Automation.dll",
        ),
        "unrealpak": (UE59_PAK, UE59_EDITOR),
    }
    for name, (tool, substitute) in tools.items():
        shutil.copyfile(engine / substitute, mirror / tool)
        try:
            reject(name)
        finally:
            shutil.copyfile(engine / tool, mirror / tool)

    version = mirror / UE59_BUILD_ROOT / "Build.version"
    manifest = mirror / "Engine/Binaries/Win64/UnrealEditor.modules"
    version.write_bytes(version.read_bytes().replace(b"61469031", b"60738873"))
    manifest.write_bytes(manifest.read_bytes().replace(b"61469031", b"60738873"))
    reject("preview2")

    shutil.copyfile(engine / UE59_BUILD_ROOT / "Build.version", version)
    reject("mixed-build-id")
    shutil.copyfile(engine / manifest.relative_to(mirror), manifest)
    (mirror / UE59_BUILD_ROOT / "InstalledBuild.txt").unlink()
    reject("missing-installed-marker")


def test_named_harbor_target_on_launcher():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_LAUNCHER")
    descriptor = materialize(work / "p", Variant.AMBIGUOUS, engine=engine)
    (work / "Build.dh").write_text(
        f'format 2 engine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        'pipeline compile { build { target = "HarborAlternate" } build { role = editor } }\n'
        'pipeline qa { package { target = "HarborAlternate" scenes = [@quay] strict = true } }\n'
        'pipeline archive { package { target = "HarborAlternate" } }\n',
        encoding="utf-8",
    )
    run_cli(engine, work, "compile", "run", "compile", "--out", "b")
    build = read_json(work / "b/step-1/build-result.json")
    assert (build["target"], build["outcome"]) == ("HarborAlternate", "succeeded")
    receipt = read_json(work / "b/step-1" / build["receipt"])
    assert receipt["TargetName"] == "HarborAlternate"
    assert any(
        Path(item["path"]).name == "HarborAlternate.exe" for item in build["binaries"]
    )

    generate_maps(descriptor, engine, work / "m")
    run_cli(engine, work, "package", "run", "qa", "--out", "q")
    step = work / "q/step-1"
    args = read_json(step / "uat.argv.json")["argv"]
    assert "-target=HarborAlternate" in args
    inventory = read_json(step / "inventory.json")
    assert (inventory["status"], inventory["identity"]["target"]) == (
        "verified",
        "HarborAlternate",
    )
    executable = Path("Windows/HarborGame/Binaries/Win64/HarborAlternate.exe")
    assert inventory["files"][str(executable)] == digest(step / "stage" / executable)

    run_cli(engine, work, "archive", "run", "archive", "--out", "r")
    step = work / "r/step-1"
    archived = read_json(step / "package-result.json")
    assert (archived["outcome"], archived["identity"]["target"]) == (
        "succeeded",
        "HarborAlternate",
    )
    assert (
        read_json(Path(archived["source_receipt"]))["TargetName"] == "HarborAlternate"
    )
    assert (step / "archive" / executable).stat().st_size > 0


@pytest.mark.parametrize(
    ("step", "diagnostic"),
    [
        ("build { role = client }", "the installed engine matrix omits this role"),
        ("build { role = server }", "the installed engine matrix omits this role"),
        ("package { role = editor }", "the editor role cannot be packaged"),
        (
            "package { configuration = shipping scenes = [@quay] strict = true boot = @quay }",
            "shipping boot verification is unsupported",
        ),
    ],
    ids=("client", "server", "editor-package", "shipping-boot"),
)
def test_harbor_launcher_rejects_unsupported_requests(step, diagnostic):
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_LAUNCHER")
    descriptor = materialize(work / "p")
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        f"pipeline blocked {{ setup {step} }}\n",
        encoding="utf-8",
    )
    for command, args in (
        ("plan", ("--json",)),
        ("run", ("--out", "blocked")),
    ):
        with pytest.raises(subprocess.CalledProcessError) as error:
            run_cli(engine, work, command, command, "blocked", *args)

        assert error.value.returncode == 2
        assert (
            diagnostic
            in (work / f"{command}.stdout.log").read_text(encoding="utf-8").lower()
        )

    assert not (work / "blocked").exists()
    assert not (descriptor.parent / "Binaries").exists()


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


SOURCE_BUILD_TIMEOUT = 6 * 60 * 60
VERSION_KEYS = ("MajorVersion", "MinorVersion", "PatchVersion", "Changelist")
PE_HEADER_POINTER = 0x3C
PE_X64_SIGNATURE = b"PE\x00\x00\x64\x86"


def source_identity(engine, work):
    assert not (engine / "Engine/Build/InstalledBuild.txt").exists()
    version = read_json(engine / "Engine/Build/Build.version")
    invoke(work, "source-revision", ["git", "-C", engine, "rev-parse", "HEAD"])
    revision = (work / "source-revision.stdout.log").read_text().strip()
    write_json(work / "engine.json", {"version": version, "revision": revision})
    return version, revision


def source_pipeline(work, descriptor, cases):
    relative = descriptor.relative_to(work).as_posix()
    pipelines = [
        f"pipeline {role.lower()} {{ environment = @provisioned "
        f'build {{ role = {role.lower()} target = "{target}" }} }}'
        for role, target in cases
    ]
    (work / "Build.dh").write_text(
        "\n".join(
            [
                "format 2",
                f'engine unreal {{ project = "{relative}" }}',
                "environment provisioned {}",
                *pipelines,
            ]
        )
        + "\n",
        encoding="utf-8",
    )


def verify_source_plan(
    plan, engine, revision, changelist, role, target, *, operation="build", setup=False
):
    lifecycle = plan["engine_lifecycle"]
    assert (
        Path(lifecycle["root"]),
        lifecycle["distribution"],
        lifecycle["source_revision"],
        lifecycle["changelist"],
    ) == (engine, "source", revision, changelist)
    if setup:
        prepare, step = plan["steps"]
        assert prepare["operation"] == "setup"
    else:
        (step,) = plan["steps"]

    assert step["operation"] == operation
    assert step["build"] == {
        "role": role.lower(),
        "configuration": "development",
        "platform": "windows",
        "target": target,
    }


def source_snapshot(engine, work, phase, version, revision, role, target):
    pipeline = role.lower()
    discovery = f"{phase}-discovery-{pipeline}"
    try:
        run_cli(engine, work, discovery, "doctor")
    except subprocess.CalledProcessError as error:
        # Unnamed doctor also checks the built-in environment, which is optional here.
        log = (work / f"{discovery}.stdout.log").read_text(encoding="utf-8")
        if error.returncode != 3 or "Engine source " not in log:
            raise

    for command in ("doctor", "plan"):
        name = f"{phase}-{command}-{pipeline}"
        run_cli(engine, work, name, command, pipeline, "--json")
        verify_source_plan(
            read_json(work / f"{name}.stdout.log"),
            engine,
            revision,
            version["Changelist"],
            role,
            target,
        )


def verify_source_receipt(receipt, version, role, target):
    assert (
        receipt["TargetName"],
        receipt["TargetType"],
        receipt["Platform"],
        receipt["Configuration"],
        receipt["Architecture"],
    ) == (target, role, "Win64", "Development", "x64")
    assert tuple(receipt["Version"][key] for key in VERSION_KEYS) == tuple(
        version[key] for key in VERSION_KEYS
    )


def verify_source_binaries(paths, expected):
    assert expected <= {path.name for path in paths}
    for path in paths:
        if path.suffix.lower() not in {".exe", ".dll"}:
            continue

        with path.open("rb") as binary:
            assert binary.read(2) == b"MZ", path
            binary.seek(PE_HEADER_POINTER)
            pe_header = int.from_bytes(binary.read(4), "little")
            binary.seek(pe_header)
            assert binary.read(len(PE_X64_SIGNATURE)) == PE_X64_SIGNATURE, path


def qualify_source_target(engine, work, descriptor, identity, role, target, expected):
    version, revision = identity
    pipeline = role.lower()
    output = f"build-{pipeline}"
    source_snapshot(engine, work, "pre", version, revision, role, target)
    try:
        run_cli(
            engine,
            work,
            f"run-{pipeline}",
            "run",
            pipeline,
            "--out",
            output,
            timeout=SOURCE_BUILD_TIMEOUT,
        )
        step = work / output / "step-1"
        build = read_json(step / "build-result.json")
        assert (build["target"], build["outcome"], build["exit_code"]) == (
            target,
            "succeeded",
            0,
        )
        assert Path(build["engine_root"]) == engine
        assert Path(build["project"]) == descriptor
        command = build["command"]
        assert Path(command[1]) == (
            engine / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"
        )
        assert command[2:5] == [target, "Win64", "Development"]
        assert Path(command[5].removeprefix("-Project=")) == descriptor
        assert (step / build["manifest"]).is_file()
        receipt = read_json(step / build["receipt"])
        verify_source_receipt(receipt, version, role, target)
        assert (
            Path(build["source_receipt"]).parent / receipt["Project"]
        ).resolve() == descriptor
        binaries = [Path(item["path"]) for item in build["binaries"]]
        assert [path.stat().st_size for path in binaries] == [
            item["size"] for item in build["binaries"]
        ]
        verify_source_binaries(binaries, expected)
    finally:
        source_snapshot(engine, work, "post", version, revision, role, target)


HARBOR_SOURCE_CASES = (
    ("Game", "HarborGame", {"HarborGame.exe"}),
    (
        "Editor",
        "HarborGameEditor",
        {
            "UnrealEditor-HarborGame.dll",
            "UnrealEditor-HarborGameEditor.dll",
            "UnrealEditor-HarborSignals.dll",
        },
    ),
    ("Client", "HarborGameClient", {"HarborGameClient.exe"}),
    ("Server", "HarborGameServer", {"HarborGameServer.exe"}),
)


@pytest.fixture(scope="module")
def harbor_source():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_SOURCE")
    identity = source_identity(engine, work)
    descriptor = materialize(work / "p")
    source_pipeline(
        work, descriptor, [(role, target) for role, target, _ in HARBOR_SOURCE_CASES]
    )
    return engine, work, descriptor, identity


@pytest.mark.parametrize(("role", "target", "expected"), HARBOR_SOURCE_CASES)
def test_harbor_game_on_source_engine(harbor_source, role, target, expected):
    qualify_source_target(*harbor_source, role, target, expected)


SOURCE_UE59_REVISION = "3eff67728f3af055923319b71972e86b39cc77bd"
SOURCE_PACKAGE_CASES = (
    ("Client", "HarborGameClient", "WindowsClient"),
    ("Server", "HarborGameServer", "WindowsServer"),
)


def verify_source_package_receipt(data, path, descriptor, version, role, target):
    verify_source_receipt(data, version, role, target)
    receipt_version = data["Version"]
    assert receipt_version["BranchName"] == version["BranchName"]
    assert receipt_version["CompatibleChangelist"] == version["CompatibleChangelist"]
    assert receipt_version["BuildId"]
    assert path.resolve() == descriptor.parent / "Binaries/Win64" / f"{target}.target"
    assert (path.parent / data["Project"]).resolve() == descriptor
    assert data["Launch"] == f"$(ProjectDir)/Binaries/Win64/{target}.exe"


@pytest.mark.parametrize(
    ("field", "value"),
    (
        ("TargetType", "Game"),
        ("TargetType", "Server"),
        ("TargetName", "HarborGame"),
        ("Platform", "Linux"),
        ("Configuration", "Shipping"),
        ("Architecture", "arm64"),
        ("Project", "../../Other.uproject"),
        ("Launch", "$(ProjectDir)/Binaries/Win64/HarborGame.exe"),
        ("Version", dict(zip(VERSION_KEYS, (5, 9, 0, 61469031)))),
    ),
)
def test_source_package_receipt_rejects_mismatch(tmp_path, field, value):
    descriptor = tmp_path / "HarborGame.uproject"
    target = "HarborGameClient"
    receipt = tmp_path / "Binaries/Win64" / f"{target}.target"
    version = dict(
        zip(VERSION_KEYS, (5, 9, 0, 0)), BranchName="UE5", CompatibleChangelist=0
    )
    data = {
        "TargetType": "Client",
        "TargetName": target,
        "Platform": "Win64",
        "Configuration": "Development",
        "Architecture": "x64",
        "Project": "../../HarborGame.uproject",
        "Launch": f"$(ProjectDir)/Binaries/Win64/{target}.exe",
        "Version": {**version, "BuildId": "source-build"},
    }
    verify_source_package_receipt(data, receipt, descriptor, version, "Client", target)
    with pytest.raises(AssertionError):
        verify_source_package_receipt(
            {**data, field: value}, receipt, descriptor, version, "Client", target
        )


@pytest.fixture(scope="module")
def harbor_source_package():
    managed = bool(os.environ.get("DARKHEPHY_QUALIFY_SOURCE_LIFECYCLE"))
    engine, work = qualification_paths(
        "DARKHEPHY_QUALIFY_SOURCE_LIFECYCLE"
        if managed
        else "DARKHEPHY_QUALIFY_SOURCE_PACKAGE"
    )
    version, revision = source_identity(engine, work)
    assert revision == SOURCE_UE59_REVISION
    assert tuple(version[key] for key in VERSION_KEYS) == (5, 9, 0, 0)
    descriptor = materialize(work / "p", engine=engine)
    environment = "@engine.default setup" if managed else "@provisioned"
    (work / "Build.dh").write_text(
        f'format 2 engine unreal {{ project = "p/{descriptor.name}" }}\n'
        "environment provisioned {}\n"
        f"pipeline editor {{ environment = {environment} "
        'build { role = editor target = "HarborGameEditor" } }\n'
        + "".join(
            f"pipeline {role.lower()} {{ environment = {environment} "
            f"package {{ role = {role.lower()} platform = windows "
            f'configuration = development target = "{target}" }} }}\n'
            for role, target, _ in SOURCE_PACKAGE_CASES
        ),
        encoding="utf-8",
    )
    lifecycle = {}
    for role, target, _ in SOURCE_PACKAGE_CASES:
        for command in ("doctor", "plan"):
            name = f"{command}-{role.lower()}"
            run_cli(engine, work, name, command, role.lower(), "--json")
            report = read_json(work / f"{name}.stdout.log")
            verify_source_plan(
                report,
                engine,
                revision,
                0,
                role,
                target,
                operation="package",
                setup=managed,
            )
            assert report["environment"]["status"] == "ready"
            if managed:
                assert report["environment"]["recipe_version"] == 2
                netfx = next(
                    row
                    for row in report["environment"]["requirements"]
                    if row["name"] == "netfx_sdk"
                )
                assert netfx["inspection"] == "satisfied"
                assert netfx["disposition"] == "reused"
                assert report["steps"][0]["setup"]["actions"] == []

            lifecycle = report["engine_lifecycle"]
            assert "package" not in lifecycle["blockers"]

    files = [
        *(
            Path(lifecycle[key])
            for key in ("editor_command", "build_tool", "automation_tool")
        ),
        *(Path(host) for host in lifecycle["dotnet_hosts"]),
        engine / "Engine/Build/BatchFiles/RunUAT.bat",
        engine / "Engine/Binaries/Win64/UnrealPak.exe",
        engine / "Engine/Binaries/Win64/ShaderCompileWorker.exe",
    ]
    uat_directory = Path(lifecycle["automation_tool"]).parent
    for script in ("AutomationScripts.Automation.dll", "Win.Automation.dll"):
        candidates = [
            path
            for path in (uat_directory / "AutomationScripts").rglob(script)
            if path.parent.parent.name in {"Scripts", "Windows", "Win"}
        ]
        assert len(candidates) == 1, candidates
        files.extend(candidates)

    assert all(path.is_relative_to(engine) for path in files)
    write_json(
        work / "tool-identities.json",
        {
            "editor_build_id": lifecycle["editor_build_id"],
            "files": {
                path.relative_to(engine).as_posix(): {
                    "bytes": path.stat().st_size,
                    "sha256": digest(path),
                }
                for path in files
            },
        },
    )
    invoke(work, "dotnet-version", [Path(lifecycle["dotnet_hosts"][0]), "--version"])
    invoke(work, "cli-version", [Path(os.environ["DARKHEPHY_BINARY"]), "--version"])
    if managed:
        for workflow in (
            "editor",
            *(role.lower() for role, _, _ in SOURCE_PACKAGE_CASES),
        ):
            name = f"machine-{workflow}"
            run_cli(engine, work, name, "run", workflow, "--managed-setup-only")
            assert "already satisfied" in (work / f"{name}.stdout.log").read_text()

    run_cli(
        engine,
        work,
        "editor",
        "run",
        "editor",
        "--out",
        "b",
        timeout=SOURCE_BUILD_TIMEOUT,
    )
    if managed:
        run_cli(
            engine,
            work,
            "editor-warm",
            "run",
            "editor",
            "--out",
            "w",
            timeout=SOURCE_BUILD_TIMEOUT,
        )
        for product in ("b", "w"):
            report = read_json(work / product / "environment.json")
            assert report["status"] == "verified"
            assert "source_setup" not in report
            assert report["preparation"] == []
            step = work / product / "step-2"
            result = read_json(step / "build-result.json")
            assert (result["outcome"], result["exit_code"]) == ("succeeded", 0)
            receipt = read_json(step / result["receipt"])
            verify_source_receipt(receipt, version, "Editor", "HarborGameEditor")
            assert Path(result["engine_root"]) == engine
            assert (
                Path(result["engine_launch"])
                == engine / "Engine/Binaries/Win64/UnrealEditor.exe"
            )

    generate_maps(descriptor, engine, work / "m")
    return engine, work, descriptor, version, lifecycle, managed


def qualify_source_package(
    engine,
    work,
    descriptor,
    version,
    lifecycle,
    managed,
    role,
    target,
    platform_root,
    output,
):
    pipeline = role.lower()
    run_cli(
        engine,
        work,
        f"run-{output}",
        "run",
        pipeline,
        "--out",
        output,
        timeout=SOURCE_BUILD_TIMEOUT,
    )
    step = work / output / ("step-2" if managed else "step-1")
    result = read_json(step / "package-result.json")
    assert (result["outcome"], result["exit_code"]) == ("succeeded", 0)
    assert result["identity"] == {
        "engine": "unreal",
        "role": pipeline,
        "configuration": "development",
        "platform": "windows",
        "architecture": "x64",
        "target": target,
    }
    command = result["command"]
    assert Path(command[0]) == Path(lifecycle["dotnet_hosts"][0])
    assert Path(command[1]) == Path(lifecycle["automation_tool"])
    stage = step / result["stage"]
    archive = step / result["archive"]
    assert stage == step / "stage" and archive == step / "archive"
    paths = {
        "uebp_LOCAL_ROOT": engine,
        "-project": descriptor,
        "-stagingdirectory": stage,
        "-archivedirectory": archive,
    }
    for option, expected in paths.items():
        (argument,) = (value for value in command if value.startswith(f"{option}="))
        assert Path(argument.split("=", 1)[1]) == expected

    assert {
        "BuildCookRun",
        f"-target={target}",
        "-build",
        "-cook",
        "-stage",
        "-archive",
    } <= set(command)
    expected_flags = (
        {"-client", "-platform=Win64", "-clientconfig=Development"}
        if role == "Client"
        else {
            "-server",
            "-noclient",
            "-serverplatform=Win64",
            "-serverconfig=Development",
        }
    )
    assert expected_flags <= set(command)

    log = (step / "uat.stdout.log").read_text(encoding="utf-8", errors="replace")
    signals = [
        f"{phase} COMMAND COMPLETED" for phase in ("BUILD", "COOK", "STAGE", "ARCHIVE")
    ]
    signals.append("AutomationTool exiting with ExitCode=0 (Success)")
    offsets = [log.index(signal) for signal in signals]
    assert offsets == sorted(offsets)
    native_log = log.replace("/", "\\").casefold()
    for tool in ("editor_command", "build_tool"):
        assert str(Path(lifecycle[tool])).casefold() in native_log

    engine_modules = engine / "Engine/Binaries/Win64/UnrealEditor.modules"
    editor_build_id = read_json(engine_modules)["BuildId"]
    shutil.copyfile(engine_modules, step / "UnrealEditor.modules")
    receipt = Path(result["source_receipt"])
    receipt_data = read_json(receipt)
    verify_source_package_receipt(
        receipt_data, receipt, descriptor, version, role, target
    )
    shutil.copyfile(receipt, step / receipt.name)

    relative = Path(platform_root) / "HarborGame/Binaries/Win64" / f"{target}.exe"
    staged, archived = stage / relative, archive / relative
    verify_source_binaries([staged, archived], {f"{target}.exe"})
    staged_bytes = staged.stat().st_size
    assert staged_bytes > 0 and staged_bytes == archived.stat().st_size
    staged_sha, archived_sha = digest(staged), digest(archived)
    assert staged_sha == archived_sha
    wrong_targets = {
        "HarborGame.exe",
        "HarborGameClient.exe",
        "HarborGameServer.exe",
    } - {staged.name}
    for root in (stage, archive):
        native = list(root.glob("*/HarborGame/Binaries/Win64/*.exe"))
        assert wrong_targets.isdisjoint(path.name for path in native)

    write_json(
        step / "launch-manifest.json",
        {
            "identity": result["identity"],
            "source_revision": lifecycle["source_revision"],
            "editor_build_id_after_package": editor_build_id,
            "target_build_id": receipt_data["Version"]["BuildId"],
            "receipt_sha256": digest(receipt),
            "phase_signals": signals,
            "stage": {"path": str(staged), "bytes": staged_bytes, "sha256": staged_sha},
            "archive": {
                "path": str(archived),
                "bytes": archived.stat().st_size,
                "sha256": archived_sha,
            },
        },
    )


@pytest.mark.parametrize(("role", "target", "platform_root"), SOURCE_PACKAGE_CASES)
def test_harbor_packages_on_source_engine(
    harbor_source_package, role, target, platform_root
):
    qualify_source_package(
        *harbor_source_package, role, target, platform_root, role.lower()
    )


def test_harbor_program_on_source_engine():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_SOURCE")
    identity = source_identity(engine, work)
    descriptor = materialize(work / "p", Variant.PROGRAM)
    source_pipeline(work, descriptor, [("Program", "HarborTool")])
    qualify_source_target(
        engine, work, descriptor, identity, "Program", "HarborTool", {"HarborTool.exe"}
    )


@pytest.fixture(scope="module")
def lyra_source():
    original = configured_path(
        "DARKHEPHY_QUALIFY_LYRA_PROJECT", "an external Lyra .uproject"
    )
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_LYRA_ENGINE")
    assert original.is_file() and original.suffix == ".uproject"
    assert not work.is_relative_to(original.parent), (
        "Scratch must be outside the sample tree"
    )
    identity = source_identity(engine, work)
    original_digest = digest(original)
    copy = work / "p"
    shutil.copytree(
        original.parent,
        copy,
        ignore=shutil.ignore_patterns(
            ".git", ".vs", "Binaries", "Intermediate", "Saved", "DerivedDataCache"
        ),
    )
    descriptor = copy / original.name
    assert (copy / "Source/LyraEditor.Target.cs").is_file()
    source_pipeline(work, descriptor, [("Editor", "LyraEditor")])
    yield engine, work, descriptor, identity
    assert digest(original) == original_digest


def test_external_lyra_editor_build(lyra_source):
    engine, work, descriptor, (version, _) = lyra_source
    target = "LyraEditor"
    invoke(
        work,
        "direct-lyra-editor",
        [
            "cmd.exe",
            "/d",
            "/c",
            "call",
            engine / "Engine/Build/BatchFiles/Build.bat",
            target,
            "Win64",
            "Development",
            f"-Project={descriptor}",
            "-WaitMutex",
            "-NoHotReload",
        ],
        timeout=SOURCE_BUILD_TIMEOUT,
    )
    binaries = descriptor.parent / "Binaries/Win64"
    receipt = binaries / f"{target}.target"
    data = read_json(receipt)
    verify_source_receipt(data, version, "Editor", target)
    assert (receipt.parent / data["Project"]).resolve() == descriptor
    shutil.copyfile(receipt, work / "direct-lyra-editor.target")
    verify_source_binaries(
        list(binaries.glob("UnrealEditor-*.dll")),
        {"UnrealEditor-LyraGame.dll", "UnrealEditor-LyraEditor.dll"},
    )


def test_external_lyra_named_target_via_dark_hephy(lyra_source):
    engine, work, descriptor, identity = lyra_source
    try:
        run_cli(engine, work, "named-plan", "plan", "editor", "--json")
    except subprocess.CalledProcessError as error:
        diagnostic = "Read-only inspection could not determine all target roles"
        log = (work / "named-plan.stdout.log").read_text(encoding="utf-8")
        if error.returncode != 2 or diagnostic not in log:
            raise

        for command, args in (("doctor", ("--json",)), ("run", ("--out", "editor"))):
            with pytest.raises(subprocess.CalledProcessError) as blocked:
                run_cli(engine, work, f"named-{command}", command, "editor", *args)

            assert blocked.value.returncode == 2
            assert diagnostic in (work / f"named-{command}.stdout.log").read_text(
                encoding="utf-8"
            )

        assert not (work / "editor").exists()
        pytest.skip("Dark Hephy could not determine all target roles in this Lyra copy")

    qualify_source_target(
        engine,
        work,
        descriptor,
        identity,
        "Editor",
        "LyraEditor",
        {"UnrealEditor-LyraGame.dll", "UnrealEditor-LyraEditor.dll"},
    )


@pytest.mark.parametrize(
    ("observed_revision", "observed_target", "matches"),
    [
        ("official", "HarborGame", True),
        ("another-revision", "HarborGame", False),
        ("official", "AnotherTarget", False),
    ],
)
def test_source_plan_verifies_revision_and_target(
    tmp_path, observed_revision, observed_target, matches
):
    plan = {
        "engine_lifecycle": {
            "root": tmp_path.as_posix(),
            "distribution": "source",
            "source_revision": observed_revision,
            "changelist": 0,
        },
        "steps": [
            {
                "operation": "build",
                "build": {
                    "role": "game",
                    "configuration": "development",
                    "platform": "windows",
                    "target": observed_target,
                },
            },
        ],
    }
    if matches:
        verify_source_plan(plan, tmp_path, "official", 0, "Game", "HarborGame")
    else:
        with pytest.raises(AssertionError):
            verify_source_plan(plan, tmp_path, "official", 0, "Game", "HarborGame")
