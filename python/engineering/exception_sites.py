"""Render the CPP-08 exception keyword inventory for an immutable Git revision."""

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
from io import BytesIO
from pathlib import Path
import re
import subprocess
import tarfile

from tree_sitter import Language, Parser

from python.engineering.metrics import CPP, is_callable, syntax_name, tree_name, walk

KEYWORDS = ("throw", "catch", "try", "noexcept")
PATHS = ("src", "tests")
EXTENSIONS = {".cpp", ".hpp", ".cc", ".h", ".cxx", ".inl"}
UPSTREAM = "https://github.com/ocarizr/dark-hephy/blob"
MIGRATIONS = {
    "CPP-09": {
        "build_specification",
        "content_policy",
        "content_policy_contracts",
        "language",
        "models",
        "syntax",
        "workflow",
    },
    "CPP-10": {
        "environment",
        "environment_contracts",
        "git",
        "perforce",
        "platform_contracts",
        "platform_services",
        "provisioning",
        "source_evidence",
    },
    "CPP-11": {"artifacts", "directory", "engine_contracts", "http", "ugs", "unreal"},
    "CPP-12": {"application", "cli", "darkhephy", "execution"},
}
# Consume C++ comments and literals before matching standalone keywords.
LEXEMES = re.compile(
    rb"//(?:\\\r?\n|[^\r\n])*|/\*.*?\*/"
    rb'|R"(?P<raw>[^\s()\\]{0,16})\(.*?\)(?P=raw)"'
    rb"|(?:\b\d|\.\d)(?:[\w.]|'[\w]|(?<=[eEpP])[+-])*"
    rb"""|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'"""
    rb"|\b(?P<keyword>throw|catch|try|noexcept)\b",
    re.DOTALL,
)
IDENTIFIER = re.compile(rb"(?:[\w]+::)*[\w]+")


@dataclass(frozen=True)
class Site:
    kind: str
    line: int
    scope: str
    detail: str


def git(*args):
    return subprocess.check_output(["git", *args])


def native_sources(commit):
    archive = git("archive", commit, *PATHS)
    with tarfile.open(fileobj=BytesIO(archive)) as snapshot:
        for entry in snapshot:
            if entry.isfile() and Path(entry.name).suffix in EXTENSIONS:
                yield entry.name, snapshot.extractfile(entry).read()


def callable_scope(node):
    while node is not None:
        if is_callable(node, CPP):
            name = tree_name(node, CPP)
            if node.type == "lambda_expression":
                owner = name.removesuffix("::lambda_expression")
                return f"{owner} (lambda at {node.start_point.row + 1})"

            return name

        if node.type == "function_declarator":
            return f"{syntax_name(node)} (declaration)"

        node = node.parent

    return "File scope"


def describe(node, source):
    kind = node.type
    if kind == "throw":
        operand = source[node.end_byte :].lstrip()
        if operand.startswith(b";"):
            return "rethrow"

        match = IDENTIFIER.match(operand)
        return match.group().decode() if match else "throw expression"

    if kind == "catch":
        handler = node.parent.child_by_field_name("parameters")
        if handler is None:
            handler = next(
                (
                    child
                    for child in node.parent.named_children
                    if child.type == "parameter_list"
                ),
                None,
            )

        return " ".join(handler.text.decode().split()) if handler else "handler"

    return ""


def exception_tokens(root, source, *, adapted=False):
    tokens = {
        node.start_byte: node
        for node in walk(root)
        if not node.children
        and (
            node.type in KEYWORDS
            or node.type == "identifier"
            and node.text == b"noexcept"
        )
    }
    offsets = {
        match.start(): match.group("keyword")
        for match in LEXEMES.finditer(source)
        if match.group("keyword") is not None
    }
    # Grammar adaptations can shift byte offsets but preserve line numbers.
    if adapted:
        lexed = Counter(
            (source.count(b"\n", 0, start) + 1, kind) for start, kind in offsets.items()
        )
        syntax = Counter(
            (node.start_point.row + 1, node.text) for node in tokens.values()
        )
        lines = sorted(
            {line for line, _ in (lexed - syntax).keys() | (syntax - lexed).keys()}
        )
    else:
        lines = sorted(
            source.count(b"\n", 0, start) + 1
            for start in offsets.keys() ^ tokens.keys()
        )

    if lines:
        raise ValueError(f"lexer and syntax tree disagree at lines {lines}")

    return tokens.values()


def exception_sites(parser, source):
    root = parser.parse(source).root_node
    return [
        Site(
            node.type,
            node.start_point.row + 1,
            callable_scope(node.parent),
            describe(node, source),
        )
        for node in exception_tokens(root, source)
    ]


def domain_migration(path):
    root, owner, *_ = path.split("/")
    if root == "tests":
        return f"{owner} (MSTest / fixture)"

    return next(
        f"{owner} / {task}" for task, owners in MIGRATIONS.items() if owner in owners
    )


def references(sites, kind, url):
    links = [
        f"[{site.line}]({url}#L{site.line})" for site in sites if site.kind == kind
    ]
    return ", ".join(links) or "—"


def file_inventory(path, url, sites):
    counts = Counter(site.kind for site in sites)
    totals = ", ".join(f"{counts[kind]} {kind}" for kind in KEYWORDS if counts[kind])
    yield f"### {path}"
    yield ""
    yield f"[Base source]({url}) · {domain_migration(path)} · {totals}"
    yield ""
    yield "| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |"
    yield "| --- | --- | --- | --- | --- | --- |"
    scopes = defaultdict(list)
    for site in sites:
        scopes[site.scope].append(site)

    for name, group in scopes.items():
        details = dict.fromkeys(site.detail for site in group if site.detail)
        kinds = ", ".join(tick(detail) for detail in details) or "—"
        yield (
            "| "
            + " | ".join(
                [tick(name), *(references(group, key, url) for key in KEYWORDS), kinds]
            )
            + " |"
        )

    yield ""


def tick(text):
    return "`" + text.replace("|", r"\|") + "`"


def counts_row(label, groups):
    counts = Counter(site.kind for sites in groups for site in sites)
    cells = [label, *(str(counts[key]) for key in KEYWORDS), str(len(groups))]
    return "| " + " | ".join(cells) + " |"


def render(commit, files):
    yield "# CPP-08 native exception sites"
    yield ""
    yield f"Base `{commit}`. [Method, boundaries and migration decisions](cpp-08-exception-audit.md)."
    yield ""
    yield "| Tracked native tree | Throw / rethrow | Catch | Try | Noexcept | Files with sites |"
    yield "| --- | ---: | ---: | ---: | ---: | ---: |"
    for root in PATHS:
        subset = [sites for path, sites in files.items() if path.startswith(f"{root}/")]
        yield counts_row(tick(root), subset)

    yield ""
    yield "## Production by domain"
    yield ""
    yield "| Domain and migration | Throw / rethrow | Catch | Try | Noexcept | Files with sites |"
    yield "| --- | ---: | ---: | ---: | ---: | ---: |"
    domains = defaultdict(list)
    for path, sites in files.items():
        if path.startswith("src/"):
            domains[domain_migration(path)].append(sites)

    for domain, group in sorted(domains.items()):
        yield counts_row(domain, group)

    yield ""
    yield "## Sites by file"
    yield ""
    for path, sites in files.items():
        yield from file_inventory(path, f"{UPSTREAM}/{commit}/{path}", sites)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("revision")
    cli.add_argument("--output", type=Path, required=True)
    args = cli.parse_args()
    commit = git("rev-parse", f"{args.revision}^{{commit}}").decode().strip()
    parser = Parser(Language(CPP.language()))
    files = {}
    for path, source in native_sources(commit):
        try:
            sites = exception_sites(parser, source)
        except ValueError as error:
            raise SystemExit(f"{path}: {error}") from error

        if sites:
            files[path] = sites

    args.output.write_text(
        "\n".join(render(commit, files)), encoding="utf-8", newline="\n"
    )


if __name__ == "__main__":
    main()
