"""Read the source-controlled MSBuild inventory without applying host transforms."""

from dataclasses import dataclass
from pathlib import Path, PurePosixPath
import re
from xml.etree import ElementTree

INVENTORY = "build/native-inventory.props"
INCLUDE_EDGES = "build/native-include-edges.props"
HOSTS = {"windows-x64", "linux", "macos"}
ITEM_KEYS = {
    "NativeTarget": "target",
    "NativeSource": "source",
    "NativeHeader": "header",
    "NativeEdge": "edge",
}
ROOT = Path(__file__).resolve().parents[2]
NATIVE_SUFFIXES = {".cpp", ".cc", ".cxx", ".h", ".hpp", ".hh", ".hxx"}
PATH_PATTERN = re.compile(r"\.\./(?:src|tests)/(?:[a-zA-Z0-9_. -]+/)*[a-zA-Z0-9_. -]+")
NAME_PATTERN = re.compile(r"[a-z][a-z0-9_]*")
Row = tuple[str, ...]
Projection = dict[str, list[Row]]


@dataclass(frozen=True)
class Declaration:
    kind: str
    identity: str
    owner: str
    host: str
    detail: str

    @property
    def row(self) -> Row:
        if self.kind == "edge":
            return self.owner, self.identity, self.detail

        if self.kind == "target":
            return self.identity, self.detail

        return self.owner, self.identity, self.detail


def parse_inventory(root: Path) -> list[Declaration]:
    xml = ElementTree.parse(root / INVENTORY).getroot()
    properties = {tag(node): node.text for node in xml.findall("{*}PropertyGroup/*")}
    declarations = []
    for node in xml.findall("{*}ItemGroup/*"):
        kind = ITEM_KEYS[tag(node)]
        identity = node.attrib["Include"]
        owner = node.get("Owner", identity)
        host = node.get("Host", "")
        detail = declaration_detail(kind, node, properties)
        validate_declaration(kind, identity, owner, host, node.get("Reason", ""))
        declarations.append(Declaration(kind, identity, owner, host, detail))

    return declarations


def tag(node: ElementTree.Element) -> str:
    return node.tag.rsplit("}", 1)[-1]


def declaration_detail(kind: str, node: ElementTree.Element, properties: dict) -> str:
    if kind == "target":
        return properties[node.attrib["Kind"].removeprefix("$(").removesuffix(")")]

    if kind == "header":
        return node.get("Public", "false")

    if kind == "edge":
        return node.get("LinkLibraryDependencies", "true")

    return ""


def validate_declaration(kind: str, identity: str, owner: str, host: str, reason: str):
    if not NAME_PATTERN.fullmatch(owner):
        raise ValueError(f"invalid target owner: {owner}")

    if host and (host not in HOSTS | {"posix"} or not reason.strip()):
        raise ValueError(f"{identity}: host deltas need a supported host and reason")

    if kind == "edge" and not re.fullmatch(r"[a-z][a-z0-9_]*\.vcxproj", identity):
        raise ValueError(f"invalid native reference: {identity}")

    if kind in {"source", "header"} and (
        not PATH_PATTERN.fullmatch(identity)
        or set(identity.split("/")[1:]).intersection({".", ".."})
    ):
        raise ValueError(f"invalid native path: {identity}")


def project(declarations: list[Declaration], host: str) -> Projection:
    applicable = {"", host} if host == "windows-x64" else {"", host, "posix"}
    owners = {
        item.owner
        for item in declarations
        if item.kind == "target" and item.host in applicable
    }
    result: Projection = {key: [] for key in ITEM_KEYS.values()}
    for item in declarations:
        if item.host in applicable and item.owner in owners:
            result[item.kind].append(item.row)

    return result


def discover(root: Path) -> list[str]:
    return sorted(
        "../" + path.relative_to(root).as_posix()
        for directory in ("src", "tests")
        for path in (root / directory).rglob("*")
        if path.is_file() and path.suffix.lower() in NATIVE_SUFFIXES
    )


def public_key(header: str) -> str:
    _, area, owner, public, remainder = header.split("/", 4)
    if (area, public) != ("src", "public"):
        raise ValueError(f"Expected an exported native header: {header}")

    return f"{owner}/{remainder}"


def object_name(source: str, suffix: str) -> str:
    return source.removeprefix("../").replace("/", "!") + suffix


def dependency_name(reference: str) -> str:
    return PurePosixPath(reference).stem
