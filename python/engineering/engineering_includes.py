"""Resolve handwritten includes from tracked declarations and visibility rules."""

from collections import defaultdict
from pathlib import PurePosixPath
import re
from xml.etree import ElementTree

from python.build.native_inventory import INVENTORY
from python.engineering.engineering_policy import Finding, Rule, SYSTEM_HEADERS


SETTINGS = "build/native-include-edges.props"
KEY = re.compile(r"(?:[a-z][a-z0-9_]*/)+[a-z][a-z0-9_]*\.hpp")
FIXTURE = "test_support/artifacts_test/artifact_fixture.hpp"
PRIVATE_ACCESS = {
    "provisioning_test": ["src/provisioning/private"],
    "provisioning_worker_fixture": ["src/provisioning/private"],
    "unreal_test": ["src/unreal/private"],
}
TEST_ACCESS = {
    FIXTURE: (
        "tests/artifacts_test/private/artifact_fixture.hpp",
        {"artifacts_test", "directory_test", "http_test"},
    )
}
EXTERNAL_SUBPATHS = SYSTEM_HEADERS | {"sys/file.h", "sys/wait.h"}


def items(files, path, name):
    if path not in files:
        return []

    return ElementTree.fromstring(files[path]).findall(f".//{{*}}{name}")


def public_key(path):
    _, project, public, remainder = path.split("/", 3)
    if public != "public":
        raise ValueError(f"Expected an exported native header: {path}")

    return f"{project}/{remainder}"


def registered_headers(files, sources):
    if INVENTORY not in files:
        return [
            path
            for path in sources
            if path.startswith("src/") and PurePosixPath(path).parts[2:3] == ("public",)
        ]

    return [
        item.get("Include", "").removeprefix("../")
        for item in items(files, INVENTORY, "NativeHeader")
        if item.get("Public") == "true"
    ]


class IncludeInventory:
    def __init__(self, files, sources, findings):
        self.sources = sources
        self.enforce_edges = SETTINGS in files
        self.exports = {}
        self.edges = {}
        self.private_names = defaultdict(set)
        for path in sources:
            if PurePosixPath(path).parts[2:3] == ("private",):
                self.private_names[PurePosixPath(path).name].add(path)

        folded = set()
        for path in registered_headers(files, sources):
            self.register_export(path, folded, findings)

        for node in items(files, SETTINGS, "NativeIncludeEdge"):
            owner = node.get("Owner", "")
            dependency = node.get("Include", "")
            scope = node.get("Scope", "")
            if (
                (owner, dependency) in self.edges
                or scope not in {"", "contracts"}
                or node.get("Public", "") not in {"", "true"}
                or node.get("ContractPublic", "") not in {"", "true"}
                or (
                    node.get("ContractPublic") == "true"
                    and node.get("Public") != "true"
                )
                or owner == dependency
            ):
                findings.append(
                    Finding(Rule.INCLUDE, SETTINGS, 1, f"{owner} -> {dependency}")
                )

            self.edges[owner, dependency] = (
                scope,
                node.get("Public") == "true",
                node.get("ContractPublic") == "true",
            )

        if self.enforce_edges:
            self.validate_exceptions(files, findings)

    def register_export(self, path, folded, findings):
        parts = PurePosixPath(path).parts
        if path not in self.sources or len(parts) < 4 or parts[2] != "public":
            findings.append(Finding(Rule.UNRESOLVED, INVENTORY, 1, path))
            return

        key = public_key(path)
        if not KEY.fullmatch(key) or key.casefold() in folded:
            findings.append(Finding(Rule.VISIBILITY, INVENTORY, 1, key))
            return

        folded.add(key.casefold())
        self.exports[key] = path

    def validate_exceptions(self, files, findings):
        private_access = defaultdict(list)
        for node in items(files, SETTINGS, "NativePrivateAccess"):
            private_access[node.get("Owner")].append(node.get("Include"))

        test_items = items(files, SETTINGS, "NativeTestInclude")
        test_access = {
            node.get("Include"): (
                node.get("Header", "").removeprefix("../"),
                set(node.get("Consumers", "").split(",")),
            )
            for node in test_items
            if node.get("Host") == "windows-x64"
        }
        if INVENTORY in files and (
            private_access != PRIVATE_ACCESS
            or test_access != TEST_ACCESS
            or len(test_items) != len(TEST_ACCESS)
        ):
            findings.append(
                Finding(
                    Rule.VISIBILITY,
                    SETTINGS,
                    1,
                    "white-box and test support registrations",
                )
            )

    def resolve(self, path, operand):
        name = operand[1:-1]
        parts = name.split("/")
        if (
            name.startswith(("src/", "tests/"))
            or "\\" in name
            or ":" in name
            or any(part in {"", ".", ".."} for part in parts)
        ):
            return None, Rule.ESCAPE

        if operand.startswith('"'):
            return self.resolve_private(path, name)

        if name in TEST_ACCESS:
            target, consumers = TEST_ACCESS[name]
            if PurePosixPath(path).parts[1] not in consumers:
                return None, Rule.PRIVATE

            return (target, None) if target in self.sources else (None, Rule.UNRESOLVED)

        if name in self.exports:
            return self.exports[name], None

        if (len(parts) > 1 and name not in EXTERNAL_SUBPATHS) or name.endswith(".hpp"):
            return None, Rule.UNRESOLVED

        return None, None

    def resolve_private(self, path, name):
        area, owner, *_ = PurePosixPath(path).parts
        bases = [f"{area}/{owner}/private", *PRIVATE_ACCESS.get(owner, [])]
        candidates = [
            f"{base}/{name}" for base in bases if f"{base}/{name}" in self.sources
        ]
        sibling = str(PurePosixPath(path).parent / name)
        if len(candidates) == 1 and (
            sibling not in self.sources or sibling == candidates[0]
        ):
            if path in self.exports.values() or path in {
                entry[0] for entry in TEST_ACCESS.values()
            }:
                return None, Rule.PRIVATE

            return candidates[0], None

        if candidates or self.private_names.get(PurePosixPath(name).name):
            return None, Rule.PRIVATE

        return None, Rule.UNRESOLVED

    def declared(self, source, target, visibility, target_contract):
        if not self.enforce_edges:
            return True

        owner, dependency = (
            PurePosixPath(source).parts[1],
            PurePosixPath(target).parts[1],
        )
        if (
            owner == dependency
            or not target.startswith("src/")
            or target not in self.exports.values()
        ):
            return True

        scope, public, contract = self.edges.get(
            (owner, dependency), (None, False, False)
        )
        visible = {"public": public, "contract": contract, "private": True}
        return visible[visibility] and (
            scope == "" or (scope == "contracts" and target_contract)
        )
