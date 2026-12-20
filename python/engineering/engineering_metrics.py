"""Syntax metrics and exact callable-body clones across handwritten source."""

import ast
from collections import Counter, defaultdict
from dataclasses import dataclass
from io import StringIO
from itertools import combinations
from pathlib import PurePosixPath
import re
import tokenize

import tree_sitter_bash
import tree_sitter_c_sharp
import tree_sitter_cpp
import tree_sitter_groovy
import tree_sitter_kotlin
from tree_sitter import Language, Parser

from python.formatting.check_format import Shell, workflow_scripts
from python.engineering.engineering_policy import (
    DUPLICATE_LINES,
    DUPLICATE_TOKENS,
    LIMITS,
    Finding,
    Rule,
)
from python.engineering.engineering_powershell import powershell_functions


@dataclass(frozen=True)
class Function:
    name: str
    line: int
    span: int
    complexity: int
    nesting: int
    tokens: tuple[str, ...]


CPP = tree_sitter_cpp
BASH = tree_sitter_bash
CSHARP = tree_sitter_c_sharp
KOTLIN = tree_sitter_kotlin
GROOVY = tree_sitter_groovy
CPP_SUFFIXES = {
    ".c",
    ".cc",
    ".cpp",
    ".cxx",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
    ".inl",
    ".ipp",
    ".ixx",
    ".cppm",
}
GRAMMARS = dict.fromkeys(CPP_SUFFIXES, CPP) | {
    ".sh": BASH,
    ".bash": BASH,
    ".cs": CSHARP,
    ".kt": KOTLIN,
    ".kts": KOTLIN,
    ".groovy": GROOVY,
}
CALLABLES = {
    CPP: {"function_definition", "lambda_expression"},
    BASH: {"function_definition"},
    CSHARP: {
        "method_declaration",
        "constructor_declaration",
        "destructor_declaration",
        "local_function_statement",
        "lambda_expression",
        "anonymous_method_expression",
        "operator_declaration",
        "conversion_operator_declaration",
        "accessor_declaration",
    },
    KOTLIN: {
        "function_declaration",
        "anonymous_function",
        "lambda_literal",
        "secondary_constructor",
        "getter",
        "setter",
    },
    GROOVY: {
        "function_definition",
        "method_declaration",
        "closure",
        "lambda_expression",
    },
}
CONTROLS = {
    "if_statement",
    "if_expression",
    "for_statement",
    "for_expression",
    "for_each_statement",
    "foreach_statement",
    "c_style_for_statement",
    "enhanced_for_statement",
    "for_in_statement",
    "while_statement",
    "do_statement",
    "while_expression",
    "do_while_expression",
    "switch_statement",
    "switch_expression",
    "when_expression",
    "case_statement",
    "try_statement",
    "try_expression",
    "conditional_expression",
    "ternary_expression",
    "select_statement",
    "using_statement",
    "lock_statement",
    "synchronized_statement",
}
ALTERNATIVES = {
    "elif_clause",
    "catch_clause",
    "catch_block",
    "case_item",
    "switch_expression_arm",
    "when_entry",
    "case_statement_label",
    "case_pattern_switch_label",
}
LOGICAL = {"&&", "||", "??", "??="}
NON_BRANCH_CONTROLS = {
    "switch_statement",
    "switch_expression",
    "case_statement",
    "when_expression",
    "try_statement",
    "try_expression",
    "using_statement",
    "lock_statement",
    "synchronized_statement",
}
PY_FUNCTIONS = (ast.FunctionDef, ast.AsyncFunctionDef, ast.Lambda)
PY_CONTROLS = (
    ast.If,
    ast.IfExp,
    ast.For,
    ast.AsyncFor,
    ast.While,
    ast.Try,
    ast.TryStar,
    ast.With,
    ast.AsyncWith,
    ast.Match,
)
PY_BRANCHES = (
    ast.If,
    ast.IfExp,
    ast.For,
    ast.AsyncFor,
    ast.While,
    ast.ExceptHandler,
    ast.match_case,
)
PY_IGNORED = {tokenize.COMMENT, tokenize.NL, tokenize.NEWLINE, tokenize.ENDMARKER}


def walk(root):
    pending = [root]
    while pending:
        node = pending.pop()
        yield node
        pending.extend(reversed(node.children))


def tree_root(grammar, source):
    root = Parser(Language(grammar.language())).parse(source.encode()).root_node
    if root.has_error:
        bad = next(node for node in walk(root) if node.is_error or node.is_missing)
        raise ValueError(
            f"line {bad.start_point.row + 1}:{bad.start_point.column + 1}: {grammar.__name__} syntax near {bad.type}"
        )

    return root


def cpp_source(source):
    # These statement-like Unreal macros require the compiler's macro expansion.
    # Blank their lines while preserving byte locations for all remaining syntax.
    source = re.sub(
        r"(?m)^([ \t]*)(TEST_CLASS|TEST_METHOD)\((\w+)\)",
        lambda match: (
            match[1]
            + ("class " if match[2] == "TEST_CLASS" else "void ")
            + match[3]
            + ("" if match[2] == "TEST_CLASS" else "()")
        ),
        source,
    )
    source = re.sub(
        r"(?ms)^[ \t]*IMPLEMENT_(?:SIMPLE_AUTOMATION_TEST|MODULE|PRIMARY_GAME_MODULE|APPLICATION)\([^)]*\);?",
        lambda match: re.sub(r"[^\n]", " ", match[0]),
        source,
    )
    source = re.sub(r"\bHARBORSIGNALS_API\b", lambda match: " " * len(match[0]), source)
    source = source.replace(
        "INT32_MAIN_INT32_ARGC_TCHAR_ARGV()", "int main(int ArgC, TCHAR** ArgV)"
    )
    source = re.sub(r"(?<== )\{\}(?=\s*[,)])", "0 ", source)
    source = re.sub(r"\b(?:\w+::)+(?=\*)", lambda match: " " * len(match[0]), source)
    source = re.sub(
        r"(?m)^#ifdef _WIN32\nint wmain\(int argc, wchar_t \*\*wide_argv\)\n#else\n"
        r"(int main\(int argc, char \*\*argv\))\n#endif(?=\n\{)",
        lambda match: "\n\n\n" + match[1] + "\n",
        source,
    )
    source = source.replace(".*(", "+ (")
    source = re.sub(r"(?m)^(\s*\w+) WINAPI (\w+\()", r"\1 [[WINAPI]] \2", source)
    return re.sub(
        r"\bdecltype\((\w+\([^()]*\))\)(?=\{\})", "decltype_placeholder", source
    )


def syntax_name(node):
    name = node.child_by_field_name("name") or node.child_by_field_name("declarator")
    while name and name.child_by_field_name("declarator"):
        name = name.child_by_field_name("declarator")

    if name:
        return " ".join(name.text.decode().split())

    return node.type


GROOVY_CONTROL_CALLS = {
    "if": "if_statement",
    "for": "for_statement",
    "while": "while_statement",
    "switch": "switch_statement",
    "catch": "catch_clause",
    "try": "try_statement",
}


def groovy_control(node):
    if node is None or node.type != "method_invocation":
        return None

    name = node.child_by_field_name("name")
    return GROOVY_CONTROL_CALLS.get(name.text.decode()) if name else None


def groovy_control_block(node):
    parent = node.parent
    if parent and parent.type == "expression_statement":
        parent = parent.parent

    return parent and (parent.type in CONTROLS or groovy_control(parent))


def is_callable(node, grammar):
    if node.type not in CALLABLES[grammar]:
        return False

    return not (
        grammar == GROOVY and node.type == "closure" and groovy_control_block(node)
    )


def tree_kind(node, grammar):
    return (groovy_control(node) if grammar == GROOVY else None) or node.type


def branch_points(node, grammar, kind, control):
    if grammar == CPP and kind == "case_statement":
        return int(node.children[0].type == "case")

    if grammar == CSHARP and kind == "switch_section":
        return sum(child.type == "case" for child in node.children)

    if grammar == KOTLIN and kind == "when_entry":
        return int(node.child_by_field_name("condition") is not None)

    return int(
        (control and kind not in NON_BRANCH_CONTROLS)
        or kind in ALTERNATIVES
        or kind in LOGICAL
    )


def tree_shape(node, grammar, depth=0):
    """Count decisions and nesting without charging nested callable bodies."""
    if is_callable(node, grammar):
        return 0, depth

    kind = tree_kind(node, grammar)
    control = kind in CONTROLS and not (kind == "case_statement" and grammar == CPP)
    branch = branch_points(node, grammar, kind, control)
    deepest = depth + control
    for child in node.children:
        continuation = kind == "else_clause" or child.type in {
            "elif_clause",
            "else_clause",
        }
        child_depth = depth if continuation else depth + control
        decisions, nesting = tree_shape(child, grammar, child_depth)
        branch += decisions
        deepest = max(deepest, nesting)

    return branch, deepest


def leaves(node):
    if node.type not in {"comment", "line_comment", "block_comment"}:
        if node.child_count:
            for child in node.children:
                yield from leaves(child)
        elif node.text and node.text.strip():
            yield node.text.decode()


SCOPES = {
    "namespace_definition",
    "class_specifier",
    "struct_specifier",
    "class_declaration",
}
BODY_NODES = {"function_body", "block", "arrow_expression_clause"}


def cpp_signature(node):
    declarator = node.child_by_field_name("declarator")
    while declarator and declarator.type != "function_declarator":
        declarator = declarator.child_by_field_name("declarator")

    parameters = declarator.child_by_field_name("parameters") if declarator else None
    if parameters is None:
        return ""

    types = [
        child.child_by_field_name("type") or child
        for child in parameters.named_children
    ]
    return "(" + ", ".join(" ".join(item.text.decode().split()) for item in types) + ")"


def tree_name(node, grammar):
    context = []
    parent = node.parent
    scopes = CALLABLES[grammar] | SCOPES
    while parent is not None:
        if parent.type in scopes:
            context.append(syntax_name(parent))

        parent = parent.parent

    name = "::".join([*reversed(context), syntax_name(node)])
    if grammar == CPP and node.type == "function_definition":
        return name + cpp_signature(node)

    return name


def tree_body(node):
    body = node.child_by_field_name("body")
    if body is None:
        body = next(
            (
                child
                for child in reversed(node.named_children)
                if child.type in BODY_NODES
            ),
            None,
        )

    return [body] if body is not None else node.named_children


def tree_functions(root, grammar, offset=0):
    for node in walk(root):
        if not is_callable(node, grammar):
            continue

        body = tree_body(node)
        shapes = [tree_shape(child, grammar) for child in body]
        yield Function(
            tree_name(node, grammar),
            node.start_point.row + 1 + offset,
            node.end_point.row - node.start_point.row + 1,
            1 + sum(branch for branch, _ in shapes),
            max((nest for _, nest in shapes), default=0),
            tuple(token for child in body for token in leaves(child)),
        )


def python_shape(node, depth=0):
    if isinstance(node, PY_FUNCTIONS):
        return 0, depth

    control = isinstance(node, PY_CONTROLS)
    branch = int(isinstance(node, PY_BRANCHES))
    if isinstance(node, ast.BoolOp):
        branch += len(node.values) - 1
    elif isinstance(node, ast.comprehension):
        branch += 1 + len(node.ifs)
        control = True
    elif isinstance(node, (ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp)):
        deepest = depth
        for generator in node.generators:
            count, nesting = python_shape(generator, deepest)
            branch += count
            deepest = max(deepest, nesting)

        values = (
            [node.key, node.value] if isinstance(node, ast.DictComp) else [node.elt]
        )
        for value in values:
            count, nesting = python_shape(value, deepest)
            branch += count
            deepest = max(deepest, nesting)

        return branch, deepest

    deepest = depth + control
    for child in ast.iter_child_nodes(node):
        child_depth = depth + control
        if (
            isinstance(node, ast.If)
            and node.orelse == [child]
            and isinstance(child, ast.If)
            and child.col_offset == node.col_offset
        ):
            child_depth = depth

        decisions, nesting = python_shape(child, child_depth)
        branch += decisions
        deepest = max(deepest, nesting)

    return branch, deepest


def python_functions(root, source, context=()):
    for node in ast.iter_child_nodes(root):
        name = getattr(node, "name", "lambda")
        qualified = (*context, name)
        if isinstance(node, PY_FUNCTIONS):
            body = node.body if isinstance(node.body, list) else [node.body]
            shapes = [python_shape(child) for child in body]
            start = min(
                [node.lineno, *(d.lineno for d in getattr(node, "decorator_list", []))]
            )
            if isinstance(node, ast.Lambda):
                payload = ast.get_source_segment(source, node.body)
                tokens = (
                    token.string
                    for token in tokenize.generate_tokens(StringIO(payload).readline)
                    if token.type not in PY_IGNORED
                )
            else:
                # AST unparse removes trivia and preserves indentation and literal values.
                payload = ast.unparse(ast.Module(body=body, type_ignores=[]))
                tokens = (
                    token.string.strip() or tokenize.tok_name[token.type]
                    for token in tokenize.generate_tokens(StringIO(payload).readline)
                    if token.type not in PY_IGNORED
                )

            yield Function(
                "::".join(qualified),
                start,
                node.end_lineno - start + 1,
                1 + sum(branch for branch, _ in shapes),
                max(nest for _, nest in shapes),
                tuple(tokens),
            )

        child_context = (
            qualified if isinstance(node, (*PY_FUNCTIONS, ast.ClassDef)) else context
        )
        yield from python_functions(node, source, child_context)


def workflow_functions(source):
    for script in workflow_scripts(source):
        offset = script.first_line - 1
        if script.shell == Shell.POWERSHELL:
            for name, line, span, complexity, nesting, tokens in powershell_functions(
                script.source
            ):
                yield Function(name, line + offset, span, complexity, nesting, tokens)
        else:
            yield from tree_functions(tree_root(BASH, script.source), BASH, offset)


def script_functions(path, source):
    item = PurePosixPath(path)
    if item.suffix == ".py":
        yield from python_functions(ast.parse(source, filename=path), source)
    elif item.suffix in {".ps1", ".psm1"}:
        yield from (Function(*item) for item in powershell_functions(source))
    elif path.startswith(".github/workflows/") and item.suffix in {".yml", ".yaml"}:
        yield from workflow_functions(source)
    else:
        grammar = GROOVY if item.name == "Jenkinsfile" else GRAMMARS.get(item.suffix)
        if grammar:
            parsed = cpp_source(source) if grammar == CPP else source
            yield from tree_functions(tree_root(grammar, parsed), grammar)


def analyze(path, source):
    lines = source.count("\n") + int(bool(source) and not source.endswith("\n"))
    counts = Counter()
    functions = []
    for item in script_functions(path, source):
        counts[item.name] += 1
        number = counts[item.name]
        name = f"{item.name}#{number}" if number > 1 else item.name
        functions.append(
            Function(
                name, item.line, item.span, item.complexity, item.nesting, item.tokens
            )
        )

    findings = []
    advisories = []
    values = [(Rule.FILE, "file", 1, lines)]
    for item in functions:
        values.extend(
            (rule, item.name, item.line, value)
            for rule, value in [
                (Rule.SPAN, item.span),
                (Rule.COMPLEXITY, item.complexity),
                (Rule.NESTING, item.nesting),
            ]
        )

    for rule, name, line, value in values:
        preferred, ceiling = LIMITS[rule]
        if value > ceiling:
            findings.append(
                Finding(rule, path, line, name, value, f"ceiling {ceiling}")
            )
        elif value > preferred:
            advisories.append(
                Finding(rule, path, line, name, value, f"preferred {preferred}")
            )

    return findings, functions, advisories


def duplicates(functions):
    groups = defaultdict(list)
    for path, item in functions:
        if item.span >= DUPLICATE_LINES and len(item.tokens) >= DUPLICATE_TOKENS:
            groups[PurePosixPath(path).suffix, item.tokens].append(
                (path, item.name, item.line)
            )

    for (left_path, left_name, left_line), (right_path, right_name, right_line) in (
        pair for group in groups.values() for pair in combinations(sorted(group), 2)
    ):
        yield Finding(
            Rule.DUPLICATE,
            left_path,
            left_line,
            f"{left_name} and {right_path}:{right_name}",
            detail=f"matching body at {right_path}:{right_line}",
        )
