"""Cli package naming."""

import json
import os
from pathlib import Path
import subprocess
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
    runtime_build_fixture as runtime_build_fixture,
)


@pytest.mark.parametrize(
    ("environment_value", "override", "target"),
    [
        (None, None, "Marina"),
        ("Harbor", None, "Harbor"),
        ("Missing", "Marina", "Marina"),
    ],
)
def test_interpolated_package_matches_literal_plan_and_run(
    tmp_path,
    run,
    runtime_build_fixture,
    monkeypatch,
    environment_value,
    override,
    target,
):
    _, platform, write, add_target, _, _ = runtime_build_fixture
    add_target("Harbor", "Game")
    monkeypatch.delenv("PACKAGE_FIXTURE_MODE", raising=False)
    monkeypatch.delenv("FIXTURE_PACKAGE_TARGET", raising=False)
    if environment_value is not None:
        monkeypatch.setenv("FIXTURE_PACKAGE_TARGET", environment_value)

    write(
        tmp_path / "defaults.dh",
        'format 2\nexport let target = "${helper}"\nlet helper = "Marina"\n',
    )
    literal = f"""format 2
engine unreal {{ project = "Native & Project/Harbor.uproject" }}
environment inspection {{}}
pipeline qa {{
    environment = @inspection
    package {{ role = game configuration = development platform = {platform} target = "{target}" }}
}}
"""
    interpolated = f"""format 2
import "defaults.dh" as defaults
parameter target {{ type = string source = env("FIXTURE_PACKAGE_TARGET") default = "${{defaults.target}}" }}
let project = "${{directory}}/Harbor.uproject"
let directory = "Native & Project"
let workspace = "${{project}}"
let global_target = "${{target}}"
let tail = "WrongGlobalTail"
engine unreal {{ project = "${{workspace}}" }}
environment inspection {{}}
pipeline qa {{
    environment = @inspection
    package {{ role = game configuration = development platform = {platform} target = "${{prefix}}${{tail}}" }}
    let prefix = "${{global_target}}"
    let tail = ""
    let target = "WrongLocalTarget"
}}
"""
    results = []
    for label, source in (("literal", literal), ("template", interpolated)):
        write(tmp_path / "Build.dh", source)
        inputs = (
            ("--input", f"target={override}")
            if label == "template" and override
            else ()
        )
        assert run("check", *inputs, stderr="") == "Definition valid\n"
        reports = [
            json.loads(run(command, "qa", "--json", *inputs, stderr=""))
            for command in ("plan", "doctor")
        ]
        run("run", "qa", "--out", label, *inputs, stderr="")
        step = tmp_path / label / "step-1"
        packaged = json.loads(
            (step / "package-result.json").read_text(encoding="utf-8")
        )
        assert packaged["outcome"] == "succeeded"
        assert (step / "archive/packaged.bin").read_bytes() == b"package"
        results.append((reports, packaged["identity"]))

    assert results[0] == results[1]
    assert results[0][1]["target"] == target


@pytest.mark.parametrize(
    ("environment_value", "override", "number"),
    [(None, None, 42), ("7", None, 7), ("7", "90", 90)],
)
def test_configurable_package_names_follow_product_context_and_inputs(
    tmp_path,
    run,
    runtime_build_fixture,
    monkeypatch,
    environment_value,
    override,
    number,
):
    engine, platform, write, _, _, _ = runtime_build_fixture
    native = {"windows": "Win64", "linux": "Linux", "macos": "Mac"}[platform]
    write(
        engine / "Engine/Build/Build.version",
        '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":123}',
    )
    project_revision = "abcdef0123456789" * 2 + "abcdef01"
    write(tmp_path / ".git/HEAD", "ref: refs/heads/main\n")
    write(tmp_path / ".git/refs/heads/main", project_revision + "\n")
    write(engine / ".git/HEAD", "b" * 40 + "\n")
    monkeypatch.delenv("PACKAGE_FIXTURE_MODE", raising=False)
    monkeypatch.delenv("FIXTURE_BUILD_NUMBER", raising=False)
    if environment_value is not None:
        monkeypatch.setenv("FIXTURE_BUILD_NUMBER", environment_value)

    write(tmp_path / "defaults.dh", 'format 2\nexport let prefix = "QA"\n')
    write(
        tmp_path / "Build.dh",
        """format 2
import "defaults.dh" as labels
parameter build_number { type = integer source = env("FIXTURE_BUILD_NUMBER") default = 42 }
let project = "Native & Project/Harbor.uproject"
engine unreal { project = $project }
environment inspection {}
pipeline qa {
    environment = @inspection
    let suffix = "ordinary"
    package {
        target = "Marina"
        name = "${labels.prefix}-${target}-${role}-${engine}-${engine_version}-${platform}-${configuration}-${revision}-${build_number}"
    }
    package { role = client }
    package { name = $suffix }
}
""",
    )
    inputs = ("--input", f"build_number={override}") if override else ()
    assert run("check", *inputs, stderr="") == "Definition valid\n"
    expected = [
        f"QA-Marina-Game-Unreal-5.9.0-{native}-Development-{project_revision}-{number}",
        f"Breakwater-{native}-Development",
        "ordinary",
    ]
    for command in ("plan", "doctor"):
        reports = json.loads(run(command, "qa", "--json", *inputs, stderr=""))
        assert [step["package"]["name"] for step in reports["steps"]] == expected

    run("run", "qa", "--out", "named", *inputs, stderr="")
    for index, name in enumerate(expected, start=1):
        step = tmp_path / "named" / f"step-{index}"
        report = json.loads((step / "package-result.json").read_text(encoding="utf-8"))
        assert report["name"] == name
        assert report["outcome"] == "succeeded"
        assert (step / report["archive"] / "packaged.bin").read_bytes() == b"package"


@pytest.mark.parametrize(
    ("field", "definition", "diagnostic", "structural"),
    [
        (
            '"${build_number}-drop"',
            "parameter build_number { type = integer }",
            "missing required input 'build_number'",
            True,
        ),
        (
            "$build_number",
            "parameter build_number { type = integer default = 42 }",
            "expected string, got integer",
            False,
        ),
        (
            '"${project}"',
            'let project = "existing"',
            "ambiguous build-context variable 'project'",
            False,
        ),
        ('"${engine_version}"', "", "variable 'engine_version' is unavailable", True),
        ('"${revision}"', "", "variable 'revision' is unavailable", True),
        ('"${changelist}"', "", "variable 'changelist' is unavailable", True),
        ("$target", "", "variable 'target' is unavailable", True),
        ('"${unknown}"', "", "unknown variable 'unknown'", False),
        (
            "$token",
            "secret_store vault { provider = azure_key_vault } secret token { store = @vault }",
            "cannot use secret input 'token'",
            False,
        ),
        (
            "$alias",
            'secret_store vault { provider = azure_key_vault } secret token { store = @vault } let alias = "${token}"',
            "cannot interpolate secret input 'token'",
            False,
        ),
    ],
)
def test_package_name_binding_errors_precede_run_effects(
    tmp_path, run, monkeypatch, field, definition, diagnostic, structural
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 2\nengine unreal { project = "Absent.uproject" }\n'
        f"{definition}\npipeline qa {{ package {{ name = {field} }} }}\n",
        encoding="utf-8",
    )
    if structural:
        assert run("check") == "Definition valid\n"

    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    for args in [("run", "qa", "--out", "absent"), ("plan", "qa", "--json")]:
        result = subprocess.run(
            [binary, *args],
            cwd=tmp_path,
            capture_output=True,
            encoding="utf-8",
            timeout=15,
        )
        assert result.returncode == 2, result.stderr
        assert "byte " in result.stderr and diagnostic in result.stderr
        assert not result.stdout

    assert not (tmp_path / "absent").exists()


@pytest.mark.parametrize(
    "unsafe",
    [
        "",
        ".",
        "..",
        "../folder",
        "foo\\bar",
        "CON",
        "lPt9.txt",
        "COM¹.zip",
        "trail. ",
        "name:stream",
        "invalid?",
        "bad\tname",
        "bad\u0085name",
        "${unexpanded}",
    ],
)
def test_unsafe_resolved_package_name_rejected_before_effects(
    tmp_path, monkeypatch, unsafe
):
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    (tmp_path / "Build.dh").write_text(
        'format 2\nengine unreal { project = "Absent.uproject" }\n'
        'parameter label { type = string default = "valid" }\n'
        "pipeline qa { package { name = $label } }\n",
        encoding="utf-8",
    )
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    for args in [("check",), ("run", "qa", "--out", "absent")]:
        result = subprocess.run(
            [binary, *args, "--input", f"label={unsafe}"],
            cwd=tmp_path,
            capture_output=True,
            encoding="utf-8",
            timeout=15,
        )
        assert result.returncode == 2, result.stderr
        assert "byte " in result.stderr and "artifact name" in result.stderr
        assert not result.stdout

    assert not (tmp_path / "absent").exists()
