"""Exercise the changelog commands against release commits and PR working trees."""

from pathlib import Path
import subprocess
import sys

import pytest


TOOL = Path(__file__).resolve().parents[2] / "release/changelog.py"


def git(repo, *args):
    return subprocess.check_output(["git", *args], cwd=repo, text=True).strip()


def section(version):
    return f"## {version}\n\n### Changed\n\n- Readers can find the {version} changes."


def write_tree(repo, version, entries):
    path = repo / "src/models/public/darkhephy/models/version.hpp"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        f'#pragma once\n#define DARKHEPHY_VERSION "{version}"\n', encoding="utf-8"
    )
    (repo / "CHANGELOG.md").write_text(
        "# Changelog\n\n" + entries + "\n", encoding="utf-8"
    )


def commit(repo):
    git(repo, "add", ".")
    git(
        repo,
        "-c",
        "user.name=Fixture",
        "-c",
        "user.email=fixture@example.invalid",
        "commit",
        "-qm",
        "snapshot",
    )
    return git(repo, "rev-parse", "HEAD")


@pytest.fixture
def repo(tmp_path):
    git(tmp_path, "init", "-q")
    return tmp_path


def run(repo, *args, error=None):
    result = subprocess.run(
        [sys.executable, TOOL, *args],
        cwd=repo,
        capture_output=True,
        text=True,
        encoding="utf-8",
    )
    if error is None:
        assert result.returncode == 0, result.stderr
    else:
        assert result.returncode != 0
        assert error in result.stderr

    return result.stdout


@pytest.mark.parametrize(
    ("version", "published", "expected"),
    [
        ("1.0.0", [], ["1.0.0", "0.10.0", "0.9.0"]),
        ("2.0.0", ["v1.0.0", "v1.10.0"], ["2.0.0", "1.10.0", "1.2.3", "1.2.0"]),
        ("3.0.0", ["v1.0.0"], ["3.0.0", "2.0.0", "1.10.0", "1.2.3", "1.2.0"]),
        ("1.10.0", [], ["1.10.0"]),
        ("1.2.3", [], ["1.2.3"]),
    ],
)
def test_release_notes_use_only_sections_at_released_sha(
    repo, version, published, expected
):
    history = ["3.0.0", "2.0.0", "1.10.0", "1.2.3", "1.2.0", "1.0.0", "0.10.0", "0.9.0"]
    entries = "\n\n".join(map(section, history[history.index(version) :]))
    write_tree(repo, version, entries)
    sha = commit(repo)
    write_tree(repo, "4.0.0", section("4.0.0"))
    commit(repo)
    tags = repo / "published-tags.txt"
    tags.write_text("\n".join(published), encoding="utf-8")
    actual = run(repo, "notes", sha, f"v{version}", "--published-tags", str(tags))
    assert actual == "\n\n".join(map(section, expected)) + "\n"


@pytest.mark.parametrize(
    ("entries", "error"),
    [
        (section("0.9.0"), "missing"),
        (section("0.10.0") + "\n\n" + section("0.10.0"), "duplicate"),
        (section("0.10.0") + "\n\n  " + section("0.10.0"), "duplicate"),
        (section("0.9.0") + "\n\n" + section("0.10.0"), "newest first"),
        ("## 0.10.0\n\n### Fixed\n\n- <!-- fill in -->", "empty"),
        ("## 0.10.0\n\n### Bugfixes\n\n- Improved diagnostics.", "category"),
    ],
)
def test_invalid_changelog(repo, entries, error):
    write_tree(repo, "0.10.0", entries)
    run(repo, "check", error=error)


def test_pr_must_introduce_its_version_section(repo):
    # A prewritten section on the base cannot satisfy a subsequent version bump.
    entries = section("0.10.0") + "\n\n" + section("0.9.0")
    write_tree(repo, "0.9.0", entries)
    base = commit(repo)
    write_tree(repo, "0.10.0", entries.replace("Readers", "Developers"))
    run(repo, "check", "--base", base, error="already present")


def test_bootstrap_and_next_version(repo):
    write_tree(repo, "0.1.0-dev", "")
    (repo / "CHANGELOG.md").unlink()
    base = commit(repo)
    write_tree(repo, "0.9.0", section("0.9.0"))
    run(repo, "check", "--base", base)
    base = commit(repo)
    write_tree(repo, "0.10.0", section("0.10.0") + "\n\n" + section("0.9.0"))
    run(repo, "check", "--base", base)


def test_tag_must_match_version_at_commit(repo):
    write_tree(repo, "0.1.0", section("0.1.0"))
    run(repo, "notes", commit(repo), "v0.1.1", error="does not match")


def test_bump_preserves_old_entries(repo):
    write_tree(repo, "1.0.0", section("1.0.0"))
    base = commit(repo)
    write_tree(repo, "1.1.0", section("1.1.0"))
    run(repo, "check", "--base", base, error="keep the existing section for 1.0.0")


def test_migration_example_cannot_introduce_a_version_heading(repo):
    body = (
        section("1.0.0")
        + "\n\nUse this Markdown in your document.\n\n```md\n## 0.9.0\n```"
    )
    write_tree(repo, "1.0.0", body)
    run(repo, "check")
    write_tree(repo, "0.9.0", body)
    run(repo, "check", error="missing")
