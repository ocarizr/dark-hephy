"""Opt-in serial qualification of the checked-in Harbor QA worker commands."""

import itertools
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
from xml.etree import ElementTree

import pytest
import yaml

from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from unreal_qualification_checks.unreal_launcher_builds import UE59
from unreal_qualification_checks.unreal_source_evidence import digest
from unreal_qualification_checks.unreal_native_fixtures import read_json
from unreal_qualification_checks.unreal_strict_evidence import verify_ue59_tools
from qualification_support.qualification_publication_evidence import source_digests
from unreal_package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    write_json,
)


CI = Path(__file__).resolve().parents[3] / "examples/ci"
ENTRY_POINTS = ("local", "jenkins", "horde", "teamcity", "circleci")
INPUT_SETS = (("default", "local", "1"), ("shipping", "release", "42"))
FLAVOR, BRANCH, NUMBER = (
    "DARKHEPHY_QA_FLAVOR",
    "DARKHEPHY_INPUT_QA_BRANCH",
    "DARKHEPHY_QA_BUILD_NUMBER",
)


def powershell():
    return (
        Path(os.environ["SystemRoot"])
        / "System32/WindowsPowerShell/v1.0/powershell.exe"
    )


def horde_worker_command(inputs, work, environment, build_graph):
    flavor, branch, number = inputs
    graph_engine = require_path(
        "DARKHEPHY_VAR05_GRAPH_ENGINE",
        "the separate prepared BuildGraph engine",
        directory=True,
    )
    graph = work / "Build/Graph/HarborQa.xml"
    graph.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(CI / "horde/HarborQa.xml", graph)
    template = read_json(CI / "horde/harbor-qa-template.json")
    selection, *text = template["parameters"]
    (choice,) = (
        item["argumentIfEnabled"]
        for item in selection["items"]
        if item["argumentIfEnabled"].endswith("=" + flavor)
    )
    script, target = template["arguments"]
    assert (work / script.removeprefix("-Script=")) == graph
    environment["uebp_LOCAL_ROOT"] = str(work)
    environment["uebp_LogFolder"] = str(work / "graph-log")
    return [
        graph_engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe",
        graph_engine / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll",
        "BuildGraph",
        "-NoCompile",
        "-NoP4",
        f"-Script={graph}",
        target,
        f"-Set:QaWorkspace={work}",
        choice,
        *(
            parameter["argument"] + value
            for parameter, value in zip(text, (branch, number), strict=True)
        ),
    ]


def worker_command(entry, inputs, work, environment, *, build_graph=True):
    flavor, branch, number = inputs
    shell = [powershell(), "-NoProfile", "-NonInteractive"]
    if entry == "local":
        return [
            *shell,
            "-File",
            "./typed-qa/Invoke-HarborQa.ps1",
            "-Flavor",
            flavor,
            "-Branch",
            branch,
            "-BuildNumber",
            number,
        ]

    if entry == "jenkins":
        source = (CI / "jenkins/Jenkinsfile").read_text(encoding="utf-8")
        assert "booleanParam(name: 'HARBOR_QA', defaultValue: false" in source
        assert "when { expression { params.HARBOR_QA } }" in source
        choices = re.search(rf"name: '{FLAVOR}', choices: \[(.*?)\]", source)[1]
        assert repr(flavor) in choices
        for name in (BRANCH, NUMBER):
            assert f"string(name: '{name}'" in source

        body = source.split("stage('Harbor QA')", 1)[1].split("'''")[1]
        environment.update(zip((FLAVOR, BRANCH, NUMBER), inputs, strict=True))
        return [*shell, "-Command", body]

    if entry == "horde" and not build_graph:
        graph = ElementTree.parse(CI / "horde/HarborQa.xml")
        spawn = graph.find(".//{*}Spawn").attrib
        for option, value in zip(
            ("Flavor", "QaBranch", "QaBuildNumber"), inputs, strict=True
        ):
            variable = "$(" + option + ")"
            binding = next(
                item for item in spawn["Environment"].split(";") if variable in item
            )
            environment[binding.split("=")[0]] = value

        return [
            powershell(),
            *shlex.split(spawn["Arguments"].replace("$(QaWorkspace)", work.as_posix())),
        ]

    if entry == "horde":
        return horde_worker_command(inputs, work, environment, build_graph)

    if entry == "teamcity":
        source = (CI / "teamcity/settings.kts").read_text(encoding="utf-8")
        selected = source.split('id("DarkHephy_HarborQa")', 1)[1]
        choices = re.search(r"options = listOf\(([^)]+)\)", selected)[1]
        assert json.dumps(flavor) in choices
        for name in (BRANCH, NUMBER):
            assert f'text("env.{name}"' in selected

        assert f'select("env.{FLAVOR}"' in selected
        body = re.search(r'scriptContent = "([^"]+)"', selected)[1]
        environment.update(zip((FLAVOR, BRANCH, NUMBER), inputs, strict=True))
        return [os.environ["ComSpec"], "/d", "/c", body]

    return circleci_worker_command(inputs, environment)


def circleci_worker_command(inputs, environment):
    config = yaml.safe_load((CI / "circleci/config.yml").read_text(encoding="utf-8"))
    trigger = dict(
        zip(
            ("harbor_qa", "qa_flavor", "qa_branch", "qa_build_number"),
            (True, *inputs),
            strict=True,
        )
    )
    assert trigger["qa_flavor"] in config["parameters"]["qa_flavor"]["enum"]
    workflow = config["workflows"]["harbor_qa"]
    expression = r"<< pipeline\.parameters\.(\w+) >>"
    assert trigger[re.fullmatch(expression, workflow["when"])[1]]
    (job_name,) = workflow["jobs"]
    job = config["jobs"][job_name]
    for name, mapping in job["environment"].items():
        environment[name] = trigger[re.fullmatch(expression, mapping)[1]]

    (step,) = (
        step["run"]
        for step in job["steps"]
        if isinstance(step, dict) and "run" in step and "when" not in step["run"]
    )
    assert step["shell"].lower() == powershell().name.lower()
    return [powershell(), "-NoProfile", "-NonInteractive", "-Command", step["command"]]


def verify_workflow_reports(work, reports, inputs, build, publication):
    flavor, branch, number = inputs
    for operation in ("doctor", "plan"):
        report = read_json(reports / f"{operation}.json")
        assert report["workflow"] == "harbor_qa"
        assert report["environment"]["status"] == "ready"
        lifecycle = report["engine_lifecycle"]
        assert (
            lifecycle["distribution"],
            lifecycle["changelist"],
            lifecycle["editor_build_id"],
        ) == ("installed", 61469031, "61469031")
        package, publish = report["steps"]
        assert package["build"] == build
        assert package["package"]["scenes"] == [{"name": "quay", "asset_id": REQUESTED}]
        assert package["package"]["strict"]
        assert publication.items() <= publish["publish"].items()
        assert publish["publish"]["identity"] == dict(
            engine="unreal", architecture="x64", **build
        )

    public_args = ["--input", f"build_number={number}"]
    if flavor != "default":
        public_args.extend(("--input", f"flavor={flavor}"))

    for operation in ("doctor", "plan", "run"):
        invocation = read_json(reports / f"{operation}.argv.json")
        assert invocation["branch"] == branch
        assert invocation["argv"][:3] == [operation, "harbor_qa", "--file"]
        assert Path(invocation["argv"][3]) == work / "typed-qa/Build.dh"
        assert invocation["argv"][4 : 4 + len(public_args)] == public_args


def verify_package_reports(engine, stage_step, configuration, build):
    inventory = read_json(stage_step / "inventory.json")
    identity = dict(
        engine="unreal", engine_build=UE59.label, architecture="x64", **build
    )
    assert inventory["identity"] == identity
    assert inventory["status"] == "verified"
    assert inventory["mode"].endswith("legacy Pak")
    assert not (inventory["errors"] or inventory["missing"] or inventory["unexpected"])
    assert {REQUESTED.lower(), SHARED.lower()} <= inventory["observed"].keys()
    assert not {SECOND.lower(), UNRELATED.lower()} & inventory["observed"].keys()
    assert inventory["boot_verified"] is None
    assert not (stage_step / "boot.argv.json").exists()
    verify_ue59_tools(engine, stage_step, inventory, configuration)

    executable = (
        "HarborGame.exe"
        if configuration == "development"
        else "HarborGame-Win64-Shipping.exe"
    )
    target = (
        stage_step / "project/Binaries/Win64" / Path(executable).with_suffix(".target")
    )
    receipt = read_json(target)
    assert tuple(
        receipt[key]
        for key in (
            "TargetName",
            "TargetType",
            "Platform",
            "Configuration",
            "Architecture",
        )
    ) == ("HarborGame", "Game", "Win64", configuration.title(), "x64")
    assert tuple(
        receipt["Version"][key]
        for key in (
            "MajorVersion",
            "MinorVersion",
            "PatchVersion",
            "Changelist",
            "BuildId",
        )
    ) == (5, 9, 0, 61469031, "61469031")

    return inventory, target, executable


def verify_result(work, engine, inputs, result):
    flavor, branch, number = inputs
    configuration = "development" if flavor == "default" else flavor
    reports = work / "reports/typed-qa"
    stage_step = reports / "run/step-1"
    destination = work / "typed-qa/qa" / branch / number
    build = dict(
        role="game",
        configuration=configuration,
        platform="windows",
        target="HarborGame",
    )
    publication = dict(
        effect="write",
        provider="directory",
        to="qa",
        path=destination.as_posix(),
        package_step=1,
        archive="zip",
    )
    verify_workflow_reports(work, reports, inputs, build, publication)

    inventory, target, executable = verify_package_reports(
        engine, stage_step, configuration, build
    )

    (first,) = (
        Path(json.loads(line.removeprefix("publish -> ")))
        for line in (reports / "run.log").read_text(encoding="utf-8-sig").splitlines()
        if line.startswith("publish -> ")
    )
    assert first.parent.parent == destination / "builds"
    assert list(destination.glob("builds/*/receipt.json")) == [first]
    stage = source_digests(stage_step / "stage")
    assert stage == {
        Path(name).as_posix(): sha for name, sha in inventory["files"].items()
    }
    drop = read_json(first)
    manifest = read_json(first.with_name("manifest.json"))
    assert {item["path"]: item["sha256"] for item in manifest["files"]} == stage
    report = stage_step / "content-report.json"
    assert manifest["content_policy"]["report_sha256"] == digest(report)
    archive = f"HarborGame-Win64-{configuration.title()}-{number}.zip"
    assert drop["archive"]["path"] == archive
    assert (
        digest(first.with_name(archive))
        == digest(stage_step / "exports" / archive)
        == drop["archive"]["sha256"]
    )
    assert not (destination / "latest.json").exists()
    for path in reports.iterdir():
        if path.is_file():
            shutil.copy2(path, result)

    for name in ("uat.argv.json", "uat.exit.json"):
        shutil.copy2(stage_step / name, result)

    shutil.copy2(target, result / "target.json")
    shutil.copy2(first, result / "receipt.json")
    write_json(
        result / "result.json",
        {
            "inputs": {"flavor": flavor, "branch": branch, "build_number": int(number)},
            "plan": {"build": build, "publish": publication},
            "key": drop["key"],
            "receipt_sha256": digest(first),
            "executable_sha256": stage[
                f"Windows/HarborGame/Binaries/Win64/{executable}"
            ],
            "files": len(stage),
            "archive_sha256": drop["archive"]["sha256"],
        },
    )
    shutil.rmtree(reports)
    shutil.rmtree(destination)


@pytest.mark.parametrize(
    ("entry", "inputs"),
    list(itertools.product(ENTRY_POINTS, INPUT_SETS)),
    ids=[
        f"{entry}-{inputs[0]}"
        for entry, inputs in itertools.product(ENTRY_POINTS, INPUT_SETS)
    ],
)
def test_typed_harbor_qa_worker(entry, inputs):
    require_request(
        os.environ.get("DARKHEPHY_VAR05_WORKSPACE"),
        "Set DARKHEPHY_VAR05_WORKSPACE to opt in to the live typed QA worker",
    )
    work = require_path(
        "DARKHEPHY_VAR05_WORKSPACE",
        "the prepared disposable Harbor QA workspace",
        directory=True,
    )
    engine = require_path(
        "DARKHEPHY_QUALIFY_UE59", "the retail UE 5.9.0 engine root", directory=True
    )
    require(os.name == "nt", "The typed QA worker qualification requires Windows")
    binary = work / "Build/Tools/darkhephy.exe"
    assert binary.is_file() and (work / "profile.json").is_file()
    assert not (work / "reports/typed-qa").exists()
    _, branch, number = inputs
    destination = work / "typed-qa/qa" / branch / number
    assert not destination.exists()
    for output in (work / "reports/typed-qa", destination):
        assert output.resolve().is_relative_to(work)

    for path in (CI / "typed-qa").iterdir():
        shutil.copy2(path, work / "typed-qa")

    result = work / "evidence" / f"{entry}-{inputs[0]}"
    result.mkdir(parents=True)
    environment = {
        **os.environ,
        "PATH": str(binary.parent) + os.pathsep + os.environ["PATH"],
        "DARKHEPHY_ENGINE_ROOT": str(engine),
        "DARKHEPHY_PROFILE": str(work / "profile.json"),
    }
    command = worker_command(entry, inputs, work, environment)
    write_json(
        result / "worker-argv.json",
        {
            "argv": list(map(str, command)),
            "trigger": list(inputs),
            "definition_sha256": digest(work / "typed-qa/Build.dh"),
            "module_sha256": digest(work / "typed-qa/defaults.dh"),
        },
    )
    with (result / "worker.log").open("wb") as log:
        outcome = subprocess.run(
            command,
            cwd=work,
            env=environment,
            stdout=log,
            stderr=subprocess.STDOUT,
            timeout=1800,
            check=False,
        )

    write_json(result / "worker-exit.json", {"status": outcome.returncode})
    assert outcome.returncode == 0, (result / "worker.log").read_text(errors="replace")
    verify_result(work, engine, inputs, result)


@pytest.mark.skipif(os.name != "nt", reason="Windows worker adapters")
@pytest.mark.parametrize("entry", ENTRY_POINTS)
@pytest.mark.parametrize("branch", ("release", "../outside"))
def test_worker_preserves_preflight_failure_without_starting_run(
    tmp_path, entry, branch
):
    shutil.copytree(CI / "typed-qa", tmp_path / "typed-qa")
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    if entry == "horde":
        staged = tmp_path / "Build/Tools/darkhephy.exe"
        staged.parent.mkdir(parents=True)
        shutil.copy2(binary, staged)

    environment = {
        **os.environ,
        "PATH": str(binary.parent) + os.pathsep + os.environ["PATH"],
        "DARKHEPHY_ENGINE_ROOT": str(tmp_path / "missing-engine"),
    }
    environment.pop("DARKHEPHY_PROFILE", None)
    inputs = ("shipping", branch, "42")
    command = worker_command(entry, inputs, tmp_path, environment, build_graph=False)
    result = subprocess.run(
        command,
        cwd=tmp_path,
        env=environment,
        capture_output=True,
        text=True,
        # Allow a cold Windows PowerShell start under the standard CI account.
        timeout=60,
    )
    reports = tmp_path / "reports/typed-qa"
    assert not (reports / "run").exists()
    assert not (tmp_path / "typed-qa/qa").exists()
    if branch == "release":
        assert result.returncode != 0
        assert "capability strict_package" in result.stderr
        invocation = read_json(reports / "doctor.argv.json")
        assert invocation["branch"] == branch
        assert invocation["argv"][-5:] == [
            "--input",
            "build_number=42",
            "--input",
            "flavor=shipping",
            "--json",
        ]
        assert not (reports / "plan.argv.json").exists()
    else:
        assert result.returncode == 1
        assert "QA branch slug" in result.stderr
        assert not reports.exists()
