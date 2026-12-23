"""Reject missing or overridden native compile switches in captured commands."""

import pytest

from command_evidence import check_mode
from compile_probe import MODE_HEADER


@pytest.mark.parametrize(
    ("windows", "valid", "rtti_enabled", "exceptions_disabled"),
    [
        (
            True,
            ["/GR-", "/EHsc", "/WX", f"/FI{MODE_HEADER}"],
            "/GR",
            "/EHs-c-",
        ),
        (
            False,
            ["-fno-rtti", "-fexceptions", "-include", str(MODE_HEADER)],
            "-frtti",
            "-fno-exceptions",
        ),
    ],
)
def test_mode_requires_effective_switches(
    windows, valid, rtti_enabled, exceptions_disabled
):
    check_mode(valid, "production", windows=windows)
    check_mode([rtti_enabled, *valid], "production", windows=windows)
    for invalid in (valid[1:], [*valid, rtti_enabled], [*valid, exceptions_disabled]):
        with pytest.raises(ValueError, match="expected effective"):
            check_mode(invalid, "production", windows=windows)


@pytest.mark.parametrize("flag", ["/WX-", "/EHsc-"])
def test_msvc_rejects_later_warning_or_exception_override(flag):
    with pytest.raises(ValueError, match="expected effective"):
        check_mode(
            ["/GR-", "/EHsc", "/WX", f"/FI{MODE_HEADER}", flag],
            "production",
            windows=True,
        )
