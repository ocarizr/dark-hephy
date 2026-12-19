"""Unreal launcher builds."""

import os
from pathlib import Path
import subprocess
from typing import NamedTuple


WINDOWS_SDK = "10.0.26100.0"


class LauncherBuild(NamedTuple):
    variable: str
    version: tuple[int, int, int, int]
    build_id: str
    label: str
    msvc_family: str
    fixture_commandlet: bool = False


def launcher_release(
    minor: int, patch: int, cl: int, build_id: str, msvc_family: str
) -> LauncherBuild:
    return LauncherBuild(
        f"DARKHEPHY_QUALIFY_UE5{minor}",
        (5, minor, patch, cl),
        build_id,
        f"Epic Launcher Unreal 5.{minor}.{patch} CL {cl} / BuildId {build_id}",
        msvc_family,
        fixture_commandlet=5 <= minor < 8,
    )


UE58 = launcher_release(8, 4, 58902052, "55116800", "14.50.35717")


UE59 = launcher_release(9, 0, 61469031, "61469031", "14.50.35717")


def build_tool_preflight(build: LauncherBuild) -> None:
    import winreg

    vswhere = (
        Path(os.environ["ProgramFiles(x86)"])
        / "Microsoft Visual Studio/Installer/vswhere.exe"
    )
    assert vswhere.is_file(), (
        "Visual Studio Installer discovery tool (vswhere.exe) is required"
    )
    installs = subprocess.check_output(
        [
            str(vswhere),
            "-all",
            "-prerelease",
            "-products",
            "*",
            "-property",
            "installationPath",
        ],
        encoding="utf-8",
        timeout=30,
    ).splitlines()
    toolsets = [
        Path(install) / "VC/Tools/MSVC" / build.msvc_family
        for install in installs
        if install
    ]
    assert any(
        (toolset / "bin/Hostx64/x64/cl.exe").is_file()
        and (toolset / "bin/Hostx64/x64/link.exe").is_file()
        and (toolset / "lib/x64/libcmt.lib").is_file()
        for toolset in toolsets
    ), f"{build.label} requires the tested MSVC x64 toolset family {build.msvc_family}"

    with winreg.OpenKey(
        winreg.HKEY_LOCAL_MACHINE,
        r"SOFTWARE\Microsoft\Windows Kits\Installed Roots",
        0,
        winreg.KEY_READ | winreg.KEY_WOW64_32KEY,
    ) as key:
        sdk_root = Path(winreg.QueryValueEx(key, "KitsRoot10")[0])

    sdk_files = (
        f"Include/{WINDOWS_SDK}/um/Windows.h",
        f"Lib/{WINDOWS_SDK}/um/x64/Kernel32.Lib",
        f"Lib/{WINDOWS_SDK}/ucrt/x64/libucrt.lib",
        f"bin/{WINDOWS_SDK}/x64/rc.exe",
    )
    assert all((sdk_root / tool).is_file() for tool in sdk_files), (
        f"{build.label} requires the complete Windows x64 SDK {WINDOWS_SDK}"
    )


LAUNCHER_BUILDS = (
    launcher_release(3, 2, 29314046, "27405482", "14.36.32532"),
    launcher_release(4, 4, 35576357, "33043543", "14.38.33130"),
    launcher_release(5, 4, 40574608, "37670630", "14.52.36815"),
    launcher_release(6, 1, 44394996, "43139311", "14.52.36815"),
    launcher_release(7, 4, 51494982, "47537391", "14.44.35207"),
    UE58,
)


def release_id(build: LauncherBuild) -> str:
    return ".".join(map(str, build.version[:3]))
