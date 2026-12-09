"""Opt-in qualification of the installed Unreal build through the native CLI."""

import ctypes
import hashlib
import json
import os
import shutil
from pathlib import Path, PureWindowsPath
import subprocess
import sys
import tempfile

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


def source_digests(directory):
    digests = {}
    for path in directory.rglob("*"):
        if path.is_file():
            with path.open("rb") as stream:
                digests[path.relative_to(directory).as_posix()] = hashlib.file_digest(
                    stream, "sha256"
                ).hexdigest()

    return digests


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


@pytest.mark.parametrize("destination", ["local", "mounted"])
def test_win64_584_scene_inventory_through_cli(destination):
    share = os.environ.get("DARKHEPHY_QA_TEST_SHARE")
    if destination == "mounted" and not share:
        pytest.skip("Set DARKHEPHY_QA_TEST_SHARE to an authorized mounted QA test root")

    engine_root = os.environ.get("DARKHEPHY_QUALIFY_UE58")
    if sys.platform != "win32" or not engine_root:
        pytest.skip("Set DARKHEPHY_QUALIFY_UE58 to the qualified Launcher install")

    engine = Path(engine_root).resolve(strict=True)
    version = read_json(engine / "Engine/Build/Build.version")
    assert (
        version["MajorVersion"],
        version["MinorVersion"],
        version["PatchVersion"],
        version["Changelist"],
    ) == (5, 8, 4, 58902052)
    root = Path(os.environ["DARKHEPHY_QUALIFICATION_OUT"]).resolve(strict=True)
    work = Path(tempfile.mkdtemp(prefix="cli-", dir=root))
    print(f"Unreal qualification evidence at {work}", flush=True)
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    original = project(work / "fixture", engine)
    descriptor = original.with_name("Shore.uproject")
    original.rename(descriptor)
    startup_config = descriptor.parent / "Config/DefaultEngine.ini"
    startup_config.write_text(
        startup_config.read_text(encoding="utf-8").replace(
            f"GameDefaultMap={REQUESTED}", f"GameDefaultMap={SECOND}"
        ),
        encoding="utf-8",
    )
    source_graph = work / "fixture-registry.json"
    invoke(
        work,
        "generate",
        [
            engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe",
            descriptor,
            f"-ExecutePythonScript={Path(__file__).resolve().parents[1] / 'unreal_package_fixture.py'}",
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
    required = set(expected_packages({**registry, "startup": {}}))
    profile_env = {}
    if destination == "mounted":
        share_path = Path(share)
        assert share_path.is_absolute() and share_path.is_dir()
        assert ctypes.windll.kernel32.GetDriveTypeW(share_path.anchor) == 4, (
            "DARKHEPHY_QA_TEST_SHARE must be a mounted remote drive or UNC share",
            share_path,
        )
        allowed = Path(tempfile.mkdtemp(prefix="darkhephy-qa-", dir=share_path))
        drop = allowed / "qa"
        profile = work / "operator-profile.json"
        write_json(
            profile,
            {
                "schema": 1,
                "effects": ["read", "write_scratch", "publish"],
                "stores": {"qa": {"allowedRoot": allowed.as_posix()}},
            },
        )
        profile_env["DARKHEPHY_PROFILE"] = str(profile)
        print(f"Mounted QA evidence at {allowed}", flush=True)
    else:
        drop = work / "artifacts/qa"

    definition = work / "Build.dh"
    store_path = drop.as_posix() if destination == "mounted" else "artifacts/qa"
    definition.write_text(
        'format 1\nengine unreal { project = "fixture/Shore.uproject" '
        f'scenes = {{ quay = "{REQUESTED}" farther = "{SECOND}" }} }}\n'
        'pipeline exact { package { scenes = ["quay"] boot = "quay" strict = true } '
        'publish { to = "qa" } publish { to = "qa" } }\n'
        'pipeline verify { package { scenes = ["quay"] boot = "quay" strict = true } }\n'
        'pipeline selected { package { scenes = ["quay", "farther"] boot = "quay" strict = false } }\n'
        'pipeline edges { package package { scenes = ["quay"] strict = true } validate publish { to = "qa" } }\n'
        f'store qa {{ provider = "directory" path = "{store_path}" }}\n',
        encoding="utf-8",
    )

    def cli(*args):
        return subprocess.run(
            [binary, *args],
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

    plan = cli("plan", "exact", "--json")
    assert plan.returncode == 0, plan.stderr
    assert json.loads(plan.stdout)["steps"][0]["package"] == {
        "scenes": [{"name": "quay", "asset_id": REQUESTED}],
        "boot": {"name": "quay", "asset_id": REQUESTED},
        "strict": True,
    }

    assert (
        json.loads(plan.stdout)["steps"][1:]
        == [
            {
                "operation": "publish",
                "required_capabilities": [],
                "publish": {
                    "effect": "write",
                    "provider": "directory",
                    "to": "qa",
                    "path": drop.as_posix(),
                    "package_step": 1,
                },
            }
        ]
        * 2
    )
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
        inventory = read_json(step / "inventory.json")
        assert source_digests(descriptor.parent) == before
        assert (native.returncode, inventory["status"]) == (status, result), inventory
        assert inventory["errors"] == []
        assert inventory["missing"] == []
        required_ids = required | ({SECOND.lower()} if include_second else set())
        assert required_ids <= inventory["observed"].keys()
        assert required_ids == {
            key for key, value in inventory["expected"].items() if value["required"]
        }
        assert inventory["boot_verified"]
        argv = read_json(step / "boot.argv.json")["argv"]
        assert all(arg.startswith("-") for arg in argv[1:])
        assert all(
            not arg.startswith(("-map", "-ini:")) and "/Game/" not in arg
            for arg in argv[1:]
        )
        boot_log = (step / "boot.game.log").read_text(encoding="utf-8-sig")
        assert world_started(boot_log, REQUESTED)
        assert "/Game/" not in next(
            line for line in boot_log.splitlines() if "LogInit: Command Line:" in line
        )
        assert (SECOND.lower() in inventory["observed"]) == include_second
        pak = inventory["observed"][REQUESTED.lower()]["archive"]
        with (step / "stage" / pak).open("rb") as stream:
            assert (
                hashlib.file_digest(stream, "sha256").hexdigest()
                == inventory["files"][pak]
            )

        assert SHARED.lower() in inventory["observed"]
        return inventory

    positive = package_case("positive", "exact", 0, "verified")
    assert positive["unexpected"] == []
    assert UNRELATED.lower() not in positive["observed"]
    (drop_dir,) = [path for path in drop.iterdir() if (path / "receipt.json").is_file()]
    receipt = read_json(drop_dir / "receipt.json")
    manifest = receipt["manifest"]
    key = hashlib.sha256(
        json.dumps(manifest, separators=(",", ":"), ensure_ascii=False).encode()
    ).hexdigest()
    assert receipt["key"] == drop_dir.name == key
    assert manifest["type"] == "unreal-win64-development-legacy-pak"
    assert manifest["store"] == "qa"
    files = {entry["path"]: entry for entry in manifest["files"]}
    staged_digests = {
        PureWindowsPath(name).as_posix(): digest
        for name, digest in positive["files"].items()
    }
    assert {name: entry["sha256"] for name, entry in files.items()} == staged_digests
    assert source_digests(drop_dir / "files") == staged_digests
    assert all(
        (drop_dir / "files" / name).stat().st_size == entry["bytes"]
        for name, entry in files.items()
    )
    log = (work / "positive.cli.log").read_text(encoding="utf-8")
    receipts = [line for line in log.splitlines() if line.startswith("publish -> ")]
    assert len(receipts) == 2 and receipts[0] == receipts[1]
    assert not (work / "positive/step-2").exists()
    assert not (work / "positive/step-3").exists()
    before_failure = source_digests(drop)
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

    assert source_digests(drop) == before_failure
    assert "publish ->" not in (work / "contaminated.cli.log").read_text(
        encoding="utf-8"
    )
