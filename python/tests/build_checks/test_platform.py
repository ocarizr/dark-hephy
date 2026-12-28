"""Offline native platform checks on every CLI host."""

import os
from pathlib import Path
import subprocess
import time
import unicodedata

import pytest


@pytest.mark.parametrize(
    "mode",
    [
        "isolation",
        "failures",
        "cancellation",
        "timeout",
        pytest.param(
            "completion",
            marks=pytest.mark.skipif(
                os.name != "nt", reason="exercises Windows job completion"
            ),
        ),
        "files",
    ],
)
def test_platform_service(mode, tmp_path, monkeypatch):
    binary = os.environ.get("DARKHEPHY_BINARY")
    if not binary:
        pytest.skip("DARKHEPHY_BINARY is needed for the native platform fixture")

    cli = Path(binary).resolve(strict=True)
    fixture = cli.with_name(f"platform_fixture{cli.suffix}")
    root = tmp_path / "space é"
    root.mkdir()
    monkeypatch.setenv("DARKHEPHY_PLATFORM_TEST", "parent")
    subprocess.run([fixture, mode, root], check=True, timeout=12)
    if mode == "isolation":
        for log, environment in [
            ("override.log", "child"),
            ("inherited.log", "parent"),
        ]:
            lines = (root / log).read_text(encoding="utf-8").splitlines()
            assert lines[0] == environment
            assert unicodedata.normalize("NFC", lines[1]) == root.name
            assert lines[2:] == [
                "0:",
                "3:a b",
                '12:quoted"value',
                "10:trailing \\",
                "2:é",
                "stderr",
            ]

    if mode in {"cancellation", "timeout"}:
        assert (root / "descendant-started.txt").is_file()
        time.sleep(2.5)
        assert not (root / "escaped.txt").exists()
