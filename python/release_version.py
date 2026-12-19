"""Print a new release version when the changes between two revisions warrant one."""

import os
import re
import subprocess
import sys


def version_at(revision):
    return subprocess.check_output(
        ["git", "show", f"{revision}:src/version.hpp"], text=True
    )


def declared_version(header):
    definitions = re.findall(
        r"^\s*#\s*define\s+DARKHEPHY_VERSION\b([^\n]*)", header, re.MULTILINE
    )
    if len(definitions) != 1 or not (
        match := re.fullmatch(r'\s*"([^"]+)"\s*', definitions[0])
    ):
        raise ValueError("Expected one literal DARKHEPHY_VERSION in src/version.hpp")

    return match[1]


def numbers(version):
    component = r"(?:0|[1-9][0-9]*)"
    if not re.fullmatch(rf"{component}\.{component}\.{component}", version):
        raise ValueError(
            f"Expected numeric X.Y.Z without leading zeroes, got {version!r}"
        )

    return tuple(map(int, version.split(".")))


def next_version(base_header, candidate_header):
    base = declared_version(base_header)
    candidate = declared_version(candidate_header)
    parts = numbers(candidate)
    if base == "0.1.0-dev":
        if candidate != "0.1.0":
            raise ValueError("The first release must be 0.1.0")
    elif parts <= numbers(base):
        raise ValueError(f"Increase DARKHEPHY_VERSION above {base} (found {candidate})")

    return candidate


# Keep the exemption list explicit so new product paths require a release by default.
NON_RELEASE_DIRECTORIES = (
    ".github/",
    "docs/",
    "examples/",
    "fixtures/",
    "python/tests/",
    "tests/",
)
NON_RELEASE_FILES = {
    ".clang-format",
    ".clang-tidy",
    ".editorconfig",
    ".gitattributes",
    ".gitignore",
    "CONTRIBUTING.md",
    "README.md",
    "build/DarkHephy.natvis",
    "build/tests.runsettings",
    "python/artifact_qualification.py",
    "python/artifact_qualification_service.py",
    "python/artifact_qualification_worker.py",
    "python/block_spacing.py",
    "python/changelog.py",
    "python/check_format.py",
    "python/check_engineering.py",
    "python/engineering_architecture.py",
    "python/engineering_baseline.json",
    "python/engineering_debt.py",
    "python/engineering_exceptions.json",
    "python/engineering_matrix.json",
    "python/engineering_metrics.py",
    "python/engineering_policy.py",
    "python/engineering_powershell.ps1",
    "python/engineering_powershell.py",
    "python/requirements-engineering.txt",
    "python/package_release.py",
    "python/publish_release.py",
    "python/release_version.py",
    "python/requirements-format.txt",
    "python/requirements-test.txt",
    "python/unreal_package_evidence.py",
    "python/unreal_package_fixture.py",
    "python/unreal_qualification_fixture.py",
}


def release_version(base_revision, candidate_revision):
    base = version_at(base_revision)
    candidate = version_at(candidate_revision)
    version = declared_version(candidate)
    if version != declared_version(base):
        return next_version(base, candidate)

    if version != "0.1.0-dev":
        numbers(version)

    changed = subprocess.check_output(
        [
            "git",
            "diff",
            "--name-only",
            "-z",
            "--no-renames",
            base_revision,
            candidate_revision,
            "--",
        ]
    )
    for name in os.fsdecode(changed).split("\0"):
        if (
            name
            and name not in NON_RELEASE_FILES
            and not name.startswith(NON_RELEASE_DIRECTORIES)
        ):
            raise ValueError(
                f"Increase DARKHEPHY_VERSION above {version} for changes to {name!r}"
            )

    return ""


if __name__ == "__main__":
    try:
        version = release_version(sys.argv[1], sys.argv[2])
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(f"release version: {error}")

    if version:
        print(version)
