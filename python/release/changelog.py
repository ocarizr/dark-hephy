"""Validate the versioned changelog and render GitHub Release notes."""

import argparse
import os
from pathlib import Path
import re
import subprocess

from classify_version import VERSION_HEADER, declared_version, numbers, version_at


CATEGORIES = {"Added", "Changed", "Fixed", "Deprecated", "Removed", "Security"}


def git(*args):
    return subprocess.check_output(["git", *args], text=True, encoding="utf-8")


def changelog_lines(markdown):
    """Yield original lines and their structural text outside comments and code fences."""
    fence = ""
    in_comment = False
    for raw in markdown.splitlines():
        if fence:
            close = re.fullmatch(r" {0,3}(`+|~+)[ \t]*", raw)
            if close and close[1].startswith(fence):
                fence = ""

            yield raw, ""
            continue

        line = raw
        if in_comment:
            _, end, line = line.partition("-->")
            in_comment = not end

        line = re.sub(r"<!--.*?-->", "", line)
        line, start, _ = line.partition("<!--")
        in_comment = in_comment or bool(start)
        marker = re.match(r"^ {0,3}(`{3,}|~{3,})", line)
        if marker:
            fence = marker[1]
            line = ""

        yield raw, line


def parse_sections(markdown):
    sections = {}
    content = set()
    version = None
    for raw, line in changelog_lines(markdown):
        heading = re.fullmatch(r" {0,3}##[ \t]+(.*)", line)
        if heading:
            number = heading[1].strip()
            key = numbers(number)
            if number in sections:
                raise ValueError(f"duplicate section for {number}")

            if version is not None and numbers(version) < key:
                raise ValueError("order changelog versions newest first")

            version = number
            sections[version] = [raw]
        elif version is not None:
            sections[version].append(raw)
            category = re.fullmatch(r" {0,3}###[ \t]+(.*)", line)
            if category and category[1].strip() not in CATEGORIES:
                raise ValueError(
                    f"unknown changelog category {category[1]!r} in {version}"
                )

            if not re.match(r"^ {0,3}#{1,6}(?:\s|$)", line) and re.search(r"\w", line):
                content.add(version)

    for number in sections:
        if number not in content:
            raise ValueError(f"empty changelog section for {number}")

    return {number: "\n".join(lines).rstrip() for number, lines in sections.items()}


def require_current(sections, version):
    if version not in sections:
        raise ValueError(f"missing changelog section for {version}")

    if next(iter(sections)) != version:
        raise ValueError(f"the newest changelog section must match {version}")


def check(base):
    version = declared_version(Path(VERSION_HEADER).read_text(encoding="utf-8"))
    sections = parse_sections(Path("CHANGELOG.md").read_text(encoding="utf-8"))
    require_current(sections, version)
    if base and git("ls-tree", "--name-only", base, "--", "CHANGELOG.md").strip():
        old_sections = parse_sections(git("show", f"{base}:CHANGELOG.md"))
        for number in old_sections:
            if number not in sections:
                raise ValueError(f"keep the existing section for {number}")

        if version in old_sections:
            raise ValueError(
                f"{version} was already present on the PR base; add a new section"
            )


def release_notes(commit, tag, published_tags=None):
    version = declared_version(version_at(commit))
    if tag != f"v{version}":
        raise ValueError(f"{tag} does not match version {version} at {commit}")

    sections = parse_sections(git("show", f"{commit}:CHANGELOG.md"))
    require_current(sections, version)
    major, minor, patch = numbers(version)
    if not major or minor or patch:
        return sections[version]

    if published_tags is None:
        repository = os.environ.get("GITHUB_REPOSITORY", "{owner}/{repo}")
        endpoint = f"repos/{repository}/releases"
        published_tags = subprocess.check_output(
            [
                "gh",
                "api",
                "--paginate",
                endpoint,
                "--jq",
                ".[] | select(.draft == false and .prerelease == false) | .tag_name",
            ],
            text=True,
        ).splitlines()

    previous_major = 0
    for line in published_tags:
        match = re.fullmatch(r"v([1-9][0-9]*)\.0\.0", line)
        if match and previous_major < int(match[1]) < major:
            previous_major = int(match[1])

    return "\n\n".join(
        section
        for number, section in sections.items()
        if not previous_major or numbers(number) > (previous_major, 0, 0)
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    validate = commands.add_parser(
        "check", help="check the working tree against the PR base"
    )
    validate.add_argument("--base", help="base commit of the pull request")
    notes = commands.add_parser("notes", help="print notes from the released commit")
    notes.add_argument("commit")
    notes.add_argument("tag")
    notes.add_argument(
        "--published-tags", type=Path, help="published release tags, one per line"
    )
    args = parser.parse_args()
    try:
        if args.command == "check":
            check(args.base)
        else:
            tags = (
                args.published_tags.read_text(encoding="utf-8").splitlines()
                if args.published_tags
                else None
            )
            print(release_notes(args.commit, args.tag, tags))
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"changelog: {error}\n")


if __name__ == "__main__":
    main()
