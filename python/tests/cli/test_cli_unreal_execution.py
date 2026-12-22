"""Cli unreal execution."""

import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time
import pytest
from cli_support.smoke_report import (
    RUNNING_ONE,
    encode_report,
    smoke_report,
    smoke_result,
)
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    install_python_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


@pytest.mark.parametrize(
    ("mode", "cli_code", "exit_code", "outcome"),
    [
        ("fail", 1, 47, "failed"),
        ("no-manifest", 3, 0, "evidence_unavailable"),
        ("wrong-receipt", 3, 0, "evidence_unavailable"),
        ("missing-binary", 3, 0, "evidence_unavailable"),
        ("unlisted-binary", 3, 0, "evidence_unavailable"),
    ],
)
def test_failed_build_stops_pipeline_and_keeps_step_result(
    tmp_path,
    run,
    runtime_build_fixture,
    monkeypatch,
    mode,
    cli_code,
    exit_code,
    outcome,
):
    _, _, _, _, define, _ = runtime_build_fixture
    define("build package")
    run("run", "qa", "--out", "prior")
    monkeypatch.setenv("BUILD_FIXTURE_MODE", mode)
    run("run", "qa", "--out", "failure", code=cli_code)
    directory = tmp_path / "failure"
    report = json.loads((directory / "step-1/build-result.json").read_text())
    assert report["outcome"] == outcome and report["exit_code"] == exit_code
    assert report["target"] == "Marina" and "binaries" not in report
    assert not (directory / "step-2").exists()


# First reproduced against 0.6.19 before changing the adapter.
def test_smoke_rejects_empty_report_after_success(
    tmp_path, run, runtime_build_fixture, monkeypatch
):
    fixture_smoke_editor(tmp_path, runtime_build_fixture, monkeypatch, b"", RUNNING_ONE)
    run("run", "qa", "--out", "smoke", code=3)
    output = tmp_path / "smoke"
    assert (output / "step-1/index.json").read_bytes() == b""
    assert (output / "step-1/automation.log").is_file()
    assert not (output / "step-2").exists()


def fixture_smoke_editor(tmp_path, runtime, monkeypatch, report, log, exit_code=0):
    _, _, write, _, define, (editor, _, _) = runtime
    define("test package")
    install_python_fixture(editor, monkeypatch)
    write(
        tmp_path / "Native & Project/Harbor.uproject",
        f"""import sys
from pathlib import Path
report = {report!r}
log = {log!r}
for arg in sys.argv[1:]:
    if report is not None and arg.startswith("-ReportExportPath="):
        (Path(arg.split("=", 1)[1]) / "index.json").write_bytes(report)
    if log is not None and arg.startswith("-abslog="):
        Path(arg.split("=", 1)[1]).write_bytes(log)
sys.exit({exit_code})
""",
    )


SMOKE_RUNS = [
    pytest.param(None, RUNNING_ONE, 0, 3, id="missing-report"),
    pytest.param(b'{"succeeded": 1', RUNNING_ONE, 0, 3, id="truncated"),
    pytest.param(b"[]", RUNNING_ONE, 0, 3, id="wrong-root"),
    pytest.param(b'{"tests": "\xff"}', RUNNING_ONE, 0, 3, id="invalid-utf8"),
    pytest.param(
        encode_report(smoke_report() | {"tests": {}}),
        RUNNING_ONE,
        0,
        3,
        id="wrong-tests",
    ),
    pytest.param(
        encode_report(smoke_report() | {"succeeded": "1"}),
        RUNNING_ONE,
        0,
        3,
        id="string-count",
    ),
    pytest.param(
        encode_report(smoke_report() | {"succeeded": -1}),
        RUNNING_ONE,
        0,
        3,
        id="negative",
    ),
    pytest.param(
        encode_report(smoke_report() | {"succeeded": 1.0}),
        RUNNING_ONE,
        0,
        3,
        id="fraction",
    ),
    pytest.param(
        encode_report(smoke_report() | {"succeeded": 2**32}),
        RUNNING_ONE,
        0,
        3,
        id="overflow",
    ),
    pytest.param(
        encode_report(smoke_report() | {"succeeded": 0, "tests": []}),
        RUNNING_ONE,
        0,
        3,
        id="zero",
    ),
    pytest.param(
        encode_report(smoke_report() | {"failed": 1}),
        RUNNING_ONE,
        0,
        3,
        id="summary-failure",
    ),
    pytest.param(
        encode_report(smoke_report() | {"inProcess": 1}),
        RUNNING_ONE,
        0,
        3,
        id="summary-incomplete",
    ),
    pytest.param(
        encode_report(smoke_report() | {"tests": [smoke_result("Fail")]}),
        RUNNING_ONE,
        0,
        3,
        id="failed-test",
    ),
    pytest.param(
        encode_report(smoke_report() | {"tests": [smoke_result("NotRun")]}),
        RUNNING_ONE,
        0,
        3,
        id="not-run-test",
    ),
    pytest.param(
        encode_report(smoke_report() | {"tests": [smoke_result(errors=1)]}),
        RUNNING_ONE,
        0,
        3,
        id="errors",
    ),
    pytest.param(
        encode_report(smoke_report() | {"succeeded": 2}),
        RUNNING_ONE,
        0,
        3,
        id="summary-mismatch",
    ),
    pytest.param(encode_report(smoke_report()), None, 0, 3, id="missing-log"),
    pytest.param(
        encode_report(smoke_report()),
        b"other: " + RUNNING_ONE,
        0,
        3,
        id="embedded-marker",
    ),
    pytest.param(
        encode_report(smoke_report()),
        RUNNING_ONE + RUNNING_ONE.replace(b"Running 1", b"Running 2"),
        0,
        3,
        id="log-mismatch",
    ),
    pytest.param(
        encode_report(smoke_report()), RUNNING_ONE, 47, 1, id="process-failed"
    ),
    pytest.param(encode_report(smoke_report()), RUNNING_ONE, 0, 0, id="passed"),
]


@pytest.mark.parametrize(("report", "log", "exit_code", "cli_code"), SMOKE_RUNS)
def test_named_pipeline_collects_smoke_and_retains_evidence(
    tmp_path, run, runtime_build_fixture, monkeypatch, report, log, exit_code, cli_code
):
    fixture_smoke_editor(
        tmp_path, runtime_build_fixture, monkeypatch, report, log, exit_code
    )
    run("run", "qa", "--out", "smoke", code=cli_code)
    output = tmp_path / "smoke"
    for name, data in (("index.json", report), ("automation.log", log)):
        retained = output / "step-1" / name
        if data is None:
            assert not retained.exists()
        else:
            assert retained.read_bytes() == data

    assert (output / "step-2").exists() == (cli_code == 0)


def test_preflight_compiles_then_validates_then_tests(
    tmp_path, run, runtime_build_fixture, monkeypatch
):
    _, _, write, _, define, (editor, _, _) = runtime_build_fixture
    define("validate")
    install_python_fixture(editor, monkeypatch)
    write(
        tmp_path / "Native & Project/Harbor.uproject",
        f"""import sys
from pathlib import Path
root = Path(sys.argv[0]).parent
marker = root / "validation"
if "-run=DataValidation" in sys.argv:
    assert (root / "Binaries").is_dir()
    marker.touch()
else:
    assert marker.is_file()
    for arg in sys.argv[1:]:
        if arg.startswith("-ReportExportPath="):
            (Path(arg.split("=", 1)[1]) / "index.json").write_bytes({encode_report(smoke_report())!r})
        if arg.startswith("-abslog="):
            Path(arg.split("=", 1)[1]).write_text(
                "LogAutomationCommandLine: Display: Running 1 Automation Tests", encoding="utf-8"
            )
""",
    )
    run("run", "preflight", "--out", "preflight", stderr="")
    report = json.loads((tmp_path / "preflight/step-1/build-result.json").read_text())
    assert report["target"] == "HarborClient"
    assert report["outcome"] == "succeeded"
    assert (tmp_path / "preflight/step-3/index.json").is_file()


@pytest.mark.parametrize(
    ("step", "fixture_option", "report"),
    [
        ("build", "BUILD_FIXTURE_MODE", "build-result.json"),
        (
            'package { configuration = "shipping" }',
            "PACKAGE_FIXTURE_MODE",
            "package-result.json",
        ),
    ],
)
def test_cancelled_unreal_step_stops_before_packaging(
    tmp_path, runtime_build_fixture, monkeypatch, step, fixture_option, report
):
    if sys.platform == "win32":
        import ctypes

        if not ctypes.windll.kernel32.GetConsoleCP():
            pytest.skip("Console required to deliver CTRL_BREAK_EVENT")

    _, _, _, _, define, _ = runtime_build_fixture
    define(f"{step} package")
    monkeypatch.setenv(fixture_option, "cancel")
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    output = tmp_path / "cancelled"
    flags = subprocess.CREATE_NEW_PROCESS_GROUP if sys.platform == "win32" else 0
    with subprocess.Popen(
        [binary, "run", "qa", "--out", output],
        cwd=tmp_path,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        creationflags=flags,
    ) as process:
        try:
            deadline = time.monotonic() + 8
            while not (output / "step-1/child.json").exists():
                assert process.poll() is None and time.monotonic() < deadline
                time.sleep(0.02)

            cancellation = (
                signal.CTRL_BREAK_EVENT if sys.platform == "win32" else signal.SIGTERM
            )
            process.send_signal(cancellation)
            (tmp_path / "Native & Project/release").touch()
            stdout, stderr = process.communicate(timeout=12)
        finally:
            if process.poll() is None:
                process.kill()

    assert process.returncode == 3, (stdout, stderr)
    result = json.loads((output / "step-1" / report).read_text())
    assert result["outcome"] == "cancelled"
    assert not (output / "step-2").exists()
