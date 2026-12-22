"""Unreal strict evidence."""

import re
from pathlib import Path
from python.qualification.unreal.package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    world_started,
    write_json,
)
from unreal_qualification_checks.launcher_builds import UE59, WINDOWS_SDK
from unreal_qualification_checks.native_fixtures import read_json
from unreal_qualification_checks.source_evidence import VERSION_KEYS, digest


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
