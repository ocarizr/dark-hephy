"""Reject missing or overridden native compile switches in captured commands."""

import pytest

from command_evidence import check_mode
from compile_probe import MODE_HEADER


@pytest.mark.parametrize(
    ("windows", "valid", "reverse_rtti", "exceptions_disabled"),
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
    windows, valid, reverse_rtti, exceptions_disabled
):
    check_mode(valid, "production", windows=windows)
    check_mode([reverse_rtti, *valid], "production", windows=windows)
    for invalid in (valid[1:], [*valid, reverse_rtti], [*valid, exceptions_disabled]):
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


def test_macos_requires_rtti_and_exceptions_for_the_system_cxx_abi():
    options = ["-frtti", "-fexceptions", "-include", str(MODE_HEADER)]
    check_mode(options, "macos", windows=False, rtti=True)
    for invalid in (
        options[1:],
        [*options, "-fno-rtti"],
        [*options, "-fno-exceptions"],
    ):
        with pytest.raises(ValueError, match="expected effective"):
            check_mode(invalid, "macos", windows=False, rtti=True)
