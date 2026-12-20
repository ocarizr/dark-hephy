"""Run C++ MSTest and publish qualification skips in a separate TRX report."""

import argparse
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET


TRX = "http://microsoft.com/schemas/VisualStudio/TeamTest/2010"
NS = {"trx": TRX}
SKIP_MARKER = "Assert failed. [DarkHephy qualification skipped] "


def qualify_report(raw_path, report_path, runner_status):
    report = ET.parse(raw_path)
    summary = report.find("trx:ResultSummary", NS)
    counters = summary.find("trx:Counters", NS)
    skipped = 0
    for case in report.findall("trx:Results/trx:UnitTestResult", NS):
        message = case.findtext(
            "trx:Output/trx:ErrorInfo/trx:Message", default="", namespaces=NS
        )
        if case.attrib["outcome"] == "Failed" and message.startswith(SKIP_MARKER):
            reason = message.removeprefix(SKIP_MARKER)
            case.set("outcome", "NotExecuted")
            output = case.find("trx:Output", NS)
            output.remove(output.find("trx:ErrorInfo", NS))
            ET.SubElement(output, f"{{{TRX}}}StdOut").text = reason
            print(f"Skipped {case.attrib['testName']}: {reason}")
            skipped += 1
        elif case.attrib["outcome"] == "Failed":
            print(f"Failed {case.attrib['testName']}: {message}")

    failed = int(counters.attrib["failed"])
    counters.set("failed", str(failed - skipped))
    counters.set("executed", str(int(counters.attrib["executed"]) - skipped))
    counters.set("notExecuted", str(int(counters.attrib["notExecuted"]) + skipped))
    # A normal assertion-only VSTest run reports Failed and exits 1. Preserve
    # aborted runs, missing discovery and all other runner-level errors.
    only_skips = (
        runner_status == 1
        and failed == skipped > 0
        and summary.attrib["outcome"] == "Failed"
        and not report.findall("trx:ResultSummary/trx:RunInfos/trx:RunInfo", NS)
        and all(
            int(counters.get(key, "0")) == 0
            for key in (
                "error",
                "timeout",
                "aborted",
                "passedButRunAborted",
                "disconnected",
            )
        )
    )
    if only_skips:
        summary.set("outcome", "Completed")

    ET.register_namespace("", TRX)
    report.write(report_path, encoding="utf-8", xml_declaration=True)
    print(
        f"MSTest qualification: {counters.attrib['passed']} passed, "
        f"{counters.attrib['notExecuted']} skipped, {counters.attrib['failed']} failed or blocked"
    )
    return 0 if only_skips else runner_status


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runner", required=True, type=Path)
    parser.add_argument("--report", required=True, type=Path)
    parser.add_argument("--filter")
    parser.add_argument("suites", nargs="+", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[3]
    report = args.report.resolve()
    raw = report.with_name(f"{report.stem}.raw.trx")
    report.parent.mkdir(parents=True, exist_ok=True)
    raw.unlink(missing_ok=True)
    report.unlink(missing_ok=True)
    command = [
        args.runner,
        *(suite.resolve() for suite in args.suites),
        f"/Settings:{root / 'build/tests.runsettings'}",
        f"/ResultsDirectory:{report.parent}",
        f"/Logger:trx;LogFileName={raw.name}",
    ]
    if args.filter:
        command.append(f"/TestCaseFilter:{args.filter}")

    result = subprocess.run(
        command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False
    )
    raw.with_suffix(".log").write_bytes(result.stdout)
    if not raw.is_file():
        raise SystemExit(f"VSTest did not produce {raw} (exit {result.returncode})")

    status = qualify_report(raw, report, result.returncode)
    if status:
        print(result.stdout.decode(errors="replace"))

    return status


if __name__ == "__main__":
    raise SystemExit(main())
