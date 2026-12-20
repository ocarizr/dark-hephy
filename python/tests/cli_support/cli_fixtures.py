"""Cli fixtures."""

import os
from pathlib import Path
import subprocess
import pytest


@pytest.fixture
def run(tmp_path):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)

    def invoke(*args, code=0, stderr=None):
        result = subprocess.run(
            [binary, *args], cwd=tmp_path, capture_output=True, text=True, timeout=15
        )
        assert result.returncode == code, (args, result.stdout, result.stderr)
        if stderr is not None:
            assert result.stderr == stderr

        return result.stdout

    return invoke


@pytest.fixture
def project(tmp_path, run):
    (tmp_path / "First Game.uproject").write_text("{}", encoding="utf-8")
    run("init")
    return tmp_path / "Build.dh"
