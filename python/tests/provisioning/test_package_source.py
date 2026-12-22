"""Exercise package source guards with the disposable P4 server and Unreal stand-ins."""

import json
import os
from pathlib import Path
import shutil
import subprocess

import pytest

from cli_support.unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    install_python_fixture,
    runtime_build_fixture as runtime_build_fixture,
)
from provisioning.test_perforce_source import server as server


@pytest.fixture
def package_source(server, runtime_build_fixture, monkeypatch, tmp_path):
    workspace, p4_env, p4, executable = server
    engine, _, _, _, _, (editor, _, _) = runtime_build_fixture
    project = workspace / "Game"
    shutil.copytree(tmp_path / "Native & Project", project)
    p4("add", "-t", "binary", str(project / "..."))
    p4("submit", "-d", "Package project fixture")
    for key, value in p4_env.items():
        if key.startswith("P4"):
            monkeypatch.setenv(key, value)

    monkeypatch.setenv("DARKHEPHY_SOURCE", "perforce")
    monkeypatch.setenv("DARKHEPHY_P4_ROOT", str(workspace))
    monkeypatch.setenv("DARKHEPHY_P4_EXE", str(executable))
    temp = tmp_path / "run-temp"
    temp.mkdir()
    monkeypatch.setenv("TEMP", str(temp))
    monkeypatch.setenv("TMP", str(temp))
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve()
    definition = tmp_path / "Build.dh"

    def invoke(command, *args):
        return subprocess.run(
            [binary, command, "qa", "--file", definition, "--engine", engine, *args],
            cwd=tmp_path,
            check=False,
            capture_output=True,
            text=True,
            timeout=40,
        )

    definition.write_text(
        'format 2\nengine unreal { project = "workspace/Game/Harbor.uproject" }\n'
        "environment inspection {}\n"
        'pipeline qa { environment = @inspection package { target = "Marina" } }\n',
        encoding="utf-8",
    )
    return project, temp, definition, editor, invoke


def test_package_output_scope_tracks_observation_presence(package_source, tmp_path):
    project, temp, _, _, invoke = package_source
    planned = invoke("plan", "--json")
    assert planned.returncode == 0, planned.stderr
    assert json.loads(planned.stdout)["project_source"]["state"] == "verified"

    inside = project / "inside"
    denied = invoke("run", "--out", inside)
    assert denied.returncode == 2
    assert "outside the verified Perforce project scope" in denied.stderr
    assert not inside.exists()

    verified = invoke("run")
    assert verified.returncode == 0, verified.stderr
    (package,) = temp.glob(".darkhephy/runs/*/step-1/archive/packaged.bin")
    assert package.read_bytes() == b"package"

    (project / "Untracked.txt").write_text("local changes", encoding="utf-8")
    planned = invoke("plan", "--json")
    assert planned.returncode == 0, planned.stderr
    assert json.loads(planned.stdout)["project_source"]["state"] == "modified"
    output = tmp_path / "ordinary"
    ordinary = invoke("run", "--out", output)
    assert ordinary.returncode == 0, ordinary.stderr
    assert (output / "step-1/archive/packaged.bin").read_bytes() == b"package"


def test_package_reinspects_after_prior_step_and_stops_before_launch(
    package_source, monkeypatch, tmp_path
):
    project, _, definition, editor, invoke = package_source
    definition.write_text(
        definition.read_text(encoding="utf-8").replace(
            "package {", "validate package {"
        ),
        encoding="utf-8",
    )
    install_python_fixture(editor, monkeypatch)
    hooks = tmp_path / "editor-hooks"
    hooks.mkdir()
    (hooks / "sitecustomize.py").write_text(
        "import sys\nfrom pathlib import Path\n"
        'if "-run=DataValidation" in sys.argv:\n'
        '    Path(sys.argv[0]).with_name("NewAfterPlan.txt").write_text("new input")\n',
        encoding="utf-8",
    )
    monkeypatch.setenv("PYTHONPATH", str(hooks))
    output = tmp_path / "stale"
    rejected = invoke("run", "--out", output)
    assert rejected.returncode == 3, rejected.stdout + rejected.stderr
    assert "Project source changed after planning the package" in rejected.stderr
    assert (project / "NewAfterPlan.txt").read_text(encoding="utf-8") == "new input"
    assert not (output / "step-2").exists()
