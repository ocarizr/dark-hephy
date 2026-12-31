"""Run the shared QA-02 definition through production composition and controlled Unreal tools."""

import json
import os
from pathlib import Path

import pytest

from cli_support.fixtures import run as run
from cli_support.unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    install_python_fixture,
    runtime_build_fixture as runtime_build_fixture,
)
from cli_support.smoke_report import (
    RUNNING_ONE,
    encode_report,
    smoke_report,
    smoke_result,
)

DEFINITION = (
    Path(__file__).resolve().parents[3] / "fixtures/engine-conformance/Build.dh"
)
INPUT = ("--input", "flavor=development")


@pytest.fixture
def unreal_conformance(tmp_path, runtime_build_fixture, monkeypatch):
    (tmp_path / "Build.dh").write_bytes(DEFINITION.read_bytes())
    _, _, write, _, _, (editor, _, _) = runtime_build_fixture
    install_python_fixture(editor, monkeypatch)

    def prepare(report, log=RUNNING_ONE, status=0, preflight=False):
        # Dispatch before reading the project argument, which must stay valid Unreal JSON.
        helpers = tmp_path / "editor-hooks"
        monkeypatch.setenv(
            "PYTHONPATH",
            os.pathsep.join((str(helpers), os.environ.get("PYTHONPATH", ""))),
        )
        write(
            helpers / "sitecustomize.py",
            f"""import os
import sys
from pathlib import Path
project = Path(sys.argv[0])
if project.suffix == ".uproject":
    trace = project.parent / "editor-order"
    if "-run=DataValidation" in sys.argv:
        if {preflight!r}:
            assert (project.parent / "Binaries").is_dir()
        trace.write_text("validate\\n", encoding="utf-8")
    else:
        assert trace.read_text(encoding="utf-8") == "validate\\n"
        trace.write_text("validate\\ntest\\n", encoding="utf-8")
        for arg in sys.argv[1:]:
            report = {report!r}
            if report is not None and arg.startswith("-ReportExportPath="):
                (Path(arg.split("=", 1)[1]) / "index.json").write_bytes(report)
            if arg.startswith("-abslog="):
                Path(arg.split("=", 1)[1]).write_bytes({log!r})
        os._exit({status})
""",
        )
        return tmp_path / "Native & Project/editor-order"

    return prepare, editor


def test_unreal_shared_pipeline_runs_in_order_and_collects_products(
    tmp_path, run, unreal_conformance
):
    report = encode_report(smoke_report())
    trace = unreal_conformance[0](report)
    run("check", *INPUT)
    preview = json.loads(run("plan", "qa", "--json", *INPUT))
    assert preview["engine_provider"] == "unreal"
    assert [step["operation"] for step in preview["steps"]] == [
        "validate",
        "test",
        "package",
    ]
    assert not trace.exists()
    run("run", "qa", "--out", "pipeline", *INPUT)
    assert trace.read_text(encoding="utf-8").splitlines() == ["validate", "test"]
    output = tmp_path / "pipeline"
    assert (output / "step-2/index.json").read_bytes() == report
    assert (output / "step-2/automation.log").read_bytes() == RUNNING_ONE
    package = json.loads((output / "step-3/package-result.json").read_text())
    assert (package["role"], package["configuration"], package["target"]) == (
        "game",
        "development",
        "Marina",
    )
    assert package["outcome"] == "succeeded"
    assert (output / "step-3/archive/packaged.bin").read_bytes() == b"package"


@pytest.mark.skipif(os.name != "nt", reason="Windows workflow resume inputs")
@pytest.mark.parametrize("configured", ["none", "receipt", "pin", "both"])
def test_windows_workflow_checks_ugs_resume_pair_before_effects(
    tmp_path, run, unreal_conformance, monkeypatch, configured
):
    trace = unreal_conformance[0](encode_report(smoke_report()))
    for key, selected, value in (
        ("DARKHEPHY_UGS_RESUME_RECEIPT", "receipt", "retained.json"),
        ("DARKHEPHY_UGS_RESUME_SHA256", "pin", "0" * 64),
    ):
        if configured in {selected, "both"}:
            monkeypatch.setenv(key, value)
        else:
            monkeypatch.delenv(key, raising=False)

    args = ("run", "qa", "--out", "pipeline", *INPUT)
    if configured in {"receipt", "pin"}:
        run(
            *args,
            code=2,
            stderr="Set both the UGS resume receipt and its independent SHA-256 pin\n",
        )
        assert not trace.exists()
        assert not any((tmp_path / "pipeline").iterdir())
    else:
        run(*args)
        assert trace.read_text(encoding="utf-8").splitlines() == ["validate", "test"]


def test_unreal_shared_compile_and_preflight_collect_evidence(
    tmp_path, run, unreal_conformance
):
    trace = unreal_conformance[0](encode_report(smoke_report()), preflight=True)
    output = run("run", "preflight", "--out", "preflight", *INPUT)
    assert (
        output.index("build_editor ->")
        < output.index("validate ->")
        < output.index("test ->")
    )
    run("run", "compile", "--out", "compile", *INPUT)
    for output, target in (("compile", "Marina"), ("preflight", "HarborClient")):
        result = json.loads(
            (tmp_path / output / "step-1/build-result.json").read_text()
        )
        assert result["target"] == target and result["outcome"] == "succeeded"

    assert trace.read_text(encoding="utf-8").splitlines() == ["validate", "test"]
    assert (tmp_path / "preflight/step-3/index.json").read_bytes() == encode_report(
        smoke_report()
    )


@pytest.mark.parametrize(
    ("report", "log", "native_status", "cli_status"),
    [
        (None, RUNNING_ONE, 0, 3),
        (b"{", RUNNING_ONE, 0, 3),
        (encode_report(smoke_report() | {"inProcess": 1}), RUNNING_ONE, 0, 3),
        (
            encode_report(smoke_report() | {"tests": [smoke_result("Fail")]}),
            RUNNING_ONE,
            0,
            3,
        ),
        (
            encode_report(smoke_report()),
            RUNNING_ONE.replace(b"Running 1", b"Running 2"),
            0,
            3,
        ),
        (encode_report(smoke_report()), RUNNING_ONE, 47, 1),
    ],
    ids=["missing", "malformed", "incomplete", "failed", "mismatched", "native-failed"],
)
def test_unreal_shared_workflow_stops_after_smoke_failure(
    tmp_path, run, unreal_conformance, report, log, native_status, cli_status
):
    trace = unreal_conformance[0](report, log, native_status)
    run("run", "qa", "--out", "failure", *INPUT, code=cli_status)
    assert trace.read_text(encoding="utf-8").splitlines() == ["validate", "test"]
    assert not (tmp_path / "failure/step-3").exists()


def test_unreal_shared_workflow_blocks_without_editor(
    tmp_path, run, unreal_conformance
):
    prepare, editor = unreal_conformance
    trace = prepare(encode_report(smoke_report()))
    editor.unlink()
    run("run", "qa", "--out", "blocked", *INPUT, code=2)
    assert not trace.exists()
    assert not (tmp_path / "blocked").exists()


def test_unreal_controlled_installation_cannot_downgrade_strict_package(
    tmp_path, run, unreal_conformance
):
    trace = unreal_conformance[0](encode_report(smoke_report()))
    run("run", "strict_qa", "--out", "strict", *INPUT, code=2)
    assert not trace.exists()
    assert not (tmp_path / "strict").exists()


def test_production_cannot_select_the_test_engine(tmp_path, run):
    (tmp_path / "Build.dh").write_text(
        'format 2 engine synthetic { project = "Quartz.synthetic" }', encoding="utf-8"
    )
    run("check", code=2)
