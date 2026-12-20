"""Cli variables."""

import os
from pathlib import Path
import subprocess
import pytest
from cli_support.cli_fixtures import run as run


def test_variable_modules_and_scopes_are_checked_offline(tmp_path, run):
    modules = tmp_path / "settings"
    modules.mkdir()
    (modules / "base.dh").write_text(
        'format 2\nexport let public = $helper\nlet helper = "base"\n',
        encoding="utf-8",
    )
    (modules / "override.dh").write_text(
        'format 2\nimport "base.dh" as base\n'
        'export let public = $base.public\nlet helper = "override"\n',
        encoding="utf-8",
    )
    entry = tmp_path / "project"
    entry.mkdir()
    (entry / "Build.dh").write_text(
        """format 2
let global = $shared.public
let copy = $again.public
import "../settings/override.dh" as shared
import "../settings/./override.dh" as again
engine unreal { project = "Game.uproject" }
pipeline qa { let chosen = $global let global = true validate }
pipeline prod { let chosen = $global let global = -1 validate }
""",
        encoding="utf-8",
    )
    assert run("check", "--file", "project/Build.dh") == "Definition valid\n"


def test_nested_module_aliases_are_private_and_cycles_point_to_the_closing_import(
    tmp_path, run
):
    entry = (
        b'format 2\nimport "outer.dh" as outer\nlet a = $inner.value\n'
        b'engine unreal { project = "Game.uproject" }\n'
    )
    (tmp_path / "Build.dh").write_bytes(entry)
    modules = tmp_path / "settings"
    modules.mkdir()
    (tmp_path / "outer.dh").write_bytes(
        b'format 2\nimport "settings/inner.dh" as inner\n'
    )
    inner = modules / "inner.dh"
    inner.write_bytes(b"format 2\nexport let value = true\n")
    alias_byte = entry.index(b"$inner") + 1
    run(
        "check",
        code=2,
        stderr=f"{tmp_path.resolve() / 'Build.dh'}: byte {alias_byte}: "
        "unknown module alias 'inner'\n",
    )

    content = b'format 2\nimport "../outer.dh" as outer\n'
    inner.write_bytes(content)
    closing_byte = content.index(b'"') + 1
    run(
        "check",
        code=2,
        stderr=(
            f"{inner.resolve()}: byte {closing_byte}: "
            f"cyclic module import '{(tmp_path / 'outer.dh').resolve()}'\n"
        ),
    )


VARIABLE_DIAGNOSTICS = [
    ("let a = 1 let a = 2", None, "a = 2", "duplicate variable 'a'", False),
    (
        "pipeline qa { let a = 1 let a = 2 validate }",
        None,
        "a = 2",
        "duplicate variable 'a'",
        False,
    ),
    ("let a = $missing", None, "$missing", "unknown variable 'missing'", False),
    (
        "let a = $missing.name",
        None,
        "$missing.name",
        "unknown module alias 'missing'",
        False,
    ),
    ("let a = $b let b = $a", None, "$a", "a -> b -> a", False),
    (
        "let outer = $local pipeline qa { let local = 1 validate }",
        None,
        "$local",
        "unknown variable 'local'",
        False,
    ),
    (
        "pipeline qa { let local = 1 validate } pipeline prod { let a = $local validate }",
        None,
        "$local",
        "unknown variable 'local'",
        False,
    ),
    (
        'import "values.dh" as config let a = $config.helper',
        "let helper = 1",
        "$config.helper",
        "variable 'helper' is private",
        False,
    ),
    (
        'import "values.dh" as config let a = $config.absent',
        "export let helper = 1",
        "$config.absent",
        "unknown variable 'absent'",
        False,
    ),
    (
        'import "values.dh" as config let a = $helper',
        "export let helper = 1",
        "$helper",
        "unknown variable 'helper'",
        False,
    ),
    (
        'import "values.dh" as config let helper = 1',
        "# Québec\r\nexport let a = $helper",
        "$helper",
        "unknown variable 'helper'",
        True,
    ),
    (
        'import "values.dh" as config',
        'import "./Build.dh" as entry',
        '"./Build.dh"',
        "cyclic module import",
        True,
    ),
    (
        'import "values.dh" as config',
        'import "missing.dh" as absent',
        '"missing.dh"',
        "cannot open module",
        True,
    ),
    (
        'import "values.dh" as config',
        "pipeline hidden { validate }",
        "pipeline",
        "module declaration",
        True,
    ),
    (
        'import "values.dh" as config',
        "# Québec\r\nexport let a = 01",
        "01",
        "invalid integer literal",
        True,
    ),
    (
        'import "values.dh" as config',
        None,
        '"values.dh"',
        "cannot open module",
        False,
    ),
    (
        'import "values.dh" as config import "again.dh" as config',
        "let a = 1",
        "config",
        "duplicate module alias 'config'",
        False,
    ),
    ("export let a = 1", None, "export", "module declaration", False),
    (
        "let a = $config.name.extra",
        None,
        "$config.name.extra",
        "invalid variable reference",
        False,
    ),
    (
        "let a = 9223372036854775808",
        None,
        "9223372036854775808",
        "invalid integer literal",
        False,
    ),
    (
        'import "values.dh" as config',
        "let a = $b let b = $a",
        "$a",
        "a -> b -> a",
        True,
    ),
    (
        'import "values.dh" as config',
        "export let a = 1 let a = 2",
        "a = 2",
        "duplicate variable 'a'",
        True,
    ),
]


@pytest.mark.parametrize(
    "entry,module,anchor,diagnostic,in_module",
    VARIABLE_DIAGNOSTICS,
)
def test_variable_diagnostics(tmp_path, entry, module, anchor, diagnostic, in_module):
    source = f'format 2\n{entry}\nengine unreal {{ project = "Game.uproject" }}\n'
    entry_path = tmp_path / "Build.dh"
    entry_path.write_bytes(source.encode())
    module_path = tmp_path / "values.dh"
    if module is not None:
        module = "\ufeffformat 2\r\n" + module
        module_path.write_bytes(module.encode())

    result = subprocess.run(
        [Path(os.environ["DARKHEPHY_BINARY"]).resolve(), "check"],
        cwd=tmp_path,
        capture_output=True,
        encoding="utf-8",
        timeout=15,
    )
    origin = module_path if in_module else entry_path
    text = module if in_module else source
    byte = text.encode().rindex(anchor.encode()) + 1
    assert result.returncode == 2, result
    assert f"{origin.name}: byte {byte}: " in result.stderr
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    "source,anchor,diagnostic",
    [
        ("format 1\nlet a = 1", " a", "unknown or duplicate declaration: let"),
        (
            "format 1\nparameter a { type = boolean default = true }",
            " a",
            "unknown or duplicate declaration: parameter",
        ),
        ("format 2\npipeline qa { let local = 1 }", "}", "empty pipeline"),
    ],
)
def test_variables_require_format_two_and_a_real_pipeline_step(
    tmp_path, run, source, anchor, diagnostic
):
    entry = f'{source}\nengine unreal {{ project = "Game.uproject" }}\n'
    (tmp_path / "Build.dh").write_bytes(entry.encode())
    expected_byte = entry.index(anchor) + 1
    run("check", code=2, stderr=f"byte {expected_byte}: {diagnostic}\n")
