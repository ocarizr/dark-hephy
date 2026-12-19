"""Cli unreal fixtures."""

import os
from pathlib import Path
import shutil
import sys
import pytest


SCENE_ENGINE = (
    'engine unreal { scenes = { harbor = "/Game/Maps/Harbor" night = "/Game/Maps/Night" }'
    ' project = "Absent.uproject" }\n'
)


@pytest.fixture
def build_variant_fixture(tmp_path, monkeypatch):
    platform, engine_platform, platform_dir, rid, extension = {
        "win32": ("windows", "Win64", "Windows", "win-x64", ".exe"),
        "linux": ("linux", "Linux", "Linux", "linux-x64", ""),
        "darwin": ("macos", "Mac", "Mac", "mac-arm64", ""),
    }[sys.platform]
    engine = tmp_path / "Fixture Engine"
    project_root = tmp_path / "Native & Project"
    binaries = engine / "Engine/Binaries"

    def write(path, content="fixture"):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def target(name, role):
        return write(
            project_root / "Source" / f"{name}.Target.cs",
            f"using UnrealBuildTool; public class {name}Target : TargetRules {{ "
            f"public {name}Target(TargetInfo Target) : base(Target) {{ Type = "
            f'TargetType.{role}; ExtraModuleNames.Add("Harbor"); }} }}',
        )

    def define(steps, recipe='environment = "inspection"'):
        write(
            tmp_path / "Build.dh",
            'format 1 engine unreal { project = "Native & Project/Harbor.uproject" } '
            f"environment inspection {{}} pipeline qa {{ {recipe} {steps} }}",
        )

    monkeypatch.setenv("DARKHEPHY_ENGINE_ROOT", str(engine))
    monkeypatch.delenv("DARKHEPHY_PROFILE", raising=False)
    monkeypatch.setenv("DARKHEPHY_DEPENDENCY_ROOT", str(tmp_path / "worker"))
    write(engine / "Engine/Build/Build.version", '{"MajorVersion":5,"Changelist":123}')
    write(binaries / "DotNET/UnrealBuildTool/UnrealBuildTool.dll")
    automation = write(binaries / "DotNET/AutomationTool/AutomationTool.dll")
    editor = write(binaries / engine_platform / f"UnrealEditor-Cmd{extension}")
    if platform == "windows":
        for helper in (
            "ShaderCompileWorker.exe",
            "UnrealPak.exe",
            "BootstrapPackagedGame-Win64-Shipping.exe",
        ):
            write(editor.parent / helper)

        scripts = automation.parent / "AutomationScripts"
        write(scripts / "Scripts/net10.0/AutomationScripts.Automation.dll")
        write(scripts / "Platforms/Windows/net10.0/Win.Automation.dll")

    dotnet = write(binaries / "ThirdParty/DotNet/10.0" / rid / f"dotnet{extension}")
    write(dotnet.parent / "sdk/10.0.107/dotnet.dll")
    ubt = engine / "Engine/Source/Programs/UnrealBuildTool"
    write(ubt / "UnrealBuildTool.csproj", "<Project/>")
    write(ubt / "Platform" / platform_dir / f"UEBuild{platform_dir}.cs")
    write(
        project_root / "Harbor.uproject",
        '{"FileVersion":3,"Modules":[{"Name":"Harbor","Type":"Runtime"}]}',
    )
    for name, role in (
        ("Marina", "Game"),
        ("HarborClient", "Editor"),
        ("Breakwater", "Client"),
        ("Lighthouse", "Server"),
    ):
        target(name, role)

    return engine, platform, write, target, define, (editor, automation, dotnet)


def install_python_fixture(destination, monkeypatch):
    interpreter = Path(sys._base_executable).resolve(strict=True)
    if sys.platform == "win32":
        shutil.copyfile(interpreter, destination)
        for library in interpreter.parent.glob("*.dll"):
            if library.name.startswith(("python", "vcruntime")):
                shutil.copyfile(library, destination.parent / library.name)

        monkeypatch.setenv("PYTHONHOME", sys.base_prefix)
    else:
        destination.unlink()
        destination.symlink_to(interpreter)


@pytest.fixture
def runtime_build_fixture(build_variant_fixture, monkeypatch):
    _, platform, _, _, _, tools = build_variant_fixture
    editor, automation, dotnet = tools
    install_python_fixture(dotnet, monkeypatch)
    fixture = Path(__file__).with_name("unreal_build_tool.py")
    shutil.copyfile(fixture, automation)
    shutil.copyfile(
        fixture, automation.parent.parent / "UnrealBuildTool/UnrealBuildTool.dll"
    )
    native = {"windows": "Win64", "linux": "Linux", "macos": "Mac"}[platform]
    monkeypatch.setenv("BUILD_FIXTURE_PLATFORM", native)
    monkeypatch.delenv("BUILD_FIXTURE_MODE", raising=False)
    return build_variant_fixture


@pytest.fixture
def launcher_variant_fixture(build_variant_fixture):
    launcher_root = os.environ.get("DARKHEPHY_QUALIFY_TARGETS_ROOT")
    if not launcher_root:
        pytest.skip(
            "Set DARKHEPHY_QUALIFY_TARGETS_ROOT for exact Launcher identity fixtures"
        )

    launcher = Path(launcher_root) / "UE_5.8/UE_5.8"
    engine, _, write, _, _, _ = build_variant_fixture
    for metadata in (
        "Engine/Build/Build.version",
        "Engine/Build/InstalledBuild.txt",
        "Engine/Binaries/Win64/UnrealEditor.modules",
    ):
        target = engine / metadata
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(launcher / metadata, target)

    rows = "".join(
        '+InstalledPlatformConfigurations=(PlatformName="Win64",'
        f'Configuration="{configuration}",PlatformType="{role}",'
        'Architecture="x64",ProjectType="Any")\n'
        for role, configuration in (
            ("Editor", "Development"),
            ("Game", "Development"),
            ("Game", "Shipping"),
        )
    )
    write(
        engine / "Engine/Config/BaseEngine.ini",
        "[InstalledPlatforms]\nHasInstalledPlatformInfo=true\n" + rows,
    )
    return build_variant_fixture
