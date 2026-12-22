"""Run Release CLI qualification and retain private readback evidence."""

import argparse
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
import shutil
import ssl
import subprocess
from urllib.error import HTTPError
from urllib.request import Request, urlopen
from zipfile import ZIP_STORED, ZipFile

from qualification_service import BLOCK, CHANNEL

EXAMPLE = (
    Path(__file__).resolve().parents[3] / "examples/artifact-qualification/Build.dh"
)
ENDPOINT = "https://localhost:18443"
DEFINITION = "Publication.dh"
EXPECTED_VERSION = (5, 9, 0, 61469031)
DEPLOYED_WORKER = "artifact_qualification_worker.py"
STORES = {
    "multipart": ("post", "qualified", 4),
    "json": ("put", "qualified", 5),
    "retry": ("put", "qualified", 6),
    "raw": ("put", "default_name", 2),
    "bad": ("put", "bad_confirmation", 2),
}


def read_json(path):
    return json.loads(path.read_bytes())


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def make_profile(work, operator, python, mapped, unc):
    work.joinpath(DEFINITION).write_text(
        EXAMPLE.read_text(encoding="utf-8")
        .replace("X:/qualification/copy", mapped + "/copy")
        .replace("//server/qa/qualification/move", unc + "/move"),
        encoding="utf-8",
    )
    tooling = Path(__file__).resolve().parents[2]
    worker = "secret_worker.py"
    shutil.copyfile(tooling / "worker" / worker, operator / worker)
    shutil.copyfile(
        Path(__file__).with_name("directory_worker.py"), operator / DEPLOYED_WORKER
    )

    stores = {"mapped": {"allowedRoot": mapped}, "unc": {"allowedRoot": unc}}
    grants = {}
    for name, (method, workflow, step) in STORES.items():
        ledger = operator / name
        ledger.mkdir()
        alias = name + "_token"
        route = "bad-confirmation" if name == "bad" else name
        stores["studio_" + name] = {
            "endpoint": ENDPOINT + "/" + route,
            "method": method,
            "headers": {"x-artifact-channel": CHANNEL},
            "authorization": alias,
            "receiptRoot": ledger.as_posix(),
            "idempotency": True,
        }
        grants[alias] = {
            "definition": (work / DEFINITION).as_posix(),
            "workflow": workflow,
            "step": str(step),
            "scope": "harbor-qualification",
            "identifier": "upload-token",
            "version": "0123456789abcdef0123456789abcdef",
            "consumer": "http",
        }

    return {
        "schema": 1,
        "effects": ["read", "write_scratch", "publish", "read_secret"],
        "stores": stores,
        "secretAccess": {
            "python": python.as_posix(),
            "worker": (operator / DEPLOYED_WORKER).as_posix(),
            "stores": {"fixture": {"provider": "azure_key_vault", "grants": grants}},
        },
    }


def cli(args, profile, workflow, command, label, expected=0):
    switches = ["--out", str(args.work / label)] if command == "run" else ["--json"]
    log = args.operator / (label + ".log")
    with log.open("wb") as stream:
        result = subprocess.run(
            [
                args.binary,
                command,
                workflow,
                "--engine",
                args.engine,
                "--file",
                DEFINITION,
                "--input",
                "build_number=42",
                "--input",
                "candidate=true",
                *switches,
            ],
            cwd=args.work,
            env={**os.environ, "DARKHEPHY_PROFILE": str(profile)},
            stdin=subprocess.DEVNULL,
            stdout=stream,
            stderr=subprocess.STDOUT,
            timeout=3600,
        )

    if result.returncode != expected:
        raise RuntimeError(f"{label} returned {result.returncode}. See {log}")

    return log


def signature(path):
    with path.open("rb") as stream:
        digest = file_digest(stream, "sha256")
        return {"bytes": stream.tell(), "sha256": digest.hexdigest()}


def verify_stage(stage, files):
    paths = {
        path.relative_to(stage).as_posix()
        for path in stage.rglob("*")
        if path.is_file()
    }
    assert paths == {item["path"] for item in files}
    for item in files:
        measured = signature(stage / item["path"])
        assert measured == {field: item[field] for field in measured}


def verify_zip(path, files):
    with ZipFile(path) as archive:
        assert archive.namelist() == [item["path"] for item in files]
        for expected in files:
            entry = archive.getinfo(expected["path"])
            assert entry.compress_type == ZIP_STORED
            assert entry.file_size == expected["bytes"]
            with archive.open(entry) as stream:
                assert file_digest(stream, "sha256").hexdigest() == expected["sha256"]


def verify_share(root, latest, name):
    (receipt_path,) = root.glob("builds/*/receipt.json")
    receipt = read_json(receipt_path)
    manifest = receipt_path.with_name("manifest.json").read_bytes()
    assert sha256(manifest).hexdigest() == receipt["manifest_sha256"]
    assert sha256(manifest.rstrip(b"\n")).hexdigest() == receipt_path.parent.name
    assert receipt_path.parent.name == receipt["key"]
    if latest:
        pointer = read_json(root / "latest.json")
        assert root / pointer["receipt"] == receipt_path
        assert pointer["key"] == receipt["key"]
    else:
        assert not (root / "latest.json").exists()

    assert receipt["archive"]["path"] == name
    archive = receipt_path.with_name(name)
    measured = signature(archive)
    assert measured == {key: receipt["archive"][key] for key in measured}
    files = json.loads(manifest)["files"]
    verify_zip(archive, files)
    return measured, files


def verify_http(operator, name, expected_name, metadata, archive_signature, files):
    (receipt_path,) = (operator / name).glob("*.json")
    receipt = read_json(receipt_path)
    key = receipt_path.stem
    token = (operator / "token.txt").read_text(encoding="ascii").strip()
    context = ssl.create_default_context(cafile=str(operator / "cert.pem"))
    headers = {"Authorization": "Bearer " + token}
    with urlopen(
        Request(f"{ENDPOINT}/record/{key}", headers=headers),
        context=context,
        timeout=60,
    ) as response:
        record = json.load(response)

    assert record["filename"] == expected_name
    assert json.dumps(record["metadata"], sort_keys=True) == json.dumps(
        metadata, sort_keys=True
    )
    assert record["route"] == "/" + name
    assert record["method"] == STORES[name][0].upper()
    download = operator / "readback.zip"
    try:
        with (
            urlopen(
                Request(f"{ENDPOINT}/download/{key}", headers=headers),
                context=context,
                timeout=60,
            ) as response,
            download.open("xb") as stream,
        ):
            shutil.copyfileobj(response, stream, BLOCK)

        measured = signature(download)
        assert measured == {field: receipt["archive"][field] for field in measured}
        assert measured == {field: record[field] for field in measured}
        assert measured == archive_signature
        verify_zip(download, files)
    finally:
        download.unlink(missing_ok=True)


def verify_http_rejection(operator, key):
    token = (operator / "token.txt").read_text(encoding="ascii").strip()
    context = ssl.create_default_context(cafile=str(operator / "cert.pem"))
    for request, expected in (
        (Request(f"{ENDPOINT}/download/{key}"), 401),
        (
            Request(
                f"{ENDPOINT}/retry",
                method="PUT",
                data=b"conflicting bytes",
                headers={
                    "Authorization": "Bearer " + token,
                    "Idempotency-Key": key,
                    "X-Artifact-Channel": CHANNEL,
                    "Content-Type": "application/zip",
                    "Content-Disposition": 'attachment; filename="conflict.zip"',
                },
            ),
            409,
        ),
    ):
        try:
            with urlopen(request, context=context, timeout=60):
                raise AssertionError(f"request should fail with {expected}")
        except HTTPError as error:
            with error:
                assert error.code == expected


def export_evidence(log):
    for line in log.read_text(encoding="utf-8").splitlines():
        if line.startswith('{"action":"export_zip"'):
            result = json.loads(line)
            return {field: result[field] for field in ("bytes", "sha256")}

    raise AssertionError("strict package never exported a ZIP")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("binary", "engine", "work", "operator", "secret-python"):
        parser.add_argument("--" + name, required=True, type=Path)

    parser.add_argument("--mapped", required=True)
    parser.add_argument("--unc", required=True)
    parser.add_argument(
        "--workflow",
        choices=("qualified", "default_name", "bad_confirmation"),
        default="qualified",
    )
    parser.add_argument("--existing-profile", action="store_true")
    parser.add_argument("--readback-only", action="store_true")
    args = parser.parse_args()
    if args.operator.resolve().is_relative_to(args.work.resolve()):
        parser.error("--operator must be outside --work")

    version = read_json(args.engine / "Engine/Build/Build.version")
    fields = ("MajorVersion", "MinorVersion", "PatchVersion", "Changelist")
    assert tuple(version[field] for field in fields) == EXPECTED_VERSION
    assert (args.engine / "Engine/Build/InstalledBuild.txt").is_file()
    assert (args.work / "p/Content/Maps/Requested.umap").is_file()
    profile = args.operator / "profile.json"
    if not (args.existing_profile or args.readback_only):
        data = make_profile(
            args.work, args.operator, args.secret_python, args.mapped, args.unc
        )
        write_json(profile, data)

    name = args.workflow
    if not args.readback_only:
        for command in ("plan", "doctor"):
            cli(args, profile, name, command, f"{name}-{command}")

        if name == "qualified":
            denied = read_json(profile)
            denied["stores"]["studio_json"]["headers"]["x-artifact-channel"] = "denied"
            denied_profile = args.operator / "denied-profile.json"
            write_json(denied_profile, denied)
            rejected = cli(
                args, denied_profile, name, "plan", "denied-grant", expected=2
            )
            assert "denies HTTP publication" in rejected.read_text(encoding="utf-8")

    if name == "bad_confirmation":
        log = args.operator / (name + ".log")
        if not args.readback_only:
            cli(args, profile, name, "run", name, expected=3)

        diagnostic = "HTTP response did not confirm the verified ZIP digest and size"
        assert diagnostic in log.read_text(encoding="utf-8")
        ledger = args.operator / "bad"
        assert len(list(ledger.glob("*.blocked"))) == 1
        assert not list(ledger.glob("*.json"))
        return

    log = args.operator / (name + ".log")
    if not args.readback_only:
        cli(args, profile, name, "run", name)

    if name == "default_name":
        verify_default_name(args, name)
        return

    verify_qualified_readback(args, name, log)


def verify_default_name(args, name):
    (archive,) = (args.work / name).rglob("exports/*.zip")
    assert archive.name == "HarborGame-Win64-Shipping.zip"
    with ZipFile(archive) as zipped:
        files = []
        for entry in zipped.infolist():
            with zipped.open(entry) as stream:
                files.append(
                    {
                        "path": entry.filename,
                        "bytes": entry.file_size,
                        "sha256": file_digest(stream, "sha256").hexdigest(),
                    }
                )

    verify_stage(args.work / name / "step-1/stage", files)
    verify_http(args.operator, "raw", archive.name, {}, signature(archive), files)


def verify_qualified_readback(args, name, log):
    filename = "HarborGame-Win64-Shipping-42.zip"
    copy = verify_share(Path(args.mapped) / "copy", True, filename)
    moved = verify_share(Path(args.unc) / "move", False, filename)
    assert copy == moved
    assert copy[0] == export_evidence(log)
    verify_stage(args.work / name / "step-1/stage", copy[1])
    (retry_receipt,) = (args.operator / "retry").glob("*.json")
    verify_http_rejection(args.operator, retry_receipt.stem)
    assert not list((args.work / name).rglob("exports/*.zip"))
    for route, metadata in (
        (
            "multipart",
            {
                "project": "HarborGame",
                "platform": "Win64",
                "configuration": "Shipping",
                "build": 42,
                "candidate": True,
            },
        ),
        ("json", {"target": "HarborGame", "build": 42, "candidate": True}),
        ("retry", {}),
    ):
        verify_http(args.operator, route, filename, metadata, *copy)

    write_json(
        args.operator / "readback.json", {"archive": copy[0], "entries": len(copy[1])}
    )


if __name__ == "__main__":
    main()
