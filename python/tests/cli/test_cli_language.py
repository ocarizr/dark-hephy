"""Cli language."""

import os
from pathlib import Path
import subprocess
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import SCENE_ENGINE


@pytest.fixture
def harbor_definitions():
    spec = Path(__file__).resolve().parents[3] / "docs/language-format-2.md"
    examples = spec.read_text(encoding="utf-8").split(
        "## Equivalent Harbor definitions", 1
    )[1]
    return [block.split("\n```", 1)[0] for block in examples.split("```text\n")[1:]]


def test_documented_harbor_definitions_pass_binding(
    tmp_path, run, monkeypatch, harbor_definitions
):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    first, second = harbor_definitions
    assert first.startswith("format 1\n") and second.startswith("format 2\n")
    for source in (first, second):
        (tmp_path / "Build.dh").write_text(source, encoding="utf-8")
        assert run("check") == "Definition valid\n"


@pytest.mark.parametrize(
    ("original", "replacement"),
    [
        ("environment = @studio", "environment = @engine.default"),
        ("environment = @studio", ""),
        ('path = "artifacts/qa"', r'path = "artifacts/\${build}"'),
        ("harbor", "qa"),
        ("format 2", "\ufeff# comment\r\nformat\t2# edition"),
    ],
)
def test_format_two_accepts_documented_variants(
    tmp_path, run, monkeypatch, harbor_definitions, original, replacement
):
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    source = harbor_definitions[1].replace(original, replacement)
    (tmp_path / "Build.dh").write_bytes(source.encode())
    assert run("check") == "Definition valid\n"


INVALID_FORMAT_TWO_TOKENS = [
    ("to = @qa", 'to = "qa"', '"qa"', "expected a store reference, got a string"),
    (
        "to = @qa",
        "to = qa",
        "qa }",
        "expected a store reference, got an identifier",
    ),
    (
        "provider = directory",
        'provider = "directory"',
        '"directory"',
        "expected a bare store provider ID, got a string",
    ),
    (
        "provider = directory",
        "provider = @directory",
        "@directory",
        "expected a bare store provider ID, got a reference",
    ),
    (
        "provider = directory",
        "provider = unreal",
        "unreal path",
        "unsupported store provider",
    ),
    (
        "engine unreal",
        'engine "unreal"',
        '"unreal"',
        "expected a bare engine provider ID, got a string",
    ),
    (
        "engine unreal",
        "engine directory",
        "directory {",
        "Engine adapter unavailable: directory",
    ),
    (
        "role = editor",
        'role = "editor"',
        '"editor"',
        "expected a bare role member, got a string",
    ),
    (
        "configuration = development",
        "configuration = @development",
        "@development",
        "expected a bare configuration member, got a reference",
    ),
    (
        'target = "HarborGame"',
        "target = HarborGame",
        "HarborGame\n",
        "expected a string, got an identifier",
    ),
    (
        'target = "HarborGame"',
        'target = "Harbor/Game"',
        '"Harbor/Game"',
        "invalid build target name",
    ),
    (
        'version = "3.13.2"',
        "version = 3",
        "3 }",
        "expected a string, got an integer",
    ),
    (
        "strict = true",
        'strict = "true"',
        '"true"',
        "expected a boolean, got a string",
    ),
    ("strict = true", "strict = 1", "1\n", "expected a boolean, got an integer"),
    ("strict = true", "strict = 01", "01", "invalid integer literal"),
    (
        "strict = true",
        "strict = 9223372036854775808",
        "9223372036854775808",
        "invalid integer literal",
    ),
    (
        "strict = true",
        "strict = true_1",
        "true_1",
        "expected a boolean, got an identifier",
    ),
    (
        "scenes = [@night, @harbor]",
        'scenes = [@night, "harbor"]',
        '"harbor"',
        "expected a scene reference, got a string",
    ),
    (
        "scenes = [@night, @harbor]",
        "scenes = []",
        "[]",
        "scene list must be nonempty",
    ),
    (
        "scenes = [@night, @harbor]",
        "scenes = [@harbor, @harbor]",
        "@harbor]",
        "duplicate scene",
    ),
    (
        "scenes = [@night, @harbor]",
        "scenes = [@night,]",
        "]",
        "expected a scene reference",
    ),
    (
        "scenes = [@night, @harbor]",
        "scenes = [@night, @qa]",
        "@qa]",
        "expected a scene reference, but 'qa' is declared as store",
    ),
    (
        "scenes = [@night, @harbor]",
        "scenes = [@night]",
        "@harbor",
        "boot scene is outside",
    ),
    ("to = @qa", "to = @# separator\nqa", "@#", "invalid reference"),
    ("to = @qa", "to = @ qa", "@ qa", "invalid reference"),
    ("to = @qa", "to = @QA", "@QA", "invalid reference"),
    ("to = @qa", "to = @qa.other", "@qa.other", "invalid reference"),
    (
        "to = @qa",
        "to = @engine.default_suffix",
        "@engine.default_suffix",
        "invalid reference",
    ),
    (
        "to = @qa",
        "to = @engine.default",
        "@engine.default }",
        "expected a store reference, but 'engine.default' is a built-in environment",
    ),
    ("to = @qa", "to = @qa to = @qa", "to = @qa }", "duplicate field"),
    ("to = @qa", "", "}\n}", "missing required field: to"),
    (
        "to = @qa",
        "to = @missing",
        "@missing",
        "unknown store 'missing'; available stores: @qa",
    ),
    (
        "extends = @engine.default",
        "extends = @studio",
        "@studio\n    tool",
        "studio -> studio",
    ),
    (
        "publish { to = @qa }",
        "package publish { to = @qa }",
        "@qa",
        "nearest preceding package",
    ),
]


@pytest.mark.parametrize(
    ("original", "replacement", "anchor", "diagnostic"),
    INVALID_FORMAT_TWO_TOKENS,
)
def test_format_two_reports_invalid_token(
    tmp_path, harbor_definitions, original, replacement, anchor, diagnostic
):
    source = harbor_definitions[1].replace(original, replacement, 1)
    source = ("\ufeff# Québec\r\n" + source.replace("\n", "\r\n")).encode()
    (tmp_path / "Build.dh").write_bytes(source)
    byte = source.index(anchor.replace("\n", "\r\n").encode()) + 1
    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check"],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=15,
    )
    assert result.returncode == 2
    assert result.stderr.startswith(f"byte {byte}: ")
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    "command", [("check",), ("plan", "qa"), ("doctor", "qa"), ("run", "qa")]
)
def test_format_two_rejects_wrong_kind_parent_before_work(tmp_path, run, command):
    prefix = (
        "\ufeff# Québec 🗺\r\nformat 2\r\n"
        'engine unreal { project = "Absent.uproject" }\r\n'
        "environment selected { extends = "
    )
    (tmp_path / "Build.dh").write_bytes(
        (
            prefix + "@qa }\r\n"
            "pipeline qa { environment = @selected setup build { role = editor } }\r\n"
            'store qa { provider = directory path = "artifacts" }\r\n'
        ).encode()
    )
    run(
        *command,
        code=2,
        stderr=(
            f"byte {len(prefix.encode()) + 1}: expected an environment reference, "
            "but 'qa' is declared as store, pipeline; "
            "available environments: @engine.default, @selected\n"
        ),
    )
    assert list(tmp_path.iterdir()) == [tmp_path / "Build.dh"]


@pytest.mark.parametrize(
    ("extra", "anchor", "diagnostic"),
    [
        (
            'engine unreal { project = "other" }',
            "engine",
            "duplicate engine declaration",
        ),
        (
            'store qa { provider = directory path = "other" }',
            "qa",
            "duplicate store: qa",
        ),
    ],
)
def test_format_two_duplicate_declaration_locations(
    tmp_path, run, harbor_definitions, extra, anchor, diagnostic
):
    prefix = harbor_definitions[1] + "\n"
    (tmp_path / "Build.dh").write_bytes((prefix + extra).encode())
    byte = len(prefix.encode()) + extra.index(anchor) + 1
    run("check", code=2, stderr=f"byte {byte}: {diagnostic}\n")


@pytest.mark.parametrize(
    ("before", "after", "diagnostic"),
    [
        (
            "environment entry { extends = @outer }\n"
            "environment outer { extends = @inner }\n"
            "environment inner { extends = ",
            "@outer }",
            "environment inheritance cycle: outer -> inner -> outer",
        ),
        (
            "environment achild { extends = @zbase tool python { version = ",
            '"2" } }\nenvironment zbase { tool python { version = "1" } }',
            "conflicting versions for tool 'python' in environments 'zbase' and 'achild'",
        ),
        (
            "pipeline qa { environment = ",
            '@harbor validate }\nstore harbor { provider = directory path = "qa" }',
            "expected an environment reference, but 'harbor' is declared as scene, store; "
            "available environments: @engine.default",
        ),
        (
            "environment child { extends = ",
            "@missing }\nenvironment parent { }\npipeline missing_hint { validate }",
            "unknown environment 'missing'; available environments: @engine.default, @child, @parent",
        ),
        ("store qa { provider = directory ", "}", "missing required field: path"),
        ('store qa { path = "artifacts" ', "}", "missing required field: provider"),
        (
            "environment tooling { tool python { ",
            "} }",
            "missing required field: version",
        ),
        (
            "pipeline qa { validate }\npipeline ",
            "qa { test }",
            "duplicate or reserved workflow name",
        ),
        (
            "environment base {}\nenvironment ",
            "base {}",
            "duplicate environment 'base'",
        ),
        (
            'environment base { sdk kit { version = "1" } sdk ',
            'kit { version = "1.0" } }',
            "duplicate sdk requirement 'kit'",
        ),
        (
            "pipeline qa { package { ",
            "unlisted = @harbor } }",
            "unknown field: unlisted",
        ),
        ("pipeline qa { build { ", "scenes } }", "unknown field: scenes"),
    ],
)
def test_format_two_declaration_and_reference_anchors(
    tmp_path, run, before, after, diagnostic
):
    prefix = ("\ufeffformat 2\r\n# Québec 🗺\r\n" + SCENE_ENGINE + before).encode()
    (tmp_path / "Build.dh").write_bytes(prefix + after.encode())
    run("check", code=2, stderr=f"byte {len(prefix) + 1}: {diagnostic}\n")


def test_format_two_accepts_forward_parent_and_normalized_inherited_pins(tmp_path, run):
    (tmp_path / "Build.dh").write_text(
        "format 2\npipeline harbor { validate environment = @harbor }\n"
        'environment harbor { extends = @parent tool toolchain { version = "1" } '
        'sdk toolchain { version = "2" } }\n'
        'environment parent { extends = @engine.default tool toolchain { version = "1.0.0" } }\n'
        + SCENE_ENGINE
        + 'store harbor { provider = directory path = "qa" }\n',
        encoding="utf-8",
    )
    assert run("check") == "Definition valid\n"


@pytest.mark.parametrize(
    "number", ["02", "2_0", "2.0", "2Engine", "1editor", "99", "+2", "-2"]
)
def test_malformed_and_unsupported_headers_fail_before_declarations(
    tmp_path, run, number
):
    prefix = "\ufeff# Québec\r\nformat "
    source = prefix + number + "\nengine unknown {"
    (tmp_path / "Build.dh").write_bytes(source.encode())
    run(
        "check",
        code=2,
        stderr=f"byte {len(prefix.encode()) + 1}: expected format 1 or format 2\n",
    )


@pytest.mark.parametrize(
    ("header", "byte", "diagnostic"),
    [
        ("", 1, "expected format"),
        ("engine unreal {", 1, "expected format"),
        ("format", 7, "expected format 1 or format 2"),
        ("format 2", 9, "missing engine declaration"),
        (
            'format 2 engine unreal { project = "Game" ',
            43,
            "expected an identifier, got end of input",
        ),
    ],
)
def test_definition_header_and_eof_locations(tmp_path, run, header, byte, diagnostic):
    (tmp_path / "Build.dh").write_bytes(header.encode())
    run("check", code=2, stderr=f"byte {byte}: {diagnostic}\n")


@pytest.mark.parametrize(
    "invalid", [b"\x80", b"\xc0\xaf", b"\xed\xa0\x80", b"\xf4\x90\x80\x80", b"\xe2\x82"]
)
def test_format_two_rejects_invalid_utf8_even_in_comments(tmp_path, run, invalid):
    prefix = '\ufeffformat 2\r\nengine unreal { project = "Québec 🗺" }\r\n# '.encode()
    (tmp_path / "Build.dh").write_bytes(prefix + invalid)
    run("check", code=2, stderr=f"byte {len(prefix) + 1}: invalid UTF-8\n")


@pytest.mark.parametrize(
    ("original", "replacement"),
    [
        ('to = "qa"', "to = @qa"),
        ('configuration = "development"', "configuration = development"),
    ],
)
def test_format_one_rejects_format_two_spellings(
    tmp_path, run, harbor_definitions, original, replacement
):
    (tmp_path / "Build.dh").write_text(
        harbor_definitions[0].replace(original, replacement), encoding="utf-8"
    )
    run("check", code=2)
