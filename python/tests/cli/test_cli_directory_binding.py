"""Cli directory binding."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import pytest
from cli_support.cli_fixtures import run as run


def test_check_accepts_multiple_strict_package_publications(tmp_path, run):
    definition = tmp_path / "Build.dh"
    workflow = (
        'format 1 engine unreal { project = "Harbor.uproject" '
        'scenes = { quay = "/Game/Quay" } } '
        'pipeline qa { package { scenes = ["quay"] strict = true } '
        'publish { to = "qa" } package { configuration = "shipping" '
        'scenes = ["quay"] strict = true } publish { to = "qa" } } '
        'store qa { provider = "directory" path = "artifacts/qa" }'
    )
    definition.write_text(workflow, encoding="utf-8")
    run("check")

    definition.write_text(
        workflow.replace(
            'configuration = "shipping" scenes = ["quay"] strict = true',
            'configuration = "shipping" scenes = ["quay"] strict = false',
        ),
        encoding="utf-8",
    )
    rejected = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True), "check"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert rejected.returncode == 2
    assert "nearest preceding package to use strict = true" in rejected.stderr
    assert not (tmp_path / "artifacts").exists()


def test_publish_binds_to_the_nearest_package_after_runtime_strict_resolution(
    tmp_path, run
):
    (tmp_path / "Build.dh").write_text(
        """format 2
parameter verify { type = boolean default = true }
engine unreal { project = "Harbor.uproject" scenes = { quay = "/Game/Quay" } }
store qa { provider = directory path = "artifacts/qa" }
pipeline qa {
    package { scenes = [@quay] strict = true }
    package { scenes = [@quay] strict = $verify }
    publish { to = @qa }
}
""",
        encoding="utf-8",
    )
    run("check", "--input", "verify=true")
    rejected = subprocess.run(
        [
            Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True),
            "check",
            "--input",
            "verify=false",
        ],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert rejected.returncode == 2
    assert "nearest preceding package to use strict = true" in rejected.stderr
    assert not (tmp_path / "artifacts").exists()


def test_shipped_typed_drop_preserves_store_and_publish_checks(
    tmp_path, run, monkeypatch
):
    sample = Path(__file__).resolve().parents[3] / "examples" / "typed-parameters"
    definition = tmp_path / "Build.dh"
    shutil.copyfile(sample / "Build.dh", definition)
    shutil.copyfile(sample / "defaults.dh", tmp_path / "defaults.dh")
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    assert run("check", stderr="") == "Definition valid\n"
    profile = tmp_path / "profile.json"
    profile.write_text(
        json.dumps({"schema": 1, "effects": ["read"], "stores": {}}), encoding="utf-8"
    )
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    run("check", code=2)
    monkeypatch.delenv("DARKHEPHY_PROFILE")
    source = definition.read_text(encoding="utf-8")
    definition.write_text(
        source.replace("let verify = true", "let verify = false"), encoding="utf-8"
    )
    run("check", code=2)
    definition.write_text(
        source.replace('"artifacts/qa"', '"../outside"'), encoding="utf-8"
    )
    run("check", code=2)
    assert not (tmp_path / "artifacts").exists()


@pytest.mark.parametrize(
    ("definition", "diagnostic"),
    [
        (
            "format 2\npipeline qa { package { archive = zip } }",
            "archive = zip requires strict = true",
        ),
        ('format 2\npipeline qa { package { archive = "zip" } }', "expected"),
        ("format 2\npipeline qa { package { archive = tar } }", "unknown"),
        ("format 2\npipeline qa { build { archive = zip } }", "unknown field"),
        ("format 1\npipeline qa { package { archive = zip } }", "unknown field"),
    ],
)
def test_archive_selection_requires_format_two_and_strict_package(
    tmp_path, definition, diagnostic
):
    edition, pipeline = definition.split("\n", 1)
    (tmp_path / "Build.dh").write_text(
        f'{edition}\nengine unreal {{ project = "Harbor.uproject" }}\n{pipeline}\n',
        encoding="utf-8",
    )
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    result = subprocess.run(
        [binary, "check"], cwd=tmp_path, capture_output=True, text=True, timeout=15
    )
    assert result.returncode == 2
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    ("package", "publication", "options", "diagnostic"),
    [
        ("archive = zip", "archive = zip", "transfer = move latest = true", ""),
        ("archive = zip", "archive = zip", "transfer = copy latest = false", ""),
        (
            "",
            "archive = zip",
            "",
            "requires archive = zip on the nearest preceding package",
        ),
        ("archive = zip", "", "transfer = move", "requires archive publication"),
        ("archive = zip", "", "latest = true", "requires archive publication"),
        (
            "archive = zip",
            "archive = zip",
            "transfer = hardlink",
            "unknown directory transfer",
        ),
        ("archive = zip", "archive = zip", 'latest = "true"', "boolean"),
    ],
)
def test_directory_archive_publication_options(
    tmp_path, run, monkeypatch, package, publication, options, diagnostic
):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 2\nengine unreal { project = "Harbor.uproject" '
        'scenes = { quay = "/Game/Maps/Quay" } }\n'
        f'store qa {{ provider = directory path = "drops" {options} }}\n'
        f"pipeline qa {{ package {{ scenes = [@quay] strict = true {package} }} "
        f"publish {{ to = @qa {publication} }} }}\n",
        encoding="utf-8",
    )
    if diagnostic:
        binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
        result = subprocess.run(
            [binary, "check"], cwd=tmp_path, capture_output=True, text=True, timeout=15
        )
        assert result.returncode == 2
        assert diagnostic in result.stderr
    else:
        assert run("check", stderr="") == "Definition valid\n"
        profile = tmp_path / "profile.json"
        profile.write_text(json.dumps({"schema": 1, "effects": ["read"], "stores": {}}))
        monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
        run(
            "check", code=2, stderr="Operator profile denies publication to store: qa\n"
        )

    assert not (tmp_path / "drops").exists()
