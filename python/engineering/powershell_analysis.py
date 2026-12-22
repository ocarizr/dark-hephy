"""Invoke PowerShell's parser without executing the analyzed input."""

import json
from pathlib import Path

from python.formatting.check_format import run_tool


def powershell_functions(source):
    result = run_tool(
        "pwsh",
        "-NoLogo",
        "-NoProfile",
        "-NonInteractive",
        "-File",
        str(Path(__file__).with_name("analyze_powershell.ps1")),
        source=source,
    )
    if result.returncode:
        raise ValueError(result.stderr.strip() or "PowerShell syntax analysis failed")

    for item in json.loads(result.stdout):
        name, line, span, complexity, nesting, tokens = item
        yield name, line, span, complexity, nesting, tuple(tokens)
