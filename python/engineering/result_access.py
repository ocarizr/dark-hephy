"""Check common unchecked uses of the shared result's alternative observers."""

from python.engineering.metrics import CPP, is_callable, walk

OBSERVERS = {b"value_if", b"error_if", b"has_value"}


def children(node):
    return [child for child in node.named_children if child.type != "comment"]


def call_parts(node):
    if node.type == "call_expression":
        return node.child_by_field_name("function"), children(
            node.child_by_field_name("arguments")
        )

    return None, []


def receiver(function):
    if function.type == "field_expression":
        return function.child_by_field_name("argument"), function.child_by_field_name(
            "field"
        ).text

    return None, b""


def observer(node):
    function, arguments = call_parts(node)
    if function is not None and not arguments:
        owner, name = receiver(function)
        if name in OBSERVERS:
            return owner, name

    return None, b""


def discarded(node):
    parent = node.parent
    while parent.type in {"parenthesized_expression", "attributed_statement"}:
        parent = parent.parent

    return parent.type == "expression_statement"


def unwrap(node):
    while node is not None and node.type in {
        "parenthesized_expression",
        "condition_clause",
    }:
        node = node.child_by_field_name("value") or next(iter(children(node)), None)

    return node


def ignores_call(node):
    return (
        node.type == "assignment_expression"
        and node.child_by_field_name("left").text in {b"std::ignore", b"::std::ignore"}
        and unwrap(node.child_by_field_name("right")).type == "call_expression"
    )


def explicit_void_call(node, function, arguments):
    if node.type == "cast_expression":
        target = node.child_by_field_name("type")
        return (
            target.text == b"void"
            and unwrap(node.child_by_field_name("value")).type == "call_expression"
        )

    if function is not None and function.type == "template_function" and arguments:
        template_arguments = children(function.child_by_field_name("arguments"))
        return (
            function.child_by_field_name("name").text == b"static_cast"
            and len(template_arguments) == 1
            and template_arguments[0].text == b"void"
            and unwrap(arguments[0]).type == "call_expression"
        )

    return False


def dereferenced(node):
    storage = node
    while storage.parent.type == "parenthesized_expression":
        storage = storage.parent

    parent = storage.parent
    operator = parent.child_by_field_name("operator")
    return (
        parent.type in {"field_expression", "pointer_expression"}
        and operator is not None
        and operator.type in {"*", "->"}
    ) or (
        parent.type == "subscript_expression"
        and parent.child_by_field_name("argument") == storage
    )


def condition_facts(condition, taken):
    node = unwrap(condition)
    if node is None:
        return

    if node.type == "declaration":
        node = node.child_by_field_name("value") or node

    owner, name = observer(node)
    if owner is not None:
        yield owner.text, taken != (name == b"error_if")
    elif node.type == "identifier":
        yield node.text, taken
    elif node.type == "unary_expression" and operation(node) == b"!":
        yield from condition_facts(node.child_by_field_name("argument"), not taken)
    elif node.type == "binary_expression":
        yield from binary_facts(node, taken)


def operation(node):
    operator = node.child_by_field_name("operator")
    return operator.text if operator is not None else b""


def binary_facts(node, taken):
    left, right = (node.child_by_field_name(side) for side in ("left", "right"))
    operator = operation(node)
    if (taken and operator == b"&&") or (not taken and operator == b"||"):
        yield from condition_facts(left, taken)
        yield from condition_facts(right, taken)

    if operator in {b"==", b"!="}:
        operand = {left.text, right.text}
        if b"nullptr" in operand:
            checked = left if right.text == b"nullptr" else right
            yield from condition_facts(checked, taken == (operator == b"!="))


def exits(branch):
    if branch.type == "compound_statement":
        statements = children(branch)
        branch = statements[-1] if statements else branch

    return branch.type in {"return_statement", "continue_statement", "break_statement"}


def batch_success(loop):
    # Recognize a loop that checks every listed result and returns on any failure.
    values = loop.child_by_field_name("right")
    body = loop.child_by_field_name("body")
    declarator = loop.child_by_field_name("declarator")
    if values.type != "initializer_list" or body.type != "compound_statement":
        return

    statements = children(body)
    if len(statements) != 1 or statements[0].type != "if_statement":
        return

    guard = statements[0]
    consequence = guard.child_by_field_name("consequence")
    statements = (
        children(consequence)
        if consequence.type == "compound_statement"
        else [consequence]
    )
    if not statements or statements[-1].type != "return_statement":
        return

    item = declarator.child_by_field_name("declarator")
    names = list(condition_facts(guard.child_by_field_name("condition"), False))
    if item is None or names != [(item.text, True)]:
        return

    for value in children(values):
        item = value.child_by_field_name("argument")
        if operation(value) == b"&" and item.type == "identifier":
            yield item.text, True


def declaration_names(statement):
    if statement.type == "declaration":
        for field in statement.children_by_field_name("declarator"):
            while name := field.child_by_field_name("declarator"):
                field = name

            yield field.text


def preceding(scope, statement):
    return reversed(
        [child for child in children(scope) if child.end_byte <= statement.start_byte]
    )


def statement_facts(earlier):
    if earlier.type == "if_statement" and exits(
        earlier.child_by_field_name("consequence")
    ):
        yield from condition_facts(earlier.child_by_field_name("condition"), False)
    elif earlier.type == "for_range_loop":
        yield from batch_success(earlier)


def branch_facts(parent, node):
    condition = parent.child_by_field_name("condition")
    if parent.type in {"if_statement", "conditional_expression"}:
        if node == parent.child_by_field_name("consequence"):
            yield from condition_facts(condition, True)
        elif node == parent.child_by_field_name("alternative"):
            yield from condition_facts(condition, False)

    if parent.type == "binary_expression" and node == parent.child_by_field_name(
        "right"
    ):
        operator = operation(parent)
        if operator in {b"&&", b"||"}:
            yield from condition_facts(
                parent.child_by_field_name("left"), operator == b"&&"
            )


def visible_facts(node, name):
    while node.parent is not None:
        parent = node.parent
        if parent.type == "compound_statement":
            for earlier in preceding(parent, node):
                if name in declaration_names(earlier):
                    return

                yield from statement_facts(earlier)
        else:
            yield from branch_facts(parent, node)

        if is_callable(parent, CPP) and parent.type != "lambda_expression":
            break

        node = parent


def result_issues(root):
    for node in walk(root):
        if node.type not in {
            "call_expression",
            "cast_expression",
            "assignment_expression",
        }:
            continue

        function, arguments = call_parts(node)
        if ignores_call(node) or explicit_void_call(node, function, arguments):
            yield (
                node,
                "explicitly discarded call; handle the outcome instead of suppressing diagnostics",
            )
            continue

        owner, name = observer(node)
        if owner is None:
            continue

        if discarded(node):
            yield (
                node,
                "ignored result observation; check the active alternative or propagate the error",
            )
        elif name != b"has_value" and dereferenced(node) and owner.type == "identifier":
            if (owner.text, name == b"value_if") not in visible_facts(node, owner.text):
                yield (
                    node,
                    "unchecked result access; establish the active alternative before dereferencing",
                )
