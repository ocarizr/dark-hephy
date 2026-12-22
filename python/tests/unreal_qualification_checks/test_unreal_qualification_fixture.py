"""Check the portable Unreal qualification fixture without launching Unreal."""

import json

import pytest

from python.qualification.unreal.qualification_fixture import (
    Variant,
    materialize,
)


def files_at(root):
    return {
        p.relative_to(root).as_posix(): p.read_bytes()
        for p in root.rglob("*")
        if p.is_file()
    }


def test_materialization_is_reproducible_and_refuses_to_overwrite(tmp_path):
    first = materialize(tmp_path / "first")
    second = materialize(tmp_path / "second")
    assert first.name == second.name == "HarborGame.uproject"
    original = files_at(first.parent)
    assert original == files_at(second.parent)
    with pytest.raises(FileExistsError):
        materialize(first.parent, Variant.MISSING)

    assert files_at(first.parent) == original
    assert not {"Binaries", "Content", "Intermediate", "Saved"} & {
        path.name for path in first.parent.iterdir()
    }


def test_native_fixture_defines_all_roles_modules_and_plugin(tmp_path):
    project = materialize(tmp_path / "project")
    descriptor = json.loads(project.read_text(encoding="utf-8"))
    assert {item["Name"]: item["Type"] for item in descriptor["Modules"]} == {
        "HarborGame": "Runtime",
        "HarborGameEditor": "Editor",
    }
    source = project.parent / "Source"
    assert {file.name for file in source.glob("*.Target.cs")} == {
        "HarborGame.Target.cs",
        "HarborGameEditor.Target.cs",
        "HarborGameClient.Target.cs",
        "HarborGameServer.Target.cs",
    }
    for role in ("Game", "Editor", "Client", "Server"):
        suffix = "" if role == "Game" else role
        assert f"Type = TargetType.{role};" in (
            source / f"HarborGame{suffix}.Target.cs"
        ).read_text(encoding="utf-8")

    plugin = project.parent / "Plugins/HarborSignals/HarborSignals.uplugin"
    assert {"Name": plugin.stem, "Enabled": True} in descriptor["Plugins"]
    assert (
        json.loads(plugin.read_text(encoding="utf-8"))["Modules"][0]["Type"]
        == "Runtime"
    )
    assert list(source.rglob("*Test.cpp"))


@pytest.mark.parametrize(
    ("variant", "added", "removed"),
    [
        (
            Variant.NAMED,
            {"Marina.Target.cs", "Breakwater.Target.cs"},
            {"HarborGame.Target.cs", "HarborGameClient.Target.cs"},
        ),
        (Variant.MISSING, set(), {"HarborGameServer.Target.cs"}),
        (Variant.AMBIGUOUS, {"HarborAlternate.Target.cs"}, set()),
        (Variant.INVALID, set(), set()),
    ],
)
def test_role_variants_change_only_their_own_target_rules(
    tmp_path, variant, added, removed
):
    original = materialize(tmp_path / "original")
    modified = materialize(tmp_path / "modified", variant)
    left, right = files_at(original.parent), files_at(modified.parent)
    assert right.keys() - left.keys() == {f"Source/{name}" for name in added}
    assert left.keys() - right.keys() == {f"Source/{name}" for name in removed}
    changed = {path for path in left.keys() & right.keys() if left[path] != right[path]}
    expected = (
        {"Source/HarborGameServer.Target.cs"} if variant is Variant.INVALID else set()
    )
    assert changed == expected


def test_program_is_separate_from_native_and_content_only_baseline(tmp_path):
    content = materialize(tmp_path / "content", Variant.CONTENT)
    assert "Modules" not in json.loads(content.read_text(encoding="utf-8"))
    assert not (content.parent / "Source").exists()
    assert not (content.parent / "Plugins").exists()

    program = materialize(tmp_path / "program", Variant.PROGRAM)
    assert program.name == "HarborTool.uproject"
    assert "TargetType.Program" in (
        program.parent / "Source/HarborTool.Target.cs"
    ).read_text(encoding="utf-8")
    assert not list(program.parent.rglob("HarborGame*"))


def test_native_fixture_enables_available_headless_map_plugins(tmp_path):
    engine = tmp_path / "engine"
    for path in (
        "Engine/Plugins/FX/Cascade/Cascade.uplugin",
        "Engine/Plugins/MovieScene/SequencerScripting/SequencerScripting.uplugin",
    ):
        descriptor = engine / path
        descriptor.parent.mkdir(parents=True)
        descriptor.touch()

    project = materialize(tmp_path / "project", engine=engine)
    plugins = {
        item["Name"]: item
        for item in json.loads(project.read_text(encoding="utf-8"))["Plugins"]
    }
    assert plugins["Cascade"]["Enabled"]
    assert plugins["SequencerScripting"] == {
        "Name": "SequencerScripting",
        "Enabled": True,
        "TargetAllowList": ["Editor"],
    }
