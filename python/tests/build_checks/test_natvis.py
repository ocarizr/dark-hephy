import re
from collections import Counter
from pathlib import Path
from xml.etree import ElementTree

import pytest

from native_inventory import ROOT

NAMESPACE = "http://schemas.microsoft.com/vstudio/debugger/natvis/2010"
VISUALIZER = ROOT / "build" / "DarkHephy.natvis"
NS = {"n": NAMESPACE}
STATEFUL_TYPES = {
    "dh::Result<*>",
    "dh::Result<void>",
    "dh::SourceLocation",
    "dh::artifacts::ArchiveDropReceipt",
    "dh::engine::EngineIdentity",
    "dh::engine::ProbeResult",
    "dh::engine::SmokeEvidence",
    "dh::provisioning::PreparationRecord",
}


def visualizers(path: Path) -> dict[str, ElementTree.Element]:
    root = ElementTree.parse(path).getroot()
    assert root.tag == f"{{{NAMESPACE}}}AutoVisualizer"
    types = root.findall("n:Type", NS)
    counts = Counter(node.attrib["Name"] for node in types)
    assert types, "no Natvis visualizers"
    assert not [name for name, count in counts.items() if count != 1], (
        "duplicate Natvis visualizer"
    )
    return {node.attrib["Name"]: node for node in types}


def test_checked_in_natvis_has_one_visualizer_per_type():
    assert visualizers(VISUALIZER)


@pytest.mark.parametrize(
    "body",
    [
        '<Type Name="Example"/><Type Name="Example"/>',
        '<Type Name="Example">',
    ],
)
def test_invalid_natvis_is_rejected(tmp_path, body):
    path = tmp_path / "invalid.natvis"
    path.write_text(
        f'<AutoVisualizer xmlns="{NAMESPACE}">{body}</AutoVisualizer>',
        encoding="utf-8",
    )
    with pytest.raises((AssertionError, ElementTree.ParseError)):
        visualizers(path)


@pytest.mark.parametrize("name", sorted(STATEFUL_TYPES))
def test_stateful_visualizer_has_guard_and_unconditional_summary(name):
    node = visualizers(VISUALIZER)[name]
    summaries = node.findall("n:DisplayString", NS)
    assert summaries[0].get("Condition")
    assert "Condition" not in summaries[-1].attrib
    expansion = node.find("n:Expand", NS)
    assert expansion is not None and expansion.get("HideRawView") == "true"


@pytest.mark.parametrize(
    ("name", "safe_items"),
    [
        ("dh::Variable", {"source", "exported", "declared_type"}),
        ("dh::Located<*>", {"source"}),
        ("dh::engine::Invocation", set()),
        ("dh::platform::ProcessContext", {"inherit_environment"}),
        ("dh::platform::ProcessRequest", {"output", "timeout"}),
    ],
)
def test_payload_boundaries_expose_only_safe_fields(name, safe_items):
    node = visualizers(VISUALIZER)[name]
    expansion = node.find("n:Expand", NS)
    assert expansion is not None and expansion.get("HideRawView") == "true"
    assert {item.text for item in expansion.findall("n:Item", NS)} <= safe_items


@pytest.mark.parametrize(
    ("name", "safe_items"),
    [
        ("dh::Result<*>", {"storage._Which == 0", "storage._Tail._Head.code"}),
        ("dh::Result<void>", {"storage._Which == 0", "storage._Tail._Head.code"}),
        ("dh::Error", {"code"}),
    ],
)
def test_shared_result_view_exposes_only_state_and_code(name, safe_items):
    node = visualizers(VISUALIZER)[name]
    expansion = node.find("n:Expand", NS)
    assert expansion is not None and expansion.get("HideRawView") == "true"
    assert {child.text for child in expansion} == safe_items
    assert all(child.tag == f"{{{NAMESPACE}}}Item" for child in expansion)
    summaries = node.findall("n:DisplayString", NS)
    expressions = {
        expression
        for summary in summaries
        for expression in re.findall(r"{([^{}]+)}", summary.text)
    }
    assert expressions <= safe_items
    for expression in [*summaries, *expansion]:
        if "storage._Tail._Head.code" in expression.text:
            assert expression.get("Condition") == "storage._Which == 1"
