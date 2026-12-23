"""Validate real compile and link commands against the native inventory."""

from pathlib import Path, PureWindowsPath
import re
import shlex

from compile_probe import MODE_HEADER
from native_inventory import ROOT, dependency_name, object_name

ARCHIVE = "StaticLibrary"
MSTEST = "microsoft.visualstudio.testtools.cppunittestframework.lib"
STANDALONE = "provisioning_fixture"


def require(condition, scope, detail):
    if not condition:
        raise ValueError(f"{scope}: {detail}")


def last_option(options, pattern):
    return next((flag for flag in reversed(options) if re.fullmatch(pattern, flag)), "")


def check_mode(options, scope, *, windows, rtti=False):
    if windows:
        options = [option.lower() for option in options]
        require(
            last_option(options, r"/gr-?") == "/gr-", scope, "expected effective /GR-"
        )
        require(
            last_option(options, r"/eh.*") == "/ehsc", scope, "expected effective /EHsc"
        )
        require(
            last_option(options, r"/wx-?") == "/wx", scope, "expected effective /WX"
        )
        guard = f"/FI{MODE_HEADER}".lower()
        require(guard in options, scope, "missing compiler mode guard")
    else:
        rtti_flag = "-frtti" if rtti else "-fno-rtti"
        require(
            last_option(options, r"-f(no-)?rtti") == rtti_flag,
            scope,
            f"expected effective {rtti_flag}",
        )
        require(
            last_option(options, r"-f(no-)?(cxx-)?exceptions") == "-fexceptions",
            scope,
            "expected effective -fexceptions",
        )
        includes = [
            value for flag, value in zip(options, options[1:]) if flag == "-include"
        ]
        require(str(MODE_HEADER) in includes, scope, "missing compiler mode guard")


def archive_closure(projection, entry, *, include_unlinked=False):
    archives = {name for name, kind in projection["target"] if kind == ARCHIVE}
    pending = [entry]
    visited = set()
    while pending:
        owner = pending.pop()
        if owner in visited:
            continue

        visited.add(owner)
        pending.extend(
            dependency_name(reference)
            for parent, reference, link in projection["edge"]
            if parent == owner and (include_unlinked or link.lower() != "false")
        )

    return visited & archives


def tracking_lines(output, name):
    tracking = output.parent / "obj" / output.stem
    (log,) = tracking.glob(f"*.tlog/{name}")
    return log.read_text(encoding="utf-16").splitlines()


def windows_commands(lines):
    for line in lines:
        if line.startswith("^"):
            roots = line[1:].split("|")
        elif line.strip():
            yield (
                roots,
                [
                    arg.replace('"', "")
                    for arg in re.findall(r'(?:[^\s"]|"[^"]*")+', line)
                ],
            )


def verify_windows_compile(owner, output, sources, crt, sanitize, analysis):
    windows_root = PureWindowsPath(ROOT)
    expected = {windows_root / source.removeprefix("../") for source in sources}
    found = set()
    for units, options in windows_commands(tracking_lines(output, "CL.command.1.tlog")):
        found.update(map(PureWindowsPath, units))
        scope = units[0]
        flags = [arg.lower() for arg in options]
        if owner != STANDALONE:
            check_mode(options, scope, windows=True)

        require(
            last_option(flags, r"/m[td]d?") == crt, scope, f"expected static CRT {crt}"
        )
        require(
            ("/fsanitize=address" in flags) == (sanitize and owner != STANDALONE),
            scope,
            "unexpected ASan compile mode",
        )
        if analysis and sources[0].startswith("../src/"):
            require("/analyze" in flags, scope, "missing effective MSVC analysis")

    require(found == expected, owner, f"unexpected compiler inputs {found ^ expected}")


def verify_windows_link(owner, kind, output, projection, sanitize):
    reads = [
        PureWindowsPath(line)
        for line in tracking_lines(output, "link.read.1.tlog")
        if not line.startswith("^")
    ]
    names = {path.name.lower() for path in reads}
    objects = {path.name.lower() for path in reads if path.suffix.lower() == ".obj"}
    expected_objects = {
        object_name(path, ".obj").lower()
        for subject, path, _ in projection["source"]
        if subject == owner
    }
    require(expected_objects <= objects, owner, "missing expected linker object inputs")
    archive_names = {
        f"{name}.lib" for name, kind in projection["target"] if kind == ARCHIVE
    }
    if owner in {
        "darkhephy",
        "provisioning_worker_fixture",
        "platform_fixture",
        STANDALONE,
    }:
        expected = {f"{name}.lib" for name in archive_closure(projection, owner)}
        require(
            names & archive_names == expected,
            owner,
            "unexpected linked production archives",
        )

    require(
        (MSTEST in names) == (kind == "DynamicLibrary"),
        owner,
        "unexpected MSTest framework linkage",
    )
    require(
        "synthetic_engine_test.lib" not in names,
        owner,
        "linked the synthetic test import library",
    )
    if sanitize and owner != STANDALONE:
        require(
            any(name.startswith("clang_rt.asan") for name in names),
            owner,
            "missing ASan link input",
        )


def verify_windows_commands(projection, outputs, configuration, *, sanitize, analysis):
    crt = "/mtd" if configuration == "Debug" else "/mt"
    for owner, kind in projection["target"]:
        if owner not in outputs:
            continue

        sources = [
            path for subject, path, _ in projection["source"] if subject == owner
        ]
        verify_windows_compile(owner, outputs[owner], sources, crt, sanitize, analysis)
        if kind != ARCHIVE:
            verify_windows_link(owner, kind, outputs[owner], projection, sanitize)


def unix_commands(path, executable):
    for line in path.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        command = line.strip()
        if command.startswith((f'"{executable}" ', f"{executable} ")):
            yield shlex.split(command)[1:]


def verify_unix_compile_commands(
    commands, projection, *, sanitize, analysis, rtti=False
):
    found = set()
    for options in commands:
        separator = "--" if analysis else "-c"
        if separator not in options:
            continue

        index = options.index(separator)
        source = Path(options[index - 1] if analysis else options[index + 1])
        source = (ROOT / "build" / source).resolve().relative_to(ROOT).as_posix()
        require(source not in found, source, "duplicate compile or analysis input")
        found.add(source)
        check_mode(
            options[index + 1 :] if analysis else options,
            source,
            windows=False,
            rtti=rtti,
        )
        require(
            ("-fsanitize=address" in options) == sanitize,
            source,
            "unexpected ASan compile mode",
        )

    expected = {
        path.removeprefix("../")
        for _, path, _ in projection["source"]
        if not analysis or path.startswith("../src/")
    }
    require(
        found == expected,
        "Unix compile inputs",
        f"missing or unexpected sources: {sorted(found ^ expected)}",
    )


def verify_unix_links(commands, projection, *, sanitize):
    links = {
        Path(options[-1]).name: options
        for options in commands
        if "-o" in options and "-c" not in options
    }
    require(
        set(links) == {"darkhephy", "platform_fixture"},
        "Unix link",
        "unexpected executable outputs",
    )
    for owner, options in links.items():
        require(
            not any(
                flag.startswith(
                    (
                        "-fno-rtti",
                        "-frtti",
                        "-fexceptions",
                        "-fno-exceptions",
                        "-fno-omit-frame-pointer",
                        "-include",
                        "-iquote",
                        "-std=",
                        "-D",
                        "-I",
                        "-O",
                        "-W",
                        "-g",
                    )
                )
                for flag in options
            ),
            owner,
            "compile-only options found on linker invocation",
        )
        libraries = {Path(arg).name for arg in options if arg.endswith(".a")}
        expected = {
            f"lib{name}.a"
            for name in archive_closure(projection, owner, include_unlinked=True)
        }
        require(libraries == expected, owner, "unexpected linked archives")
        objects = {Path(arg).name for arg in options if arg.endswith(".o")}
        expected = {
            object_name(path, ".o")
            for subject, path, _ in projection["source"]
            if subject == owner
        }
        require(objects == expected, owner, "unexpected entry objects")
        require(
            ("-fsanitize=address" in options) == sanitize,
            owner,
            "unexpected ASan link mode",
        )


def verify_unix_commands(log, compiler, projection, *, sanitize, rtti=False):
    commands = list(unix_commands(log, compiler))
    verify_unix_compile_commands(
        commands, projection, sanitize=sanitize, analysis=False, rtti=rtti
    )
    verify_unix_links(commands, projection, sanitize=sanitize)
