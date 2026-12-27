"""Reject production exception bridges and enforce explicit native failure handling."""

from collections import Counter
from hashlib import sha256
from itertools import chain
from pathlib import PurePosixPath

from python.engineering.error_reviews import BOUNDARIES, GUARANTEES
from python.engineering.exception_sites import callable_scope, exception_tokens
from python.engineering.filesystem_errors import filesystem_issues
from python.engineering.metrics import CPP, CPP_SUFFIXES, cpp_source, tree_root, walk
from python.engineering.result_access import call_parts, children, result_issues
from python.engineering.stream_errors import stream_issues

BRIDGE_NAMES = {
    "current_exception",
    "exception_ptr",
    "make_exception_ptr",
    "rethrow_exception",
    "throw_with_nested",
    "rethrow_if_nested",
    "nested_exception",
    "throwing_boundary",
}
DEPENDENCY_ERRORS = {
    b"fs::filesystem_error",
    b"std::filesystem::filesystem_error",
    b"std::runtime_error",
}


def syntax_tokens(node):
    return tuple(
        leaf.text for leaf in walk(node) if not leaf.children and leaf.type != "comment"
    )


def fingerprint(node):
    return sha256(b"\0".join(syntax_tokens(node))).hexdigest()


def identity(path, node, scope):
    return (path, callable_scope(scope), fingerprint(node))


def single_return(body):
    statements = [child for child in body.named_children if child.type != "comment"]
    if len(statements) == 1 and statements[0].type == "return_statement":
        return next(iter(statements[0].named_children), None)

    return None


def matching_conditional(specifier, value):
    # The grammar represents the inner noexcept operator as a call.
    condition = next(iter(specifier.named_children), None)
    if condition is None or condition.type != "call_expression":
        return False

    operator = condition.child_by_field_name("function")
    arguments = condition.child_by_field_name("arguments")
    return (
        operator.text == b"noexcept"
        and len(arguments.named_children) == 1
        and syntax_tokens(arguments.named_children[0]) == syntax_tokens(value)
    )


def simple_noexcept(specifier, definition):
    if specifier.parent != definition.child_by_field_name("declarator"):
        return False

    body = definition.child_by_field_name("body")
    kind = definition.child_by_field_name("type")
    if body is None or kind is None:
        return False

    value = single_return(body)
    qualifier = syntax_tokens(specifier)
    scalar = kind.type == "primitive_type"
    if qualifier == (b"noexcept", b"(", b"false", b")"):
        return True

    if value is None:
        return scalar and kind.text == b"void" and syntax_tokens(body) == (b"{", b"}")

    if scalar and value.type in {"true", "false", "number_literal", "char_literal"}:
        # User-defined literals and type-changing conditional specifications need review.
        return len(syntax_tokens(value)) == 1 and qualifier in {
            (b"noexcept",),
            (b"noexcept", b"(", b"true", b")"),
        }

    return kind.text == b"decltype(auto)" and matching_conditional(specifier, value)


def dependency_translation(region):
    handlers = [node for node in region.named_children if node.type == "catch_clause"]
    if len(handlers) != 1:
        return False

    handler = handlers[0]
    parameters = children(handler.child_by_field_name("parameters"))
    if len(parameters) != 1:
        return False

    parameter = parameters[0]
    kind = parameter.child_by_field_name("type")
    declarator = parameter.child_by_field_name("declarator")
    if kind is None or kind.text not in DEPENDENCY_ERRORS or declarator is None:
        return False

    tokens = syntax_tokens(parameter)
    typed_reference = tokens[0] == b"const" and b"&" in tokens
    value = single_return(handler.child_by_field_name("body"))
    function, _ = call_parts(value) if value is not None else (None, [])
    return bool(
        typed_reference
        and function is not None
        and function.type == "qualified_identifier"
        and function.child_by_field_name("name").text == b"failure"
        and function.child_by_field_name("scope").text.startswith(
            (b"Result<", b"dh::Result<")
        )
    )


def exception_issue(path, node, approved):
    if node.type == "throw":
        return "internal throw or rethrow; return dh::Result with a typed error"

    if node.type == "try":
        region = node.parent
        if not dependency_translation(region):
            return "catch must translate a single specific dependency exception to dh::Result::failure"

        key = identity(path, region, region.parent)
        if key not in BOUNDARIES:
            return "unreviewed try region; isolate the throwing dependency and translate its specific exception to dh::Result"

        approved["try", key] += 1
        return None

    if node.type == "noexcept" and node.parent.type == "noexcept":
        specifier = node.parent
        owner = specifier.parent.parent
        if owner.type == "function_definition" and simple_noexcept(specifier, owner):
            return None

        key = identity(path, owner, specifier.parent)
        if key not in GUARANTEES:
            return "unreviewed noexcept; remove it, mirror the operand guarantee, or document the nonthrowing operations"

        approved["noexcept", key] += 1

    return None


def bridge_issue(node):
    if node.type in {"identifier", "type_identifier", "namespace_identifier"}:
        if node.text.decode() in BRIDGE_NAMES:
            return "exception bridge; pass the typed error through dh::Result"

    if (
        node.type in {"system_lib_string", "string_literal"}
        and node.parent.type == "preproc_include"
    ):
        if b"throwing_boundary" in node.text:
            return "retired result-to-exception include; use the shared dh::Result"


def production_issues(files):
    approved = Counter()
    for path, source in files.items():
        if (
            not path.startswith("src/")
            or PurePosixPath(path).suffix not in CPP_SUFFIXES
        ):
            continue

        yield from source_issues(path, source, approved)

    for kind, registry in (("try", BOUNDARIES), ("noexcept", GUARANTEES)):
        for key in registry:
            if approved[kind, key] != 1:
                path, scope, _ = key
                yield f"{path}: {scope}: expected one reviewed {kind} site; reconcile the review entry"


def source_issues(path, source, approved):
    # Use the existing native grammar adaptations for current preprocessor idioms.
    parsed = cpp_source(source if source.endswith("\n") else source + "\n")
    root = tree_root(CPP, parsed)
    try:
        tokens = exception_tokens(root, source.encode(), adapted=parsed != source)
    except ValueError as error:
        yield f"{path}: {error}"
        return

    yield from diagnostics(
        path, tokens, lambda node: exception_issue(path, node, approved)
    )
    yield from diagnostics(path, walk(root), bridge_issue)
    for node, message in chain(
        result_issues(root), filesystem_issues(root), stream_issues(root)
    ):
        yield location(path, node, message)


def diagnostics(path, nodes, check):
    for node in nodes:
        if message := check(node):
            yield location(path, node, message)


def location(path, node, message):
    row, column = node.start_point
    return f"{path}:{row + 1}:{column + 1}: {message}"
