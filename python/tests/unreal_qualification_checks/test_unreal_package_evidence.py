import pytest

from python.qualification.unreal.package_evidence import (
    compare,
    expected_packages,
    list_packages,
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    world_started,
)


def test_list_packages_keeps_package_provenance_and_deduplicates_sidecars():
    log = """
LogPakFile: Display: Listing fixture.pak with mount point "../../../"
LogPakFile: Display: "Fixture/Content/Maps/Requested.umap" offset: 0, size: 1 bytes
LogPakFile: Display: "Fixture/Content/Maps/Requested.uexp" offset: 1, size: 1 bytes
LogPakFile: Display: "Engine/Content/EngineMaterials/DefaultMaterial.uasset" offset: 2, size: 1 bytes
LogPakFile: Display: 3 files (3 bytes)
"""
    assert list_packages(log, "fixture.pak") == {
        "/game/maps/requested": ["Fixture/Content/Maps/Requested.umap"],
        "/engine/enginematerials/defaultmaterial": [
            "Engine/Content/EngineMaterials/DefaultMaterial.uasset"
        ],
    }


@pytest.mark.parametrize(
    "log",
    [
        "",
        'LogPakFile: Display: Listing fixture.pak with mount point "../../../"',
        'LogPakFile: Display: Listing fixture.pak with mount point "../../../"\nLogPakFile: Display: "Other/Content/A.uasset" offset: 0, size: 1 bytes\nLogPakFile: Display: 1 files (1 bytes)',
        'LogPakFile: Display: Listing fixture.pak with mount point "../../../"\nLogPakFile: Display: 7 files (1 bytes)',
    ],
)
def test_missing_or_unreadable_inventory_is_visible(log):
    with pytest.raises(ValueError):
        list_packages(log, "fixture.pak")


def test_comparison_reports_missing_and_extra_ids():
    assert compare(
        {"/game/requested", "/game/shared"}, {"/game/shared", "/game/extra"}
    ) == {
        "missing": ["/game/requested"],
        "unexpected": ["/game/extra"],
    }


def test_allowlist_uses_requested_closure_and_explicit_startup_roots():
    startup = "/Engine/EngineMaterials/DefaultPhysicalMaterial"
    child = "/Engine/EngineMaterials/StartupChild"
    registry = {
        "graph": {
            REQUESTED: [SHARED],
            SECOND: [SHARED, "/Game/OnlySecond"],
            UNRELATED: [],
            SHARED: [],
            startup: [child],
            child: [],
        },
        "startup": {startup: "Engine.Engine default physics material"},
    }
    assert expected_packages(registry) == {
        REQUESTED.lower(): "requested root",
        SHARED.lower(): f"source Asset Registry dependency of {REQUESTED.lower()}",
        startup.lower(): "Engine.Engine default physics material",
        child.lower(): f"source Asset Registry dependency of {startup.lower()}",
    }
    registry["graph"][REQUESTED].append(UNRELATED)
    with pytest.raises(ValueError, match="unrequested fixture map"):
        expected_packages(registry)


def test_start_requires_world_play_and_exact_path():
    log = "LogLoad: LoadMap: /Game/Maps/Requested\n"
    assert not world_started(log, "/Game/Maps/Requested")
    log += "LogWorld: Bringing World /Game/Maps/Requested.Requested up for play (max tick rate 0) at 2026.12.08"
    assert world_started(log, "/Game/Maps/Requested")
    assert not world_started(log, "/Game/Maps/Reques")
