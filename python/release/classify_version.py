"""Print a new release version when the changes between two revisions warrant one."""

import os
import re
import subprocess
import sys


VERSION_HEADER = "src/models/public/version.hpp"
GROUPED_VERSION_HEADER = "src/models/public/models/version.hpp"
QA03_VERSION_HEADER = "src/models/public/darkhephy/models/version.hpp"
LEGACY_VERSION_HEADER = "src/version.hpp"
VERSION_HEADERS = (
    VERSION_HEADER,
    GROUPED_VERSION_HEADER,
    QA03_VERSION_HEADER,
    LEGACY_VERSION_HEADER,
)


def version_at(revision):
    entries = subprocess.check_output(
        [
            "git",
            "ls-tree",
            "--name-only",
            "-z",
            "--full-tree",
            revision,
            "--",
            *VERSION_HEADERS,
        ]
    )
    paths = set(os.fsdecode(entries).split("\0"))
    path = next((header for header in VERSION_HEADERS if header in paths), None)
    if path is None:
        raise ValueError(f"{revision}: no version header found")

    return subprocess.check_output(["git", "show", f"{revision}:{path}"], text=True)


def declared_version(header):
    definitions = re.findall(
        r"^\s*#\s*define\s+DARKHEPHY_VERSION\b([^\n]*)", header, re.MULTILINE
    )
    if len(definitions) != 1 or not (
        match := re.fullmatch(r'\s*"([^"]+)"\s*', definitions[0])
    ):
        raise ValueError("Expected one literal DARKHEPHY_VERSION in the version header")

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
    "python/qualification/artifacts/qualify_publication.py",
    "python/qualification/artifacts/qualification_service.py",
    "python/qualification/artifacts/directory_worker.py",
    "python/formatting/block_spacing.py",
    "python/release/changelog.py",
    "python/formatting/check_format.py",
    "python/engineering/check_engineering.py",
    "python/engineering/architecture.py",
    "python/engineering/baseline.json",
    "python/engineering/debt.py",
    "python/engineering/error_reviews.py",
    "python/engineering/exception_sites.py",
    "python/engineering/explicit_errors.py",
    "python/engineering/filesystem_errors.py",
    "python/engineering/result_access.py",
    "python/engineering/stream_errors.py",
    "python/engineering/includes.py",
    "python/engineering/source_layout.py",
    "python/engineering/exceptions.json",
    "python/engineering/ownership_matrix.json",
    "python/engineering/layout_path_migration.json",
    "python/engineering/metrics.py",
    "python/engineering/policy.py",
    "python/engineering/analyze_powershell.ps1",
    "python/engineering/powershell_analysis.py",
    "python/engineering/requirements.txt",
    "python/release/package_release.py",
    "python/release/publish_release.py",
    "python/release/classify_version.py",
    "python/formatting/requirements.txt",
    "python/testing/requirements.txt",
    "python/qualification/unreal/package_evidence.py",
    "python/qualification/unreal/package_fixture.py",
    "python/qualification/unreal/qualification_fixture.py",
}


# Revisions preceding CPP-04 may still use these development paths.
LEGACY_NON_RELEASE_FILES = {
    "python/engineering/engineering_architecture.py",
    "python/engineering/engineering_baseline.json",
    "python/engineering/engineering_debt.py",
    "python/engineering/engineering_exceptions.json",
    "python/engineering/engineering_includes.py",
    "python/engineering/engineering_matrix.json",
    "python/engineering/engineering_metrics.py",
    "python/engineering/engineering_policy.py",
    "python/engineering/engineering_powershell.ps1",
    "python/engineering/engineering_powershell.py",
    "python/engineering/requirements-engineering.txt",
    "python/formatting/requirements-format.txt",
    "python/qualification/artifacts/artifact_qualification.py",
    "python/qualification/artifacts/artifact_qualification_service.py",
    "python/qualification/artifacts/artifact_qualification_worker.py",
    "python/qualification/unreal/unreal_package_evidence.py",
    "python/qualification/unreal/unreal_package_fixture.py",
    "python/qualification/unreal/unreal_qualification_fixture.py",
    "python/release/release_version.py",
    "python/testing/requirements-test.txt",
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
            and name not in NON_RELEASE_FILES | LEGACY_NON_RELEASE_FILES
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
