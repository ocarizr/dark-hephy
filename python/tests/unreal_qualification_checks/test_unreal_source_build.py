"""Unreal source build."""

import pytest
from unreal_qualification_fixture import (
    Variant,
    materialize,
)
from unreal_qualification_checks.unreal_source_evidence import (
    qualify_source_target,
    source_pipeline,
    verify_source_plan,
)
from unreal_qualification_checks.unreal_native_fixtures import qualification_paths
from unreal_qualification_checks.unreal_source_evidence import source_identity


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
