"""Check or insert a blank line between a control statement and the next statement."""

import argparse
from collections.abc import Iterator
from enum import StrEnum
from pathlib import Path

import tree_sitter_cpp
from tree_sitter import Language, Parser


class CppNode(StrEnum):
    IF = "if_statement"
    FOR = "for_statement"
    RANGE_FOR = "for_range_loop"
    WHILE = "while_statement"
    DO = "do_statement"
    SWITCH = "switch_statement"
    TRY = "try_statement"
    ELSE_DIRECTIVE = "preproc_else"
    ELIF_DIRECTIVE = "preproc_elif"
    COMMENT = "comment"
    ELSE = "else_clause"
    CATCH = "catch_clause"
    DO_WHILE_TAIL = "while"


CPP_SUFFIXES = {".cpp", ".hpp", ".h", ".cc", ".cxx", ".hxx"}
CONTROL_STATEMENTS = {
    CppNode.IF,
    CppNode.FOR,
    CppNode.RANGE_FOR,
    CppNode.WHILE,
    CppNode.DO,
    CppNode.SWITCH,
    CppNode.TRY,
}


def cpp_spacing(data: bytes) -> Iterator[tuple[int, bool]]:
    parser = Parser(Language(tree_sitter_cpp.language()))
    root = parser.parse(data).root_node
    lines = data.split(b"\n")
    pending = [root]
    while pending:
        node = pending.pop()
        pending.extend(reversed(node.named_children))
        for branch in continuations(node):
            row = branch.start_point.row
            if row and not lines[row - 1].strip():
                yield row, True

        if node.type in CONTROL_STATEMENTS:
            yield from control_gap(node, lines)


def continuations(node):
    return (
        child
        for child in node.children
        if child.type in {CppNode.ELSE, CppNode.CATCH}
        or (node.type == CppNode.DO and child.type == CppNode.DO_WHILE_TAIL)
    )


def control_gap(node, lines):
    end = node.end_point.row
    following = node.next_named_sibling
    while following and following.type == CppNode.COMMENT:
        following = following.next_named_sibling

    if following and following.type not in {
        CppNode.ELSE_DIRECTIVE,
        CppNode.ELIF_DIRECTIVE,
    }:
        start = following.start_point.row
        if start > end and all(line.strip() for line in lines[end + 1 : start]):
            yield start, False


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--fix", action="store_true")
    cli.add_argument("files", nargs="*", type=Path)
    options = cli.parse_args()
    root = Path(__file__).resolve().parents[2]
    files = options.files or sorted(
        path
        for folder in ("src", "tests")
        for path in (root / folder).rglob("*")
        if path.suffix in CPP_SUFFIXES
    )
    failed = False
    for path in files:
        data = path.read_bytes()
        gaps = sorted({line for line, attached in cpp_spacing(data) if not attached})
        if not gaps:
            continue

        if options.fix:
            lines = data.splitlines(keepends=True)
            for index in reversed(gaps):
                newline = b"\r\n" if lines[index - 1].endswith(b"\r\n") else b"\n"
                lines.insert(index, newline)

            path.write_bytes(b"".join(lines))
        else:
            failed = True
            for index in gaps:
                print(
                    f"{path}:{index + 1}: expected a blank line after the control block"
                )

    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
