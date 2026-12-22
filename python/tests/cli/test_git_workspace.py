"""Git workspace observations through the CLI."""

import json
import shutil
import subprocess

import pytest
from cli_support.fixtures import project as project, run as run
from cli_support.unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    runtime_build_fixture as runtime_build_fixture,
)
from python.qualification.unreal.qualification_fixture import Variant, materialize


def initialize_git(directory, monkeypatch):
    executable = shutil.which("git")
    if executable is None:
        pytest.skip("Git is required for the local repository fixture")

    monkeypatch.setenv("DARKHEPHY_GIT", executable)

    def git(*args):
        return subprocess.check_output([executable, *args], cwd=directory, text=True)

    (directory / ".gitignore").write_text("ignored\n", encoding="utf-8")
    git("init")
    git("config", "core.autocrlf", "false")
    git("add", ".")
    git(
        "-c",
        "user.name=Fixture",
        "-c",
        "user.email=fixture@example.invalid",
        "commit",
        "-m",
        "fixture",
    )
    return git


@pytest.fixture
def git_workspace(tmp_path, monkeypatch, project):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    monkeypatch.delenv("DARKHEPHY_SOURCE", raising=False)
    return initialize_git(tmp_path, monkeypatch)


def test_reports_project_git_workspace(tmp_path, run, git_workspace):
    revision = git_workspace("rev-parse", "HEAD").strip()
    index = tmp_path / ".git/index"
    evidence = index.read_bytes(), index.stat().st_mtime_ns

    def check(state):
        for command, code in (("plan", 0), ("doctor", 3)):
            report = json.loads(run(command, "preflight", "--json", code=code))
            assert report["project_source"] == {
                "provider": "git",
                "revision": revision,
                "cleanliness": state,
            }

        assert f"Git project source {state} at {revision}" in run("plan", "preflight")

    check("clean")
    (tmp_path / "ignored").touch()
    check("clean")
    (tmp_path / "untracked").touch()
    check("dirty")
    (tmp_path / "untracked").unlink()
    assert (index.read_bytes(), index.stat().st_mtime_ns) == evidence


@pytest.mark.parametrize("change", ["staged", "unstaged", "deleted"])
def test_dirty_with_unchanged_head(tmp_path, run, git_workspace, change):
    revision = git_workspace("rev-parse", "HEAD").strip()
    descriptor = tmp_path / "First Game.uproject"
    if change == "deleted":
        (tmp_path / ".gitignore").unlink()
    else:
        descriptor.write_text('{"FileVersion":3}', encoding="utf-8")
        if change == "staged":
            git_workspace("add", descriptor.name)

    report = json.loads(run("plan", "preflight", "--json"))["project_source"]
    assert report["revision"] == revision
    assert report["cleanliness"] == "dirty"


@pytest.mark.parametrize("head", ["loose", "packed", "detached"])
def test_missing_git_preserves_head(tmp_path, run, monkeypatch, git_workspace, head):
    revision = git_workspace("rev-parse", "HEAD").strip()
    if head == "packed":
        git_workspace("pack-refs", "--all")
    elif head == "detached":
        git_workspace("checkout", "--detach", revision)

    monkeypatch.setenv("DARKHEPHY_GIT", str(tmp_path / "missing-git"))
    report = json.loads(run("plan", "preflight", "--json"))["project_source"]
    assert report == {"provider": "git", "revision": revision, "cleanliness": "unknown"}


def test_submodule_local_changes(tmp_path, run, monkeypatch, git_workspace):
    submodule = tmp_path / "submodule"
    submodule.mkdir()
    tracked = submodule / "content"
    tracked.write_text("initial", encoding="utf-8")
    initialize_git(submodule, monkeypatch)
    git_workspace("-c", "advice.addEmbeddedRepo=false", "add", "submodule")
    git_workspace(
        "-c",
        "user.name=Fixture",
        "-c",
        "user.email=fixture@example.invalid",
        "commit",
        "-m",
        "gitlink",
    )
    assert (
        json.loads(run("plan", "preflight", "--json"))["project_source"]["cleanliness"]
        == "clean"
    )
    tracked.write_text("changed", encoding="utf-8")
    assert (
        json.loads(run("plan", "preflight", "--json"))["project_source"]["cleanliness"]
        == "dirty"
    )


@pytest.mark.parametrize("state", ["clean", "dirty", "unknown"])
def test_build_records_workspace_before_outputs(
    tmp_path, run, runtime_build_fixture, monkeypatch, state
):
    _, _, write, _, _, (editor, automation, _) = runtime_build_fixture
    editor.unlink()
    automation.unlink()
    source = tmp_path / "program"
    materialize(source, Variant.PROGRAM)
    write(
        tmp_path / "Build.dh",
        'format 1 engine unreal { project = "program/HarborTool.uproject" } '
        'environment inspection {} pipeline qa { environment = "inspection" setup '
        'build { role = "program" target = "HarborTool" } }',
    )
    git = initialize_git(source, monkeypatch)
    revision = git("rev-parse", "HEAD").strip()
    if state == "dirty":
        (source / "untracked").touch()
    elif state == "unknown":
        monkeypatch.delenv("DARKHEPHY_GIT")

    assert f"Git project source {state} at {revision}" in run("doctor", "qa")
    run("run", "qa", "--out", "program/compiled")
    report = json.loads((source / "compiled/step-2/build-result.json").read_text())
    assert report["outcome"] == "succeeded"
    assert report["project_source"] == {
        "provider": "git",
        "cleanliness": state,
        "revision": revision,
    }


def test_configured_external_filter_yields_unknown(tmp_path, run, git_workspace):
    attributes = tmp_path / ".gitattributes"
    attributes.write_text("*.uproject filter=fixture\n", encoding="utf-8")
    git_workspace("add", attributes.name)
    git_workspace(
        "-c",
        "user.name=Fixture",
        "-c",
        "user.email=fixture@example.invalid",
        "commit",
        "-m",
        "attributes",
    )
    git_workspace("config", "filter.fixture.clean", "exit 97")
    git_workspace("config", "filter.fixture.required", "true")
    report = json.loads(run("plan", "preflight", "--json"))["project_source"]
    assert report["cleanliness"] == "unknown"


def test_linked_metadata_preserves_revision_without_git(
    tmp_path, run, monkeypatch, git_workspace
):
    revision = git_workspace("rev-parse", "HEAD").strip()
    git_workspace("pack-refs", "--all")
    admin = tmp_path / ".git/worktrees/fixture"
    admin.mkdir(parents=True)
    (admin / "HEAD").write_bytes((tmp_path / ".git/HEAD").read_bytes())
    (admin / "commondir").write_text("../..\n", encoding="utf-8")
    linked = tmp_path / "linked"
    linked.mkdir()
    (linked / ".git").write_text(
        "gitdir: ../.git/worktrees/fixture\n", encoding="utf-8"
    )
    (linked / "First Game.uproject").write_text("{}", encoding="utf-8")
    definition = (tmp_path / "Build.dh").read_text(encoding="utf-8")
    (linked / "Build.dh").write_text(definition, encoding="utf-8")
    monkeypatch.delenv("DARKHEPHY_GIT")

    report = json.loads(run("plan", "preflight", "--file", "linked/Build.dh", "--json"))
    assert report["project_source"] == {
        "provider": "git",
        "revision": revision,
        "cleanliness": "unknown",
    }


def test_invalid_index_is_unknown_and_is_not_rewritten(tmp_path, run, git_workspace):
    revision = git_workspace("rev-parse", "HEAD").strip()
    index = tmp_path / ".git/index"
    index.write_bytes(b"invalid index")
    before = index.stat().st_mtime_ns

    source = json.loads(run("plan", "preflight", "--json"))["project_source"]
    assert source["revision"] == revision
    assert source["cleanliness"] == "unknown"
    assert index.stat().st_mtime_ns == before
    assert index.read_bytes() == b"invalid index"
