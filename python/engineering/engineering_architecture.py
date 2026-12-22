"""Check ownership and direct edges in native includes and build declarations."""

from collections import defaultdict
from dataclasses import dataclass
import json
from pathlib import Path, PurePosixPath
import posixpath
import re
from xml.parsers import expat
from xml.etree import ElementTree

from python.build.native_inventory import INVENTORY
from python.engineering.engineering_includes import IncludeInventory, SETTINGS
from python.engineering.engineering_metrics import (
    CPP_SUFFIXES,
    CPP,
    cpp_source,
    tree_root,
    walk,
)
from python.engineering.engineering_native import (
    allows_native_effects,
    native_symbols,
    platform_include,
    windows_native_units,
)
from python.engineering.engineering_policy import Finding, Rule


MATRIX = Path(__file__).with_name("engineering_matrix.json")
PRIVATE = "private"
PUBLIC = "public"
CONTRACT = "contract"
PLATFORM = "platform_services"
CONTRACT_PROJECTS = (
    "platform_contracts engine_contracts source_evidence models artifacts"
).split()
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
    contract_implementation: bool = False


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
    if path in policy["legacy_sources"] or path in policy["legacy_contracts"]:
        visibility = PRIVATE
        if path in policy["legacy_contracts"]:
            visibility = CONTRACT
        elif path in policy["legacy_public"]:
            visibility = PUBLIC

        return Surface(
            policy["legacy_sources"].get(path, PurePosixPath(path).parts[1]), visibility
        )

    parts = PurePosixPath(path).parts
    if parts[0] == "src":
        return native_source_surface(parts, policy)

    if parts[0] == "tests":
        return test_surface(path, parts, policy)

    return None


def native_source_surface(parts, policy):
    if len(parts) < 3:
        return None

    project = parts[1]
    if project.endswith("_contracts") and parts[2] == PRIVATE:
        domain = project.removesuffix("_contracts")
        if domain in policy["dependencies"]:
            return Surface(domain, PRIVATE, contract_implementation=True)

    owner = policy["legacy_projects"].get(project, project)
    if owner not in policy["dependencies"]:
        return None

    if parts[2] != PUBLIC:
        return Surface(owner, PRIVATE)

    return Surface(owner, CONTRACT if parts[3:4] == ("contracts",) else PUBLIC)


def test_surface(path, parts, policy):
    stem = PurePosixPath(path).stem
    subject = policy["test_subjects"].get(stem)
    subject = subject or policy["test_subjects"].get(parts[1], parts[1])
    if path == "tests/artifacts_test/private/artifact_fixture.hpp":
        return Surface("test:artifacts", PUBLIC)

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
        visibility = CONTRACT if owner in CONTRACT_PROJECTS else PUBLIC
        return Surface(owner, visibility)

    if stem.endswith("_contracts") and stem[:-10] in policy["dependencies"]:
        return Surface(stem[:-10], CONTRACT, contract_implementation=True)

    return None


def allowed(source, target, policy):
    owner = source.owner.removeprefix("test:")
    if source.contract_implementation and target.visibility != CONTRACT:
        return False

    if target.owner in {source.owner, owner}:
        return True

    if source.owner == "integration":
        return target.visibility != PRIVATE

    edges = [
        *policy["dependencies"].get(owner, []),
        *policy.get("test_dependencies", {}).get(source.owner, []),
    ]
    return target.owner in edges or (
        target.visibility == CONTRACT and f"{target.owner}:contract" in edges
    )


def include_access(path, line, target_path, surface, target, policy):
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


def include_nodes(root):
    for node in walk(root):
        if node.type == "preproc_include":
            operand = node.child_by_field_name("path")
            yield node.start_point.row + 1, operand.text.decode() if operand else ""


def includes(path, root, surface, surfaces, policy, native_units, inventory):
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

        name = literal[1:-1]
        target_path, issue = inventory.resolve(path, literal)
        if issue:
            yield Finding(
                issue, path, line, name, detail="use a visible canonical header key"
            )

        if platform_include(name) and not allows_native_effects(
            path, surface, native_units
        ):
            yield Finding(
                Rule.OS,
                path,
                line,
                name,
                detail="native headers belong in platform implementation",
            )

        if target_path is None:
            continue

        target = surfaces[target_path]
        if target_path in native_units and path not in native_units:
            yield Finding(
                Rule.OS,
                path,
                line,
                target_path,
                detail="native backend headers stay within the backend",
            )

        if allowed(surface, target, policy) and not inventory.declared(
            path, target_path, surface.visibility, target.visibility == CONTRACT
        ):
            yield Finding(
                Rule.INCLUDE,
                path,
                line,
                target_path,
                detail="missing direct native include edge",
            )

        yield from include_access(path, line, target_path, surface, target, policy)
        yield Edge(path, line, surface.owner, target.owner, target_path)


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
            if target.owner == "artifacts" and surface.owner in {"directory", "http"}:
                target = Surface(target.owner, CONTRACT)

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
    return (
        len(parts) != 3
        or parts[0] not in {"src", "tests"}
        or parts[2] != "private"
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
                or value == "$(VCInstallDir)Auxiliary/VS/UnitTest/include"
                or (
                    path == "build/native-common.props"
                    and value
                    in {"$(NativeIncludeDirectory)", "$(NativePrivateDirectory)"}
                )
                or (
                    path == "build/native-visual-studio.props"
                    and value
                    in {
                        "@(NativeWhiteBoxDirectory->'$(NativeCheckout)/%(Identity)')",
                        "%(ClCompile.AdditionalIncludeDirectories)",
                    }
                )
            ):
                continue

            target = posixpath.normpath(posixpath.join(posixpath.dirname(path), value))
            if escapes_visibility(target, project):
                yield Finding(
                    Rule.VISIBILITY,
                    path,
                    1,
                    value,
                    detail="use the scoped include view and registered private roots",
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


def include_edge_findings(inventory, policy):
    for (owner, dependency), (scope, _, _) in inventory.edges.items():
        consumer = project_surface(f"build/{owner}.vcxproj", policy)
        producer = project_surface(f"build/{dependency}.vcxproj", policy)
        visibility = CONTRACT if scope == "contracts" else PUBLIC
        if (
            not consumer
            or not producer
            or not allowed(consumer, Surface(producer.owner, visibility), policy)
        ):
            yield Finding(Rule.INCLUDE, SETTINGS, 1, f"{owner} -> {dependency}")


def architecture(files, policy):
    findings = []
    include_edges = []
    project_edges = []
    physical_project_edges = []
    sources, projects = owned_files(files, policy, findings)
    inventory = IncludeInventory(files, sources, findings)
    findings.extend(include_edge_findings(inventory, policy))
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

    native_units = windows_native_units(declarations, sources, policy)
    for path, surface in sources.items():
        root = tree_root(CPP, cpp_source(files[path]))
        collect(
            includes(path, root, surface, sources, policy, native_units, inventory),
            findings,
            include_edges,
        )
        findings.extend(native_symbols(path, root, surface, native_units))

    for path, items in declarations.items():
        references = [
            (line, attributes.get("Include", ""))
            for kind, attributes, line in items
            if kind == "ProjectReference"
        ]
        for item in reference_targets(path, references, projects, policy):
            if isinstance(item, Finding):
                findings.append(item)
            else:
                project_edges.append(item)
                physical_project_edges.append(
                    Edge(item.path, item.line, item.path, item.detail, item.detail)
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
