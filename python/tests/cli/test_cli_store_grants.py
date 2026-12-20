"""Cli store grants."""

import json
import subprocess
import sys
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import SCENE_ENGINE


def test_nonpublishing_commands_need_no_store_grant(tmp_path, run, monkeypatch):
    (tmp_path / "Build.dh").write_text(
        'format 1\nengine unreal { project = "Absent.uproject" }\n'
        'store qa { provider = "directory" path = "artifacts/qa" }\n',
        encoding="utf-8",
    )
    profile = tmp_path / "profile.json"
    profile.write_text(
        json.dumps({"schema": 1, "effects": ["read", "write_scratch"], "stores": {}}),
        encoding="utf-8",
    )
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))

    assert run("plan", "preflight", stderr="") == "build_editor\nvalidate\ntest\n"
    preview = json.loads(run("plan", "preflight", "--json", stderr=""))
    assert preview["workflow"] == "preflight"
    assert [step["operation"] for step in preview["steps"]] == [
        "build_editor",
        "validate",
        "test",
    ]
    assert all("publish" not in step for step in preview["steps"])
    missing_project = f"Missing Unreal project: {tmp_path / 'Absent.uproject'}\n"
    run("run", "preflight", "--out", "results", code=3, stderr=missing_project)
    run("doctor", code=3, stderr=missing_project)
    run("check", code=2, stderr="Operator profile denies publication to store: qa\n")
    assert not (tmp_path / "results").exists()
    assert not (tmp_path / "artifacts").exists()


@pytest.mark.parametrize(
    ("pipeline", "stores", "code"),
    [
        (
            'package { scenes = ["harbor"] strict = true } validate publish { to = "qa" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            0,
        ),
        (
            'publish { to = "qa" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            2,
        ),
        (
            'package { scenes = ["harbor"] strict = true } package publish { to = "qa" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            2,
        ),
        (
            'package { scenes = ["harbor"] strict = true } publish { to = "unknown" }',
            'store qa { provider = "directory" path = "artifacts/qa" }',
            2,
        ),
        ("validate", 'store qa { provider = "remote" path = "artifacts/qa" }', 2),
    ],
)
def test_directory_publication_binding_is_offline(
    tmp_path, run, pipeline, stores, code
):
    (tmp_path / "Build.dh").write_text(
        f"format 1\npipeline drop {{ {pipeline} }}\n{SCENE_ENGINE}{stores}\n",
        encoding="utf-8",
    )
    run("check", code=code)
    run("plan", "preflight", code=code)
    assert not (tmp_path / "artifacts").exists()


@pytest.mark.parametrize(
    "store_path",
    ["../escaped", "inside/../escaped", "inside/CON", "inside/ads:stream"],
)
def test_artifact_store_rejects_unsafe_paths_before_effects(tmp_path, run, store_path):
    (tmp_path / "Build.dh").write_text(
        f"format 1\n{SCENE_ENGINE}"
        f'store qa {{ provider = "directory" path = "{store_path}" }}\n'
        'pipeline drop { package { scenes = ["harbor"] strict = true } publish { to = "qa" } }\n',
        encoding="utf-8",
    )
    run("check", code=2)
    run("plan", "preflight")
    run("run", "drop", "--out", "results", code=2)
    assert not (tmp_path / "results").exists()
    assert not (tmp_path / "inside").exists()


def test_operator_profile_must_grant_publication_to_the_named_store(
    tmp_path, run, monkeypatch
):
    allowed = tmp_path.resolve() / "allowed"
    allowed.mkdir()
    definition = tmp_path / "Build.dh"
    definition.write_text(
        f"format 1\n{SCENE_ENGINE}"
        f'store qa {{ path = "{allowed.as_posix()}/new" provider = "directory" }}\n',
        encoding="utf-8",
    )
    profile = tmp_path / "profile.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    for effects, stores, code in [
        (["read"], {"qa": {"allowedRoot": allowed.as_posix()}}, 2),
        (["publish"], {"other": {"allowedRoot": allowed.as_posix()}}, 2),
        (["publish"], {"qa": {"allowedRoot": allowed.as_posix()}}, 0),
    ]:
        profile.write_text(
            json.dumps({"schema": 1, "effects": effects, "stores": stores}),
            encoding="utf-8",
        )
        run("check", code=code)
        assert not (allowed / "new").exists()


@pytest.mark.skipif(
    sys.platform != "win32", reason="Checks Windows junction containment"
)
def test_store_rejects_directory_junction(tmp_path, run):
    outside = tmp_path / "actual"
    outside.mkdir()
    subprocess.run(
        ["cmd", "/c", "mklink", "/J", "linked", str(outside)],
        cwd=tmp_path,
        check=True,
        capture_output=True,
    )
    (tmp_path / "Build.dh").write_text(
        f'format 1\n{SCENE_ENGINE}store qa {{ provider = "directory" path = "linked/qa" }}\n',
        encoding="utf-8",
    )
    run("check", code=2)
    assert not (outside / "qa").exists()


def test_smb_credential_binding_requires_an_exact_operator_grant(
    tmp_path, monkeypatch, run
):
    if sys.platform != "win32":
        pytest.skip("Explicit SMB credentials require Windows")

    definition = tmp_path / "Build.dh"
    source = (
        'format 2\nengine unreal { project = "Harbor.uproject" '
        'scenes = { quay = "/Game/Maps/Quay" } }\n'
        "secret_store release { provider = azure_key_vault }\n"
        "secret smb_login { store = @release }\n"
        'store qa { provider = directory path = "//invalid.example/qa/drops" '
        "credential = @smb_login }\n"
        "pipeline qa { package { scenes = [@quay] strict = true archive = zip } "
        "publish { to = @qa archive = zip } }\n"
    )
    definition.write_text(source, encoding="utf-8")
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    run("check", code=2)
    profile = tmp_path / "operator.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    settings = {
        "schema": 1,
        "effects": ["publish", "read_secret"],
        "stores": {
            "qa": {"allowedRoot": "//invalid.example/qa", "credential": "smb_login"}
        },
        "secretAccess": {
            "python": "C:/nonexistent/python.exe",
            "worker": "C:/nonexistent/secret_worker.py",
            "stores": {
                "release": {
                    "provider": "azure_key_vault",
                    "grants": {
                        "smb_login": {
                            "definition": definition.as_posix(),
                            "workflow": "qa",
                            "step": "2",
                            "scope": "fixture",
                            "identifier": "unused",
                            "version": "0123456789abcdef0123456789abcdef",
                            "consumer": "smb",
                        }
                    },
                }
            },
        },
    }
    profile.write_text(json.dumps(settings), encoding="utf-8")
    # Checking validates configuration without fetching a credential or contacting SMB.
    assert run("check", stderr="") == "Definition valid\n"
    definition.write_text(
        source.replace("//invalid.example/qa/drops", "X:/drops"), encoding="utf-8"
    )
    run("check", code=2)
    definition.write_text(source.replace("@smb_login", "@missing"), encoding="utf-8")
    run("check", code=2)
    definition.write_text(
        source.replace("/qa/drops", "/another/drops"), encoding="utf-8"
    )
    run("check", code=2)
    definition.write_text(
        source.replace("publish { to = @qa archive = zip }", "publish { to = @qa }"),
        encoding="utf-8",
    )
    run("check", code=2)
