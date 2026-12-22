"""Unreal container qualification."""

import hashlib
from pathlib import Path
import subprocess
import zipfile
import pytest
from python.qualification.unreal.package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
)
from python.qualification.unreal.qualification_fixture import (
    generate_maps,
    materialize,
)
from qualification_support.qualification_publication_evidence import (
    source_digests,
    verify_committed_drop,
)
from unreal_qualification_checks.native_fixtures import (
    qualification_paths,
    read_json,
    run_cli,
)


@pytest.mark.parametrize("distribution", ["launcher", "source"])
@pytest.mark.parametrize("mode", ["pak", "iostore"])
def test_ue59_selected_container_inventory(distribution, mode):
    # Project-default IoStore is deliberately enabled in the fixture. The Pak
    # cell exercises the explicit override against that same setting.
    engine, work = qualification_paths(
        f"DARKHEPHY_QUALIFY_UE59_{distribution.upper()}_CONTAINERS"
    )
    descriptor = materialize(work / "p", engine=engine)
    settings = descriptor.parent / "Config/DefaultGame.ini"
    settings.write_text(
        settings.read_text(encoding="utf-8").replace(
            "bUseIoStore=False", "bUseIoStore=True"
        ),
        encoding="utf-8",
    )
    container = "project_default" if mode == "iostore" else "pak"
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" }} }}\n'
        "pipeline editor { build { role = editor } }\n"
        "pipeline selected {\n"
        '  package { target = "HarborGame" scenes = [@quay] boot = @quay strict = true '
        f"container = {container} archive = zip }}\n"
        "  publish { to = @qa }\n"
        '}\nstore qa { provider = directory path = "qa" }\n',
        encoding="utf-8",
    )
    run_cli(engine, work, "editor", "run", "editor", "--out", "editor")
    generate_maps(descriptor, engine, work / "maps")
    run_cli(engine, work, "selected", "run", "selected", "--out", "ok")
    step = work / "ok/step-1"
    inventory = read_json(step / "inventory.json")
    assert inventory["status"] == "verified"
    assert inventory["container"] == mode
    assert inventory["requested_container"] == container
    assert inventory["boot_verified"] is True
    assert inventory["missing"] == inventory["unexpected"] == inventory["errors"] == []
    assert {REQUESTED.lower(), SHARED.lower()} <= inventory["observed"].keys()
    assert not {SECOND.lower(), UNRELATED.lower()} & inventory["observed"].keys()
    observed = inventory["observed"][REQUESTED.lower()]
    assert Path(observed["archive"]).suffix == (
        ".utoc" if mode == "iostore" else ".pak"
    )
    assert (step / observed["listing"]).is_file()
    stage = source_digests(step / "stage")
    assert stage == {
        name.replace("\\", "/"): value for name, value in inventory["files"].items()
    }
    (archive,) = step.rglob("*.zip")
    with zipfile.ZipFile(archive) as zipped:
        assert set(zipped.namelist()) == stage.keys()

        for path, digest in stage.items():
            with zipped.open(path) as entry:
                assert hashlib.file_digest(entry, "sha256").hexdigest() == digest

    (receipt,) = (work / "qa").rglob("receipt.json")
    verify_committed_drop(
        receipt.parent, stage, f"unreal-selected-scene-{mode}", inventory["identity"]
    )
    config = descriptor.parent / "Config/DefaultEditor.ini"
    with config.open("a", encoding="utf-8") as file:
        file.write(f"\n[AlwaysCookMaps]\n+Map={UNRELATED}\n")

    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(engine, work, "contaminated", "run", "selected", "--out", "bad")

    assert error.value.returncode == 1
    rejected = read_json(work / "bad/step-1/inventory.json")
    assert rejected["status"] == "failed"
    assert rejected["unexpected"] == [UNRELATED.lower()]
    assert "publish ->" not in (work / "contaminated.stdout.log").read_text(
        encoding="utf-8"
    )
    assert not list((work / "bad").rglob("*.zip"))
