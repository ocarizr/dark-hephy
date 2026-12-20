"""Read the native ZIP fixtures with Python's independent standard ZIP reader."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from zipfile import ZIP_STORED, ZipFile

import pytest

from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)


def artifact_test_runner(suite_name="artifacts_test.dll"):
    require(
        sys.platform == "win32",
        "The ZIP interoperability qualification requires Windows",
    )
    vstest = require_path("DARKHEPHY_QUALIFY_VSTEST", "the native MSTest console")
    binary = require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    suite = binary.with_name(suite_name)
    require(suite.is_file(), f"Build the native MSTest suite at {suite}")
    return vstest, suite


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
    if variable != "DARKHEPHY_TEST_ZIP_OUTPUT":
        require_request(
            os.environ.get("DARKHEPHY_QUALIFY_ZIP64"),
            "Set DARKHEPHY_QUALIFY_ZIP64 for the live ZIP64 cases",
        )
    else:
        require_request(
            os.environ.get("DARKHEPHY_QUALIFY_VSTEST"),
            "Set DARKHEPHY_QUALIFY_VSTEST for ZIP interoperability",
        )

    vstest, suite = artifact_test_runner()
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


def test_published_zip_and_receipt_readback(tmp_path):
    require_request(
        os.environ.get("DARKHEPHY_QUALIFY_VSTEST"),
        "Set DARKHEPHY_QUALIFY_VSTEST for the native archive fixture",
    )
    vstest, suite = artifact_test_runner("directory_test.dll")
    store = tmp_path / "store"
    result = subprocess.run(
        [
            vstest,
            str(suite),
            "/TestCaseFilter:Name=PublishesArchiveToDirectory",
            "/Platform:x64",
        ],
        env={**os.environ, "DARKHEPHY_TEST_ARCHIVE_STORE": str(store)},
        capture_output=True,
        text=True,
        timeout=60,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    latest = json.loads((store / "latest.json").read_bytes())
    receipt_path = store / latest["receipt"]
    receipt = json.loads(receipt_path.read_bytes())
    assert latest["key"] == receipt["key"] == receipt_path.parent.name
    manifest_bytes = receipt_path.with_name("manifest.json").read_bytes()
    assert hashlib.sha256(manifest_bytes).hexdigest() == receipt["manifest_sha256"]
    assert hashlib.sha256(manifest_bytes.rstrip(b"\n")).hexdigest() == latest["key"]
    with receipt_path.with_name(receipt["archive"]["path"]).open("rb") as archive:
        assert (
            hashlib.file_digest(archive, "sha256").hexdigest()
            == receipt["archive"]["sha256"]
        )
        assert archive.tell() == receipt["archive"]["bytes"]
        with ZipFile(archive) as zipped:
            inventory = json.loads(manifest_bytes)["files"]
            assert zipped.namelist() == [item["path"] for item in inventory]
            for item in inventory:
                data = zipped.read(item["path"])
                assert len(data) == item["bytes"]
                assert hashlib.sha256(data).hexdigest() == item["sha256"]


def test_archive_publication_recovers_after_test_host_exit(tmp_path):
    require_request(
        os.environ.get("DARKHEPHY_QUALIFY_VSTEST"),
        "Set DARKHEPHY_QUALIFY_VSTEST for the native archive fixture",
    )
    vstest, suite = artifact_test_runner("directory_test.dll")
    stage = tmp_path / "stage"
    stage.mkdir()
    megabyte = 1024 * 1024
    (stage / "artifact.pak").write_bytes(b"x" * (3 * megabyte))
    command = [
        vstest,
        str(suite),
        "/TestCaseFilter:Name=ArchiveInterruptionWorker",
        "/Platform:x64",
    ]
    env = {**os.environ, "DARKHEPHY_TEST_ARCHIVE_INTERRUPTION": str(tmp_path)}
    interrupted = subprocess.run(command, env=env, capture_output=True, timeout=60)
    assert interrupted.returncode != 0
    store = tmp_path / "store"
    assert not (store / "latest.json").exists()
    assert not list((store / "builds").iterdir())
    staging = store / ".darkhephy-staging-v1"
    (partial,) = staging.glob("*/drop/*.zip")
    assert partial.stat().st_size == megabyte
    assert not partial.with_name("receipt.json").exists()

    # A fresh CLI run re-exports from the still-owned stage before reconciling.
    (tmp_path / "retry").touch()
    (previous_export,) = (tmp_path / "exports").glob("*.zip")
    previous_export.rename(previous_export.with_suffix(".previous"))
    retry = subprocess.run(command, env=env, capture_output=True, text=True, timeout=60)
    assert retry.returncode == 0, retry.stdout + retry.stderr
    assert sorted(entry.name for entry in staging.iterdir()) == [".owner-v1"]
    (archive,) = (store / "builds").glob("*/*.zip")
    with ZipFile(archive) as published:
        assert published.read("artifact.pak") == (stage / "artifact.pak").read_bytes()

    assert (store / "latest.json").is_file()


def test_ugs_editor_bundle_matches_its_receipt():
    require_request(
        os.environ.get("DARKHEPHY_UGS_RECEIPT"), "Set DARKHEPHY_UGS_RECEIPT to opt in"
    )
    receipt_path = require_path(
        "DARKHEPHY_UGS_RECEIPT", "a production editor-bundle.json"
    )
    receipt = json.loads(receipt_path.read_bytes())
    assert receipt["product"] == "editor_bundle" and receipt["format"] == "ugs"
    archive_info = receipt["archive"]
    archive_path = receipt_path.parent / "exports" / archive_info["name"]
    assert archive_path.stat().st_size == archive_info["bytes"]
    with archive_path.open("rb") as archive_file:
        assert (
            hashlib.file_digest(archive_file, "sha256").hexdigest()
            == archive_info["sha256"]
        )

    with ZipFile(archive_path) as archive:
        names = archive.namelist()
        assert names == [item["path"] for item in receipt["files"]]
        name_set = set(names)
        assert len(names) == len({name.casefold() for name in names})
        assert "Engine/Build/PrecompiledBinaries.txt" in names
        assert "Engine/Binaries/Win64/UnrealEditor.uclasses" in names
        assert "Engine/Binaries/DotNET/SwarmAgent.exe" in names
        assert "Engine/Binaries/DotNET/Ionic.Zip.Reduced.dll" in names
        assert any(
            name.startswith("Engine/Binaries/ThirdParty/DotNet/")
            and name.endswith("/win-x64/dotnet.exe")
            for name in names
        )
        assert "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll" in names
        for executable in (
            "UnrealEditor",
            "ShaderCompileWorker",
            "XGEControlWorker",
            "UnrealLightmass",
            "InterchangeWorker",
            "UnrealPak",
            "UnrealInsights",
            "UnrealTraceServer",
            "CrashReportClient-Win64-Development",
            "CrashReportClientEditor-Win64-Development",
            "zen",
            "zenserver",
        ):
            assert f"Engine/Binaries/Win64/{executable}.exe" in names

        python_plugin = "Engine/Plugins/Experimental/PythonScriptPlugin/"
        python_descriptor = (
            "$(EngineDir)/"
            + python_plugin.removeprefix("Engine/")
            + "PythonScriptPlugin.uplugin"
        )
        if any(
            dependency["Path"] == python_descriptor
            for name in names
            if name.endswith(".target")
            for dependency in json.loads(archive.read(name)).get(
                "RuntimeDependencies", []
            )
        ):
            assert (
                python_plugin + "Content/Python/_unreal_content_lifecycle.py"
                in name_set
            )

        verify_ugs_receipt_members(archive, receipt, name_set)


def verify_ugs_receipt_members(archive, receipt, name_set):
    editor = json.loads(archive.read("Engine/Binaries/Win64/UnrealEditor.version"))
    code = receipt["editor_code_changelist"]
    assert editor["Changelist"] == editor["CompatibleChangelist"] == code
    engine = json.loads(archive.read("Engine/Build/Build.version"))
    assert engine["Changelist"] == engine["CompatibleChangelist"] == code
    modules = set()
    for item in receipt["files"]:
        name = item["path"]
        path = Path(name)
        assert not path.is_absolute() and ".." not in path.parts and "\\" not in name
        assert path.suffix.lower() not in {
            ".pdb",
            ".ipdb",
            ".iobj",
            ".map",
            ".objpaths",
            ".dbg",
            ".sym",
            ".obj",
            ".ilk",
        }
        assert {part.casefold() for part in path.parts}.isdisjoint(
            {"source", "saved", "deriveddatacache", "symbols", ".git"}
        )
        info = archive.getinfo(name)
        assert info.file_size == item["bytes"]
        with archive.open(info) as entry:
            assert hashlib.file_digest(entry, "sha256").hexdigest() == item["sha256"]

        if path.suffix.lower() == ".pem":
            pem = archive.read(name)
            assert b"-----BEGIN CERTIFICATE-----" in pem
            assert b"PRIVATE KEY-----" not in pem

        if name.endswith("/UnrealEditor.modules"):
            manifest = json.loads(archive.read(name))
            assert manifest["BuildId"] == editor["BuildId"]
            for module, binary in manifest["Modules"].items():
                modules.add(module)
                assert name.rpartition("/")[0] + "/" + binary in name_set

            classes_name = name.removesuffix(".modules") + ".uclasses"
            if classes_name in name_set:
                classes = json.loads(archive.read(classes_name))
                assert classes["BuildId"] == manifest["BuildId"]

    expected = os.environ.get("DARKHEPHY_UGS_MODULES", "").split()
    assert modules and modules.issuperset(expected)
