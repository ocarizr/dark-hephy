"""Unreal launcher."""

from pathlib import Path
import subprocess
import pytest
from python.qualification.unreal.package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    invoke,
    write_json,
)
from python.qualification.unreal.qualification_fixture import (
    Variant,
    generate_maps,
    materialize,
)
from unreal_qualification_checks.native_fixtures import (
    qualification_paths,
    read_json,
    run_cli,
)
from unreal_qualification_checks.source_evidence import (
    VERSION_KEYS,
    digest,
)


def verify_launcher_compiled_targets(engine, work):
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
    verify_launcher_compiled_targets(engine, work)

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
