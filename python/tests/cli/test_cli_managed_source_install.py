"""Cli managed source install."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import pytest
from cli_support.cli_fixtures import run as run
from cli_support.cli_unreal_fixtures import (
    build_variant_fixture as build_variant_fixture,
)


def prepare_managed_source_policy(build_variant_fixture, tmp_path, monkeypatch, run):
    engine, _, write, _, define, (editor, automation, dotnet) = build_variant_fixture
    version = engine / "Engine/Build/Build.version"
    write(
        version, '{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}'
    )
    write(engine / ".git/HEAD", "3eff67728f3af055923319b71972e86b39cc77bd")
    write(engine / "Engine/Source/ThirdParty/zlib/1.3/lib/Win64/Release/zlibstatic.lib")
    for filename in ("coreclr.dll", "hostpolicy.dll", "System.Private.CoreLib.dll"):
        write(dotnet.parent / "shared/Microsoft.NETCore.App/10.0.7" / filename)

    for filename in ("vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll"):
        write(editor.parent / filename)

    (automation.parent.parent / "UnrealBuildTool/UnrealBuildTool.dll").unlink()
    write(
        engine / "Engine/Build/BatchFiles/BuildUBT.bat",
        "@echo off\n> checkout-side-effect.txt echo ran\n",
    )
    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", str(tmp_path / "missing-msvc"))
    monkeypatch.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(tmp_path / "missing-sdk"))
    payload = tmp_path / "operator" / "layout" / "fixture.exe"
    payload.parent.mkdir(parents=True)
    shutil.copyfile(
        Path(os.environ["DARKHEPHY_BINARY"])
        .resolve()
        .with_name("provisioning_fixture.exe"),
        payload,
    )
    pin = hashlib.sha256(payload.read_bytes()).hexdigest()
    recipe_scope = {"revision": "1", "platform": "Win64"}
    recipes = {}
    grants = {}
    for name, component, version in (
        ("worker-compiler", "msvc", "14.50.35739"),
        ("worker-sdk", "windows_sdk", "10.0.26100"),
    ):
        grant = {**recipe_scope, "component": component}
        recipes[name] = {
            **grant,
            "version": version,
            "payload": payload.as_posix(),
            "sha256": pin,
            "arguments": ["--quiet", "--norestart"],
        }
        grants[name] = grant

    policy = {"recipes": recipes, "grants": grants}
    profile = tmp_path / "operator" / "profile.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))

    def save_profile(managed=policy):
        write(
            profile,
            json.dumps(
                {"schema": 1}
                if managed is None
                else {"schema": 1, "managedInstall": managed}
            ),
        )

    def inspect(command="plan", code=0, json_output=True):
        flags = ["--json"] if json_output else []
        snapshot = {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
        result = run(command, "qa", *flags, code=code)
        assert snapshot == {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
        return json.loads(result) if json_output and code != 2 else result

    def rows(report):
        return {row["name"]: row for row in report["environment"]["requirements"]}

    define('setup build { role = "game" }', recipe="")
    return (
        engine,
        write,
        editor,
        payload,
        define,
        save_profile,
        inspect,
        rows,
        policy,
        recipes,
        grants,
    )


def verify_managed_layout_identity(payload, tmp_path, save_profile, inspect, rows):
    from microsoft_toolchain_layout import layout_identity, operator_profile

    package = payload.with_name("sample package.cab")
    package.write_bytes(b"component")
    digest = layout_identity(payload.parent)
    approved = operator_profile(payload, digest, tmp_path / "build-tools")[
        "managedInstall"
    ]
    save_profile(approved)
    installs = [
        action
        for action in inspect()["steps"][0]["setup"]["actions"]
        if action["action"] == "install_machine_prerequisite"
    ]
    assert {action["recipe"] for action in installs} == {
        "ue59-msvc",
        "ue59-windows_sdk",
    }
    assert all(action["layout_sha256"] == digest for action in installs)
    package.write_bytes(b"changed")
    assert "layout SHA-256" in rows(inspect(code=3))["windows_sdk"]["reason"]
    package.unlink()
    assert "layout SHA-256" in rows(inspect(code=3))["windows_sdk"]["reason"]
    save_profile()


def verify_managed_policy_rejections(
    save_profile, inspect, rows, policy, recipes, grants, tmp_path, define, monkeypatch
):
    for replacement, reason in (
        (None, "grant"),
        ({**grants["worker-sdk"], "revision": "2"}, "grant"),
        ({**grants["worker-sdk"], "platform": "WinArm64"}, "grant"),
        ({**grants["worker-sdk"], "component": "msvc"}, "grant"),
    ):
        altered = {**grants}
        if replacement is None:
            altered.pop("worker-sdk")
        else:
            altered["worker-sdk"] = replacement

        save_profile({**policy, "grants": altered})
        sdk_row = rows(inspect(code=3))["windows_sdk"]
        assert sdk_row["disposition"] == "denied"
        assert reason in sdk_row["reason"]

    for overrides, reason in (
        ({"payload": (tmp_path / "absent.exe").as_posix()}, "payload"),
        ({"sha256": "0" * 64}, "SHA-256"),
        ({"version": "10.0.22000"}, "compatible"),
        ({"revision": "2"}, "revision"),
        ({"platform": "WinArm64"}, "Win64"),
    ):
        save_profile(
            {
                **policy,
                "recipes": {
                    **recipes,
                    "worker-sdk": {**recipes["worker-sdk"], **overrides},
                },
            }
        )
        sdk_row = rows(inspect(code=3))["windows_sdk"]
        assert sdk_row["disposition"] == "blocked"
        assert reason in sdk_row["reason"]

    save_profile({**policy, "recipes": {"worker-compiler": recipes["worker-compiler"]}})
    assert "recipe" in rows(inspect(code=3))["windows_sdk"]["reason"]
    save_profile(
        {
            **policy,
            "recipes": {
                **recipes,
                "worker-sdk": {**recipes["worker-sdk"], "arguments": "bad"},
            },
        }
    )
    inspect(code=2)
    save_profile()
    monkeypatch.setenv("DARKHEPHY_MSVC_ROOT", "relative-path")
    assert rows(inspect(code=3))["msvc"]["disposition"] == "unknown"
    define('build { role = "game" }', recipe="")
    assert "no setup" in rows(inspect(code=3))["windows_sdk"]["reason"]


def verify_satisfied_managed_environment(
    define,
    save_profile,
    inspect,
    rows,
    payload,
    editor,
    run,
    tmp_path,
    elevated,
    engine,
    write,
):
    define("setup validate", recipe="")
    save_profile(None)
    ready = inspect()
    assert ready["environment"] == inspect("doctor")["environment"]
    assert ready["environment"]["status"] == "ready"
    assert set(rows(ready)) == {
        "unreal_editor",
        "unreal_shader_compile_worker",
        "unreal_vc_runtime",
    }
    assert ready["steps"][0]["setup"]["actions"] == []
    shutil.copyfile(payload, editor)
    assert "already satisfied" in run(
        "run", "qa", "--managed-setup-only", "--out", "setup-products", stderr=""
    )
    assert not (tmp_path / "setup-products").exists()
    assert not (tmp_path / "Native & Project" / "engine-visited.txt").exists()
    if elevated:
        run("run", "qa", "--out", "ready-products", code=3)
        assert not (tmp_path / "ready-products").exists()
        assert not (tmp_path / "Native & Project" / "engine-visited.txt").exists()
    else:
        run("run", "qa", "--out", "ready-products", stderr="")
        assert (tmp_path / "Native & Project" / "engine-visited.txt").is_file()
        define("validate", recipe="")
        run("run", "qa", "--engine", engine, "--out", "external-products", stderr="")
        assert not (tmp_path / "external-products/source-setup").exists()
        define("setup validate", recipe="")

    head = engine / ".git/HEAD"
    write(head, "f" * 40)
    for command in ("doctor", "plan"):
        rejected = inspect(command, code=3)
        assert "revision" in rejected["environment"]["reason"]
        assert "standalone" in rejected["environment"]["reason"]

    run("run", "qa", "--engine", engine, "--out", "wrong-revision", code=3)
    assert not (tmp_path / "wrong-revision").exists()


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 managed source recipes")
def test_managed_source_install_policy_is_scoped_and_read_only(
    tmp_path, run, monkeypatch, build_variant_fixture
):
    from ctypes import windll

    elevated = bool(windll.shell32.IsUserAnAdmin())
    (
        engine,
        write,
        editor,
        payload,
        define,
        save_profile,
        inspect,
        rows,
        policy,
        recipes,
        grants,
    ) = prepare_managed_source_policy(build_variant_fixture, tmp_path, monkeypatch, run)
    save_profile()
    snapshot = {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}
    denied = "requires an already elevated administrator worker"
    expected = "Use --managed-setup-only to isolate" if elevated else denied
    assert expected in run("run", "qa", "--out", "blocked", code=3)
    if not elevated:
        assert denied in run(
            "run", "qa", "--managed-setup-only", "--out", "blocked", code=3
        )

    assert snapshot == {p: p.stat().st_mtime_ns for p in tmp_path.rglob("*")}

    assert not (tmp_path / "blocked").exists()
    assert not (tmp_path / "Native & Project" / "engine-visited.txt").exists()
    assert not list(tmp_path.rglob("checkout-side-effect.txt"))

    verify_managed_policy_rejections(
        save_profile,
        inspect,
        rows,
        policy,
        recipes,
        grants,
        tmp_path,
        define,
        monkeypatch,
    )
    verify_satisfied_managed_environment(
        define,
        save_profile,
        inspect,
        rows,
        payload,
        editor,
        run,
        tmp_path,
        elevated,
        engine,
        write,
    )


@pytest.mark.skipif(sys.platform != "win32", reason="Win64 managed source recipes")
def test_managed_source_install_policy_plan_and_reuse(
    tmp_path, run, monkeypatch, build_variant_fixture
):
    from ctypes import windll

    authority = (
        "administrator_available"
        if windll.shell32.IsUserAnAdmin()
        else "administrator_required"
    )
    (
        engine,
        write,
        editor,
        payload,
        define,
        save_profile,
        inspect,
        rows,
        policy,
        recipes,
        grants,
    ) = prepare_managed_source_policy(build_variant_fixture, tmp_path, monkeypatch, run)
    save_profile()
    plan = inspect()
    assert plan["environment"] == inspect("doctor")["environment"]
    assert plan["steps"] == inspect("doctor")["steps"]
    assert plan["environment"]["status"] == "preparable"
    assert rows(plan)["windows_sdk"]["scope"] == "machine"
    assert rows(plan)["unreal_build_tool"]["scope"] == "checkout"
    assert rows(plan)["unreal_build_tool"]["disposition"] == "preparable"
    actions = plan["steps"][0]["setup"]["actions"]
    assert actions[0]["action"] == "source_engine"
    (sdk,) = (action for action in actions if action.get("recipe") == "worker-sdk")
    assert sdk["action"] == "install_machine_prerequisite"
    assert sdk["components"] == ["windows_sdk"]
    assert sdk["scope"] == "machine"
    assert sdk["revision"] == "1"
    assert sdk["platform"] == "Win64"
    assert sdk["permissions"] == ["administrator"]
    assert sdk["restart_possible"] is True
    assert sdk["execution_authority"] == authority
    for command in ("plan", "doctor"):
        result = inspect(command, json_output=False)
        for phrase in (
            "worker-sdk",
            "windows_sdk",
            "machine",
            "administrator",
            "restart",
            authority,
        ):
            assert phrase in result

    sdk_root = tmp_path / "partial-sdk"
    for component in (
        "Include/10.0.26100.0/um/Windows.h",
        "Include/10.0.26100.0/ucrt/corecrt.h",
        "Include/10.0.26100.0/shared/sdkddkver.h",
        "Lib/10.0.26100.0/um/x64/kernel32.lib",
        "Lib/10.0.26100.0/ucrt/x64/libucrt.lib",
        "bin/10.0.26100.0/x64/rc.exe",
    ):
        write(sdk_root / component)

    with monkeypatch.context() as partial:
        partial.setenv("DARKHEPHY_WINDOWS_SDK_ROOT", str(sdk_root))
        prepared = inspect()
        assert rows(prepared)["windows_sdk"]["disposition"] == "reused"
        assert [
            action["recipe"]
            for action in prepared["steps"][0]["setup"]["actions"]
            if action["action"] == "install_machine_prerequisite"
        ] == ["worker-compiler"]

    verify_managed_layout_identity(payload, tmp_path, save_profile, inspect, rows)
