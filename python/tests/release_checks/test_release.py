"""Version and publication contracts for main-commit releases."""

import hashlib
import json
from pathlib import Path
import subprocess

import pytest

import publish_release
import classify_version


def header(version):
    return f'#pragma once\n#define DARKHEPHY_VERSION "{version}"\n'


@pytest.mark.parametrize(
    ("base", "candidate"),
    [
        ("0.1.0-dev", "0.1.0"),
        ("1.9.9", "1.10.0"),
        ("1.99.9", "2.0.0"),
    ],
)
def test_version_increases_numerically(base, candidate):
    assert classify_version.next_version(header(base), header(candidate)) == candidate


@pytest.mark.parametrize(
    ("base", "candidate"),
    [
        ("0.1.0-dev", "0.0.9"),
        ("0.1.0-dev", "0.1.1"),
        ("0.1.0", "0.1.0-dev"),
        ("1.10.0", "1.9.9"),
        ("1.2.3", "1.2.3"),
        ("0.0.1", "01.2.3"),
        ("0.0.1", "1.2"),
        ("0.0.1", "v1.2.3"),
        ("0.0.1", "1.2.3+build"),
        ("0.0.1", "１.2.3"),
        ("1.2.3-dev", "1.2.3"),
    ],
)
def test_version_rejects_invalid_transition(base, candidate):
    with pytest.raises(ValueError):
        classify_version.next_version(header(base), header(candidate))


def test_requires_a_single_version_definition():
    with pytest.raises(ValueError):
        classify_version.next_version(
            header("1.0.0"), header("2.0.0") + header("3.0.0")
        )


@pytest.fixture
def release_commits(tmp_path, monkeypatch):
    monkeypatch.chdir(tmp_path)
    subprocess.run(["git", "init"], check=True, capture_output=True)
    subprocess.run(["git", "config", "user.name", "Test"], check=True)
    subprocess.run(["git", "config", "user.email", "test@example.org"], check=True)

    def commit():
        subprocess.run(["git", "add", "."], check=True)
        subprocess.run(
            ["git", "commit", "-m", "Test revision"], check=True, capture_output=True
        )
        return subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()

    return commit


def write_version(version, location=classify_version.VERSION_HEADER):
    path = Path(location)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(header(version), encoding="utf-8")


@pytest.mark.parametrize(
    ("path", "requires_release"),
    [
        ("docs/acceptance.md", False),
        (".github/workflows/health.yml", False),
        ("tests/content_policy_test/private/evaluation_test.cpp", False),
        ("python/tests/release_checks/test_release.py", False),
        ("python/release/classify_version.py", False),
        ("python/engineering/check_engineering.py", False),
        ("python/engineering/architecture.py", False),
        ("python/engineering/baseline.json", False),
        ("python/engineering/debt.py", False),
        ("python/engineering/exceptions.json", False),
        ("python/engineering/ownership_matrix.json", False),
        ("python/engineering/metrics.py", False),
        ("python/engineering/policy.py", False),
        ("python/engineering/includes.py", False),
        ("python/engineering/source_layout.py", False),
        ("python/worker/requirements.txt", True),
        ("python/engineering/analyze_powershell.ps1", False),
        ("python/engineering/powershell_analysis.py", False),
        ("python/engineering/requirements.txt", False),
        ("python/engineering_runtime.py", True),
        ("src/features.cpp", True),
        ("build/native.proj", True),
        ("python/worker/secret_worker.py", True),
        ("CHANGELOG.md", True),
        ("future/runtime.txt", True),
    ],
)
def test_unchanged_version_follows_changed_paths(
    release_commits, path, requires_release
):
    write_version("0.5.12")
    base = release_commits()
    change = Path(path)
    change.parent.mkdir(parents=True, exist_ok=True)
    change.write_text("test change", encoding="utf-8")
    Path("README.md").write_text("accompanying documentation", encoding="utf-8")
    candidate = release_commits()
    if requires_release:
        with pytest.raises(ValueError, match="Increase DARKHEPHY_VERSION"):
            classify_version.release_version(base, candidate)
    else:
        assert classify_version.release_version(base, candidate) == ""


def test_renaming_product_code_to_an_exempt_path_still_requires_a_bump(release_commits):
    write_version("0.5.12")
    source = Path("src/feature.cpp")
    source.write_text("int feature;", encoding="ascii")
    base = release_commits()
    Path("docs").mkdir()
    source.rename("docs/moved.cpp")
    candidate = release_commits()
    with pytest.raises(ValueError, match="src/feature.cpp"):
        classify_version.release_version(base, candidate)


def test_release_version_across_header_move(release_commits):
    write_version("0.6.12", classify_version.LEGACY_VERSION_HEADER)
    base = release_commits()
    Path(classify_version.LEGACY_VERSION_HEADER).unlink()
    write_version("0.6.13")
    candidate = release_commits()
    assert classify_version.release_version(base, candidate) == "0.6.13"


@pytest.mark.parametrize(
    "candidate_path",
    [classify_version.VERSION_HEADER, classify_version.GROUPED_VERSION_HEADER],
)
def test_release_version_from_qa03_layout(release_commits, candidate_path):
    old = classify_version.QA03_VERSION_HEADER
    write_version("0.6.22", old)
    base = release_commits()
    Path(old).unlink()
    write_version("0.6.23", candidate_path)
    candidate = release_commits()
    assert classify_version.release_version(base, candidate) == "0.6.23"


def test_current_header_takes_precedence_even_when_invalid(release_commits):
    write_version("0.6.10", classify_version.LEGACY_VERSION_HEADER)
    write_version("0.6.11", classify_version.QA03_VERSION_HEADER)
    write_version("0.6.12", classify_version.GROUPED_VERSION_HEADER)
    write_version("0.6.13")
    Path(classify_version.VERSION_HEADER).write_text("invalid", encoding="utf-8")
    candidate = release_commits()
    with pytest.raises(ValueError, match="Expected one literal"):
        classify_version.declared_version(classify_version.version_at(candidate))


def test_voluntary_bump_still_validates_version_order(release_commits):
    write_version("0.5.12")
    base = release_commits()
    write_version("0.5.13")
    candidate = release_commits()
    assert classify_version.release_version(base, candidate) == "0.5.13"
    with pytest.raises(ValueError, match="Increase DARKHEPHY_VERSION"):
        classify_version.release_version(candidate, base)


def test_tag_retry_and_collision(tmp_path, monkeypatch):
    monkeypatch.chdir(tmp_path)
    subprocess.run(["git", "init", "--bare", "remote"], check=True)
    subprocess.run(["git", "init", "client"], check=True)
    monkeypatch.chdir("client")
    subprocess.run(["git", "remote", "add", "origin", "../remote"], check=True)

    def commit(message):
        subprocess.run(
            [
                "git",
                "-c",
                "user.name=Test",
                "-c",
                "user.email=test@example.org",
                "commit",
                "--allow-empty",
                "-m",
                message,
            ],
            check=True,
        )
        return subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()

    first = commit("first")
    publish_release.ensure_tag("v1.0.0", first)
    publish_release.ensure_tag("v1.0.0", first)
    second = commit("second")
    with pytest.raises(subprocess.CalledProcessError):
        publish_release.ensure_tag("v1.0.0", second)

    remote = subprocess.check_output(
        ["git", "ls-remote", "origin", "refs/tags/v1.0.0"], text=True
    )
    assert remote.split()[0] == first


@pytest.fixture
def assets(tmp_path):
    files = {
        name: tmp_path / name
        for name in ("windows.zip", "linux.tar.gz", "macos.tar.gz", "SHA256SUMS")
    }
    for name, path in files.items():
        path.write_bytes(name.encode())

    return files


def asset(path):
    return {
        "name": path.name,
        "state": "uploaded",
        "digest": "sha256:" + hashlib.sha256(path.read_bytes()).hexdigest(),
    }


def test_resume_partial_upload_and_completed_retry(assets, monkeypatch):
    tag, sha = "v1.0.0", "a" * 40
    draft = {"tagName": tag, "targetCommitish": sha, "isDraft": True, "assets": []}
    calls = []

    def gh(*args, notes=None):
        calls.append(args[0])
        if args[0] == "view":
            return json.dumps(draft)

        if args[0] == "upload":
            draft["assets"].extend(asset(Path(path)) for path in args[2:])

        if args[0] == "edit":
            assert args[2:] == ("--draft=false", "--notes-file", "-")
            assert notes == "## 1.0.0\n\n- Verified changes."
            draft["isDraft"] = False

    monkeypatch.setattr(
        publish_release,
        "release_notes",
        lambda sha, tag: "## 1.0.0\n\n- Verified changes.",
    )
    draft["assets"].append(asset(assets["windows.zip"]))
    monkeypatch.setattr(publish_release, "gh_release", gh)
    monkeypatch.setattr(publish_release, "ensure_tag", lambda *args: None)
    publish_release.publish(tag, sha, assets)
    assert not draft["isDraft"]
    assert sorted(item["name"] for item in draft["assets"]) == sorted(assets)
    calls.clear()
    publish_release.publish(tag, sha, assets)
    assert set(calls) == {"view"}


@pytest.mark.parametrize(
    "conflict", ["commit", "unexpected asset", "wrong digest", "incomplete published"]
)
def test_release_collisions_preserve_existing_assets(conflict, assets, monkeypatch):
    tag, sha = "v1.0.0", "a" * 40
    release = {"tagName": tag, "targetCommitish": sha, "isDraft": True, "assets": []}
    if conflict == "commit":
        release["targetCommitish"] = "b" * 40
    elif conflict == "incomplete published":
        release["isDraft"] = False
    else:
        item = asset(assets["windows.zip"])
        item["name" if conflict == "unexpected asset" else "digest"] = "conflict"
        release["assets"].append(item)

    def view_only(action, *args):
        assert action == "view"
        return json.dumps(release)

    monkeypatch.setattr(publish_release, "gh_release", view_only)
    monkeypatch.setattr(publish_release, "ensure_tag", lambda *args: None)
    with pytest.raises(ValueError):
        publish_release.publish(tag, sha, assets)


def test_fresh_release_is_staged_and_verified_before_publish(assets, monkeypatch):
    tag, sha = "v1.0.0", "a" * 40
    release = None
    events = []

    def notes_for_commit(commit, selected_tag):
        assert (commit, selected_tag) == (sha, tag)
        return "## 1.0.0\n\n- Verified changes."

    monkeypatch.setattr(publish_release, "release_notes", notes_for_commit)

    def gh(action, selected_tag, *args, notes=None):
        nonlocal release
        assert selected_tag == tag
        events.append(action)
        if action == "view":
            if release is None:
                raise subprocess.CalledProcessError(
                    1, "gh", stderr="release not found\n"
                )

            return json.dumps(release)

        if action == "create":
            assert (
                "--draft" in args
                and "--verify-tag" in args
                and args[args.index("--target") + 1] == sha
            )
            release = {
                "tagName": tag,
                "targetCommitish": sha,
                "isDraft": True,
                "assets": [],
            }
        elif action == "upload":
            release["assets"] = [asset(Path(path)) for path in args]
        elif action == "edit":
            assert args == ("--draft=false", "--notes-file", "-")
            assert notes == "## 1.0.0\n\n- Verified changes."
            release["isDraft"] = False

    monkeypatch.setattr(publish_release, "gh_release", gh)
    monkeypatch.setattr(
        publish_release, "ensure_tag", lambda *args: events.append("tag")
    )
    publish_release.publish(tag, sha, assets)
    assert events == ["view", "tag", "create", "view", "upload", "view", "edit"]
