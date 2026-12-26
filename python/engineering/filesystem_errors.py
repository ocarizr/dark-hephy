"""Check status-returning overloads at repository-owned filesystem effects."""

from python.engineering.metrics import walk
from python.engineering.result_access import (
    call_parts,
    children,
    discarded,
    operation,
    receiver,
)

STATUS_QUERIES = {
    b"exists",
    b"is_block_file",
    b"is_character_file",
    b"is_directory",
    b"is_fifo",
    b"is_other",
    b"is_regular_file",
    b"is_socket",
    b"is_symlink",
    b"status_known",
}
STATUS_PRODUCERS = {b"status", b"symlink_status"}
ITERATORS = {b"directory_iterator", b"recursive_directory_iterator"}
STDIO = {b"fread", b"fwrite", b"fflush", b"fclose", b"fseek", b"fopen"}
STATUS_OVERLOADS = {
    **dict.fromkeys(
        b"absolute canonical weakly_canonical create_directories file_size hard_link_count "
        b"is_empty read_symlink remove remove_all space status symlink_status".split(),
        1,
    ),
    **dict.fromkeys(
        b"copy copy_file copy_symlink create_directory_symlink create_hard_link create_symlink "
        b"equivalent permissions rename resize_file".split(),
        2,
    ),
    **dict.fromkeys(
        b"create_directory current_path last_write_time proximate relative temp_directory_path".split(),
        0,
    ),
}
FILESYSTEM = {b"fs", b"std::filesystem", b"::std::filesystem"}


def filesystem_name(function, namespaces):
    if function is not None and function.type == "qualified_identifier":
        scope = function.child_by_field_name("scope")
        name = function.child_by_field_name("name")
        if scope is None:
            return filesystem_name(name, namespaces)

        if name.type == "qualified_identifier":
            inner = name.child_by_field_name("scope")
            if scope.text + b"::" + inner.text in namespaces:
                return name.child_by_field_name("name").text

        if scope.text in namespaces:
            return name.text

    return b""


def aliases(nodes):
    return FILESYSTEM | {
        node.child_by_field_name("name").text
        for node in nodes
        if node.type == "namespace_alias_definition"
        and children(node)[-1].text in FILESYSTEM
    }


def file_status_value(value, known, namespaces):
    if value.type in {"identifier", "field_expression"}:
        return value.text in known

    function, _ = call_parts(value)
    if function is None:
        return False

    owner, member = receiver(function)
    return (
        filesystem_name(function, namespaces) in STATUS_PRODUCERS | {b"file_status"}
        or owner is not None
        and member in STATUS_PRODUCERS
    )


def declarations(nodes, namespaces):
    status = set()
    errors = set()
    for node in nodes:
        if node.type not in {"declaration", "parameter_declaration"}:
            continue

        kind = node.child_by_field_name("type")
        if kind is None:
            continue

        for declarator in node.children_by_field_name("declarator"):
            if declarator.type == "init_declarator":
                value = declarator.child_by_field_name("value")
                declarator = declarator.child_by_field_name("declarator")
                if value is not None and file_status_value(value, status, namespaces):
                    status.add(declarator.text)

            while declarator.type in {"reference_declarator", "pointer_declarator"}:
                declarator = children(declarator)[0]

            if kind.text in {b"std::error_code", b"::std::error_code"}:
                errors.add(declarator.text)

            if filesystem_name(kind, namespaces) == b"file_status":
                status.add(declarator.text)

    return status, errors


def needs_status(name, arguments, status, errors, namespaces):
    if name in STATUS_QUERIES:
        if len(arguments) == 1:
            return not file_status_value(arguments[0], status, namespaces)

        return not arguments or arguments[-1].text not in errors

    if name in STATUS_OVERLOADS:
        return (
            len(arguments) <= STATUS_OVERLOADS[name] or arguments[-1].text not in errors
        )

    return name in ITERATORS and bool(arguments) and arguments[-1].text not in errors


def iterator_declarations(nodes, namespaces, errors):
    names = set()
    for node in nodes:
        if node.type != "declaration":
            continue

        kind = node.child_by_field_name("type")
        if kind is None or filesystem_name(kind, namespaces) not in ITERATORS:
            continue

        for declaration in node.children_by_field_name("declarator"):
            name = declaration.child_by_field_name("declarator") or declaration
            names.add(name.text)
            arguments = declaration.child_by_field_name(
                "parameters"
            ) or declaration.child_by_field_name("value")
            if arguments is not None and needs_status(
                b"directory_iterator", children(arguments), set(), errors, namespaces
            ):
                yield (
                    declaration,
                    "directory iterator construction can throw; pass a checked std::error_code",
                )

    return names


def call_issue(node, namespaces, status, errors, iterators):
    function, arguments = call_parts(node)
    if needs_status(
        filesystem_name(function, namespaces), arguments, status, errors, namespaces
    ):
        return "filesystem effect can throw; use a std::error_code overload and handle its status"

    if function.text.removeprefix(b"::").removeprefix(b"std::") in STDIO and discarded(
        node
    ):
        return "ignored C file I/O result; check the operation and propagate its status"

    owner, member = receiver(function)
    if owner is None:
        return None

    if member == b"exceptions" and arguments:
        return "stream exception mode setter; check stream status and return dh::Result"

    if owner.text in iterators and member in STATUS_PRODUCERS | {b"increment"}:
        if not arguments or arguments[-1].text not in errors:
            return (
                "directory iterator operation can throw; pass a checked std::error_code"
            )

    return None


def filesystem_issues(root):
    nodes = tuple(walk(root))
    namespaces = aliases(nodes)
    status, errors = declarations(nodes, namespaces)
    iterators = yield from iterator_declarations(nodes, namespaces, errors)
    for node in nodes:
        if node.type == "call_expression":
            if message := call_issue(node, namespaces, status, errors, iterators):
                yield node, message
        elif node.type == "update_expression" and operation(node) == b"++":
            if node.child_by_field_name("argument").text in iterators:
                yield (
                    node,
                    "directory iteration can throw; use increment(status) and handle its status",
                )
        elif node.type == "compound_literal_expression":
            kind = node.child_by_field_name("type")
            value = node.child_by_field_name("value")
            if needs_status(
                filesystem_name(kind, namespaces),
                children(value),
                status,
                errors,
                namespaces,
            ):
                yield (
                    node,
                    "filesystem effect can throw; use a std::error_code overload and handle its status",
                )
