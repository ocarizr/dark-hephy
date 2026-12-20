"""Report optional qualification intent and check its filesystem prerequisites."""

import os
from pathlib import Path

import pytest


def require_request(requested, reason):
    if not requested:
        pytest.skip(f"Skipped: {reason}")


def require(condition, reason):
    if not condition:
        pytest.fail(f"Blocked: {reason}", pytrace=False)


def require_path(variable, description, *, directory=False):
    value = os.environ.get(variable)
    require(value, f"Set {variable} to {description}")
    path = Path(value)
    try:
        exists = path.is_dir() if directory else path.is_file()
        if exists:
            return path.resolve(strict=True)
    except OSError as error:
        pytest.fail(f"Blocked: cannot access {variable}: {error}", pytrace=False)

    pytest.fail(f"Blocked: {variable} must name {description}: {path}", pytrace=False)
