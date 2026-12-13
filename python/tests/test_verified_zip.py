"""Read the native ZIP fixtures with Python's independent standard ZIP reader."""

import hashlib
import os
from pathlib import Path
import subprocess
import sys
from zipfile import ZIP_STORED, ZipFile

import pytest


@pytest.mark.parametrize(
    ("variable", "test"),
    [
        (
            "DARKHEPHY_TEST_ZIP_OUTPUT",
            "ExportsStoredZipWithExactInventoryAndStableIdentity",
        ),
        (
            "DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT",
            "ExportsZip64AtTheFileSizeAndOffsetSentinels",
        ),
        ("DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT", "ExportsZip64AtTheEntryCountSentinel"),
    ],
    ids=["small", "zip64-size-and-offset", "zip64-count"],
)
def test_ms_test_archive_interoperates_with_standard_zip_reader(
    tmp_path, variable, test
):
    vstest = os.environ.get("DARKHEPHY_QUALIFY_VSTEST")
    if sys.platform != "win32" or not vstest:
        pytest.skip("Set DARKHEPHY_QUALIFY_VSTEST to the native MSTest console")

    if variable != "DARKHEPHY_TEST_ZIP_OUTPUT" and not os.environ.get(
        "DARKHEPHY_QUALIFY_ZIP64"
    ):
        pytest.skip("Set DARKHEPHY_QUALIFY_ZIP64 for real ZIP64 file and count tests")

    suite = (
        Path(os.environ["DARKHEPHY_BINARY"])
        .resolve(strict=True)
        .with_name("artifacts_test.dll")
    )
    output = tmp_path / "exports"
    result = subprocess.run(
        [vstest, str(suite), f"/TestCaseFilter:Name={test}", "/Platform:x64"],
        env={**os.environ, variable: str(output)},
        capture_output=True,
        text=True,
        timeout=600,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    (archive,) = output.glob("*.zip")
    with ZipFile(archive) as exported:
        entries = exported.infolist()
        names = exported.namelist()
        assert names == sorted(set(names))
        assert all(entry.compress_type == ZIP_STORED for entry in entries)
        assert exported.read("game/artifact.pak") == b"abc"
        if variable == "DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT":
            expected_size = (1 << 32) - 1
            boundary = exported.getinfo("boundary.bin")
            assert boundary.file_size == expected_size
            assert boundary.extract_version == 45
            assert exported.getinfo("game/artifact.pak").header_offset > expected_size
            expected = hashlib.sha256(b"start")
            zeros = bytes(1024 * 1024)
            whole, tail = divmod(expected_size - 5, len(zeros))
            for _ in range(whole):
                expected.update(zeros)

            expected.update(zeros[:tail])
            with exported.open(boundary) as stream:
                assert (
                    hashlib.file_digest(stream, "sha256").digest() == expected.digest()
                )
        elif variable == "DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT":
            assert len(entries) == (1 << 16) - 1
            assert sum(entry.file_size for entry in entries) == 3
            assert exported.testzip() is None
            # The end/locator signatures are present even though every member fits ZIP32.
            with archive.open("rb") as stream:
                stream.seek(-42, os.SEEK_END)
                assert stream.read(4) == b"PK\x06\x07"
        else:
            assert names == ["game/artifact.pak", "game/\u00e9/empty"]
            assert exported.read(names[1]) == b""
            assert exported.testzip() is None
