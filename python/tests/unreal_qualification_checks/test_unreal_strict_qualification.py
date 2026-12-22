"""Unreal strict qualification."""

import json
from pathlib import Path
import shutil
import subprocess
import pytest
from python.qualification.unreal.package_evidence import (
    REQUESTED,
    SECOND,
    UNRELATED,
    write_json,
)
from python.qualification.unreal.qualification_fixture import (
    generate_maps,
    materialize,
)
from unreal_qualification_checks.launcher_builds import (
    UE59,
    build_tool_preflight,
)
from qualification_support.qualification_publication_evidence import (
    source_digests,
    verify_committed_drop,
)
from unreal_qualification_checks.strict_evidence import (
    UE59_BUILD_ROOT,
    UE59_CONFIGURATIONS,
    UE59_EDITOR,
    UE59_EXECUTABLES,
    UE59_FINGERPRINTS,
    UE59_PAK,
    UE59_UAT,
)
from unreal_qualification_checks.native_fixtures import (
    qualification_paths,
    read_json,
    run_cli,
)
from unreal_qualification_checks.source_evidence import digest
from unreal_qualification_checks.strict_evidence import (
    strict_harbor_steps,
    verify_launcher_final,
    verify_ue59_inventory,
)


def prepare_final_harbor_project(engine, work):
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
    return descriptor, config, original, alternate_default


def verify_final_harbor_preflight(engine, work, profile, grant, overrides):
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


def verify_final_harbor_drops(engine, work):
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
    return results


def test_harbor_strict_ue59_final():
    engine, work = qualification_paths(UE59.variable)
    verify_launcher_final(engine, work)
    build_tool_preflight(UE59)
    descriptor, config, original, alternate_default = prepare_final_harbor_project(
        engine, work
    )

    profile = work / "profile.json"
    grant = {
        "schema": 1,
        "effects": ["read", "write_scratch", "publish"],
        "stores": {"qa": {"allowedRoot": work.as_posix()}},
    }
    write_json(profile, grant)
    overrides = {"DARKHEPHY_PROFILE": str(profile)}
    verify_final_harbor_preflight(engine, work, profile, grant, overrides)

    write_json(profile, grant)
    run_cli(engine, work, "qa", "run", "qa", "--out", "q", overrides=overrides)
    assert config.read_text(encoding="utf-8") == alternate_default
    # Shipping uses the project's default map because this workflow has no boot request.
    config.write_text(original, encoding="utf-8")
    run_cli(
        engine, work, "shipping", "run", "shipping", "--out", "s", overrides=overrides
    )
    results = verify_final_harbor_drops(engine, work)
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
