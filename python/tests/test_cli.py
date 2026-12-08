"""Black-box checks against the native executable selected by DARKHEPHY_BINARY."""

import os
from pathlib import Path
import subprocess

import pytest

from release_version import declared_version


@pytest.fixture
def run(tmp_path):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)

    def invoke(*args, code=0):
        result = subprocess.run(
            [binary, *args], cwd=tmp_path, capture_output=True, text=True, timeout=15
        )
        assert result.returncode == code, (args, result.stdout, result.stderr)
        return result.stdout

    return invoke


@pytest.fixture
def project(tmp_path, run):
    (tmp_path / "First Game.uproject").write_text("{}", encoding="utf-8")
    run("init")
    return tmp_path / "Build.dh"


def test_binary_reports_checked_in_version(run):
    header = Path(__file__).resolve().parents[2] / "src/version.hpp"
    assert (
        run("--version").strip() == f"darkhephy {declared_version(header.read_text())}"
    )


def test_init_requires_a_project(run):
    run("init", code=2)


def test_existing_definition_is_preserved(project, run):
    original = project.read_bytes()
    run("init", code=2)
    assert project.read_bytes() == original


def test_local_plan(project, run):
    with project.open("a", encoding="utf-8") as definition:
        definition.write("pipeline qa { validate package }\n")

    run("check")
    assert run("plan", "qa").splitlines() == ["validate", "package"]
    assert run("plan", "preflight").splitlines() == ["build_editor", "validate", "test"]


def test_missing_engine_is_an_infrastructure_error(project, run):
    run("run", "package", "--engine", str(project.parent / "missing"), code=3)


def test_unknown_workflow_is_a_definition_error(project, run):
    run("plan", "absent", code=2)


@pytest.mark.parametrize(
    "declaration",
    ["pipeline qa { publish }", "pipeline qa {}", "pipeline test { validate }"],
)
def test_invalid_pipeline_is_rejected(project, run, declaration):
    with project.open("a", encoding="utf-8") as definition:
        definition.write(declaration)

    run("check", code=2)
