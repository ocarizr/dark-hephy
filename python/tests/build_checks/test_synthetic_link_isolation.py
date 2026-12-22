"""Check the synthetic boundary in the shared graph and recorded MSVC link inputs."""

import os
from pathlib import Path, PureWindowsPath
import re
import sys

import pytest

from native_inventory import ROOT, parse_inventory, project

TARGET = "synthetic_engine_test"
ADAPTER_CONTRACTS = {
    "artifacts",
    "build_specification",
    "engine_contracts",
    "environment",
    "models",
}


def closure(edges, root):
    visited = set()
    pending = [root]
    while pending:
        owner = pending.pop()
        if owner in visited:
            continue

        visited.add(owner)
        pending.extend(
            Path(reference).stem for parent, reference, _ in edges if parent == owner
        )

    return visited


def test_inventory_keeps_synthetic_engine_out_of_production():
    declarations = parse_inventory(ROOT)
    for host in ("windows-x64", "linux", "macos"):
        graph = project(declarations, host)
        assert TARGET not in closure(graph["edge"], "darkhephy")
        if host == "windows-x64":
            dependencies = closure(graph["edge"], TARGET)
            assert {
                "application",
                "engine_contracts",
                "execution",
                "language",
                "workflow",
            } <= dependencies
            assert not dependencies & {
                "darkhephy",
                "environment",
                "content_policy",
                "platform_services",
                "unreal",
                "ugs",
            }
        else:
            assert TARGET not in dict(graph["target"])


def test_synthetic_adapter_imports_only_declared_contracts():
    base = ROOT / "tests" / TARGET / "private"
    for name in ("synthetic_engine.cpp", "synthetic_engine.hpp"):
        for include in re.findall(
            r'^\s*#\s*include\s*[<"]([^>"]+)', (base / name).read_text(), re.M
        ):
            if include == "synthetic_engine.hpp" or "/" not in include:
                continue

            namespace, owner, *_ = include.split("/")
            assert namespace == "darkhephy" and owner in ADAPTER_CONTRACTS


@pytest.mark.skipif(
    sys.platform != "win32", reason="MSVC linker tracking is Windows-only"
)
def test_msvc_linker_reads_only_core_archives_and_host_libraries():
    executable = os.environ.get("DARKHEPHY_BINARY")
    if not executable:
        pytest.skip("Set DARKHEPHY_BINARY to the CLI from the Windows solution build")

    build_directory = Path(executable).resolve().parent
    (tracking,) = (build_directory / "obj" / TARGET).glob("*.tlog/link.read.1.tlog")
    reads = [
        PureWindowsPath(line)
        for line in tracking.read_text(encoding="utf-16").splitlines()
        if not line.startswith("^")
    ]
    known = {item.identity for item in parse_inventory(ROOT) if item.kind == "target"}
    core = {
        path.stem.lower()
        for path in reads
        if path.suffix.lower() == ".lib" and path.stem.lower() in known
    }
    assert core == {
        "application",
        "artifacts",
        "build_specification",
        "content_policy_contracts",
        "environment_contracts",
        "execution",
        "language",
        "syntax",
        "workflow",
    }
    assert all("unreal" not in path.name.lower() for path in reads)
