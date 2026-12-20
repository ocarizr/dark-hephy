"""Check that qualification skips cannot hide runner or test failures."""

import xml.etree.ElementTree as ET

import pytest

from build_checks.run_native_tests import NS, SKIP_MARKER, TRX, qualify_report


@pytest.mark.parametrize(
    ("outcome", "message", "expected_status", "expected_outcome"),
    [
        ("Failed", SKIP_MARKER + "optional fixture", 0, "NotExecuted"),
        ("Failed", "Assert failed. Blocked: fixture missing", 1, "Failed"),
        ("Failed", "Assert failed. receipt disagreed", 1, "Failed"),
        ("Aborted", SKIP_MARKER + "optional fixture", 1, "NotExecuted"),
    ],
    ids=["unrequested", "blocked", "executed-failure", "runner-aborted"],
)
def test_native_qualification_trx_preserves_failure(
    tmp_path, outcome, message, expected_status, expected_outcome
):
    raw = tmp_path / "raw.trx"
    report = tmp_path / "qualification.trx"
    raw.write_text(
        f"""<TestRun xmlns="{TRX}">
  <Results>
    <UnitTestResult testName="FixtureCase" outcome="Failed">
      <Output><ErrorInfo><Message>{message}</Message></ErrorInfo></Output>
    </UnitTestResult>
  </Results>
  <ResultSummary outcome="{outcome}">
    <Counters total="1" executed="1" passed="0" failed="1" notExecuted="0" />
  </ResultSummary>
</TestRun>""",
        encoding="utf-8",
    )
    assert qualify_report(raw, report, 1) == expected_status
    case = ET.parse(report).find("trx:Results/trx:UnitTestResult", NS)
    assert case.attrib["outcome"] == expected_outcome
    if expected_outcome == "NotExecuted":
        assert (
            case.findtext("trx:Output/trx:StdOut", namespaces=NS) == "optional fixture"
        )

    assert message in raw.read_text(encoding="utf-8")
