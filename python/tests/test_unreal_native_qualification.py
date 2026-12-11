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


def run_cli(engine, work, name, *args, timeout=7200):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    environment = os.environ.copy()
    environment.pop("DARKHEPHY_PROFILE", None)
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
        f'format 1 engine unreal {{ project = "p/{descriptor.name}" }}\n'
        'pipeline editor { build { role = "editor" } }\n'
        'pipeline shipping { package { configuration = "shipping" target = "HarborGame" } }\n',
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
        f'pipeline {role.lower()} {{ environment = "provisioned" '
        f'build {{ role = "{role.lower()}" target = "{target}" }} }}'
        for role, target in cases
    ]
    (work / "Build.dh").write_text(
        "\n".join(
            [
                "format 1",
                f'engine unreal {{ project = "{relative}" }}',
                "environment provisioned {}",
                *pipelines,
            ]
        )
        + "\n",
        encoding="utf-8",
    )


def verify_source_plan(plan, engine, revision, changelist, role, target):
    lifecycle = plan["engine_lifecycle"]
    assert (
        Path(lifecycle["root"]),
        lifecycle["distribution"],
        lifecycle["source_revision"],
        lifecycle["changelist"],
    ) == (engine, "source", revision, changelist)
    assert len(plan["steps"]) == 1
    assert plan["steps"][0]["operation"] == "build"
    assert plan["steps"][0]["build"] == {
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
