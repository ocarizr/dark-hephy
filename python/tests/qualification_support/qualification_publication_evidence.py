"""Qualification publication evidence."""

import ctypes
import hashlib
import json
import os
from pathlib import Path
import sys
from qualification_support.qualification_prerequisites import require, require_path


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def source_digests(directory):
    return {
        path.relative_to(directory).as_posix(): sha256(path)
        for path in directory.rglob("*")
        if path.is_file()
    }


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def qualification_share():
    require(sys.platform == "win32", "The mounted qualification requires Windows")
    require(
        Path(os.environ.get("DARKHEPHY_QA_TEST_SHARE", "")).is_absolute(),
        "Set DARKHEPHY_QA_TEST_SHARE to an existing absolute QA test root",
    )
    resolved = require_path(
        "DARKHEPHY_QA_TEST_SHARE", "an authorized mounted QA test root", directory=True
    )
    share = Path(os.environ["DARKHEPHY_QA_TEST_SHARE"])
    get_drive_type = ctypes.windll.kernel32.GetDriveTypeW
    get_drive_type.argtypes = [ctypes.c_wchar_p]
    get_drive_type.restype = ctypes.c_uint
    require(
        get_drive_type(share.anchor) == get_drive_type(resolved.anchor) == 4,
        "DARKHEPHY_QA_TEST_SHARE must be a mapped remote drive or UNC share",
    )
    return share


def committed_drop(store, staged_digests, product_type, identity=None):
    (drop,) = [path for path in store.iterdir() if (path / "receipt.json").is_file()]

    verify_committed_drop(drop, staged_digests, product_type, identity)
    return drop


def verify_committed_drop(drop, staged_digests, product_type, identity=None):
    receipt = read_json(drop / "receipt.json")
    manifest = receipt["manifest"]
    key = hashlib.sha256(
        json.dumps(manifest, separators=(",", ":"), ensure_ascii=False).encode()
    ).hexdigest()
    assert receipt == {"key": key, "manifest": manifest}
    assert drop.name == key
    assert manifest["schema"] == (2 if identity else 1)
    assert manifest.get("identity") == identity
    assert manifest["type"] == product_type
    assert manifest["store"] == "qa"
    entries = manifest["files"]
    files = {entry["path"]: entry for entry in entries}
    assert [entry["path"] for entry in entries] == sorted(files)
    assert {name: entry["sha256"] for name, entry in files.items()} == staged_digests
    assert source_digests(drop / "files") == staged_digests
    assert all(
        (drop / "files" / name).stat().st_size == entry["bytes"]
        for name, entry in files.items()
    )
    return receipt
