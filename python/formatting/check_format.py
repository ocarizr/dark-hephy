"""Check repository source and GitHub Actions scripts without modifying them."""

import ast
from collections.abc import Iterator
from dataclasses import dataclass
from enum import StrEnum
from io import StringIO
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tokenize

import tree_sitter_bash
from tree_sitter import Language, Parser
import yaml

from python.formatting.block_spacing import CPP_SUFFIXES, cpp_spacing


ROOT = Path(__file__).resolve().parents[2]
PYTHON_CONTROLS = (
    ast.If,
    ast.For,
    ast.AsyncFor,
    ast.While,
    ast.Try,
    ast.TryStar,
    ast.With,
    ast.AsyncWith,
    ast.Match,
)
EXPRESSION = re.compile(r"\$\{\{(?:'[^']*'|[^'}]|}(?!}))*\}\}", re.DOTALL)
BRANCH_SPACING = "keep the continuation attached to its block"
BLOCK_SPACING = "expected a blank line after the control block"
SCRIPT_SPACING = "expected a blank line after the block or around the function"


class Shell(StrEnum):
    BASH = "bash"
    SH = "sh"
    POWERSHELL = "pwsh"


class PythonBranch(StrEnum):
    ELIF = "elif"
    ELSE = "else"
    EXCEPT = "except"
    FINALLY = "finally"


class BashNode(StrEnum):
    IF = "if_statement"
    FOR = "for_statement"
    C_FOR = "c_style_for_statement"
    WHILE = "while_statement"
    CASE = "case_statement"
    SELECT = "select_statement"
    FUNCTION = "function_definition"
    ELIF = "elif_clause"
    ELSE = "else_clause"
    COMMENT = "comment"
    REDIRECTED = "redirected_statement"


BASH_BLOCKS = {
    BashNode.IF,
    BashNode.FOR,
    BashNode.C_FOR,
    BashNode.WHILE,
    BashNode.CASE,
    BashNode.SELECT,
    BashNode.FUNCTION,
}
BASH_BRANCHES = {BashNode.ELIF, BashNode.ELSE}


@dataclass(frozen=True)
class Script:
    shell: Shell
    first_line: int
    source: str


def needs_gap(lines: list[str], end: int, start: int) -> bool:
    return not any(not line.strip() for line in lines[end : start - 1])


def python_gaps(source: str) -> set[int]:
    lines = source.split("\n")
    gaps = set()
    for node in ast.walk(ast.parse(source)):
        for _, suite in ast.iter_fields(node):
            if isinstance(suite, list) and suite and isinstance(suite[0], ast.stmt):
                for statement, following in zip(suite, suite[1:]):
                    start = min(
                        (
                            item.lineno
                            for item in getattr(following, "decorator_list", [])
                        ),
                        default=following.lineno,
                    )
                    if isinstance(statement, PYTHON_CONTROLS) and needs_gap(
                        lines, statement.end_lineno, start
                    ):
                        gaps.add(start)

    return gaps


def python_branch_gaps(source: str) -> Iterator[int]:
    lines = source.split("\n")
    at_statement_start = True
    for token in tokenize.generate_tokens(StringIO(source).readline):
        if token.type == tokenize.NEWLINE:
            at_statement_start = True
        elif token.type not in {
            tokenize.COMMENT,
            tokenize.NL,
            tokenize.INDENT,
            tokenize.DEDENT,
        }:
            line = token.start[0]
            if (
                at_statement_start
                and token.type == tokenize.NAME
                and token.string in PythonBranch
                and line > 1
                and not lines[line - 2].strip()
            ):
                yield line

            at_statement_start = False


def bash_spacing(source: str) -> Iterator[tuple[int, str]]:
    parser = Parser(Language(tree_sitter_bash.language()))
    root = parser.parse(source.encode()).root_node
    if root.has_error:
        raise ValueError("shell syntax could not be parsed")

    lines = source.split("\n")
    pending = [root]
    while pending:
        node = pending.pop()
        pending.extend(node.named_children)
        if node.type in BASH_BRANCHES and not lines[node.start_point.row - 1].strip():
            yield node.start_point.row + 1, BRANCH_SPACING

        block = node
        if node.type == BashNode.REDIRECTED:
            block = node.child_by_field_name("body") or node

        following = node.next_named_sibling
        while following and following.type == BashNode.COMMENT:
            following = following.next_named_sibling

        if (
            following
            and following.type not in BASH_BRANCHES
            and (block.type in BASH_BLOCKS or following.type == BashNode.FUNCTION)
        ):
            end = node.end_point.row + 1
            start = following.start_point.row + 1
            if needs_gap(lines, end, start):
                yield start, SCRIPT_SPACING


def run_tool(
    name: str, *args: str, source: str | None = None
) -> subprocess.CompletedProcess:
    suffix = ".exe" if sys.platform == "win32" else ""
    executable = Path(sys.executable).with_name(name + suffix)
    location = str(executable) if executable.is_file() else shutil.which(name)
    if location is None:
        raise ValueError(f"{name} is required. See docs/native-development.md.")

    return subprocess.run(
        [location, *args],
        input=source,
        capture_output=True,
        text=True,
        encoding="utf-8",
    )


def script_spacing(shell: Shell, source: str) -> Iterator[tuple[int, str]]:
    if shell != Shell.POWERSHELL:
        yield from bash_spacing(source)
        return

    result = run_tool(
        "pwsh",
        "-NoLogo",
        "-NoProfile",
        "-NonInteractive",
        "-File",
        str(ROOT / "python/formatting/check_powershell.ps1"),
        source=source,
    )
    if result.returncode:
        raise ValueError(
            result.stderr.strip() or "PowerShell syntax could not be parsed"
        )

    for finding in result.stdout.splitlines():
        line, _, message = finding.partition(" ")
        yield int(line), message


def shell_for(value: str) -> Shell:
    command = value.split()[0] if value else ""
    if command == "powershell":
        return Shell.POWERSHELL

    try:
        return Shell(command)
    except ValueError:
        raise ValueError(f"no formatting rule for workflow shell {value!r}") from None


def yaml_fields(node: yaml.Node | None) -> dict[str, yaml.Node]:
    if node is None:
        return {}

    if not isinstance(node, yaml.MappingNode):
        raise ValueError(f"line {node.start_mark.line + 1}: expected a YAML mapping")

    return {key.value: value for key, value in node.value}


def default_shell(
    fields: dict[str, yaml.Node], fallback: str | None = None
) -> str | None:
    defaults = yaml_fields(fields.get("defaults"))
    run = yaml_fields(defaults.get("run"))
    return run["shell"].value if "shell" in run else fallback


def workflow_scripts(source: str) -> Iterator[Script]:
    workflow = yaml_fields(yaml.compose(source, Loader=yaml.BaseLoader))
    jobs = yaml_fields(workflow.get("jobs"))
    default = default_shell(workflow)
    for job_node in jobs.values():
        job = yaml_fields(job_node)
        job_shell = default_shell(job, default)
        if "steps" not in job:
            continue

        for step_node in job["steps"].value:
            step = yaml_fields(step_node)
            if "run" not in step:
                continue

            run = step["run"]
            first_line = run.start_mark.line + (2 if run.style in {"|", ">"} else 1)
            shell = step["shell"].value if "shell" in step else job_shell
            if not shell:
                runner = job.get("runs-on")
                if not isinstance(runner, yaml.ScalarNode) or "${{" in runner.value:
                    raise ValueError(
                        f"line {first_line}: set shell explicitly for a dynamic runner"
                    )

                shell = "pwsh" if runner.value.startswith("windows-") else "bash"

            if run.style != "|" and "\n" in run.value.rstrip("\n"):
                raise ValueError(
                    f"line {first_line}: use a literal YAML block for a multiline script"
                )

            # Mask expressions that would be substituted by Actions before shell parsing.
            payload = EXPRESSION.sub(
                lambda match: "workflow_expression" + "\n" * match[0].count("\n"),
                run.value,
            )
            yield Script(shell_for(shell), first_line, payload)


def script_diagnostics(script: Script) -> Iterator[tuple[int, str]]:
    if script.shell != Shell.POWERSHELL:
        result = run_tool(
            "shfmt",
            "-ln",
            "posix" if script.shell == Shell.SH else "bash",
            "-i",
            "2",
            source=script.source,
        )
        if result.returncode:
            raise ValueError(result.stderr.strip())

        if result.stdout.rstrip("\n") != script.source.rstrip("\n"):
            yield script.first_line, "script differs from shfmt -i 2"

    for line, message in sorted(set(script_spacing(script.shell, script.source))):
        yield script.first_line + line - 1, message


def main() -> int:
    paths = (
        subprocess.check_output(
            ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
            cwd=ROOT,
        )
        .decode("utf-8")
        .split("\0")
    )
    failed = False
    for relative in sorted(set(filter(None, paths))):
        path = ROOT / relative
        if not path.is_file():
            continue

        try:
            diagnostics = []
            if path.suffix in CPP_SUFFIXES:
                result = run_tool("clang-format", "--dry-run", "--Werror", str(path))
                if result.returncode:
                    diagnostics.append((1, result.stderr.strip()))

                diagnostics.extend(
                    (line + 1, BRANCH_SPACING if attached else BLOCK_SPACING)
                    for line, attached in sorted(cpp_spacing(path.read_bytes()))
                )
            elif path.suffix == ".py":
                result = run_tool("ruff", "format", "--check", str(path))
                if result.returncode:
                    diagnostics.append((1, (result.stderr or result.stdout).strip()))

                source = path.read_text(encoding="utf-8")
                diagnostics.extend(
                    (line, BLOCK_SPACING) for line in sorted(python_gaps(source))
                )
                diagnostics.extend(
                    (line, BRANCH_SPACING) for line in python_branch_gaps(source)
                )
            elif path.parent == ROOT / ".github/workflows" and path.suffix in {
                ".yml",
                ".yaml",
            }:
                for script in workflow_scripts(path.read_text(encoding="utf-8")):
                    diagnostics.extend(script_diagnostics(script))
            elif path.suffix in {".sh", ".bash", ".ps1", ".psm1"}:
                source = path.read_text(encoding="utf-8")
                shell = (
                    Shell.POWERSHELL if path.suffix in {".ps1", ".psm1"} else Shell.BASH
                )
                if path.suffix == ".sh" and re.match(
                    r"^#![^\n]*[ /]sh(?:[ \t]|\n|$)", source
                ):
                    shell = Shell.SH

                diagnostics.extend(script_diagnostics(Script(shell, 1, source)))
            elif path.suffix in {".bat", ".cmd"}:
                diagnostics.append(
                    (1, "enable batch validation when introducing batch source")
                )

            for line, message in diagnostics:
                print(f"{relative}:{line}: {message}")
                failed = True
        except (SyntaxError, ValueError, yaml.YAMLError) as error:
            print(f"{relative}: {error}")
            failed = True

    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
