"""Check the CLI boundary against the shared production build inventory."""

import re
from pathlib import Path
from xml.etree import ElementTree

from python.engineering.engineering_architecture import (
    architecture_policy,
    source_surface,
)

from python.build.native_inventory import INVENTORY
from python.engineering.engineering_includes import IncludeInventory, SETTINGS


ROOT = Path(__file__).resolve().parents[3]
MSBUILD = "{http://schemas.microsoft.com/developer/msbuild/2003}"
PROVIDER_CONSTRUCTION = re.compile(
    r"\bunreal_adapter\b|"
    r"\bUnrealOperationPorts\s*(?:\{|\((?!\*))|"
    r"\b(?:DirectoryProvider|HttpProvider)\s+(?!::)\w+\s*[({]|"
    r"\bmake_unique\s*<\s*(?:\w+::)*(?:DirectoryProvider|HttpProvider)\s*>"
)


def inventory(kind):
    tree = ElementTree.parse(ROOT / "build" / "native-inventory.props")
    return [item.attrib for item in tree.iter(f"{MSBUILD}Native{kind}")]


def test_cli_and_test_projects_link_only_their_declared_boundaries():
    edges = inventory("Edge")
    assert {row["Include"] for row in edges if row["Owner"] == "cli"} == {
        "application.vcxproj",
        "models.vcxproj",
    }
    assert {row["Include"] for row in edges if row["Owner"] == "cli_test"} == {
        "cli.vcxproj"
    }
    pending = ["cli_test"]
    reachable = set()
    while pending:
        owner = pending.pop()
        if owner in reachable:
            continue

        reachable.add(owner)
        pending.extend(
            Path(row["Include"]).stem for row in edges if row["Owner"] == owner
        )

    assert reachable.isdisjoint({"darkhephy", "unreal", "platform_services"})


def test_cli_includes_only_application_models_and_its_own_headers():
    policy = architecture_policy()
    members = inventory("Source") + inventory("Header")
    paths = [row["Include"].removeprefix("../") for row in members]
    surfaces = {path: source_surface(path, policy) for path in paths}
    declarations = {
        name: (ROOT / name).read_text(encoding="utf-8")
        for name in (INVENTORY, SETTINGS)
    }
    findings = []
    includes = IncludeInventory(declarations, surfaces, findings)
    assert not findings
    for row in members:
        if row["Owner"] != "cli":
            continue

        path = row["Include"].removeprefix("../")
        text = (ROOT / path).read_text(encoding="utf-8")
        for operand in re.findall(
            r'^\s*#\s*include\s*("[^"]+"|<[^>]+>)', text, re.MULTILINE
        ):
            target, issue = includes.resolve(path, operand)
            assert issue is None, (path, operand, issue)
            if target:
                assert surfaces[target].owner in {"cli", "application", "models"}


def test_command_adapter_construction_is_at_startup():
    sources = inventory("Source") + inventory("Header")
    for source in sources:
        if source["Owner"] not in {"cli", "application", "darkhephy"}:
            continue

        path = source["Include"].removeprefix("../")
        text = (ROOT / path).read_text(encoding="utf-8")
        if path == "src/darkhephy/private/startup.cpp":
            assert "unreal_adapter" in text
            assert "make_unique<dh::artifacts::DirectoryProvider>" in text
            assert "make_unique<dh::artifacts::HttpProvider>" in text
        else:
            assert not PROVIDER_CONSTRUCTION.search(text), path
