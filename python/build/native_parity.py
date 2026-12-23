"""Compare native MSBuild evaluations and actual librarian outputs to shared inventory."""

import argparse
from collections import Counter
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree

from command_evidence import (
    check_mode,
    unix_commands,
    verify_unix_commands,
    verify_unix_compile_commands,
    verify_windows_commands,
)
from compile_probe import (
    verify_compile_probes,
    windows_compile_options,
    windows_mode_options,
)
from native_inventory import (
    HOSTS,
    INCLUDE_EDGES,
    ROOT,
    Declaration,
    Projection,
    dependency_name,
    discover,
    object_name,
    parse_inventory,
    project,
    public_key,
)

WINDOWS = "windows-x64"
MACOS_ARCHIVE_INDEXES = frozenset({"__.SYMDEF", "__.SYMDEF SORTED"})
HOST_BY_PLATFORM = {"win32": WINDOWS, "linux": "linux", "darwin": "macos"}
SOLUTION_PROJECT = re.compile(
    r'^Project\("[^"]+"\) = "[^"]+", "(build\\[^"]+\.vcxproj)", "([^"]+)"', re.M
)
ARCHIVE_KIND = "StaticLibrary"


def check_coverage(declared, actual) -> list[str]:
    counts = Counter(declared)
    return (
        [
            f"missing inventory entry: {name}"
            for name in sorted(set(actual) - counts.keys())
        ]
        + [
            f"declared path does not exist: {name}"
            for name in sorted(counts.keys() - set(actual))
        ]
        + [
            f"duplicate inventory entry: {name}"
            for name, count in sorted(counts.items())
            if count > 1
        ]
    )


def compare_rows(scope, expected, observed) -> list[str]:
    wanted, found = Counter(expected), Counter(observed)
    return [
        f"{scope}: missing {item!r}" for item in sorted((wanted - found).elements())
    ] + [
        f"{scope}: unexpected {item!r}" for item in sorted((found - wanted).elements())
    ]


def check_projection(host, expected, observed) -> list[str]:
    return [
        error
        for key in sorted(expected.keys() | observed.keys())
        for error in compare_rows(
            f"{host} {key}", expected.get(key, []), observed.get(key, [])
        )
    ]


def check_archives(expected, observed) -> list[str]:
    errors = compare_rows("archive outputs", list(expected), list(observed))
    for name in sorted(expected.keys() & observed.keys()):
        errors.extend(compare_rows(name, expected[name], observed[name]))

    return errors


def run(*command: str) -> str:
    result = subprocess.run(
        command,
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if result.returncode:
        raise ValueError(f"{' '.join(command)} failed\n{result.stdout}{result.stderr}")

    return result.stdout.lstrip("\ufeff")


def query(msbuild: list[str], path: str, configuration: str, *args: str) -> dict:
    return json.loads(
        run(*msbuild, path, "-nologo", f"-p:Configuration={configuration}", *args)
    )


def solution_projects(configuration: str) -> list[tuple[str, str]]:
    text = (ROOT / "DarkHephy.sln").read_text(encoding="utf-8-sig")
    projects = SOLUTION_PROJECT.findall(text)
    build_ids = re.findall(
        rf"^\s*({{[^}}]+}})\.{configuration}\|x64\.Build\.0 =", text, re.M
    )
    errors = compare_rows(
        "solution build registrations", [guid for _, guid in projects], build_ids
    )
    if errors:
        raise ValueError("\n".join(errors))

    return [(path.replace("\\", "/"), guid) for path, guid in projects]


def validate_windows_natvis(items: list[dict], owner: str) -> None:
    expected = ROOT / "build" / "DarkHephy.natvis"
    paths = [Path(item["FullPath"]).resolve() for item in items]
    if paths != [expected]:
        raise ValueError(f"{owner}: expected one Natvis registration for {expected}")


def windows_project(items: dict, owner: str, kind: str, projection: Projection):
    validate_windows_natvis(items["Natvis"], owner)
    for item in items["ClCompile"]:
        if item.get("ExcludedFromBuild", "").lower() == "true":
            continue

        path = item["Identity"].replace("\\", "/")
        output = Path(item["ObjectFileName"]).name
        if output != object_name(path, ".obj"):
            raise ValueError(f"{owner}: unexpected object name {output} for {path}")

        projection["source"].append((owner, path, ""))

    for item in items["ClInclude"]:
        projection["header"].append(
            (owner, item["Identity"].replace("\\", "/"), item.get("Public", "false"))
        )

    for item in items["ProjectReference"]:
        link = item.get("LinkLibraryDependencies", "true").lower()
        if kind == ARCHIVE_KIND:
            link = "true"  # An archive records the graph but does not absorb referenced archives.

        projection["edge"].append((owner, item["Identity"].replace("\\", "/"), link))


def windows_projection(msbuild, configuration, overrides=()):
    projection: Projection = {key: [] for key in ("target", "source", "header", "edge")}
    outputs = {}
    projects = solution_projects(configuration)
    guids = {Path(path).name: guid for path, guid in projects}
    for path, guid in projects:
        data = query(
            msbuild,
            path,
            configuration,
            "-p:Platform=x64",
            *overrides,
            "-getProperty:ConfigurationType,TargetPath,ProjectGuid,PlatformToolset,NativeIncludeDirectory",
            "-getItem:ClCompile,ClInclude,ProjectReference,Natvis",
        )
        properties = data["Properties"]
        if properties["ProjectGuid"] != guid or properties["PlatformToolset"] != "v145":
            raise ValueError(f"{path}: unexpected GUID or platform toolset")

        owner, kind = Path(path).stem, properties["ConfigurationType"]
        projection["target"].append((owner, kind))
        for reference in data["Items"]["ProjectReference"]:
            if guids.get(reference["Identity"]) != reference.get("Project"):
                raise ValueError(f"{owner}: invalid GUID for {reference['Identity']}")

        for source in data["Items"]["ClCompile"]:
            includes = source.get("AdditionalIncludeDirectories", "").split(";")
            visible = Path(properties["NativeIncludeDirectory"]).resolve()
            if visible not in {Path(root).resolve() for root in includes if root}:
                raise ValueError(
                    f"{owner}: evaluated VC compiler is missing its include view"
                )

        windows_project(data["Items"], owner, kind, projection)
        if kind != "Utility":
            outputs[owner] = Path(properties["TargetPath"])

    return projection, outputs


def unix_projection(msbuild, configuration, host, properties=()):
    data = query(
        msbuild,
        "build/native.proj",
        configuration,
        "-t:Plan",
        *properties,
        "-getProperty:OutputDir,ArchiveDir,Host",
        "-getItem:BuildTarget,BuildSource,BuildHeader,BuildEdge,Archive,LinkArchive",
    )
    items = data["Items"]
    properties = data["Properties"]
    if properties["Host"] != host:
        raise ValueError(
            f"expected native MSBuild host {host}, got {properties['Host']}"
        )

    projection = {
        "target": [(item["Identity"], item["Kind"]) for item in items["BuildTarget"]],
        "source": [
            (item["Owner"], item["Identity"], "") for item in items["BuildSource"]
        ],
        "header": [
            (item["Owner"], item["Identity"], item.get("Public", "false"))
            for item in items["BuildHeader"]
        ],
        "edge": [
            (
                item["Owner"],
                item["Identity"],
                item.get("LinkLibraryDependencies", "true"),
            )
            for item in items["BuildEdge"]
        ],
    }
    archives = [item["Identity"] for item in items["Archive"]]
    linked = [item["Identity"] for item in items["LinkArchive"]]
    errors = compare_rows("linked archives", archives, linked)
    errors.extend(check_link_order(linked, projection["edge"]))
    if errors:
        raise ValueError("\n".join(errors))

    outputs = {name: Path(properties["ArchiveDir"]) / f"lib{name}.a" for name in linked}
    for name in ("darkhephy", "platform_fixture"):
        outputs[name] = Path(properties["OutputDir"]) / name

    return projection, outputs


def check_link_order(linked: list[str], edges: list[tuple]) -> list[str]:
    position = {name: index for index, name in enumerate(linked)}
    return [
        f"link order: {owner} must precede {dependency}"
        for owner, reference, _ in edges
        if (dependency := dependency_name(reference)) in position
        and owner in position
        and position[owner] >= position[dependency]
    ]


def archive_members(path: Path, host: str) -> list[str]:
    command = ("lib.exe", "/nologo", "/list") if host == WINDOWS else ("ar", "t")
    # Apple ar lists the archive's linker index alongside its object members.
    indexes = MACOS_ARCHIVE_INDEXES if host == "macos" else ()
    members = (line.strip() for line in run(*command, str(path)).splitlines())
    return [Path(member).name for member in members if member and member not in indexes]


def verify_outputs(projection, outputs, host):
    expected, observed = {}, {}
    suffix = ".obj" if host == WINDOWS else ".o"
    for owner, kind in projection["target"]:
        if kind != ARCHIVE_KIND or owner not in outputs:
            continue

        archive = outputs[owner]
        expected[archive.name] = [
            object_name(source, suffix)
            for source_owner, source, _ in projection["source"]
            if source_owner == owner
        ]
        if archive.is_file():
            observed[archive.name] = archive_members(archive, host)

    if host != WINDOWS:
        directory = outputs["darkhephy"].parent / "archives"
        for archive in sorted(directory.glob("*.a")):
            if archive.name not in observed:
                observed[archive.name] = archive_members(archive, host)

    errors = check_archives(expected, observed)
    errors.extend(
        f"missing build output: {path}"
        for path in outputs.values()
        if not path.is_file()
    )
    return observed, errors


def include_views(msbuild, configuration, *, public_only):
    data = query(
        msbuild,
        "build/prepare-includes.proj",
        configuration,
        "-t:PrepareNativeIncludes",
        f"-p:NativeIncludePublicOnly={str(public_only).lower()}",
        "-getItem:NativeIncludeView",
    )
    return {
        item["Identity"]: Path(item["Path"])
        for item in data["Items"]["NativeIncludeView"]
    }


def verify_headers(headers, host, compiler, views, options, mode):
    with TemporaryDirectory(prefix="darkhephy-headers-") as directory:
        unit = Path(directory) / "header.cpp"
        for owner, header, public in sorted(headers):
            if public != "true":
                continue

            key = public_key(header)
            view = views[owner]
            unit.write_text(f"#include <{key}>\n", encoding="utf-8")
            syntax = (
                ["/Zs", f"/I{view}"]
                if host == WINDOWS
                else ["-fsyntax-only", f"-I{view}"]
            )
            run(compiler, *options, *mode, *syntax, str(unit))


def unix_options(msbuild, configuration, properties):
    data = query(
        msbuild,
        "build/native.proj",
        configuration,
        *properties,
        "-t:Plan",
        "-getProperty:CompileOptions,LinkOptions,Host",
        "-getItem:BuildSource",
    )
    compile_options = shlex.split(data["Properties"]["CompileOptions"])
    link_options = shlex.split(data["Properties"]["LinkOptions"])
    modes = {
        source["ModeOptions"]
        for source in data["Items"]["BuildSource"]
        if source["Identity"].startswith("../src/")
    }
    (mode,) = modes
    mode_options = shlex.split(mode)
    check_mode(
        [*compile_options, *mode_options],
        "evaluated Unix production mode",
        windows=False,
        rtti=data["Properties"]["Host"] == "macos",
    )
    return compile_options, mode_options, link_options


def verify_modes(args, msbuild, host, observed, outputs, properties, views):
    if host == WINDOWS:
        compiler = "cl.exe"
        options = windows_compile_options(args.configuration, args.sanitize)
        mode = windows_mode_options()
        link_options = []
        verify_windows_commands(
            observed,
            outputs,
            args.configuration,
            sanitize=args.sanitize,
            analysis=args.msvc_analysis,
        )
    else:
        compiler = args.compiler
        options, mode, link_options = unix_options(
            msbuild, args.configuration, properties
        )
        if args.build_log:
            verify_unix_commands(
                args.build_log,
                compiler,
                observed,
                sanitize=args.sanitize,
                rtti=host == "macos",
            )

        if args.analysis_log:
            verify_unix_compile_commands(
                unix_commands(args.analysis_log, args.analyzer),
                observed,
                sanitize=False,
                analysis=True,
                rtti=host == "macos",
            )

    verify_headers(observed["header"], host, compiler, views, options, mode)
    if host == "macos" and args.configuration == "Release" and not args.sanitize:
        verify_headers(
            observed["header"],
            host,
            compiler,
            views,
            options,
            ["-fno-rtti", "-fexceptions"],
        )

    archives = [path for path in outputs.values() if path.suffix in {".a", ".lib"}]
    verify_compile_probes(
        compiler,
        options,
        mode,
        host,
        [views["execution"], views["workflow"]],
        archives,
        link_options,
    )


def layout_issue(item: Declaration, test_support: set[str]) -> str | None:
    if item.kind not in {"header", "source"}:
        return None

    root = "tests" if item.owner.endswith(("_test", "_fixture")) else "src"
    visibility = (
        "public" if item.kind == "header" and item.detail == "true" else "private"
    )
    if root == "tests" and item.kind == "header" and item.identity in test_support:
        visibility = "support"

    prefix = f"../{root}/{item.owner}/{visibility}/"
    if not item.identity.startswith(prefix):
        return f"{item.identity}: expected location under {prefix}"

    return None


def validate_inventory(declarations: list[Declaration]) -> list[str]:
    settings = ElementTree.parse(ROOT / INCLUDE_EDGES)
    test_support = {
        node.attrib["Header"] for node in settings.findall(".//{*}NativeTestInclude")
    }
    targets = {item.identity for item in declarations if item.kind == "target"}
    errors = check_coverage(
        [item.identity for item in declarations if item.kind in {"source", "header"}],
        discover(ROOT),
    )
    for item in declarations:
        if item.owner not in targets:
            errors.append(f"{item.identity}: undeclared owner {item.owner}")

        if issue := layout_issue(item, test_support):
            errors.append(issue)

        if item.kind == "edge" and dependency_name(item.identity) not in targets:
            errors.append(f"{item.owner}: undeclared dependency {item.identity}")

    for host in sorted(HOSTS):
        active = project(declarations, host)
        names = {name for name, _ in active["target"]}
        for owner, reference, _ in active["edge"]:
            if dependency_name(reference) not in names:
                errors.append(f"{host}: {owner} depends on absent {reference}")

    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--configuration", choices=("Debug", "Release"), default="Release"
    )
    parser.add_argument("--msbuild", help="Override the MSVC MSBuild executable")
    parser.add_argument(
        "--compiler", default="clang++", help="Unix compiler used for public headers"
    )
    parser.add_argument("--report", type=Path)
    parser.add_argument(
        "--output-directory", type=Path, help="Override the build output directory"
    )
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--msvc-analysis", action="store_true")
    parser.add_argument(
        "--build-log", type=Path, help="Unix MSBuild normal-verbosity file log"
    )
    parser.add_argument(
        "--analysis-log", type=Path, help="Unix Analyze normal-verbosity file log"
    )
    parser.add_argument("--analyzer", default="clang-tidy")
    args = parser.parse_args()
    try:
        host = HOST_BY_PLATFORM[sys.platform]
        declarations = parse_inventory(ROOT)
        errors = validate_inventory(declarations)
        expected = project(declarations, host)
        if host == WINDOWS:
            msbuild = [args.msbuild or "msbuild"]
            properties = [f"-p:EnableASAN={str(args.sanitize).lower()}"]
            if args.output_directory:
                properties.append(
                    f"-p:OutDir={args.output_directory.resolve().as_posix()}/"
                )

            observed, outputs = windows_projection(
                msbuild, args.configuration, properties
            )
        else:
            msbuild = ["dotnet", "msbuild"]
            properties = [f"-p:Sanitize={str(args.sanitize).lower()}"]
            if args.output_directory:
                properties.append(
                    f"-p:OutputDir={args.output_directory.resolve().as_posix()}"
                )

            observed, outputs = unix_projection(
                msbuild, args.configuration, host, properties
            )

        errors.extend(check_projection(host, expected, observed))
        archives, output_errors = verify_outputs(expected, outputs, host)
        errors.extend(output_errors)
        if errors:
            raise ValueError("\n".join(errors))

        views = include_views(msbuild, args.configuration, public_only=True)
        verify_modes(args, msbuild, host, observed, outputs, properties, views)
        if args.report:
            args.report.write_text(
                json.dumps(
                    {
                        "host": host,
                        "configuration": args.configuration,
                        "inventory": {
                            key: sorted(rows) for key, rows in observed.items()
                        },
                        "archives": archives,
                        "compile_mode": {
                            "runtime_type_information": host == "macos",
                            "exceptions": True,
                            "sanitizer": args.sanitize,
                            "command_evidence": host == WINDOWS or bool(args.build_log),
                            "analysis_evidence": args.msvc_analysis
                            or bool(args.analysis_log),
                        },
                    },
                    indent=2,
                )
                + "\n",
                encoding="utf-8",
            )
    except (KeyError, ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")

    print(
        f"{host} {args.configuration} parity: {len(observed['target'])} targets, {len(observed['source'])} sources, {len(observed['edge'])} dependencies, {len(archives)} static archives, {sum(public == 'true' for _, _, public in observed['header'])} standalone public headers"
    )


if __name__ == "__main__":
    main()
