"""Compare the version headers at two Git revisions and print the release version."""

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


if __name__ == "__main__":
    print(next_version(version_at(sys.argv[1]), version_at(sys.argv[2])))
