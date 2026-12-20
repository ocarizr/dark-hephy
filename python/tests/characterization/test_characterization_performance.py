"""Opt-in, Windows-only timing of controlled CLI fixtures for DIST-02."""

import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import subprocess
import time

import pytest

from characterization.test_characterization import (
    WINDOWS,
    build_variant_fixture as build_variant_fixture,
    capture as capture,
    preflight_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


class MemoryCounters(ctypes.Structure):
    _fields_ = [
        ("cb", wintypes.DWORD),
        ("fault_count", wintypes.DWORD),
        ("peak_working_set", ctypes.c_size_t),
        ("working_set", ctypes.c_size_t),
        ("peak_paged_pool", ctypes.c_size_t),
        ("paged_pool", ctypes.c_size_t),
        ("peak_nonpaged_pool", ctypes.c_size_t),
        ("nonpaged_pool", ctypes.c_size_t),
        ("pagefile", ctypes.c_size_t),
        ("peak_pagefile", ctypes.c_size_t),
    ]


def measure(binary, root, args):
    query = ctypes.WinDLL("psapi", use_last_error=True).GetProcessMemoryInfo
    query.argtypes = [wintypes.HANDLE, ctypes.POINTER(MemoryCounters), wintypes.DWORD]
    query.restype = wintypes.BOOL
    counters = MemoryCounters()
    counters.cb = ctypes.sizeof(counters)
    peak = 0
    with (root / "benchmark.log").open("wb") as log:
        start = time.perf_counter()
        with subprocess.Popen(
            [binary, *args],
            cwd=root,
            stdin=subprocess.DEVNULL,
            stdout=log,
            stderr=subprocess.STDOUT,
        ) as child:
            while child.poll() is None:
                if query(int(child._handle), ctypes.byref(counters), counters.cb):
                    peak = max(peak, counters.peak_working_set)

                if time.perf_counter() - start > 20:
                    child.kill()
                    pytest.fail(f"Benchmark timed out: {args}")

                time.sleep(0.001)

            seconds = time.perf_counter() - start

    assert child.returncode == 0, (root / "benchmark.log").read_text(errors="replace")
    assert peak > 0, ("No working-set sample", args)
    return {"seconds": seconds, "cli_peak_bytes": peak}


@WINDOWS
@pytest.mark.skipif(
    not os.environ.get("DARKHEPHY_PERFORMANCE_OUT"), reason="opt-in DIST-02 measurement"
)
@pytest.mark.parametrize("trial", range(1, 8))
def test_performance(capture, tmp_path, request, monkeypatch, trial):
    runtime = request.getfixturevalue("runtime_build_fixture")
    project = tmp_path / "Native & Project/Harbor.uproject"
    metadata = project.read_bytes()
    preflight_fixture(tmp_path, runtime, monkeypatch)
    commands = {
        "startup": ("--version",),
        "check": ("check",),
        "plan": ("plan", "qa", "--json"),
        "preflight": ("run", "preflight"),
        "package": ("run", "qa"),
    }
    raw = Path(os.environ["DARKHEPHY_PERFORMANCE_OUT"])
    for name, args in commands.items():
        if name == "package":
            project.write_bytes(metadata)
            runtime[4]('package { configuration = "shipping" target = "Marina" }')

        samples = []
        for phase in ("cold", "warm"):
            output = ("--out", f"{name}-{phase}") if args[0] == "run" else ()
            samples.append(
                {
                    "trial": trial,
                    "command": name,
                    "condition": phase,
                    **measure(capture.binary, tmp_path, (*args, *output)),
                }
            )

        with raw.open("a", encoding="utf-8") as stream:
            for row in samples:
                stream.write(json.dumps(row) + "\n")
