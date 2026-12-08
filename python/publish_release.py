"""Publish the tested archives from a main push. Run on the Actions release runner."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

from changelog import release_notes
from package_release import ARCHIVES


def ensure_tag(tag, sha):
    # A non-forced tag push is atomic and succeeds again for the same object.
    subprocess.run(["git", "push", "origin", f"{sha}:refs/tags/{tag}"], check=True)


def gh_release(*args, notes=None):
    return subprocess.check_output(
        ["gh", "release", *args, "--repo", os.environ["GITHUB_REPOSITORY"]],
        input=notes,
        encoding="utf-8",
        stderr=subprocess.PIPE,
    )


def lookup(tag):
    try:
        return json.loads(
            gh_release("view", tag, "--json", "tagName,targetCommitish,isDraft,assets")
        )
    except subprocess.CalledProcessError as error:
        if error.stderr.strip() == "release not found":
            return None

        raise


def missing_assets(release, tag, sha, digests):
    if release["tagName"] != tag or release["targetCommitish"] != sha:
        raise ValueError(f"Existing release for {tag} does not target {sha}")

    missing = dict(digests)
    for asset in release["assets"]:
        name = asset["name"]
        if (
            name not in missing
            or asset["state"] != "uploaded"
            or asset["digest"] != missing[name]
        ):
            raise ValueError(f"Unexpected or conflicting release asset: {name}")

        del missing[name]

    if missing and not release["isDraft"]:
        raise ValueError(f"Published release {tag} is incomplete")

    return missing


def publish(tag, sha, files):
    digests = {
        name: "sha256:" + hashlib.sha256(path.read_bytes()).hexdigest()
        for name, path in files.items()
    }
    release = lookup(tag)
    if release is not None:
        # Check for release collisions before creating a possibly missing tag.
        missing = missing_assets(release, tag, sha, digests)

    ensure_tag(tag, sha)
    if release is None:
        gh_release(
            "create",
            tag,
            "--draft",
            "--verify-tag",
            "--target",
            sha,
            "--title",
            tag,
            "--notes",
            "",
        )
        release = lookup(tag)
        if release is None:
            raise RuntimeError(f"Created draft {tag} could not be read")

        missing = missing_assets(release, tag, sha, digests)

    if missing:
        gh_release("upload", tag, *(str(files[name]) for name in missing))
        release = lookup(tag)
        if release is None or missing_assets(release, tag, sha, digests):
            raise RuntimeError(f"Incomplete upload for {tag}")

    if release["isDraft"]:
        gh_release(
            "edit",
            tag,
            "--draft=false",
            "--notes-file",
            "-",
            notes=release_notes(sha, tag),
        )


if __name__ == "__main__":
    version, sha, directory = sys.argv[1:]
    try:
        publish(
            f"v{version}",
            sha,
            {
                name: Path(directory) / name
                for name in (*ARCHIVES.values(), "SHA256SUMS")
            },
        )
    except subprocess.CalledProcessError as error:
        sys.exit(error.stderr or str(error))
