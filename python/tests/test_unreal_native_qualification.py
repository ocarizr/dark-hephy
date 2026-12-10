"""Opt-in execution against provisioned Unreal engines and an external sample."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import pytest

from unreal_package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    invoke,
    write_json,
)
from unreal_qualification_fixture import Variant, generate_maps, materialize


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


def run_cli(engine, work, name, *args):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    environment = os.environ.copy()
    environment.pop("DARKHEPHY_PROFILE", None)
    invoke(
        work, name, [binary, *args, "--engine", engine], env=environment, timeout=7200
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
        f'format 1\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        'pipeline compile { build build { role = "editor" } }\n'
        "pipeline packages {\n"
        '  package { configuration = "development" scenes = ["quay"] strict = true boot = "quay" }\n'
        '  package { configuration = "debuggame" scenes = ["quay"] strict = true boot = "quay" }\n'
        '  package { configuration = "shipping" scenes = ["quay"] strict = true }\n'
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


def test_named_harbor_target_on_launcher():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_LAUNCHER")
    descriptor = materialize(work / "p", Variant.AMBIGUOUS, engine=engine)
    (work / "Build.dh").write_text(
        f'format 1 engine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        'pipeline compile { build { target = "HarborAlternate" } build { role = "editor" } }\n'
        'pipeline qa { package { target = "HarborAlternate" scenes = ["quay"] strict = true } }\n'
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
        ('build { role = "client" }', "the installed engine matrix omits this role"),
        ('build { role = "server" }', "the installed engine matrix omits this role"),
        ('package { role = "editor" }', "the editor role cannot be packaged"),
        (
            'package { configuration = "shipping" scenes = ["quay"] strict = true boot = "quay" }',
            "shipping boot verification is unsupported",
        ),
    ],
    ids=("client", "server", "editor-package", "shipping-boot"),
)
def test_harbor_launcher_rejects_unsupported_requests(step, diagnostic):
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_LAUNCHER")
    descriptor = materialize(work / "p")
    (work / "Build.dh").write_text(
        f'format 1\nengine unreal {{ project = "p/{descriptor.name}" '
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


def test_harbor_game_on_source_engine():
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_HARBOR_SOURCE")
    assert not (engine / "Engine/Build/InstalledBuild.txt").exists()
    assert (
        engine / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"
    ).is_file()
    descriptor = materialize(work / "p")
    (work / "Build.dh").write_text(
        f'format 1\nengine unreal {{ project = "p/{descriptor.name}" }}\n'
        "environment provisioned {}\n"
        'pipeline compile { environment = "provisioned" build build { role = "editor" } '
        'build { role = "client" } build { role = "server" } }\n',
        encoding="utf-8",
    )
    run_cli(engine, work, "plan", "plan", "compile", "--json")
    run_cli(engine, work, "compile", "run", "compile", "--out", "b")
    for index, suffix in enumerate(("", "Editor", "Client", "Server"), start=1):
        build = read_json(work / "b" / f"step-{index}" / "build-result.json")
        assert (build["target"], build["configuration"], build["outcome"]) == (
            f"HarborGame{suffix}",
            "development",
            "succeeded",
        )
        assert build["binaries"]


def test_external_lyra_editor_build():
    original = configured_path(
        "DARKHEPHY_QUALIFY_LYRA_PROJECT", "a clean external Lyra .uproject"
    )
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_LYRA_ENGINE")
    assert original.is_file() and original.suffix == ".uproject"
    assert not work.is_relative_to(original.parent), (
        "Scratch must be outside the sample tree"
    )
    copy = work / "p"
    shutil.copytree(
        original.parent,
        copy,
        ignore=shutil.ignore_patterns(
            ".git", ".vs", "Binaries", "Intermediate", "Saved", "DerivedDataCache"
        ),
    )
    # Use an explicit external UBT target for the sample. DH adds no named-target syntax.
    target = "LyraEditor"
    assert (copy / "Source" / f"{target}.Target.cs").is_file()
    invoke(
        work,
        "lyra-editor",
        [
            "cmd.exe",
            "/d",
            "/c",
            "call",
            engine / "Engine/Build/BatchFiles/Build.bat",
            target,
            "Win64",
            "Development",
            f"-Project={copy / original.name}",
            "-WaitMutex",
            "-NoHotReload",
        ],
        timeout=7200,
    )
    receipt = read_json(copy / "Binaries/Win64/LyraEditor.target")
    assert (receipt["TargetName"], receipt["TargetType"], receipt["Configuration"]) == (
        target,
        "Editor",
        "Development",
    )
    assert list((copy / "Binaries/Win64").glob("UnrealEditor-*.dll"))
