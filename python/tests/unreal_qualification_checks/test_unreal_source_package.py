"""Unreal source package."""

import os
from pathlib import Path
import shutil
import pytest
from python.qualification.unreal.package_evidence import (
    invoke,
    write_json,
)
from python.qualification.unreal.qualification_fixture import (
    generate_maps,
    materialize,
)
from unreal_qualification_checks.source_evidence import (
    verify_source_plan,
    verify_source_receipt,
)
from unreal_qualification_checks.native_fixtures import (
    qualification_paths,
    read_json,
    run_cli,
)
from unreal_qualification_checks.source_evidence import (
    SOURCE_BUILD_TIMEOUT,
    SOURCE_UE59_REVISION,
    VERSION_KEYS,
    digest,
    source_identity,
    verify_source_binaries,
    verify_source_package_receipt,
)


SOURCE_PACKAGE_CASES = (
    ("Client", "HarborGameClient", "WindowsClient"),
    ("Server", "HarborGameServer", "WindowsServer"),
)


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


def attest_source_package_toolchain(
    engine, work, version, revision, descriptor, managed
):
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
    return lifecycle


def prepare_source_editor(engine, work, lifecycle, managed, version):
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
    lifecycle = attest_source_package_toolchain(
        engine, work, version, revision, descriptor, managed
    )
    prepare_source_editor(engine, work, lifecycle, managed, version)

    generate_maps(descriptor, engine, work / "m")
    return engine, work, descriptor, version, lifecycle, managed


def verify_source_package_tools_and_receipt(
    step, engine, lifecycle, result, descriptor, version, role, target
):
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
    return editor_build_id, receipt_data, receipt, signals


def verify_source_package_command(
    result, lifecycle, step, engine, descriptor, role, target
):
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

    return stage, archive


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
    stage, archive = verify_source_package_command(
        result, lifecycle, step, engine, descriptor, role, target
    )

    editor_build_id, receipt_data, receipt, signals = (
        verify_source_package_tools_and_receipt(
            step, engine, lifecycle, result, descriptor, version, role, target
        )
    )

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
