"""Report engineering metrics and reject debt above the trusted baseline."""

import argparse
from datetime import UTC, datetime
from io import BytesIO
import json
from pathlib import Path, PurePosixPath
import subprocess
import sys
from xml.parsers import expat

import yaml

from python.engineering.architecture import (
    XML_SUFFIXES,
    architecture,
    architecture_policy,
)
from python.engineering.debt import (
    approval_issues,
    compare,
    observed,
    validate_register,
)
from python.engineering.explicit_errors import production_issues
from python.engineering.metrics import GRAMMARS, analyze, duplicates
from python.engineering.source_layout import source_layout


ROOT = Path(__file__).resolve().parents[2]
BOOTSTRAP = "eef5aa7ae7045145968d2bcd28e718dca02c9c3f"
REGISTER = "python/engineering/baseline.json"
EXCEPTIONS = "python/engineering/exceptions.json"
PRE_CPP04_REGISTERS = (
    "python/engineering/engineering_baseline.json",
    "python/engineering/engineering_exceptions.json",
)
SOURCE_SUFFIXES = set(GRAMMARS) | {".py", ".ps1", ".psm1", ".dh"} | XML_SUFFIXES
UNSUPPORTED_SUFFIXES = {
    ".bat",
    ".cmd",
    ".js",
    ".ts",
    ".jsx",
    ".tsx",
    ".rb",
    ".go",
    ".rs",
    ".java",
    ".swift",
    ".lua",
    ".pl",
    ".m",
    ".mm",
    ".fs",
    ".vb",
}
SOURCE_NAMES = {"Jenkinsfile"}
EXCLUDED = {}  # Exact repository paths only, with generated/vendor provenance.


def git(*args, data=None):
    return subprocess.check_output(["git", *args], cwd=ROOT, input=data)


def tracked_sources(path):
    item = PurePosixPath(path)
    if path in EXCLUDED:
        return False

    if item.suffix.lower() in SOURCE_SUFFIXES and item.suffix not in SOURCE_SUFFIXES:
        raise ValueError(f"{path}: use a canonical lowercase source extension")

    if item.suffix.lower() in UNSUPPORTED_SUFFIXES:
        raise ValueError(f"{path}: add an analyzer or an explicit reviewed exclusion")

    return (
        item.suffix in SOURCE_SUFFIXES
        or item.name in SOURCE_NAMES
        or item.suffix in {".yaml", ".yml"}
        and path.startswith(".github/workflows/")
    )


def committed_paths(revision):
    entries = git("ls-tree", "-r", "-z", "--full-tree", revision).decode().split("\0")
    for entry in filter(None, entries):
        metadata, path = entry.split("\t", 1)
        if not tracked_sources(path):
            continue

        mode, kind, oid = metadata.split()
        if kind != "blob" or mode not in {"100644", "100755"}:
            raise ValueError(f"{path}: expected regular committed source")

        yield path, oid


def committed_files(revision):
    entries = sorted(committed_paths(revision))
    if not entries:
        return {}

    requests = "".join(f"{oid}\n" for _, oid in entries).encode()
    stream = BytesIO(git("cat-file", "--batch", data=requests))
    files = {}
    for path, oid in entries:
        header = stream.readline().decode().split()
        if len(header) != 3 or header[:2] != [oid, "blob"]:
            raise ValueError(f"{path}: could not load committed source")

        size = int(header[2])
        source = stream.read(size)
        if len(source) != size or stream.read(1) != b"\n":
            raise ValueError(f"{path}: incomplete committed source")

        files[path] = source.decode("utf-8-sig").replace("\r\n", "\n")

    return files


def working_paths():
    names = git("ls-files", "-z", "--cached", "--others", "--exclude-standard")
    return sorted(set(filter(None, names.decode().split("\0"))))


def candidate_paths(revision):
    if revision:
        names = git("ls-tree", "-r", "--name-only", "-z", "--full-tree", revision)
        return filter(None, names.decode().split("\0"))

    return (path for path in working_paths() if (ROOT / path).exists())


def files_at(revision=None):
    if revision:
        return committed_files(revision)

    files = {}
    for path in working_paths():
        item = ROOT / path
        if tracked_sources(path):
            if item.is_symlink():
                raise ValueError(f"{path}: source symlinks require an explicit policy")

            if item.is_file():
                files[path] = item.read_text(encoding="utf-8-sig")

    return files


def measure(files, policy):
    findings = []
    advise = []
    functions = []
    errors = []
    for path, source in files.items():
        try:
            ceiling, callables, preferred = analyze(path, source)
        except (SyntaxError, ValueError, yaml.YAMLError) as error:
            errors.append(f"{path}: {error}")
            continue

        findings.extend(ceiling)
        advise.extend(preferred)
        functions.extend((path, function) for function in callables)

    if errors:
        raise ValueError("\n".join(errors))

    findings.extend(duplicates(functions))
    findings.extend(architecture(files, policy))
    return findings, advise


def unique_object(pairs):
    record = {}
    for key, value in pairs:
        if key in record:
            raise ValueError(f"duplicate register field or identity {key!r}")

        record[key] = value

    return record


def read_register(path, revision=None, exceptions=False):
    data = git("show", f"{revision}:{path}") if revision else (ROOT / path).read_bytes()
    register = json.loads(data, object_pairs_hook=unique_object)
    validate_register(register, exceptions)
    return register


def migrate_register(register, paths):
    relocated = {}
    for key, entry in register.items():
        rule, path, subject = json.loads(key)
        target = json.dumps(
            [rule, paths.get(path, path), paths.get(subject, subject)],
            ensure_ascii=False,
        )
        if target in relocated:
            raise ValueError(f"duplicate migrated register identity {target}")

        relocated[target] = entry

    return relocated


def trusted_registers(revision):
    if git("ls-tree", "--full-tree", revision, "--", REGISTER):
        return read_register(REGISTER, revision), read_register(
            EXCEPTIONS, revision, exceptions=True
        )

    old_baseline, old_exceptions = PRE_CPP04_REGISTERS
    if git("ls-tree", "--full-tree", revision, "--", old_baseline):
        return read_register(old_baseline, revision), read_register(
            old_exceptions, revision, exceptions=True
        )

    migration = Path(__file__).with_name("layout_path_migration.json")
    paths = json.loads(migration.read_text(encoding="utf-8"))
    if len(set(paths.values())) != len(paths):
        raise ValueError("layout migration must map paths one-to-one")

    baseline = read_register("python/engineering_baseline.json", revision)
    approvals = read_register(
        "python/engineering_exceptions.json", revision, exceptions=True
    )
    return migrate_register(baseline, paths), migrate_register(approvals, paths)


def trusted_state(base, policy):
    full_base = git("rev-parse", "--verify", f"{base}^{{commit}}").decode().strip()
    if full_base == BOOTSTRAP:
        findings, _ = measure(files_at(full_base), policy)
        return (
            {key: {"value": value} for key, value in observed(findings).items()},
            {},
            set(),
        )

    baseline, approvals = trusted_registers(full_base)
    return (
        baseline,
        approvals,
        set(approvals) & set(observed(measure(files_at(full_base), policy)[0]))
        if approvals
        else set(),
    )


def run(args):
    policy = architecture_policy()
    files = files_at(args.revision)
    findings, advisories = measure(files, policy)
    findings.extend(source_layout(candidate_paths(args.revision), policy))
    if args.inventory:
        entries = {}
        for finding in sorted(findings, key=lambda item: (item.key, item.line)):
            entries.setdefault(finding.key, {"line": finding.line, "value": 0})
            entries[finding.key]["value"] += finding.value

        print(json.dumps(entries, indent=2, ensure_ascii=False))
        return 0

    error_issues = list(production_issues(files))
    for message in error_issues:
        print(f"explicit errors: {message}", file=sys.stderr)

    baseline, trusted, base_active = trusted_state(args.base, policy)
    candidate = read_register(REGISTER, args.revision)
    exceptions = read_register(EXCEPTIONS, args.revision, exceptions=True)
    today = datetime.now(UTC).date()
    effective = {
        key: entry for key, entry in trusted.items() if exceptions.get(key) == entry
    }
    issues = compare(findings, baseline, candidate, effective, args.release, today)
    issues.extend(
        approval_issues(
            exceptions, trusted, base_active, observed(findings), today, args.release
        )
    )
    by_key = {finding.key: finding for finding in reversed(findings)}
    grandfathered = observed(findings).keys() & baseline.keys()
    for item in sorted(
        advisories, key=lambda finding: (finding.path, finding.line, finding.rule)
    ):
        print(f"advisory: {item.diagnostic()}")

    for disposition, key in issues:
        subject = by_key.get(key)
        if subject:
            print(f"{disposition}: {subject.diagnostic()}", file=sys.stderr)
        else:
            print(f"{disposition}: {key}", file=sys.stderr)

    print(
        f"{len(files)} files, {len(advisories)} advisories, {len(grandfathered)} legacy identities, "
        f"{len(exceptions)} exception records, {len(issues) + len(error_issues)} blocking findings"
    )
    return int(bool(issues or error_issues))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", default="origin/main", help="trusted main commit")
    parser.add_argument(
        "--revision", help="measure a committed candidate instead of the working tree"
    )
    parser.add_argument(
        "--inventory", action="store_true", help="print measured debt for review"
    )
    parser.add_argument(
        "--release", action="store_true", help="require zero debt and exceptions"
    )
    try:
        return run(parser.parse_args())
    except (
        OSError,
        ValueError,
        expat.ExpatError,
        subprocess.CalledProcessError,
    ) as error:
        print(f"engineering quality: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
