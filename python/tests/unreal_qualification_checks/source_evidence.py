"""Unreal source evidence."""

import hashlib
import subprocess
from python.qualification.unreal.package_evidence import (
    invoke,
    write_json,
)
from pathlib import Path
from unreal_qualification_checks.native_fixtures import read_json, run_cli


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


SOURCE_BUILD_TIMEOUT = 6 * 60 * 60


VERSION_KEYS = ("MajorVersion", "MinorVersion", "PatchVersion", "Changelist")


def source_identity(engine, work):
    assert not (engine / "Engine/Build/InstalledBuild.txt").exists()
    version = read_json(engine / "Engine/Build/Build.version")
    invoke(work, "source-revision", ["git", "-C", engine, "rev-parse", "HEAD"])
    revision = (work / "source-revision.stdout.log").read_text().strip()
    write_json(work / "engine.json", {"version": version, "revision": revision})
    return version, revision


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


SOURCE_UE59_REVISION = "3eff67728f3af055923319b71972e86b39cc77bd"


def verify_source_package_receipt(data, path, descriptor, version, role, target):
    verify_source_receipt(data, version, role, target)
    receipt_version = data["Version"]
    assert receipt_version["BranchName"] == version["BranchName"]
    assert receipt_version["CompatibleChangelist"] == version["CompatibleChangelist"]
    assert receipt_version["BuildId"]
    assert path.resolve() == descriptor.parent / "Binaries/Win64" / f"{target}.target"
    assert (path.parent / data["Project"]).resolve() == descriptor
    assert data["Launch"] == f"$(ProjectDir)/Binaries/Win64/{target}.exe"


PE_HEADER_POINTER = 0x3C


PE_X64_SIGNATURE = b"PE\x00\x00\x64\x86"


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
