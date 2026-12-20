"""Cli content policy."""

import json
import os
from pathlib import Path
import subprocess
import pytest
from cli_support.cli_fixtures import run as run


def test_content_policy_check_plan_and_execution_guard(tmp_path, run, monkeypatch):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    definition = tmp_path / "Build.dh"
    definition.write_text(
        """format 2
engine unreal { project = "Missing.uproject" }
content_policy prototype {
    editor_content = report
    restricted_content = block
    restricted_paths = ["/Game/Temporary/"]
    allowed_paths = ["/Game/Temporary/Keep"]
}
pipeline qa {
    package { content_policy = @prototype }
    package
}
pipeline with_setup {
    setup
    package { content_policy = @prototype }
}
""",
        encoding="utf-8",
    )
    assert "qa package step 1: content_policy @prototype" in run("check")
    assert "package content_policy @prototype" in run("plan", "qa")
    steps = json.loads(run("plan", "qa", "--json"))["steps"]
    assert steps[0]["package"]["content_policy"] == {
        "name": "prototype",
        "editor_content": "report",
        "restricted_content": "block",
        "restricted_paths": ["/game/temporary/"],
        "allowed_paths": ["/game/temporary/keep"],
        "enforcement": "requires_explicit_scenes",
    }
    assert "content_policy" not in steps[1]["package"]
    for workflow, flags in (
        ("qa", ()),
        ("with_setup", ()),
        ("with_setup", ("--managed-setup-only",)),
    ):
        source = definition.read_bytes()
        step = source.index(workflow.encode() + b" {")
        byte = source.index(b"@prototype", step) + 1
        run(
            "run",
            workflow,
            *flags,
            code=2,
            stderr=f"byte {byte}: package uses content_policy @prototype; "
            "content policy enforcement requires explicit scenes\n",
        )

    assert set(tmp_path.iterdir()) == {definition}


def test_content_detection_preflight_guards_before_any_package_effect(tmp_path, run):
    definition = tmp_path / "Build.dh"
    definition.write_text(
        """format 2
engine unreal { project = "Missing.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
content_policy review { editor_content = report }
store qa { provider = directory path = "qa" }
pipeline ordinary { setup package { content_policy = @review } }
pipeline inspect { package { scenes = [@harbor] content_policy = @review } }
pipeline export_zip {
    setup
    package { scenes = [@harbor] strict = true content_policy = @review archive = zip }
}
pipeline publish_game {
    setup
    package { scenes = [@harbor] strict = true content_policy = @review }
    publish { to = @qa }
}
""",
        encoding="utf-8",
    )
    run("check")
    source = definition.read_bytes()
    byte = source.index(b"@review", source.index(b"pipeline ordinary")) + 1
    run(
        "run",
        "ordinary",
        "--out",
        "results",
        code=2,
        stderr=f"byte {byte}: package uses content_policy @review; "
        "content policy enforcement requires explicit scenes\n",
    )
    for workflow in ("inspect", "export_zip", "publish_game"):
        run("run", workflow, "--out", "results", code=2)

    assert set(tmp_path.iterdir()) == {definition}


@pytest.mark.parametrize(
    ("declaration", "field", "anchor", "diagnostic"),
    [
        ("", "@missing", "@missing", "unknown content_policy 'missing'"),
        ("", "@harbor", "@harbor", "expected a content_policy reference"),
        (
            "",
            '"prototype"',
            '"prototype"',
            "expected a content_policy reference, got a string",
        ),
        ("", "$missing", "$missing", "unknown variable"),
        (
            "content_policy prototype {}",
            None,
            "}",
            "requires at least one report or block rule",
        ),
        (
            "content_policy prototype { editor_content = warn }",
            None,
            "warn",
            "unknown content policy severity",
        ),
        (
            "content_policy prototype { editor_content = true }",
            None,
            "true",
            "expected a bare severity member",
        ),
        (
            "content_policy prototype { editor_content = report editor_content = block }",
            None,
            "editor_content = block",
            "duplicate field: editor_content",
        ),
        (
            "content_policy duplicate { editor_content = report }\ncontent_policy duplicate { editor_content = block }",
            None,
            "duplicate { editor_content = block",
            "duplicate content_policy",
        ),
        (
            "content_policy prototype { restricted_content = report restricted_paths = [] }",
            None,
            "[]",
            "path list must be nonempty",
        ),
        (
            'content_policy prototype { restricted_content = block restricted_paths = ["/Game/../Escape"] }',
            None,
            '"/Game/../Escape"',
            "expected an absolute Unreal virtual package",
        ),
        (
            'content_policy prototype { restricted_content = block restricted_paths = ["/Game/A/", "/game/a/"] }',
            None,
            '"/game/a/"',
            "duplicate content policy path",
        ),
        (
            'content_policy prototype { restricted_content = block restricted_paths = ["/Game/A/"] '
            'allowed_paths = ["/Game/Ab/"] }',
            None,
            '"/Game/Ab/"',
            "allowed path must be strictly within a restricted directory",
        ),
    ],
)
def test_invalid_content_policy_reports_source_byte(
    tmp_path, declaration, field, anchor, diagnostic
):
    definition = tmp_path / "Build.dh"
    prefix = 'format 2\nengine unreal { project = "Game.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }\n'
    package = (
        f"pipeline qa {{ package {{ content_policy = {field} }} }}" if field else ""
    )
    source = prefix + declaration + "\n" + package
    definition.write_bytes(source.encode("utf-8"))
    byte = source.index(anchor, len(prefix)) + 1
    # Variable binding diagnostics also include the definition file path.
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    result = subprocess.run(
        [binary, "check"],
        cwd=tmp_path,
        stdin=subprocess.DEVNULL,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert result.returncode == 2
    assert f"byte {byte}: " in result.stderr
    assert diagnostic in result.stderr


def test_content_policy_is_format_two_package_only(tmp_path, run):
    definition = tmp_path / "Build.dh"
    for edition, declaration in (
        (1, "content_policy review { editor_content = report }"),
        (1, 'pipeline qa { package { content_policy = "review" } }'),
        (2, "pipeline qa { build { content_policy = @review } }"),
    ):
        definition.write_text(
            f'format {edition}\nengine unreal {{ project = "Game.uproject" }}\n{declaration}\n',
            encoding="utf-8",
        )
        run("check", code=2)


def test_content_policy_context_and_runtime_binding(tmp_path, run):
    definition = tmp_path / "Build.dh"
    definition.write_text(
        """format 2
engine unreal { project = "Game.uproject" scenes = { shared = "/Game/Maps/Harbor" } }
content_policy shared { editor_content = report }
content_policy production { editor_content = block }
parameter selected { type = content_policy }
pipeline qa {
    package { content_policy = @shared }
    package { content_policy = $selected }
}
""",
        encoding="utf-8",
    )
    check = run("check")
    assert "qa package step 1: content_policy @shared" in check
    assert "qa package step 2: content_policy requires a runtime input" in check
    plan = run("plan", "qa", "--input", "selected=@production", "--json")
    packages = [step["package"] for step in json.loads(plan)["steps"]]
    assert packages[0]["content_policy"]["name"] == "shared"
    assert packages[1]["content_policy"]["name"] == "production"
