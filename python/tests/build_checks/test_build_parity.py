from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

import pytest

from native_parity import (
    archive_members,
    check_archives,
    check_coverage,
    check_projection,
    layout_issue,
    object_name,
    query,
    validate_inventory,
    validate_windows_natvis,
)
from native_inventory import Declaration, ROOT, discover, parse_inventory, project

WINDOWS = "windows-x64"
LINUX = "linux"
SOURCES = ("../src/one/item.cpp", "../src/two/item.cpp")


@pytest.mark.parametrize(
    ("paths", "valid"),
    [
        (["DarkHephy.natvis"], True),
        ([], False),
        (["Other.natvis"], False),
        (["DarkHephy.natvis", "DarkHephy.natvis"], False),
    ],
)
def test_windows_requires_one_shared_natvis_registration(paths, valid):
    items = [{"FullPath": str(ROOT / "build" / path)} for path in paths]
    if valid:
        validate_windows_natvis(items, "darkhephy")
    else:
        with pytest.raises(ValueError, match="Natvis registration"):
            validate_windows_natvis(items, "darkhephy")


@pytest.mark.parametrize(
    ("declared", "actual", "diagnostic"),
    [
        (SOURCES[:1], SOURCES, "missing"),
        (SOURCES + SOURCES[:1], SOURCES, "duplicate"),
        (SOURCES + ("../src/spare.cpp",), SOURCES, "does not exist"),
        (SOURCES, SOURCES, None),
    ],
)
def test_recursive_source_coverage(declared, actual, diagnostic):
    findings = check_coverage(declared, actual)
    assert any(diagnostic in item for item in findings) if diagnostic else not findings


@pytest.mark.parametrize(
    ("expected", "observed"),
    [
        (
            {"source": [("unreal", SOURCES[0])]},
            {"source": [("environment", SOURCES[0])]},
        ),
        ({"edge": [("unreal", "build")]}, {"edge": [("unreal", "language")]}),
        ({"target": [("unreal", "StaticLibrary")]}, {"target": []}),
    ],
)
def test_projection_drift(expected, observed):
    assert check_projection(LINUX, expected, observed)
    assert not check_projection(WINDOWS, expected, expected)


def test_archive_members_use_full_relative_paths():
    members = [object_name(source, ".o") for source in SOURCES]
    assert len(set(members)) == 2
    archives = {"libexample.a": members}
    assert not check_archives(archives, archives)
    assert check_archives(archives, {"libexample.a": members + ["stale.o"]})
    assert check_archives(archives, {"libexample.a": members[:1]})
    assert check_archives(archives, {"libforeign.a": members})


@pytest.mark.parametrize("index", ["__.SYMDEF", "__.SYMDEF SORTED"])
def test_macos_archive_ignores_only_symbol_index(monkeypatch, tmp_path, index):
    path = tmp_path / "libexample.a"
    members = [index, "src!example.cpp.o", "stale.o", "__.SYMDEF-extra"]
    monkeypatch.setattr("native_parity.run", lambda *args: "\n".join(members))
    assert archive_members(path, "macos") == members[1:]
    assert archive_members(path, LINUX) == members


def test_recursive_discovery_includes_nested_sources(tmp_path):
    for name in reversed(SOURCES):
        path = tmp_path / name.removeprefix("../")
        path.parent.mkdir(parents=True)
        path.touch()

    assert discover(tmp_path) == list(SOURCES)


def test_only_declared_platform_deltas_are_accepted():
    declarations = [
        Declaration("target", "unreal", "unreal", "", "StaticLibrary"),
        Declaration("source", SOURCES[0], "unreal", "", ""),
        Declaration("source", SOURCES[1], "unreal", WINDOWS, ""),
    ]
    windows = project(declarations, WINDOWS)
    unix = project(declarations, LINUX)
    assert windows["source"] == [("unreal", path, "") for path in SOURCES]
    assert unix == project(declarations, "macos")
    assert not check_projection(LINUX, unix, unix)
    assert check_projection(LINUX, unix, windows)


@pytest.mark.skipif(
    sys.platform not in {"linux", "darwin"},
    reason="requires native Unix MSBuild and Clang",
)
def test_native_rebuild_drops_removed_member(tmp_path):
    for tool in ("dotnet", "clang++", "ar"):
        if not shutil.which(tool):
            pytest.skip(f"{tool} is required for the native archive fixture")

    build = tmp_path / "build"
    build.mkdir()
    for filename in (
        "native.proj",
        "native-compile-mode.props",
        "native_compile_mode.hpp",
        "native-include-map.cs",
        "native-include-map.targets",
        "native-include-settings.props",
        "native-link.targets",
        "native-objects.props",
    ):
        shutil.copyfile(ROOT / "build" / filename, build / filename)

    (build / "native-include-edges.props").write_text(
        """<Project><ItemGroup>
    <NativeIncludeEdge Include="support" Owner="example" />
    </ItemGroup></Project>""",
        encoding="utf-8",
    )

    for name, source in {
        SOURCES[0]: "#include <support/value.hpp>\nint one() { return support(); }",
        "../src/support/public/value.hpp": "#pragma once\nint support();",
        SOURCES[1]: "int spare() { return 2; }",
        "../src/support.cpp": "int support() { return 1; }",
        "../src/darkhephy/private/startup.cpp": "int one(); int main() { return one() != 1; }",
    }.items():
        path = build / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(source, encoding="utf-8")

    output = tmp_path / "out"
    inventory_path = build / "native-inventory.props"
    inventory = """<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup>
    <NativeTarget Include="darkhephy" Kind="Application" />
    <NativeTarget Include="example" Kind="StaticLibrary" />
    <NativeTarget Include="support" Kind="StaticLibrary" />
    <NativeSource Include="../src/darkhephy/private/startup.cpp" Owner="darkhephy" />
    <NativeSource Include="../src/one/item.cpp" Owner="example" />
    <NativeSource Include="../src/two/item.cpp" Owner="example" />
    <NativeSource Include="../src/support.cpp" Owner="support" />
    <NativeHeader Include="../src/support/public/value.hpp" Owner="support" Public="true" />
    <NativeEdge Include="example.vcxproj" Owner="darkhephy" />
    <NativeEdge Include="support.vcxproj" Owner="example" />
  </ItemGroup>
</Project>
"""
    host = "macos" if sys.platform == "darwin" else LINUX
    expected = [object_name(source, ".o") for source in SOURCES]
    for declarations, members in (
        (inventory, expected),
        (
            inventory.replace(
                '    <NativeSource Include="../src/two/item.cpp" Owner="example" />', ""
            ),
            expected[:1],
        ),
    ):
        inventory_path.write_text(declarations, encoding="utf-8")
        result = subprocess.run(
            ["dotnet", "msbuild", str(build / "native.proj"), f"-p:OutputDir={output}"],
            cwd=tmp_path,
            capture_output=True,
            text=True,
        )
        assert result.returncode == 0, result.stdout + result.stderr
        archive = output / "archives" / "libexample.a"
        assert archive_members(archive, host) == members
        support = output / "archives" / "libsupport.a"
        assert archive_members(support, host) == [
            object_name("../src/support.cpp", ".o")
        ]
        subprocess.run([output / "darkhephy"], check=True)


@pytest.mark.parametrize("registered", [True, False])
def test_support_header_requires_a_registration(registered):
    path = "../tests/artifacts_test/support/archive_fixture.hpp"
    item = Declaration("header", path, "artifacts_test", "", "false")
    assert bool(layout_issue(item, {path} if registered else set())) is not registered


def test_inventory_accepts_registered_support_headers():
    assert not validate_inventory(parse_inventory(ROOT))


@pytest.fixture
def windows_archive_root():
    # MSVC's file tracker excludes files under the system temporary directory.
    scratch = ROOT / "out"
    scratch.mkdir(exist_ok=True)
    with TemporaryDirectory(prefix="archive-test-", dir=scratch) as directory:
        yield Path(directory)


def windows_archive_project(root):
    build = root / "build"
    build.mkdir()
    for filename in (
        "native-common.props",
        "native-compile-mode.props",
        "native_compile_mode.hpp",
        "native-include-map.cs",
        "native-include-map.targets",
        "native-include-settings.props",
        "native-objects.props",
        "native-visual-studio.props",
    ):
        shutil.copyfile(ROOT / "build" / filename, build / filename)

    (build / "native-include-edges.props").write_text("<Project />", encoding="utf-8")
    project_file = build / "example.vcxproj"
    project_file.write_text(
        """<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <Import Project="native-inventory.props" />
  <PropertyGroup Label="Globals"><NativeKind>StaticLibrary</NativeKind></PropertyGroup>
  <Import Project="native-common.props" />
  <Import Project="native-visual-studio.props" />
  <Import Project="$(VCTargetsPath)/Microsoft.Cpp.targets" />
</Project>
""",
        encoding="utf-8",
    )
    return project_file


@pytest.mark.windows_native_build
@pytest.mark.skipif(sys.platform != "win32", reason="requires Windows MSVC v145")
def test_windows_archive_skips_noop_builds_and_drops_removed_members(
    windows_archive_root,
):
    msbuild = shutil.which("msbuild")
    if not msbuild:
        pytest.skip("MSBuild is required for the Windows archive fixture")

    project_file = windows_archive_project(windows_archive_root)
    build = project_file.parent
    inventory = build / "native-inventory.props"
    sources = [
        "../src/example/private/one.cpp",
        "../src/example/private/two.cpp",
    ]
    for number, name in enumerate(sources):
        source = build / name
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(
            f"int member_{number}() {{ return {number}; }}\n", encoding="utf-8"
        )

    def select_sources(paths):
        items = "".join(
            f'<NativeSource Include="{path}" Owner="example" />' for path in paths
        )
        inventory.write_text(
            '<Project><ItemGroup><NativeTarget Include="example" Kind="StaticLibrary" />'
            f"{items}</ItemGroup></Project>",
            encoding="utf-8",
        )

    command = [
        msbuild,
        str(project_file),
        "/nologo",
        "/nr:false",
        "/p:Configuration=Release",
        "/p:Platform=x64",
    ]

    def run_build():
        result = subprocess.run(
            [*command, "/t:Build", "/v:minimal"],
            cwd=build,
            capture_output=True,
            text=True,
        )
        assert result.returncode == 0, result.stdout + result.stderr

    select_sources(sources)
    run_build()
    archive = windows_archive_root / "out/windows-x64/Release/example.lib"
    tools = subprocess.check_output(
        [*command, "/getProperty:VCToolsInstallDir"], cwd=build, text=True
    ).strip()
    librarian = Path(tools) / "bin/Hostx64/x64/lib.exe"

    def members():
        return {
            Path(line.strip()).name
            for line in subprocess.check_output(
                [str(librarian), "/nologo", "/list", str(archive)], text=True
            ).splitlines()
            if line.strip()
        }

    assert members() == {object_name(path, ".obj") for path in sources}
    timestamp = archive.stat().st_mtime_ns
    run_build()
    assert archive.stat().st_mtime_ns == timestamp, (
        "an unchanged build rewrote the archive"
    )

    select_sources(sources[:1])
    run_build()
    assert members() == {object_name(sources[0], ".obj")}
    timestamp = archive.stat().st_mtime_ns
    run_build()
    assert archive.stat().st_mtime_ns == timestamp

    select_sources(sources)
    run_build()
    assert members() == {object_name(path, ".obj") for path in sources}


@pytest.mark.skipif(sys.platform != "win32", reason="requires Windows MSVC v145")
def test_only_solution_builds_skip_recursive_header_only_references():
    msbuild = shutil.which("msbuild")
    if not msbuild:
        pytest.skip("MSBuild is required to evaluate Windows references")

    def references(project_file, *properties):
        data = query(
            [msbuild],
            f"build/{project_file}.vcxproj",
            "Release",
            "-p:Platform=x64",
            "-getItem:ProjectReference",
            *properties,
        )
        return {item["Identity"]: item for item in data["Items"]["ProjectReference"]}

    solution_build = "-p:BuildingSolutionFile=true"
    scheduled = references("ugs", solution_build)
    assert {
        name
        for name, item in scheduled.items()
        if item.get("BuildReference") == "false"
    } == {
        "engine_contracts.vcxproj",
        "models.vcxproj",
        "platform_contracts.vcxproj",
        "source_evidence.vcxproj",
    }

    for properties in (
        (),
        (solution_build, "-p:BuildingInsideVisualStudio=true"),
        (solution_build, "-p:DesignTimeBuild=true"),
        (solution_build, "-p:IsGraphBuild=true"),
    ):
        regular = references("ugs", *properties)
        assert regular.keys() == scheduled.keys()
        assert all(item.get("BuildReference") != "false" for item in regular.values())

    fixtures = references("provisioning_test", solution_build)
    for name in ("provisioning_fixture.vcxproj", "provisioning_worker_fixture.vcxproj"):
        assert fixtures[name]["LinkLibraryDependencies"] == "false"
        assert fixtures[name].get("BuildReference") != "false"


@pytest.mark.skipif(sys.platform != "win32", reason="requires Windows MSBuild")
def test_header_only_scheduling_keeps_projects_with_build_inputs(tmp_path):
    msbuild = shutil.which("msbuild")
    if not msbuild:
        pytest.skip("MSBuild is required to evaluate Windows references")

    fixture = tmp_path / "consumer.proj"
    fixture.write_text(
        """<Project>
  <ItemGroup>
    <NativeTarget Include="header_leaf;with_source;with_reference" Kind="Utility" HeaderOnly="true" />
    <NativeTarget Include="archive" Kind="StaticLibrary" HeaderOnly="true" />
    <NativeSource Include="../src/with_source/private/source.cpp" Owner="with_source" />
    <NativeEdge Include="archive.vcxproj" Owner="with_reference" />
    <NativeEdge Include="header_leaf.vcxproj;with_source.vcxproj;with_reference.vcxproj;archive.vcxproj" Owner="consumer" />
  </ItemGroup>
  <Import Project="$(NativeProperties)" />
</Project>
""",
        encoding="utf-8",
    )
    data = query(
        [msbuild],
        str(fixture),
        "Release",
        f"-p:NativeProperties={ROOT / 'build/native-visual-studio.props'}",
        "-p:BuildingSolutionFile=true",
        "-getItem:ProjectReference",
    )
    references = data["Items"]["ProjectReference"]
    assert len(references) == 4
    assert {
        item["Identity"] for item in references if item.get("BuildReference") == "false"
    } == {"header_leaf.vcxproj"}
