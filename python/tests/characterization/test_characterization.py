"""Compare public CLI behavior with reviewed captures from the 0.6.0 release."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys

import pytest

from cli_support.cli_environment_fixtures import (
    environment_plan_worker as environment_plan_worker,
)
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    install_python_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


from cli_support.smoke_report import encode_report, smoke_report


REFERENCE = "0.6.0"
SNAPSHOTS = Path(__file__).parent
WINDOWS = pytest.mark.skipif(sys.platform != "win32", reason="Windows fixture contract")


def normalize(value, root):
    if isinstance(value, dict):
        return {key: normalize(item, root) for key, item in value.items()}

    if isinstance(value, list):
        return [normalize(item, root) for item in value]

    if not isinstance(value, str):
        return value

    escaped = str(root).replace("\\", "\\\\")
    for spelling in {str(root), root.as_posix(), escaped}:
        value = value.replace(spelling, "<fixture>")

    value = value.replace("<fixture>\\\\", "<fixture>/")
    value = value.replace("<fixture>\\", "<fixture>/")

    return value


class Capture:
    def __init__(self, root):
        self.root = root
        self.binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
        self.observations = {}

    def cli(self, label, *args):
        result = subprocess.run(
            [self.binary, *args],
            cwd=self.root,
            capture_output=True,
            stdin=subprocess.DEVNULL,
            text=True,
            encoding="utf-8",
            timeout=20,
        )
        stdout = result.stdout
        if "--json" in args and stdout.startswith("{"):
            stdout = json.loads(stdout)

        if args == ("--version",):
            assert re.fullmatch(r"darkhephy \d+\.\d+\.\d+\n", stdout)
            stdout = "darkhephy <version>\n"

        self.observations[label] = normalize(
            {"exit": result.returncode, "stdout": stdout, "stderr": result.stderr},
            self.root,
        )

    def report(self, label, relative):
        path = self.root / relative
        assert path.is_file(), self.observations
        self.observations[label] = normalize(
            json.loads(path.read_text(encoding="utf-8")), self.root
        )

    def verify(self, name):
        record_dir = os.environ.get("DARKHEPHY_CHARACTERIZATION_RECORD")
        if record_dir:
            version = subprocess.check_output([self.binary, "--version"], text=True)
            assert version == f"darkhephy {REFERENCE}\n"
            (Path(record_dir) / f"{name}.json").write_text(
                json.dumps(self.observations, ensure_ascii=False, indent=2) + "\n",
                encoding="utf-8",
            )
            return

        expected = json.loads((SNAPSHOTS / f"{name}.json").read_text(encoding="utf-8"))
        assert self.observations.keys() == expected.keys()
        for label, observation in self.observations.items():
            assert observation == expected[label], label


@pytest.fixture
def capture(tmp_path, monkeypatch):
    for name in tuple(os.environ):
        if name.upper().startswith(
            ("DARKHEPHY_", "BUILD_FIXTURE_", "PACKAGE_FIXTURE_")
        ):
            if name not in {
                "DARKHEPHY_BINARY",
                "DARKHEPHY_CHARACTERIZATION_RECORD",
                "DARKHEPHY_PERFORMANCE_OUT",
            }:
                monkeypatch.delenv(name)

    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(tmp_path / "missing-engine"))
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(tmp_path / "worker"))
    return Capture(tmp_path)


def write(path, text):
    # Preserve the reference input bytes so diagnostics keep their exact offsets.
    path.write_text(text, encoding="utf-8", newline="\r\n")


def test_language_and_cli(capture, tmp_path, monkeypatch):
    definition = tmp_path / "Offline Build.dh"
    write(definition, 'format 1\nengine unreal { project = "Absent.uproject" }\n')
    capture.cli("help", "--help")
    capture.cli("version", "--version")
    capture.cli("duplicate flag", "plan", "preflight", "--json", "--json")
    capture.cli("unsupported option", "check", "--engine", "UE")
    capture.cli("format one", "check", "--file", definition.name)
    capture.cli("preflight text", "plan", "preflight", "--file", definition.name)
    capture.cli(
        "preflight JSON", "plan", "preflight", "--file", definition.name, "--json"
    )
    preview = capture.observations["preflight JSON"]["stdout"]
    native = {"win32": "windows", "linux": "linux", "darwin": "macos"}[sys.platform]
    assert preview["host_target"] == native
    preview["host_target"] = "<native host>"
    write(
        definition,
        """format 2
engine unreal { project = "Absent.uproject" }
parameter flavor { type = configuration default = development }
pipeline qa { validate package { configuration = $flavor } validate }
""",
    )
    options = ("--file", definition.name, "--input")
    capture.cli("format two", "check", *options, "flavor=shipping")
    capture.cli("invalid input", "run", "qa", *options, "flavor=bogus")
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT")
    write(definition, 'format 1\nengine unreal { project = "Absent.uproject" }\n')
    capture.cli("missing project", "run", "preflight", "--file", definition.name)
    write(definition, "format 2\nengine unreal { project = 42 }\n")
    capture.cli("invalid definition", "check", "--file", definition.name)
    assert set(tmp_path.iterdir()) == {definition}
    capture.verify("language")


@WINDOWS
def test_environment_contract(capture, tmp_path, request):
    root, staged, profile, payload, grants = request.getfixturevalue(
        "environment_plan_worker"
    )
    payload(staged, "sdk", "console", "7")
    payload(staged, "tool", "formatter", "1")
    before = sorted(root.rglob("*"))
    grants(console="8")
    capture.cli("doctor text", "doctor", "prepare")
    capture.cli("doctor JSON", "doctor", "prepare", "--json")
    capture.cli("denied run", "run", "prepare", "--out", "denied")
    assert not (tmp_path / "denied").exists()
    assert sorted(root.rglob("*")) == before
    grants()
    capture.cli("authorized plan", "plan", "prepare", "--json")
    assert sorted(root.rglob("*")) == before
    capture.cli("activate staged dependencies", "run", "prepare", "--out", "first")
    capture.report("preparation report", "first/environment.json")
    header = "sdk/id-console/include/sdk.h"
    assert (root / header).read_bytes() == (staged / header).read_bytes()
    profile.unlink()
    capture.cli("ready plan text", "plan", "prepare")
    capture.cli("ready doctor JSON", "doctor", "prepare", "--json")
    capture.cli("reuse", "run", "prepare", "--out", "repeat")
    capture.report("reuse report", "repeat/environment.json")
    capture.verify("environment-win32")


def preflight_fixture(root, runtime, monkeypatch, *, report=None):
    report = encode_report(smoke_report()) if report is None else report
    _, _, write_fixture, _, define, (editor, _, _) = runtime
    define("validate")
    if not editor.with_name(editor.name + ".fixture-ready").exists():
        install_python_fixture(editor, monkeypatch)
        editor.with_name(editor.name + ".fixture-ready").touch()

    write_fixture(
        root / "Native & Project/Harbor.uproject",
        f"""import sys
from pathlib import Path

root = Path(sys.argv[0]).parent
trace = root / "order"
assert (root / "Binaries").is_dir()
if "-run=DataValidation" in sys.argv:
    trace.write_text("validate", encoding="utf-8")
else:
    assert trace.read_text(encoding="utf-8") == "validate"
    trace.write_text("validate,test", encoding="utf-8")
    for arg in sys.argv[1:]:
        if arg.startswith("-ReportExportPath="):
            (Path(arg.split("=", 1)[1]) / "index.json").write_bytes({report!r})
        if arg.startswith("-abslog="):
            Path(arg.split("=", 1)[1]).write_text(
                "LogAutomationCommandLine: Display: Running 1 Automation Tests",
                encoding="utf-8",
            )
""",
    )
    return root / "Native & Project/order"


@WINDOWS
def test_execution_contract(capture, tmp_path, request, monkeypatch):
    runtime = request.getfixturevalue("runtime_build_fixture")
    project = tmp_path / "Native & Project/Harbor.uproject"
    metadata = project.read_bytes()
    order = preflight_fixture(tmp_path, runtime, monkeypatch)
    capture.cli("preflight", "run", "preflight", "--out", "preflight")
    capture.report("editor build result", "preflight/step-1/build-result.json")
    capture.report("editor target receipt", "preflight/step-1/target-receipt.json")
    assert order.read_text(encoding="utf-8") == "validate,test"
    assert (tmp_path / "preflight/step-3/index.json").read_bytes() == encode_report(
        smoke_report()
    )
    project.write_bytes(metadata)
    write(
        tmp_path / "Build.dh",
        """format 2
engine unreal { project = "Native & Project/Harbor.uproject" }
environment inspection {}
parameter flavor { type = configuration default = development }
pipeline qa {
    environment = @inspection
    package { role = game configuration = $flavor target = "Marina" }
}
""",
    )
    options = ("--input", "flavor=shipping")
    before_plan = set(tmp_path.rglob("*"))
    capture.cli("typed plan", "plan", "qa", "--json", *options)
    assert set(tmp_path.rglob("*")) == before_plan
    capture.cli("typed package", "run", "qa", "--out", "packages", *options)
    capture.report("package result", "packages/step-1/package-result.json")
    capture.report("package arguments", "packages/step-1/archive/child.json")
    assert (
        tmp_path / "packages/step-1/archive/packaged.bin"
    ).read_bytes() == b"package"
    monkeypatch.setenv("BUILD_FIXTURE_MODE", "fail")
    order.unlink()
    preflight_fixture(tmp_path, runtime, monkeypatch)
    capture.cli("failed build", "run", "preflight", "--out", "failure")
    assert not order.exists()
    capture.report("failed build result", "failure/step-1/build-result.json")
    assert not (tmp_path / "failure/step-2").exists()
    capture.verify("execution-win32")


@WINDOWS
def test_qa01_empty_smoke_report_delta(capture, tmp_path, request, monkeypatch):
    runtime = request.getfixturevalue("runtime_build_fixture")
    order = preflight_fixture(tmp_path, runtime, monkeypatch, report=b"")
    capture.cli("preflight", "run", "preflight", "--out", "preflight")
    assert (tmp_path / "preflight/step-3/index.json").read_bytes() == b""
    assert (tmp_path / "preflight/step-3/automation.log").is_file()
    assert order.read_text(encoding="utf-8") == "validate,test"

    observed = capture.observations["preflight"]
    version = subprocess.check_output([capture.binary, "--version"], text=True).strip()
    if version == f"darkhephy {REFERENCE}":
        legacy = json.loads(
            (SNAPSHOTS / "execution-win32.json").read_text(encoding="utf-8")
        )
        assert observed == legacy["preflight"]
    else:
        assert observed["exit"] == 3
        assert "Invalid Unreal Smoke evidence" in observed["stderr"]
        assert "Succeeded:" not in observed["stdout"]


def test_publication_authorization(capture, tmp_path, monkeypatch):
    profile = tmp_path / "profile.json"
    write(
        tmp_path / "Build.dh",
        """format 2
engine unreal { project = "Absent.uproject" scenes = { quay = "/Game/Quay" } }
store studio { provider = directory path = "drops" }
pipeline release {
    package { scenes = [@quay] strict = true }
    publish { to = @studio }
}
""",
    )
    write(profile, '{"schema":1,"effects":[]}')
    capture.cli("publication binding", "check")
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    capture.cli("denied publication", "check")

    assert not (tmp_path / "denied").exists()
    assert not (tmp_path / "drops").exists()
    capture.verify("publication")


@WINDOWS
def test_directory_receipt(capture, tmp_path):
    suite = capture.binary.with_name("directory_test.dll")
    if not suite.is_file():
        suite = capture.binary.with_name("artifacts_test.dll")

    if not suite.is_file():
        pytest.skip("Directory receipt fixture requires the Release MSTest DLL")

    locator = (
        Path(os.environ["ProgramFiles(x86)"])
        / "Microsoft Visual Studio/Installer/vswhere.exe"
    )
    if not locator.is_file():
        pytest.skip("Directory receipt fixture requires Visual Studio Test Platform")

    runner = subprocess.check_output(
        [
            locator,
            "-latest",
            "-version",
            "[18.0,19.0)",
            "-find",
            "Common7/IDE/Extensions/TestPlatform/vstest.console.exe",
        ],
        text=True,
        timeout=15,
    ).strip()
    assert runner, (
        "Release MSTest DLL present but Visual Studio Test Platform is missing"
    )
    control = tmp_path / "retry"
    control.mkdir()
    (control / "release").mkdir()
    stage = tmp_path / "stage"
    stage.mkdir()
    artifact = stage / "artifact.pak"
    artifact.write_bytes(b"controlled package fixture\n")
    env = {
        **os.environ,
        "DARKHEPHY_TEST_PUBLISH_WORKER": str(control),
        "DARKHEPHY_TEST_PUBLISH_ROOT": str(tmp_path),
    }
    for label in ("first publish", "verified replay"):
        result = subprocess.run(
            [
                runner,
                suite,
                "/Tests:QualificationPublisherWorker",
                "/Platform:x64",
                f"/ResultsDirectory:{control}",
            ],
            env=env,
            capture_output=True,
            text=True,
            timeout=30,
        )
        assert result.returncode == 0, (result.stdout, result.stderr)
        key = (control / "key").read_text(encoding="utf-8").strip()
        drop = tmp_path / "qa" / key
        assert (drop / "files/artifact.pak").read_bytes() == artifact.read_bytes()
        (receipt,) = (tmp_path / "qa").glob("*/receipt.json")
        assert receipt.parent == drop
        capture.report(label, receipt.relative_to(tmp_path))

    capture.verify("directory-receipt-win32")
