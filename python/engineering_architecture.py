"""Check ownership and direct edges in native includes and build declarations."""

from collections import defaultdict
from dataclasses import dataclass
import json
from pathlib import Path, PurePosixPath
import posixpath
import re
from xml.parsers import expat
from xml.etree import ElementTree

from native_inventory import INVENTORY
from engineering_metrics import CPP_SUFFIXES, CPP, cpp_source, tree_root, walk
from engineering_policy import Finding, Rule


MATRIX = Path(__file__).with_name("engineering_matrix.json")
PRIVATE = "private"
PUBLIC = "public"
CONTRACT = "contract"
PLATFORM = "platform_services"
CORE = set(
    """
    models syntax language workflow execution application cli engine_contracts
    platform_contracts environment provisioning artifacts build_specification
    source_evidence content_policy
""".split()
)
SYSTEM_HEADERS = set(
    """
    windows.h winhttp.h aclapi.h bcrypt.h shlobj.h sddl.h io.h fcntl.h spawn.h
    unistd.h pthread.h dlfcn.h winsock2.h ws2tcpip.h processthreadsapi.h
    securitybaseapi.h shellapi.h process.h winbase.h winreg.h ntdef.h mach/mach.h
    windows.foundation.h
""".split()
)
NATIVE_SYMBOLS = set(
    """
    _WIN32 _WIN64 _M_X64 __APPLE__ __linux__ __unix__ WINAPI HANDLE DWORD HRESULT
    HWND HINTERNET SECURITY_ATTRIBUTES STARTUPINFOW PROCESS_INFORMATION HMODULE HKEY
    BOOL LPWSTR LPCWSTR SOCKET pid_t mode_t uid_t gid_t ssize_t pthread_t
    posix_spawn_file_actions_t CreateProcessW CreateProcessA CreateFileW CloseHandle
    GetLastError WaitForSingleObject GetEnvironmentVariableW SetEnvironmentVariableW
    fork execve waitpid posix_spawn posix_spawnp dlopen LoadLibraryW WinHttpOpen
    WinHttpConnect WinHttpSendRequest TerminateProcess
""".split()
)
PROVIDER_NAMES = set(
    """
    UnrealTools UnrealProcessContext UnrealBuildDistribution UnrealTargetDiscovery
    UnrealDiscoveredTarget UnrealEngineLifecycle UnrealSourcePreparation UnrealAdapter
    GitAdapter PerforceAdapter UgsAdapter HttpAdapter DirectoryAdapter WindowsPlatform
    PosixPlatform
""".split()
)
SHARED_PROJECTIONS = {
    "@(WindowsSource->WithMetadataValue('Owner', '$(MSBuildProjectName)'))",
    "@(NativeHeader->WithMetadataValue('Owner', '$(MSBuildProjectName)'))",
    "@(NativeEdge->WithMetadataValue('Owner', '$(MSBuildProjectName)'))",
}
XML_SUFFIXES = {".vcxproj", ".proj", ".props", ".targets"}


@dataclass(frozen=True)
class Surface:
    owner: str
    visibility: str


NATIVE_IMPLEMENTATIONS = {
    Surface(PLATFORM, PRIVATE),
    Surface("test:" + PLATFORM, PRIVATE),
}


@dataclass(frozen=True)
class Edge:
    path: str
    line: int
    source: str
    destination: str
    detail: str


def architecture_policy():
    return json.loads(MATRIX.read_text(encoding="utf-8"))


def source_surface(path, policy):
    if path in policy["legacy_sources"]:
        visibility = PRIVATE
        if path in policy["legacy_contracts"]:
            visibility = CONTRACT
        elif path in policy["legacy_public"]:
            visibility = PUBLIC

        return Surface(policy["legacy_sources"][path], visibility)

    parts = PurePosixPath(path).parts
    if len(parts) >= 3 and parts[0] == "src" and parts[1] in policy["dependencies"]:
        owner = parts[1]
        public = parts[2:5] == ("include", "darkhephy", owner)
        visibility = PRIVATE
        if public:
            visibility = CONTRACT if parts[5:6] == ("contracts",) else PUBLIC

        return Surface(owner, visibility)

    if parts[0] == "tests":
        return test_surface(path, parts, policy)

    return None


def test_surface(path, parts, policy):
    stem = PurePosixPath(path).stem
    subject = policy["test_subjects"].get(stem)
    subject = subject or (parts[1] if len(parts) >= 3 else "")
    if not subject and stem in {"unreal_environment_test", "unreal_targets_test"}:
        subject = "unreal"

    if subject in policy["dependencies"]:
        return Surface("test:" + subject, PRIVATE)

    if parts[1:2] == ("integration",):
        return Surface("integration", PRIVATE)

    return None


def project_surface(path, policy):
    if not path.startswith("build/"):
        return None

    stem = PurePosixPath(path).stem
    if stem in policy["test_subjects"]:
        return Surface("test:" + policy["test_subjects"][stem], PRIVATE)

    if stem.endswith("_test") and stem[:-5] in policy["dependencies"]:
        return Surface("test:" + stem[:-5], PRIVATE)

    owner = policy["legacy_projects"].get(stem, stem)
    if owner in policy["dependencies"]:
        visibility = (
            CONTRACT
            if owner
            in {"platform_contracts", "engine_contracts", "source_evidence", "models"}
            else PUBLIC
        )
        return Surface(owner, visibility)

    if stem.endswith("_contracts") and stem[:-10] in policy["dependencies"]:
        return Surface(stem[:-10], CONTRACT)

    return None


def allowed(source, target, policy):
    if source.owner == target.owner:
        return True

    owner = source.owner.removeprefix("test:")
    if source.owner.startswith("test:") and owner == target.owner:
        return True

    if source.owner == "integration":
        return target.visibility != PRIVATE

    edges = policy["dependencies"].get(owner, [])
    return target.owner in edges or (
        target.visibility == CONTRACT and f"{target.owner}:contract" in edges
    )


def include_path(path, name, surfaces):
    local = posixpath.normpath(posixpath.join(posixpath.dirname(path), name))
    if local in surfaces:
        return local

    if path.startswith("tests/") and name.startswith("src/") and name in surfaces:
        return name

    parts = PurePosixPath(name).parts
    if len(parts) >= 3 and parts[0] == "darkhephy":
        candidate = f"src/{parts[1]}/include/{name}"
        if candidate in surfaces:
            return candidate

    if path.startswith(("src/", "tests/")) and f"src/{name}" in surfaces:
        return f"src/{name}"

    return None


def include_access(path, line, target_path, surface, target, policy):
    mixed_root = path in {"src/main.cpp", "src/cli_secret.hpp"}
    if mixed_root and target.owner == "platform_contracts":
        surface = Surface("application", surface.visibility)

    if not allowed(surface, target, policy):
        yield Finding(
            Rule.INCLUDE,
            path,
            line,
            target_path,
            detail=f"{surface.owner} -> {target.owner}",
        )

    if target.visibility != PRIVATE:
        return

    if target.owner not in {surface.owner, surface.owner.removeprefix("test:")}:
        yield Finding(
            Rule.PRIVATE, path, line, target_path, detail="include an exported contract"
        )
    elif surface.visibility != PRIVATE:
        yield Finding(
            Rule.PRIVATE,
            path,
            line,
            target_path,
            detail="exported header exposes private header",
        )


def platform_include(name):
    value = name.lower()
    return value in SYSTEM_HEADERS or value.startswith(
        ("sys/", "mach/", "linux/", "winsock", "winrt/")
    )


def include_nodes(root):
    for node in walk(root):
        if node.type == "preproc_include":
            operand = node.child_by_field_name("path")
            yield node.start_point.row + 1, operand.text.decode() if operand else ""


def includes(path, root, surface, surfaces, policy):
    for line, literal in include_nodes(root):
        if not literal.startswith(('"', "<")):
            yield Finding(
                Rule.UNRESOLVED,
                path,
                line,
                literal,
                detail="use a literal include operand",
            )
            continue

        name = literal[1:-1].replace(chr(92), "/")
        if name.startswith("/") or ".." in PurePosixPath(name).parts:
            yield Finding(
                Rule.ESCAPE,
                path,
                line,
                name,
                detail="include through its exported path",
            )

        if platform_include(name) and surface not in NATIVE_IMPLEMENTATIONS:
            yield Finding(
                Rule.OS,
                path,
                line,
                name,
                detail="native headers belong in platform implementation",
            )

        target_path = include_path(path, name, surfaces)
        if target_path is None:
            if literal.startswith('"') or name.startswith("darkhephy/"):
                yield Finding(
                    Rule.UNRESOLVED, path, line, name, detail="no owned header resolves"
                )

            continue

        target = surfaces[target_path]
        yield from include_access(path, line, target_path, surface, target, policy)
        yield Edge(path, line, surface.owner, target.owner, target_path)


def native_symbols(path, root, surface):
    for node in walk(root):
        if node.type not in {
            "identifier",
            "type_identifier",
            "namespace_identifier",
            "field_identifier",
            "preproc_arg",
        }:
            continue

        text = node.text.decode()
        if node.type == "preproc_arg" and (
            not node.parent or node.parent.type != "preproc_def"
        ):
            continue

        for name in set(re.findall(r"\b\w+\b", text)):
            line = node.start_point.row + 1
            if name in NATIVE_SYMBOLS and surface not in NATIVE_IMPLEMENTATIONS:
                yield Finding(
                    Rule.OS,
                    path,
                    line,
                    name,
                    detail="use an injected portable platform contract",
                )

            if surface.owner in CORE and (
                name in PROVIDER_NAMES
                or name in {"perforce", "source_control", "unreal", "ugs"}
                and node.type == "namespace_identifier"
                and (name, surface.owner) != ("source_control", "source_evidence")
            ):
                yield Finding(
                    Rule.PROVIDER,
                    path,
                    line,
                    name,
                    detail="use the provider's owning port",
                )


def xml_items(source):
    parser = expat.ParserCreate(namespace_separator=" ")
    nodes = []
    parser.StartElementHandler = lambda name, attributes: nodes.append(
        (name.split(" ")[-1], attributes, parser.CurrentLineNumber)
    )
    parser.Parse(source, True)
    return nodes


def reference_targets(path, references, projects, policy):
    surface = projects.get(path)
    directory = posixpath.dirname(path)
    for line, item in references:
        for reference in item.split(";"):
            entry = reference.strip().replace(chr(92), "/")
            target_path = posixpath.normpath(posixpath.join(directory, entry))
            target = projects.get(target_path)
            if not surface or not target:
                yield Finding(
                    Rule.UNRESOLVED,
                    path,
                    line,
                    reference,
                    detail="project reference needs literal paths and source/target ownership",
                )
                continue

            root_link = path == "build/darkhephy.vcxproj" or surface.owner.startswith(
                "test:"
            )
            if not allowed(surface, target, policy) and not (
                root_link and target.owner == PLATFORM
            ):
                yield Finding(
                    Rule.REFERENCE,
                    path,
                    line,
                    target_path,
                    detail=f"{surface.owner} -> {target.owner}",
                )

            yield Edge(path, line, surface.owner, target.owner, target_path)


def project_membership(path, items, projects, sources):
    project = projects.get(path)
    for kind, attributes, line in items:
        include = attributes.get("Include")
        if not include:
            continue

        if kind in {"ClCompile", "ClInclude"}:
            for entry in include.split(";"):
                target = posixpath.normpath(
                    posixpath.join(posixpath.dirname(path), entry.replace("\\", "/"))
                )
                owner = sources.get(target)
                if owner is None or project is None:
                    yield Finding(
                        Rule.UNRESOLVED,
                        path,
                        line,
                        entry,
                        detail="declare literal native source membership and ownership",
                    )
                elif owner.owner != project.owner:
                    yield Finding(
                        Rule.ARCHIVE,
                        path,
                        line,
                        target,
                        detail=f"{project.owner} contains {owner.owner} source",
                    )


def inventory_project_items(items):
    kinds = {
        "NativeSource": "ClCompile",
        "NativeHeader": "ClInclude",
        "NativeEdge": "ProjectReference",
    }
    for kind, attributes, line in items:
        if kind in kinds:
            owner = attributes.get("Owner", "")
            yield f"build/{owner}.vcxproj", (kinds[kind], attributes, line)


def build_project_items(path, items):
    if path == INVENTORY:
        yield from inventory_project_items(items)
        return

    for kind, attributes, line in items:
        if (
            path == "build/native-visual-studio.props"
            and attributes.get("Include") in SHARED_PROJECTIONS
        ):
            continue

        yield path, (kind, attributes, line)


def escapes_visibility(target, project):
    parts = PurePosixPath(target).parts
    if not parts or parts[0] != "src":
        return False

    if parts[2:3] == ("include",):
        return False

    return (
        len(parts) < 2
        or project is None
        or project.owner.removeprefix("test:") != parts[1]
    )


def project_visibility(path, source, project):
    for node in ElementTree.fromstring(source).iter():
        if node.tag.rsplit("}", 1)[-1] != "AdditionalIncludeDirectories":
            continue

        for raw in (node.text or "").split(";"):
            value = (
                raw.strip()
                .replace(chr(92), "/")
                .replace("$(MSBuildProjectDirectory)", ".")
            )
            if (
                not value
                or value == "%(AdditionalIncludeDirectories)"
                or value.startswith("$(VCInstallDir)")
            ):
                continue

            target = posixpath.normpath(posixpath.join(posixpath.dirname(path), value))
            if escapes_visibility(target, project):
                yield Finding(
                    Rule.VISIBILITY,
                    path,
                    1,
                    value,
                    detail="use a public include directory or the owning target's private directory",
                )
            elif "$(" in value or "@(" in value:
                yield Finding(
                    Rule.UNRESOLVED,
                    path,
                    1,
                    value,
                    detail="declare an inspectable native include directory",
                )


def cycle_findings(edges, rule):
    graph = defaultdict(set)
    for edge in edges:
        if edge.source != edge.destination:
            graph[edge.source].add(edge.destination)

    for edge in edges:
        if edge.source == edge.destination:
            continue

        pending = [edge.destination]
        visited = set()
        while pending:
            current = pending.pop()
            if current == edge.source:
                yield Finding(
                    rule,
                    edge.path,
                    edge.line,
                    edge.detail,
                    detail=f"{edge.source} -> {edge.destination} has a return path",
                )
                break

            if current not in visited:
                visited.add(current)
                pending.extend(sorted(graph[current]))


def collect(items, findings, edges):
    for item in items:
        if isinstance(item, Edge):
            edges.append(item)
        else:
            findings.append(item)


def owned_files(files, policy, findings):
    sources = {}
    projects = {}
    for path in files:
        suffix = PurePosixPath(path).suffix
        if suffix in CPP_SUFFIXES and path.startswith(("src/", "tests/")):
            owned, surface = sources, source_surface(path, policy)
        elif suffix == ".vcxproj":
            owned, surface = projects, project_surface(path, policy)
        else:
            continue

        if surface:
            owned[path] = surface
        else:
            findings.append(
                Finding(
                    Rule.UNRESOLVED,
                    path,
                    1,
                    "owner",
                    detail="place file in an owned native domain",
                )
            )

    return sources, projects


def architecture(files, policy):
    findings = []
    include_edges = []
    project_edges = []
    physical_project_edges = []
    sources, projects = owned_files(files, policy, findings)
    for path, surface in sources.items():
        root = tree_root(CPP, cpp_source(files[path]))
        collect(includes(path, root, surface, sources, policy), findings, include_edges)
        findings.extend(native_symbols(path, root, surface))

    declarations = defaultdict(list)
    for path, source in files.items():
        if PurePosixPath(path).suffix not in XML_SUFFIXES:
            continue

        try:
            items = xml_items(source)
        except expat.ExpatError as error:
            raise ValueError(f"{path}: invalid MSBuild XML: {error}") from error

        for owner, item in build_project_items(path, items):
            declarations[owner].append(item)

        findings.extend(project_visibility(path, source, projects.get(path)))

    for path, items in declarations.items():
        references = [
            (line, attributes.get("Include", ""))
            for kind, attributes, line in items
            if kind == "ProjectReference"
        ]
        resolved = []
        collect(
            reference_targets(path, references, projects, policy), findings, resolved
        )
        project_edges.extend(resolved)
        physical_project_edges.extend(
            Edge(edge.path, edge.line, edge.path, edge.detail, edge.detail)
            for edge in resolved
        )
        findings.extend(project_membership(path, items, projects, sources))

    findings.extend(cycle_findings(include_edges, Rule.INCLUDE_CYCLE))
    project_cycles = list(cycle_findings(project_edges, Rule.PROJECT_CYCLE))
    domain_cycle_keys = {item.key for item in project_cycles}
    findings.extend(project_cycles)
    findings.extend(
        item
        for item in cycle_findings(physical_project_edges, Rule.PROJECT_CYCLE)
        if item.key not in domain_cycle_keys
    )
    return findings
