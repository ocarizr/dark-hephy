"""Inspect or stage a pinned Unreal Engine/ Git tree for an operator-managed import."""

import argparse
import hashlib
import json
import re
import subprocess
import sys
from dataclasses import dataclass
from io import BytesIO
from pathlib import Path, PureWindowsPath

REVISION = "3eff67728f3af055923319b71972e86b39cc77bd"
SCHEMA = "darkhephy-engine-import-v1"
MULTI_CHANGE_SCHEMA = "darkhephy-engine-import-v2"
DDC_SOURCE = "Source/Developer/DerivedDataCache/"
MODES = {"100644": "binary", "100755": "binary+x"}
FORBIDDEN = {"deriveddatacache", "intermediate", "saved", ".git", ".vs"}
REVIEWED_IGNORE_FOLDERS = {"binaries", "obj", "bin", "deriveddatacache"}
WINDOWS_INVALID = re.compile(r'[<>:"\\|?*#@%\x00-\x1f\x7f]')


@dataclass(frozen=True)
class Blob:
    path: str
    object_id: str
    mode: str
    size: int


def safe_parts(path):
    """Use the same spellings for Git blobs, the staging tree and depot files."""
    parts = path.split("/")
    if any(
        not part
        or part.endswith((".", " "))
        or PureWindowsPath(part).is_reserved()
        or WINDOWS_INVALID.search(part)
        for part in parts
    ):
        raise ValueError("Tracked engine tree contains an unsupported path spelling")

    return parts


def inventory(raw):
    blobs = []
    exclusions = {}
    spellings = {}
    for record in raw.split(b"\0"):
        if not record:
            continue

        metadata, _, path = record.partition(b"\t")
        mode, kind, object_id, size = metadata.decode("ascii").split()
        if not path.startswith(b"Engine/") or mode not in MODES or kind != "blob":
            raise ValueError(
                "Engine allowlist contains an unsupported Git object or file mode"
            )

        relative = path[len(b"Engine/") :].decode("utf-8")
        try:
            parts = safe_parts(relative)
        except ValueError:
            exclusions[relative] = "unsupported Windows or Perforce path"
            continue

        lowered = [part.casefold() for part in parts]
        if (
            FORBIDDEN.intersection(
                lowered[3:] if relative.startswith(DDC_SOURCE) else lowered
            )
            or any(part == ".env" or part.startswith(".env.") for part in lowered)
            or lowered[-1].endswith((".pfx", ".p12", ".key", ".ticket", ".tickets"))
        ):
            exclusions[relative] = "excluded generated or credential path"
            continue

        for index in range(1, len(parts) + 1):
            key = "/".join(lowered[:index])
            original = "/".join(parts[:index])
            if spellings.setdefault(key, original) != original:
                raise ValueError("Tracked engine tree mixes Windows case aliases")

        blobs.append(Blob(relative, object_id, mode, int(size)))

    if not blobs or len({blob.path for blob in blobs}) != len(blobs):
        raise ValueError("Engine allowlist is empty or has duplicate paths")

    return sorted(blobs, key=lambda blob: blob.path), exclusions


def git(repository, *arguments):
    return ["git", "--no-replace-objects", "-C", str(repository), *arguments]


def tracked_blobs(repository):
    actual = subprocess.check_output(
        git(repository, "rev-parse", "HEAD"), stderr=subprocess.DEVNULL
    )
    if actual.decode("ascii").strip() != REVISION:
        raise ValueError("Select the reviewed Unreal Git checkout at the pinned commit")

    data = subprocess.check_output(
        git(repository, "ls-tree", "-r", "-l", "-z", REVISION, "--", "Engine"),
        stderr=subprocess.DEVNULL,
    )
    return inventory(data)


def summarize(blobs):
    return {
        "revision": REVISION,
        "files": len(blobs),
        "bytes": sum(blob.size for blob in blobs),
        "executable_files": sum(blob.mode == "100755" for blob in blobs),
        "tracked_ignore_conflicts": sum(
            bool(
                REVIEWED_IGNORE_FOLDERS.intersection(
                    blob.path.casefold().split("/")[:-1]
                )
            )
            or blob.path.casefold().endswith((".sln", ".suo"))
            or blob.path.casefold().split("/")[-1] == "p4config.harbor"
            for blob in blobs
        ),
    }


def stream_blobs(repository, blobs, stage=None, attestation=None, change=None):
    with subprocess.Popen(
        git(repository, "cat-file", "--batch"),
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
    ) as process:
        try:
            for blob in blobs:
                process.stdin.write((blob.object_id + "\n").encode("ascii"))
                process.stdin.flush()
                expected = f"{blob.object_id} blob {blob.size}\n".encode("ascii")
                if process.stdout.readline() != expected:
                    raise ValueError(
                        "Git blob content disagrees with the reviewed tree"
                    )

                payload = process.stdout.read(blob.size)
                object_hash = hashlib.sha1(
                    f"blob {blob.size}\0".encode("ascii"), usedforsecurity=False
                )
                object_hash.update(payload)
                if (
                    len(payload) != blob.size
                    or process.stdout.read(1) != b"\n"
                    or object_hash.hexdigest() != blob.object_id
                ):
                    raise ValueError("Incomplete or corrupt Git blob")

                if payload.startswith(b"version https://git-lfs.github.com/spec/v1\n"):
                    raise ValueError(
                        "Tracked LFS pointer requires explicit dependency review"
                    )

                if stage:
                    path = stage / "Engine" / blob.path
                    path.parent.mkdir(parents=True, exist_ok=True)
                    with path.open("xb") as output:
                        output.write(payload)

                if attestation:
                    executable = "x" if blob.mode == "100755" else "-"
                    position = f"{change}\t" if change is not None else ""
                    row = f"{hashlib.sha256(payload).hexdigest()}\t{executable}\t{position}{blob.path}\n"
                    attestation.write(row.encode("utf-8"))
        finally:
            # A failed consumer may leave Git waiting for another request or writing a blob.
            process.stdin.close()
            if sys.exc_info()[0] is not None:
                process.kill()

        if process.wait() != 0:
            raise ValueError("Git could not read the complete reviewed engine tree")


def combine_attestation(
    repository, blobs, previous, previous_sha, endpoint, depot, change, destination
):
    """Bind restored first revisions to their own submitted change."""
    payload = previous.read_bytes()
    if hashlib.sha256(payload).hexdigest() != previous_sha:
        raise ValueError("Previous import attestation does not match the operator pin")

    schema, revision, port, scope, base, *rows = payload.decode("utf-8").splitlines()
    if (schema, revision, port, scope) != (SCHEMA, REVISION, endpoint, depot):
        raise ValueError("Previous import attestation belongs to a different snapshot")

    if not 0 < int(base) < change:
        raise ValueError("Previous import must precede the supplemental submission")

    by_path = {blob.path: blob for blob in blobs}
    combined = {}
    for row in rows:
        digest, executable, path = row.split("\t", 2)
        blob = by_path.pop(path, None)
        if (
            blob is None
            or executable != ("x" if blob.mode == "100755" else "-")
            or not re.fullmatch(r"[a-f0-9]{64}", digest)
        ):
            raise ValueError("Previous attestation differs from the pinned tree")

        combined[path] = f"{digest}\t{executable}\t{base}\t{path}"

    if not by_path or not all(path.startswith(DDC_SOURCE) for path in by_path):
        raise ValueError(
            "Only previously excluded pinned DerivedDataCache source can supplement this import"
        )

    with BytesIO() as restored:
        stream_blobs(repository, by_path.values(), attestation=restored, change=change)
        for row in restored.getvalue().decode("utf-8").splitlines():
            combined[row.split("\t", 3)[3]] = row

    with destination.open("x", encoding="utf-8", newline="\n") as manifest:
        manifest.write(
            f"{MULTI_CHANGE_SCHEMA}\n{REVISION}\n{endpoint}\n{depot}\n{change}\n"
        )
        for path in sorted(combined):
            manifest.write(combined[path] + "\n")


def private_destination(path, repository):
    resolved = path.resolve()
    if (
        resolved == repository
        or resolved.is_relative_to(repository)
        or resolved.is_relative_to(Path.cwd())
    ):
        raise ValueError(
            "Use an operator-owned private destination outside both Git checkouts"
        )

    return resolved


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repository", type=Path)
    output = parser.add_mutually_exclusive_group()
    output.add_argument("--stage", type=Path)
    output.add_argument("--attestation", type=Path)
    output.add_argument("--review-output", type=Path)
    parser.add_argument("--reviewed-exclusions", type=Path)
    parser.add_argument("--endpoint")
    parser.add_argument("--depot-engine")
    parser.add_argument("--change", type=int)
    parser.add_argument("--previous-attestation", type=Path)
    parser.add_argument("--previous-attestation-sha256")
    args = parser.parse_args()
    try:
        repository = args.repository.resolve(strict=True)
        blobs, exclusions = tracked_blobs(repository)
        if args.review_output:
            destination = private_destination(args.review_output, repository)
            with destination.open("x", encoding="utf-8", newline="\n") as review:
                json.dump(exclusions, review, indent=2, sort_keys=True)
                review.write("\n")

        if (args.stage or args.attestation) and exclusions:
            if not args.reviewed_exclusions:
                raise ValueError(
                    "Filenames requiring exclusions need an operator's private review"
                )

            approved = private_destination(args.reviewed_exclusions, repository)
            if json.loads(approved.read_text(encoding="utf-8")) != exclusions:
                raise ValueError("Reviewed exclusions differ from the pinned tree")

        if args.stage:
            stage = private_destination(args.stage, repository)
            stage.mkdir()
            stream_blobs(repository, blobs, stage=stage)
            with (stage / "p4-import-types.tsv").open(
                "x", encoding="utf-8", newline="\n"
            ) as types:
                for blob in blobs:
                    types.write(f"{MODES[blob.mode]}\tEngine/{blob.path}\n")

        if (args.previous_attestation or args.previous_attestation_sha256) and (
            not args.attestation
            or not args.previous_attestation
            or not args.previous_attestation_sha256
        ):
            parser.error(
                "supplemental attestation requires the previous manifest and its operator pin"
            )

        if args.attestation:
            if (
                not args.endpoint
                or not re.fullmatch(r"[a-zA-Z0-9.:_\[\]-]+", args.endpoint)
                or not args.depot_engine
                or not re.fullmatch(r"//[a-zA-Z0-9/_.-]+/Engine/", args.depot_engine)
                or not args.change
                or args.change <= 0
            ):
                parser.error(
                    "attestation requires --endpoint, --depot-engine and the observed --change"
                )

            destination = private_destination(args.attestation, repository)
            if args.previous_attestation:
                combine_attestation(
                    repository,
                    blobs,
                    private_destination(args.previous_attestation, repository),
                    args.previous_attestation_sha256,
                    args.endpoint,
                    args.depot_engine,
                    args.change,
                    destination,
                )
            else:
                with destination.open("xb") as manifest:
                    header = f"{SCHEMA}\n{REVISION}\n{args.endpoint}\n{args.depot_engine}\n{args.change}\n"
                    manifest.write(header.encode("utf-8"))
                    stream_blobs(repository, blobs, attestation=manifest)

        print(
            json.dumps(
                {**summarize(blobs), "review_required": len(exclusions)}, sort_keys=True
            )
        )
    except (OSError, ValueError, subprocess.SubprocessError):
        print(
            "Engine import preparation failed. Check the pinned tree, path policy and private destination.",
            file=sys.stderr,
        )
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
