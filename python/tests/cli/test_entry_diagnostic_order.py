"""Compatibility when a definition contains both syntax and contextual errors."""

from cli_support.cli_fixtures import run as run
import pytest


@pytest.mark.parametrize(
    ("body", "marker", "message", "file_qualified"),
    [
        (
            'format 2 engine unreal { project = "" field = [ }',
            '""',
            "expected a project path",
            False,
        ),
        (
            'format 1 store qa { provider = "directory" path = "out" } store repeat { provider = "directory" path = "out" } store repeat [',
            "repeat [",
            "duplicate store: repeat",
            False,
        ),
        (
            "format 2 pipeline delivery { package { configuration = unknown scenes = [ } }",
            "unknown",
            "unknown build configuration: unknown",
            False,
        ),
        (
            "format 2 content_policy qa { editor_content = unknown restricted_paths = [ }",
            "unknown",
            "unknown content policy severity 'unknown'; expected ignore, report or block",
            False,
        ),
        (
            'format 2 import "/rooted.dh" alias_missing',
            '"/rooted.dh"',
            "expected a relative .dh module path",
            True,
        ),
        (
            'format 2 parameter jobs { type = integer default = "bad" } *',
            '"bad"',
            "expected integer, got string",
            True,
        ),
        (
            'format 2 engine unreal { project = @wrong } import "/rooted.dh" as x',
            "@wrong",
            "expected a string, got a reference",
            False,
        ),
    ],
)
def test_entry_reports_the_first_diagnostic(
    tmp_path, run, body, marker, message, file_qualified
):
    prefix = "\ufeff# Québec\r\n"
    source = prefix + body
    path = tmp_path / "Build.dh"
    path.write_bytes(source.encode())
    start = len(source[: source.index(marker)].encode()) + 1
    qualified = f"{path}: " if file_qualified else ""
    assert run("check", code=2, stderr=f"{qualified}byte {start}: {message}\n") == ""
