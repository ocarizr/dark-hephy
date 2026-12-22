"""Unreal content qualification."""

import hashlib
from pathlib import Path
import subprocess
import zipfile
import pytest
from python.qualification.unreal.package_evidence import (
    REQUESTED,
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


def prepare_content_enforcement(engine, work, mode):
    descriptor = materialize(work / "p", engine=engine)
    (work / "Build.dh").write_text(
        f'format 2\nengine unreal {{ project = "p/{descriptor.name}" '
        f'scenes = {{ quay = "{REQUESTED}" clean = "{UNRELATED}" missing = "/Game/Maps/Missing" }} }}\n'
        "content_policy review {\n"
        "  editor_content = report restricted_content = report unlisted_maps = report\n"
        '  restricted_paths = ["/Engine/BasicShapes/", "/Game/Maps/", "/GAME/Materials/Shared"]\n'
        '  allowed_paths = ["/Engine/BasicShapes/CUBE", "/Game/Maps/Requested"]\n'
        "}\n"
        "content_policy maps_only { unlisted_maps = block }\n"
        "content_policy release {\n"
        "  editor_content = block restricted_content = report unlisted_maps = block\n"
        '  restricted_paths = ["/Game/Materials/Shared"]\n'
        "}\n"
        "parameter selected { type = content_policy default = @review }\n"
        'store qa { provider = directory path = "qa" }\n'
        "pipeline deliver {\n"
        f'  package {{ target = "HarborGame" scenes = [@quay] container = {mode} '
        "strict = true archive = zip content_policy = $selected }\n"
        "  publish { to = @qa }\n"
        "}\n"
        "pipeline clean {\n"
        f'  package {{ target = "HarborGame" configuration = shipping scenes = [@clean] container = {mode} '
        "strict = true content_policy = @release }\n"
        "}\n"
        "pipeline editor { build { role = editor } }\n"
        "pipeline guard {\n"
        f'  package {{ target = "HarborGame" scenes = [@quay] container = {mode} '
        "content_policy = @maps_only }\n"
        "}\n"
        "pipeline missing {\n"
        f'  package {{ target = "HarborGame" scenes = [@missing] container = {mode} '
        "content_policy = @review }\n"
        "}\n",
        encoding="utf-8",
    )
    run_cli(engine, work, "editor", "run", "editor", "--out", "editor")
    generate_maps(descriptor, engine, work / "maps")
    with (descriptor.parent / "Config/DefaultEditor.ini").open(
        "a", encoding="utf-8"
    ) as config:
        config.write(f"\n[AlwaysCookMaps]\n+Map={UNRELATED}\n")

    return descriptor


def verify_content_policy_warnings(engine, work, mode):
    run_cli(engine, work, "inspect", "run", "deliver", "--out", "diagnostic")
    step = work / "diagnostic/step-1"
    inventory = read_json(step / "inventory.json")
    report = read_json(step / "content-report.json")
    assert inventory["status"] == "verified"
    assert report["mode"] == "enforcement" and report["status"] == "complete"
    assert report["decision"] == "warnings"
    assert (
        inventory["unexpected"]
        == inventory["explained_unexpected"]
        == [UNRELATED.lower()]
    )
    assert inventory["unexplained_unexpected"] == []
    assert report["container"] == inventory["container"] == mode
    assert report["inventory"] == "inventory.json"
    assert report["selected_scenes"] == [REQUESTED.lower()]
    assert report["identity"] == inventory["identity"]
    assert report["policy"] == {
        "name": "review",
        "editor_content": "report",
        "restricted_content": "report",
        "unlisted_maps": "report",
        "restricted_paths": [
            "/engine/basicshapes/",
            "/game/maps/",
            "/game/materials/shared",
        ],
        "allowed_paths": ["/engine/basicshapes/cube", REQUESTED.lower()],
    }
    findings = {(row["package_id"], row["kind"]): row for row in report["findings"]}
    assert list(findings) == sorted(findings)
    cube = "/engine/basicshapes/cube"
    assert (cube, "restricted_content") not in findings
    assert (REQUESTED.lower(), "restricted_content") not in findings
    assert findings[cube, "editor_content"]["matched_path"] == "/engine/basicshapes/"
    assert findings[cube, "editor_content"]["expected"] is True
    assert findings[SHARED.lower(), "restricted_content"]["expected"] is True
    assert findings[UNRELATED.lower(), "restricted_content"]["expected"] is False
    assert findings[UNRELATED.lower(), "unlisted_maps"]["expected"] is False
    assert (REQUESTED.lower(), "unlisted_maps") not in findings
    assert ("/engine/maps/entry", "unlisted_maps") not in findings
    for (package, _), row in findings.items():
        assert row["reason"] and row["severity"] == "report"
        assert row["evidence"] == inventory["observed"][package]
        assert (step / row["evidence"]["listing"]).is_file()
        assert (step / "stage" / row["evidence"]["archive"]).is_file()

    assert report["counts"] == {
        "packages_scanned": len(inventory["observed"]),
        "editor_content": sum(kind == "editor_content" for _, kind in findings),
        "restricted_content": sum(kind == "restricted_content" for _, kind in findings),
        "unlisted_maps": 1,
        "findings": len(report["findings"]),
        "warnings": len(report["findings"]),
        "blocking": 0,
    }
    assert "complete, warnings" in (work / "inspect.stdout.log").read_text(
        encoding="utf-8"
    )
    (exported,) = (step / "exports").glob("*.zip")
    with zipfile.ZipFile(exported) as zipped:
        assert sorted(zipped.namelist()) == sorted(
            path.replace("\\", "/") for path in inventory["files"]
        )

    (receipt,) = (work / "qa").rglob("receipt.json")
    staged_files = {
        Path(path).as_posix(): digest for path, digest in inventory["files"].items()
    }
    published = verify_committed_drop(
        receipt.parent,
        staged_files,
        f"unreal-selected-scene-{mode}",
        inventory["identity"],
    )
    assert published["manifest"]["content_policy"] == {
        "report_sha256": hashlib.sha256(
            (step / "content-report.json").read_bytes()
        ).hexdigest(),
        "warnings": len(findings),
        "explained_unexpected": 1,
    }
    committed = source_digests(work / "qa")
    return inventory, committed


@pytest.mark.parametrize("mode", ["pak", "iostore"])
def test_ue59_packaged_content_enforcement(mode):
    engine, work = qualification_paths("DARKHEPHY_QUALIFY_UE59_CONTENT_DETECTION")
    descriptor = prepare_content_enforcement(engine, work, mode)

    inventory, committed = verify_content_policy_warnings(engine, work, mode)
    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(
            engine,
            work,
            "production",
            "run",
            "deliver",
            "--input",
            "selected=@release",
            "--out",
            "rejected",
        )

    assert error.value.returncode == 1
    rejected = work / "rejected/step-1"
    assert (
        read_json(rejected / "inventory.json")["observed"].keys()
        == inventory["observed"].keys()
    )
    release = read_json(rejected / "content-report.json")
    assert release["decision"] == "blocked"
    assert {(row["kind"], row["severity"]) for row in release["findings"]} == {
        ("editor_content", "block"),
        ("restricted_content", "report"),
        ("unlisted_maps", "block"),
    }
    assert not list(rejected.rglob("*.zip"))
    assert source_digests(work / "qa") == committed

    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(engine, work, "missing", "run", "missing", "--out", "missing")

    assert error.value.returncode == 1
    incomplete = read_json(work / "missing/step-1/content-report.json")
    assert incomplete["status"] == "incomplete"
    assert read_json(work / "missing/step-1/inventory.json")["status"] == "failed"

    with pytest.raises(subprocess.CalledProcessError) as error:
        run_cli(engine, work, "guard", "run", "guard", "--out", "blocked")

    assert error.value.returncode == 1
    blocked = work / "blocked/step-1"
    guarded = read_json(blocked / "content-report.json")
    assert (guarded["mode"], guarded["status"], guarded["decision"]) == (
        "enforcement",
        "complete",
        "blocked",
    )
    assert [row["package_id"] for row in guarded["findings"]] == [UNRELATED.lower()]
    assert guarded["findings"][0]["severity"] == "block"
    assert read_json(blocked / "inventory.json")["status"] == "failed"

    editor = descriptor.parent / "Config/DefaultEditor.ini"
    editor.write_text(
        editor.read_text(encoding="utf-8").replace(
            f"\n[AlwaysCookMaps]\n+Map={UNRELATED}\n", ""
        ),
        encoding="utf-8",
    )
    defaults = descriptor.parent / "Config/DefaultEngine.ini"
    defaults.write_text(
        defaults.read_text(encoding="utf-8").replace(
            f"GameDefaultMap={REQUESTED}", f"GameDefaultMap={UNRELATED}"
        ),
        encoding="utf-8",
    )
    # The clean map has no graybox references. The stock game cook still includes
    # the BasicShapes startup packages unless the project's cook settings exclude them.
    with (descriptor.parent / "Config/DefaultGame.ini").open(
        "a", encoding="utf-8"
    ) as config:
        config.write('\n+DirectoriesToNeverCook=(Path="/Engine/BasicShapes")\n')

    run_cli(engine, work, "clean", "run", "clean", "--out", "clean")
    assert read_json(work / "clean/step-1/inventory.json")["status"] == "verified"
    assert read_json(work / "clean/step-1/content-report.json")["decision"] == "clean"
