"""Unreal lyra."""

import os
import shutil
import subprocess
import pytest
from qualification_support.qualification_prerequisites import (
    require_path,
    require_request,
)
from python.qualification.unreal.package_evidence import (
    invoke,
)
from unreal_qualification_checks.source_evidence import (
    qualify_source_target,
    source_pipeline,
    verify_source_receipt,
)
from unreal_qualification_checks.native_fixtures import (
    qualification_paths,
    read_json,
    run_cli,
)
from unreal_qualification_checks.source_evidence import (
    SOURCE_BUILD_TIMEOUT,
    digest,
    source_identity,
    verify_source_binaries,
)


@pytest.fixture(scope="module")
def lyra_source():
    require_request(
        os.environ.get("DARKHEPHY_QUALIFY_LYRA_ENGINE")
        or os.environ.get("DARKHEPHY_QUALIFY_LYRA_PROJECT"),
        "Set the Lyra project and engine inputs to opt in",
    )
    original = require_path(
        "DARKHEPHY_QUALIFY_LYRA_PROJECT", "an external Lyra .uproject"
    )
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_LYRA_ENGINE", requested=True)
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
        pytest.fail(
            "Blocked: Dark Hephy could not determine all target roles in this Lyra copy",
            pytrace=False,
        )

    qualify_source_target(
        engine,
        work,
        descriptor,
        identity,
        "Editor",
        "LyraEditor",
        {"UnrealEditor-LyraGame.dll", "UnrealEditor-LyraEditor.dll"},
    )
