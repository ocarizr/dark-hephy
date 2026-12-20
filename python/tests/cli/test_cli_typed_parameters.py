"""Cli typed parameters."""

import json
import os
from pathlib import Path
import subprocess
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


TYPED_PARAMETER_DIAGNOSTICS = [
    (
        'parameter p { type = configuration default = "development" }',
        '"development"',
        "expected configuration, got string",
    ),
    (
        "parameter p { type = configuration default = editor }",
        "editor",
        "expected configuration, got bare identifier 'editor'",
    ),
    (
        "parameter p { type = integer default = 9223372036854775808 }",
        "9223372036854775808",
        "invalid integer literal",
    ),
    (
        "parameter p { type = boolean default = 1 }",
        "1 }",
        "expected boolean, got integer",
    ),
    ("parameter p { default = true }", "}", "missing required field: type"),
    (
        "parameter p { type = other default = true }",
        "other",
        "unknown parameter type 'other'",
    ),
    (
        "parameter p { type = boolean default = true default = false }",
        "default = false",
        "duplicate field: default",
    ),
    (
        "parameter p { type = store default = @missing }",
        "@missing",
        "unknown store 'missing'",
    ),
    (
        "parameter p { type = store default = @night }",
        "@night",
        "'night' is declared as scene",
    ),
    (
        "parameter p { type = scene default = @engine.default }",
        "@engine.default",
        "environment",
    ),
    (
        "parameter p { type = string default = @qa }",
        "@qa",
        "expected string, got resource reference",
    ),
    (
        "parameter p { type = store default = $q } let q = @night",
        "$q",
        "expected store, got scene reference '@night'",
    ),
    (
        "parameter p { type = store default = $q } let q = @qa",
        "@qa",
        "ambiguous resource initializer '@qa' names scene, store",
    ),
    (
        "parameter p { type = boolean default = $q } let q = $p",
        "$p",
        "cyclic variable binding: p -> q -> p",
    ),
    (
        "let p = true parameter p { type = boolean default = true }",
        "p {",
        "duplicate variable 'p'",
    ),
    (
        "parameter p { type = boolean default = true } let p = true",
        "p = true",
        "duplicate variable 'p'",
    ),
    (
        "pipeline drop { parameter p { type = boolean default = true } validate }",
        "parameter",
        "parameter declarations are only allowed in the entry file",
    ),
    (
        "let wrong = @night pipeline drop { publish { to = $wrong } }",
        "$wrong",
        "expected store, got scene reference '@night'",
    ),
    (
        "pipeline drop { build { target = $name } }",
        "$name",
        "unknown variable 'name'",
    ),
    (
        'parameter p { type = store default = "qa" }',
        '"qa"',
        "expected store, got string",
    ),
    (
        "let wrong = development pipeline drop { build { target = $wrong } }",
        "$wrong",
        "expected string, got configuration",
    ),
    (
        'let wrong = "9Invalid" pipeline drop { build { target = $wrong } }',
        "$wrong",
        "invalid build target name",
    ),
    (
        'let path = "" pipeline drop { package } store other { provider = directory path = $path }',
        "$path",
        "expected a nonempty store field",
    ),
    (
        'let pin = "invalid" environment custom { tool kit { version = $pin } }',
        "$pin",
        "expected a version with one to four unsigned 32-bit decimal components",
    ),
    (
        "let strict = true pipeline drop { package { scenes = [$strict] } }",
        "$strict",
        "expected scene, got boolean",
    ),
    (
        "let list = @night pipeline drop { package { scenes = $list } }",
        "$list",
        "expected an array of scene references, got a variable reference",
    ),
    (
        "let same = @night pipeline drop { package { scenes = [@night, $same] } }",
        "$same",
        "duplicate scene",
    ),
]


@pytest.mark.parametrize(
    ("declarations", "anchor", "diagnostic"),
    TYPED_PARAMETER_DIAGNOSTICS,
)
def test_typed_parameter_diagnostics(tmp_path, declarations, anchor, diagnostic):
    suffix = (
        '\r\nengine unreal { project = "Game.uproject" scenes = { '
        'qa = "/Game/Maps/QA" night = "/Game/Maps/Night" } }\r\n'
        'store qa { provider = directory path = "out/qa" }\r\n'
    )
    source = ("\ufeff# Québec\r\nformat 2\r\n" + declarations + suffix).encode()
    definition = tmp_path / "original.dh"
    definition.write_bytes(source)
    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check", "--file", definition],
        cwd=tmp_path,
        capture_output=True,
        encoding="utf-8",
        timeout=15,
    )
    byte = source.index(anchor.encode()) + 1
    assert result.returncode == 2, result
    assert f"byte {byte}: " in result.stderr
    assert diagnostic in result.stderr
    if diagnostic != "duplicate scene":
        assert f"original.dh: byte {byte}: " in result.stderr


@pytest.mark.parametrize(
    ("module_body", "default", "source_name", "anchor", "diagnostic"),
    [
        (
            "let hidden = development",
            "$defaults.hidden",
            "Build.dh",
            "$defaults.hidden",
            "variable 'hidden' is private",
        ),
        (
            "export let choice = @qa",
            "$defaults.choice",
            "defaults.dh",
            "@qa",
            "ambiguous resource initializer",
        ),
        (
            "parameter hidden { type = boolean default = true }",
            "development",
            "defaults.dh",
            "parameter",
            "module declaration",
        ),
    ],
)
def test_typed_defaults_report_original_module_or_use_site(
    tmp_path, module_body, default, source_name, anchor, diagnostic
):
    header = "\ufeff# Québec\r\nformat 2\r\n"
    entry = (
        header + 'import "defaults.dh" as defaults\r\n'
        f"parameter flavor {{ type = configuration default = {default} }}\r\n"
        'engine unreal { project = "Game.uproject" scenes = { qa = "/Game/QA" } }\r\n'
        'store qa { provider = directory path = "out/qa" }\r\n'
    )
    (tmp_path / "Build.dh").write_bytes(entry.encode())
    (tmp_path / "defaults.dh").write_bytes((header + module_body).encode())
    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check"],
        cwd=tmp_path,
        capture_output=True,
        encoding="utf-8",
        timeout=15,
    )
    byte = (tmp_path / source_name).read_bytes().index(anchor.encode()) + 1
    assert result.returncode == 2, result
    assert f"{source_name}: byte {byte}: " in result.stderr
    assert diagnostic in result.stderr


def test_typed_workflow_matches_literal_plan_and_runtime_evidence(
    tmp_path, run, runtime_build_fixture, monkeypatch
):
    _, platform, write, _, _, _ = runtime_build_fixture
    monkeypatch.delenv("PACKAGE_FIXTURE_MODE", raising=False)
    shared = """
format 2
engine unreal { project = "Native & Project/Harbor.uproject" }
environment inspection {}
"""
    literal = (
        shared
        + f"""
pipeline qa {{
    environment = @inspection
    package {{ role = game configuration = development platform = {platform} target = "Marina" }}
}}
"""
    )
    write(
        tmp_path / "defaults.dh",
        "format 2\nexport let flavor = $default_configuration\nlet default_configuration = development\n",
    )
    typed = (
        shared
        + f"""
import "defaults.dh" as defaults
parameter flavor {{ type = configuration default = $defaults.flavor }}
parameter recipe {{ type = environment default = @inspection }}
parameter host {{ type = platform default = {platform} }}
pipeline qa {{
    environment = $recipe
    package {{ role = $kind configuration = $flavor platform = $host target = $selected }}
    let kind = game
    let selected = "Marina"
}}
"""
    )
    for label, source in (("literal", literal), ("typed", typed)):
        write(tmp_path / "Build.dh", source)
        assert run("check", stderr="") == "Definition valid\n"
        reports = [
            json.loads(run(command, "qa", "--json", stderr=""))
            for command in ("plan", "doctor")
        ]
        run("run", "qa", "--out", label, stderr="")
        step = tmp_path / label / "step-1"
        result = json.loads((step / "package-result.json").read_text(encoding="utf-8"))
        assert result["outcome"] == "succeeded"
        assert (step / "archive/packaged.bin").read_bytes() == b"package"
        if label == "literal":
            literal_reports = reports
            literal_identity = result["identity"]
        else:
            assert reports == literal_reports
            assert result["identity"] == literal_identity

    assert literal_identity["configuration"] == "development"
    assert literal_identity["target"] == "Marina"
