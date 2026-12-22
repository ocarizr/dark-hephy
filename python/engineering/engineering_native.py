"""Enforce the native boundary and concrete-provider checks for C++."""

from collections import Counter
from pathlib import PurePosixPath
import re

from python.engineering.engineering_metrics import walk
from python.engineering.engineering_policy import (
    Finding,
    NATIVE_SYMBOLS,
    Rule,
    SYSTEM_HEADERS,
)

PLATFORM = "platform_services"
CORE = set(
    """
    models syntax language workflow execution application cli engine_contracts
    platform_contracts environment provisioning artifacts build_specification
    source_evidence content_policy
""".split()
)
PROVIDER_NAMES = set(
    """
    UnrealTools UnrealProcessContext UnrealBuildDistribution UnrealTargetDiscovery
    UnrealDiscoveredTarget UnrealEngineLifecycle UnrealSourcePreparation UnrealAdapter
    GitAdapter PerforceAdapter UgsAdapter HttpAdapter DirectoryAdapter WindowsPlatform
    PosixPlatform
""".split()
)


def windows_native_units(declarations, surfaces, policy):
    """Only a uniquely registered private Windows unit can implement a named native boundary."""
    owned = policy.get("windows_native_boundaries", {})
    memberships = Counter()
    verified = set()
    for project, items in declarations.items():
        for kind, attributes, _ in items:
            if kind not in {"ClCompile", "ClInclude"}:
                continue

            path = attributes.get("Include", "").removeprefix("../")
            if path not in owned:
                continue

            memberships[path] += 1
            surface = surfaces.get(path)
            if (
                surface
                and surface.visibility == "private"
                and PurePosixPath(project).stem == owned[path]["project"]
                and attributes.get("Host") == "windows-x64"
                and attributes.get("Reason", "").strip()
            ):
                verified.add(path)

    return {path for path in verified if memberships[path] == 1}


def allows_native_effects(path, surface, native_units):
    native = {"directory", "http", "test:directory", PLATFORM, f"test:{PLATFORM}"}
    return (
        path in native_units
        or surface.visibility == "private"
        and surface.owner in native
        and (surface.owner.endswith(PLATFORM) or path.endswith("_windows.cpp"))
        or path
        == "src/platform_contracts/public/darkhephy/platform_contracts/windows_files.hpp"
    )


def platform_include(name):
    value = name.lower()
    return value in SYSTEM_HEADERS or value.startswith(
        ("sys/", "mach/", "linux/", "winsock", "winrt/")
    )


def native_symbols(path, root, surface, native_units):
    for node in walk(root):
        if node.type not in {
            "identifier",
            "type_identifier",
            "namespace_identifier",
            "field_identifier",
            "preproc_arg",
        }:
            continue

        text = node.text.decode()
        if node.type == "preproc_arg" and (
            not node.parent or node.parent.type != "preproc_def"
        ):
            continue

        for name in set(re.findall(r"\b\w+\b", text)):
            line = node.start_point.row + 1
            if name in NATIVE_SYMBOLS and not allows_native_effects(
                path, surface, native_units
            ):
                yield Finding(
                    Rule.OS,
                    path,
                    line,
                    name,
                    detail="use an injected portable platform contract",
                )

            if surface.owner in CORE and (
                name in PROVIDER_NAMES
                or name in {"perforce", "source_control", "unreal", "ugs"}
                and node.type == "namespace_identifier"
                and (name, surface.owner) != ("source_control", "source_evidence")
            ):
                yield Finding(
                    Rule.PROVIDER,
                    path,
                    line,
                    name,
                    detail="use the provider's owning port",
                )
