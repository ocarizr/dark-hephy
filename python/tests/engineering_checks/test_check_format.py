import pytest

from python.formatting.check_format import (
    BRANCH_SPACING,
    Shell,
    Script,
    python_branch_gaps,
    python_gaps,
    run_tool,
    script_diagnostics,
    script_spacing,
    workflow_scripts,
)
from python.formatting.block_spacing import cpp_spacing


@pytest.mark.parametrize(
    ("source", "expected"),
    [
        ("if ready:\n    work()\nelse:\n    stop()\nfinish()\n", {5}),
        ("try:\n    work()\nfinally:\n    stop()\n\nfinish()\n", set()),
        ("def f():\n    if ready:\n        work()\n", set()),
        ('if ready:\n    value = """a\n\nb"""\nfinish()\n', {5}),
    ],
)
def test_python_spacing(source, expected):
    assert python_gaps(source) == expected


@pytest.mark.parametrize(
    ("shell", "source", "expected"),
    [
        (
            Shell.BASH,
            "if ok; then\n  run\nelif retry; then\n  again\nelse\n  stop\nfi\nfinish\n",
            {8},
        ),
        (Shell.BASH, "first() {\n  echo first\n}\nsecond() {\n  echo second\n}\n", {4}),
        (Shell.BASH, "if ok; then\n  run\nfi\n\nfinish\n", set()),
        (Shell.POWERSHELL, "try { Work }\nfinally { Stop }\nFinish\n", {3}),
        (Shell.POWERSHELL, "do { Work } while ($ready)\n\nFinish\n", set()),
        (Shell.POWERSHELL, "if ($ready) { Work }\nelse { Stop }\nFinish\n", {3}),
    ],
)
def test_script_spacing(shell, source, expected):
    assert {line for line, _ in script_spacing(shell, source)} == expected


def test_workflow_shell_defaults_and_offsets():
    scripts = list(
        workflow_scripts("""defaults:
  run:
    shell: bash
jobs:
  quality:
    runs-on: ubuntu-latest
    steps:
      - run: |
          if ready; then
            work
          fi
          finish
      - shell: pwsh
        run: Write-Host hello
""")
    )
    assert [(script.shell, script.first_line) for script in scripts] == [
        (Shell.BASH, 9),
        (Shell.POWERSHELL, 14),
    ]
    assert {
        line for line, _ in script_spacing(scripts[0].shell, scripts[0].source)
    } == {4}


@pytest.mark.parametrize(
    ("shell", "source", "branch_line"),
    [
        (Shell.BASH, "if ok; then\n  run\n\nelse\n  stop\nfi\n", 4),
        (Shell.POWERSHELL, "try { Work }\n\nfinally { Stop }\n", 3),
        (Shell.POWERSHELL, "do { Work }\n\nuntil ($done)\n", 3),
    ],
)
def test_disconnected_script_continuation(shell, source, branch_line):
    assert (branch_line, BRANCH_SPACING) in set(script_spacing(shell, source))
    assert not list(script_spacing(shell, source.replace("\n\n", "\n")))


def test_cpp_disconnected_continuations():
    source = b"void f() {\nif (x) {\n}\n\nelse {\n}\n\ndo {\n}\n\nwhile (x);\n}\n"
    assert set(cpp_spacing(source)) == {(4, True), (10, True)}
    corrected = source.replace(b"\n\nelse", b"\nelse").replace(b"\n\nwhile", b"\nwhile")
    assert not list(cpp_spacing(corrected))


def test_python_disconnected_continuation():
    source = "if ready:\n    work()\n\nelse:\n    stop()\n"
    assert list(python_branch_gaps(source)) == [4]
    assert not list(python_branch_gaps(source.replace("\n\n", "\n")))
    assert not list(python_branch_gaps("result = (x if ready\n\n          else y)\n"))


def test_python_formatter_expands_inline_suite():
    compact = "if ready: work()\n"
    formatted = run_tool("ruff", "format", "-", source=compact).stdout
    assert formatted == "if ready:\n    work()\n"
    assert run_tool("ruff", "format", "-", source=formatted).stdout == formatted


def test_script_diagnostics_map_workflow_lines_and_are_repeatable():
    script = Script(Shell.BASH, 21, "if ok; then\n  run\nfi\nfinish\n")
    diagnostics = list(script_diagnostics(script))
    assert [line for line, _ in diagnostics] == [24]
    assert list(script_diagnostics(script)) == diagnostics
    corrected = Script(
        script.shell, script.first_line, script.source.replace("fi\n", "fi\n\n")
    )
    assert not list(script_diagnostics(corrected))
    assert not list(script_diagnostics(corrected))
