"""Cli environment fixtures."""

import json
import os
from pathlib import Path
import shutil
import sys
from uuid import uuid4
import pytest
from cli_support.cli_unreal_fixtures import SCENE_ENGINE


@pytest.fixture
def environment_plan_worker(tmp_path, monkeypatch):
    (tmp_path / "Build.dh").write_text(
        "format 1\n"
        + SCENE_ENGINE
        + 'environment base { tool compiler { version = "3.2" } }\n'
        'environment studio { extends = "base" sdk console { version = "7" } '
        'tool formatter { version = "1" } }\n'
        'environment other { sdk unrelated { version = "9" } }\n'
        'pipeline prepare { environment = "studio" setup }\n'
        'pipeline inspect { environment = "studio" validate }\n'
        'pipeline another { environment = "other" setup '
        'package { scenes = ["harbor"] strict = true } publish { to = "drop" } }\n'
        'store drop { provider = "directory" path = "Unused" }\n',
        encoding="utf-8",
    )
    root = tmp_path / "Worker Dependencies"
    staged = tmp_path / "Operator Staging"
    root.mkdir()
    staged.mkdir()
    profile = tmp_path / "profile.json"
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(root))
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    monkeypatch.delenv("DARKHEPHY_ENGINE_ROOT", raising=False)

    def payload(base, kind, name, version):
        package = base / kind / f"id-{name}"
        if kind == "tool":
            executable = (
                package / "bin" / ("tool.exe" if sys.platform == "win32" else "tool")
            )
            executable.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(sys.executable, executable)
            executable.chmod(0o755)
        else:
            include = package / "include"
            include.mkdir(parents=True, exist_ok=True)
            (include / "sdk.h").write_text("// SDK\n", encoding="ascii")

        (package / "version.txt").write_text(version, encoding="ascii")

    def grants(*, console="7", formatter="1"):
        profile.write_text(
            json.dumps(
                {
                    "schema": 1,
                    "prepare": {
                        "sdk": {
                            "console": {
                                "version": console,
                                "sourceRoot": staged.as_posix(),
                            }
                        },
                        "tool": {
                            "formatter": {
                                "version": formatter,
                                "sourceRoot": staged.as_posix(),
                            }
                        },
                    },
                }
            ),
            encoding="utf-8",
        )

    payload(root, "tool", "compiler", "3.2.0")
    return root, staged, profile, payload, grants


def make_environment_runtime_worker(tmp_path, monkeypatch):
    (tmp_path / "Game.uproject").write_text("{}", encoding="utf-8")
    engine = tmp_path / "Fixture Engine"
    platform = {"win32": "Win64", "linux": "Linux", "darwin": "Mac"}[sys.platform]
    rid = {"win32": "win-x64", "linux": "linux-x64", "darwin": "mac-arm64"}[
        sys.platform
    ]
    binaries = engine / "Engine/Binaries"
    ext = ".exe" if sys.platform == "win32" else ""
    editor = binaries / platform / f"UnrealEditor-Cmd{ext}"
    runtime = binaries / "ThirdParty/DotNet/fixture" / rid / f"dotnet{ext}"
    editor.parent.mkdir(parents=True)
    runtime.parent.mkdir(parents=True)
    runtime.touch()
    automation = binaries / "DotNET/AutomationTool/AutomationTool.dll"
    automation.parent.mkdir(parents=True)
    automation.touch()
    if sys.platform == "win32":
        binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
        shutil.copyfile(binary.with_name("provisioning_fixture.exe"), editor)
    else:
        editor.write_text(
            '#!/bin/sh\nprintf "%s\\n" "$DARKHEPHY_TOOL_COMPILER" "$DARKHEPHY_SDK_CONSOLE" '
            '"$DARKHEPHY_SDK_UNRELATED" "$ENV07_INHERITED" > "$(dirname "$1")/engine-visited.txt"\n',
            encoding="utf-8",
        )
        editor.chmod(0o755)

    root = tmp_path / "Worker Dépendencies"
    staged = tmp_path / "Operator Staging"
    profile = tmp_path / "operator.json"
    root.mkdir()
    staged.mkdir()
    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(engine))
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(root))
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    monkeypatch.setenv("ENV07_INHERITED", "inherited")
    monkeypatch.setenv(
        "darkhephy_tool_compiler"
        if sys.platform == "win32"
        else "DARKHEPHY_TOOL_COMPILER",
        "parent",
    )
    monkeypatch.delenv("DARKHEPHY_SDK_UNRELATED", raising=False)
    monkeypatch.delenv("DARKHEPHY_SDK_CONSOLE", raising=False)

    def define(*, sdk_version="7", tool=True, extra="", steps="setup validate"):
        (tmp_path / "Build.dh").write_text(
            'format 1\nengine unreal { project = "Game.uproject" }\n'
            f'environment studio {{ sdk console {{ version = "{sdk_version}" }} {extra}'
            + ('tool compiler { version = "3.2" } ' if tool else "")
            + '}\nenvironment other { sdk unrelated { version = "9" } }\n'
            f'pipeline qa {{ environment = "studio" {steps} }}\n',
            encoding="utf-8",
        )

    return root, staged, profile, tmp_path / "engine-visited.txt", define


@pytest.fixture
def environment_runtime_worker(tmp_path, monkeypatch):
    return make_environment_runtime_worker(tmp_path, monkeypatch)


@pytest.fixture
def installer_workspace():
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    # Recent Python versions give pytest temp roots a private Windows ACL.
    # Use the normal worker ACL so the restricted installer can traverse the fixture.
    directory = binary.parent / f"installer-test-{uuid4().hex[:12]}"
    directory.mkdir()
    try:
        yield directory
    finally:
        shutil.rmtree(directory)
