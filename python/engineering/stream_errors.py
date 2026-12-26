"""Check the lifetime of directly owned standard-library output streams."""

from python.engineering.metrics import walk
from python.engineering.result_access import (
    call_parts,
    children,
    condition_facts,
    receiver,
)

OUTPUT_TYPES = {
    b"std::ofstream",
    b"std::fstream",
    b"::std::ofstream",
    b"::std::fstream",
}
STATE_MEMBERS = {b"fail", b"bad", b"good", b"operator bool"}


def local_declarations(root):
    for node in walk(root):
        if node.type != "declaration" or node.parent.type != "compound_statement":
            continue

        kind = node.child_by_field_name("type")
        if kind is not None and kind.text in OUTPUT_TYPES:
            yield node


def stream_members(scope, declaration, name):
    for node in walk(scope):
        if node.start_byte < declaration.end_byte or node.type != "call_expression":
            continue

        function, _ = call_parts(node)
        owner, member = receiver(function)
        if owner is not None and owner.text == name:
            yield node, member


def observes_state(condition, name):
    if any(
        owner == name
        for taken in (True, False)
        for owner, _ in condition_facts(condition, taken)
    ):
        return True

    return any(
        owner is not None and owner.text == name and member in STATE_MEMBERS
        for child in walk(condition)
        if child.type == "field_expression"
        for owner, member in (receiver(child),)
    )


def status_condition(statement):
    if statement.type == "return_statement":
        expressions = children(statement)
        if expressions and expressions[0].type == "conditional_expression":
            return expressions[0].child_by_field_name("condition")

    if statement.type == "if_statement":
        return statement.child_by_field_name("condition")

    return None


def checks_close(declaration, name):
    scope = declaration.parent
    close = None
    for operation, member in stream_members(scope, declaration, name):
        if member == b"close":
            close = operation
        elif member in {b"open", b"clear"}:
            close = None

    return close is not None and any(
        observes_state(node, name)
        for statement in children(scope)
        if statement.start_byte > close.end_byte
        for node in (status_condition(statement),)
        if node is not None
    )


def stream_issues(root):
    for declaration in local_declarations(root):
        for candidate in declaration.children_by_field_name("declarator"):
            name = candidate.child_by_field_name("declarator") or candidate
            if name.type == "identifier" and not checks_close(declaration, name.text):
                yield (
                    declaration,
                    "owned output stream; close it explicitly and check the final stream state",
                )
