"""Compile and run the native C++ mode controls against built production archives."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from native_inventory import ROOT

MODE_HEADER = ROOT / "build" / "native_compile_mode.hpp"
WINDOWS = "windows-x64"
HOST_CHECKS = {
    WINDOWS: "defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__)",
    "linux": "defined(__clang__) && defined(__linux__) && defined(__x86_64__)",
    "macos": "defined(__apple_build_version__) && defined(__aarch64__)",
}
NEGATIVE = {
    "cast": "return dynamic_cast<const Derived *>(&value) != nullptr;",
    "type": "return typeid(value) == typeid(Derived);",
}
NEGATIVE_SOURCE = """\
#include <typeinfo>
struct Base { virtual ~Base() = default; };
struct Derived : Base {};
bool depends_on_rtti(const Base &value)
{
    @EXPRESSION@
}
"""
POSITIVE_SOURCE = """\
#include <artifacts/models/products.hpp>
#include <execution/step_execution.hpp>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <workflow/planning.hpp>

using namespace dh;

class OperationPorts final : public engine::LowerPort, public engine::CollectPort
{
public:
    explicit OperationPorts(int &destroyed) : destroyed(destroyed) {}
    ~OperationPorts() override { ++destroyed; }

    Result<engine::LoweredOperation> lower(const engine::LowerRequest &) const override
    {
        return Result<engine::LoweredOperation>::success(engine::LoweredOperation{
            engine::Status::Ready, {engine::Action::PackageSelected}, {}, {},
            engine::EvidenceKind::StrictPackage});
    }

    engine::Collection collect(engine::EvidenceKind kind,
                               const engine::CompletedOperation &completed) const override
    {
        return engine::collect_evidence(kind, completed);
    }

private:
    int &destroyed;
};

struct Unwind
{
    int &count;
    ~Unwind() { ++count; }
};

bool dispatch(const ResolvedPlan &plan)
{
    int destroyed = 0;
    std::unique_ptr<engine::CollectPort> collect = std::make_unique<OperationPorts>(destroyed);
    // Keep both base pointers to the same object, including the adjusted collect pointer.
    auto ports = std::make_unique<OperationPorts>(destroyed);
    const engine::CollectPort &collector = *ports;
    std::unique_ptr<engine::LowerPort> lower = std::move(ports);
    const auto result = execution::execute(plan, {.engine = [&](execution::Step &step) {
        auto ran = step.run_engine({}, {}, "run", *lower, collector, [](const auto &, const auto &work) {
            const auto *action = std::get_if<engine::Action>(&work);
            if (!action || *action != engine::Action::PackageSelected)
            {
                return Result<engine::CompletedOperation>::failure({ErrorCode::InvalidState, "unexpected work"});
            }

            return Result<engine::CompletedOperation>::success(
                engine::CompletedOperation{0, engine::PackageEvidence{"run/package", true}});
        });
        if (auto *error = ran.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        return Result<int>::success(0);
    }});
    lower.reset();
    collect.reset();
    if (result.status != execution::Status::Succeeded || result.steps.size() != 1 || destroyed != 2)
    {
        return false;
    }

    const auto &record = result.steps.front().engine;
    return record && std::get<engine::PackageEvidence>(record->evidence).inventory_verified;
}

bool checked_failure(const ResolvedPlan &plan)
{
    const auto failed = execution::execute(plan, {.engine = [](execution::Step &) {
        return Result<int>::failure({ErrorCode::InvalidInput, "authorization changed"});
    }});
    return failed.status == execution::Status::Failed && failed.failure &&
           failed.failure->code == ErrorCode::InvalidInput && failed.failure->message == "authorization changed";
}

void throwing_dependency(int &destroyed)
{
    const Unwind local{destroyed};
    static_cast<void>(std::filesystem::file_size("missing-metadata"));
}

template <class Exception>
bool catches_system_filesystem_error()
{
    int destroyed = 0;
    try
    {
        throwing_dependency(destroyed);
    }
    catch (const Exception &)
    {
        return destroyed == 1;
    }

    return false;
}

bool typed_editor_source(const SourceSnapshot &project)
{
    const EditorSourceEvidence full{42, 17, "//fixture/main", project, {"engine", 11, "import"}, "inputs"};
    const auto stamp = editor_source_stamp(full);
    const auto summary = EditorSourceStamp::from_summary(42, 17);
    const ResolvedEditorBundle bundle{"editor", 1, {}, stamp};
    return stamp != summary && !summary.full_source() && bundle.full_source() &&
           *bundle.full_source() == full && stamp.code_change() == 17;
}

int main()
{
    constexpr Capability capabilities[]{Capability::Packaging};
    const EngineAdapter adapters[]{{"fixture", capabilities}};
    const Definition definition{{"fixture", "Game.uproject"}, {{"qa", {{{Operation::Package}}}}}};
    const SourceSnapshot snapshot{SourceSnapshotState::Verified, 42, 17, "source"};
    const auto selected = plan(definition, "qa", adapters, HostTarget::Windows);
    auto typed = definition;
    typed.edition = DefinitionEdition::Format2;
    const PlanningOptions options{.inspect_package_naming = [&](const auto &, auto) {
        return Result<PackageNamingEvidence>::success(PackageNamingEvidence{.project_snapshot = snapshot});
    }};
    const auto with_snapshot = plan(typed, "qa", adapters, HostTarget::Windows, options);
    const auto *planned = selected.value_if();
    const auto *observed = with_snapshot.value_if();
    if (!planned || !observed || observed->steps().empty() ||
        observed->steps().front().package.project_snapshot != snapshot || !typed_editor_source(snapshot))
    {
        return 1;
    }

    if (!catches_system_filesystem_error<std::filesystem::filesystem_error>() ||
        !catches_system_filesystem_error<std::runtime_error>())
    {
        return 2;
    }

    return dispatch(*planned) && checked_failure(*planned) ? 0 : 3;
}
"""


def windows_compile_options(configuration, sanitize):
    crt = "/MTd" if configuration == "Debug" else "/MT"
    asan = ["/fsanitize=address", "/Z7"] if sanitize else []
    return [
        "/nologo",
        "/std:c++20",
        "/permissive-",
        "/Zc:__cplusplus",
        "/Zc:preprocessor",
        "/W4",
        "/WX",
        "/D_MSVC_STL_HARDENING=1",
        crt,
        *asan,
    ]


def windows_mode_options():
    return ["/GR-", "/EHsc", f"/FI{MODE_HEADER}"]


def run_probe(command, directory, *, diagnostic=None, env=None):
    result = subprocess.run(
        command,
        cwd=directory,
        env=env,
        capture_output=True,
        text=True,
        errors="replace",
    )
    output = result.stdout + result.stderr
    if diagnostic is None and result.returncode == 0:
        return

    if diagnostic and result.returncode and diagnostic in output:
        return

    expected = f"diagnostic {diagnostic!r}" if diagnostic else "success"
    raise ValueError(
        f"{command}: expected {expected}, got {result.returncode}\n{output}"
    )


def verify_negative_probes(compiler, options, mode, directory, host):
    windows = host == WINDOWS
    syntax = "/Zs" if windows else "-fsyntax-only"
    rtti, exceptions, *guard = mode
    enabled = "/GR" if windows else "-frtti"
    disabled = "/GR-" if windows else "-fno-rtti"
    unit = directory / "control.cpp"
    for expression in NEGATIVE.values():
        unit.write_text(
            NEGATIVE_SOURCE.replace("@EXPRESSION@", expression), encoding="utf-8"
        )
        run_probe([compiler, *options, enabled, exceptions, syntax, unit], directory)
        run_probe(
            [compiler, *options, disabled, exceptions, syntax, unit],
            directory,
            diagnostic="C4541" if windows else "requires -frtti",
        )

    unit.write_text("int main() { return 0; }\n", encoding="utf-8")
    reverse_rtti = disabled if host == "macos" else enabled
    invalid = [
        (*mode, reverse_rtti),
        (rtti, *guard, "/EHs-c-" if windows else "-fno-exceptions"),
    ]
    if host != "macos":
        invalid.append((exceptions, *guard))

    for flags in invalid:
        run_probe(
            [compiler, *options, *flags, syntax, unit],
            directory,
            diagnostic="Dark Hephy native mode requires",
        )

    if windows:
        run_probe(
            [compiler, *options, *mode, syntax, unit],
            directory,
            env={**os.environ, "_CL_": "/GR"},
            diagnostic="Dark Hephy native mode requires RTTI",
        )


def verify_result_probes(compiler, flags, directory, windows):
    source = directory / "result.cpp"
    syntax = "/Zs" if windows else "-fsyntax-only"
    command = [compiler, *flags, syntax, source]
    header = "#include <result/result.hpp>\n"
    source.write_text(
        header
        + """\
struct Fallible { Fallible() {} };
static_assert(noexcept(dh::Result<int>::success(1)));
static_assert(!noexcept(dh::Result<Fallible>::success()));
int checked(dh::Result<int> result)
{
    if (auto *error = result.error_if()) { return static_cast<int>(error->code); }
    return *result.value_if();
}
bool checked_void(dh::Result<void> result) { return result.has_value(); }
""",
        encoding="utf-8",
    )
    run_probe(command, directory)

    for expression in (
        "dh::Result<int>::success(1)",
        'dh::Result<void>::failure({dh::ErrorCode::IoFailure, "fixture"})',
    ):
        source.write_text(
            header + f"void discard() {{ {expression}; }}\n", encoding="utf-8"
        )
        run_probe(
            command,
            directory,
            diagnostic="C4834" if windows else "declared with 'nodiscard' attribute",
        )


def verify_compile_probes(compiler, options, mode, host, views, archives, link_options):
    with TemporaryDirectory(prefix="darkhephy-mode-") as temporary:
        directory = Path(temporary)
        verify_negative_probes(compiler, options, mode, directory, host)
        unit = directory / "behavior.cpp"
        unit.write_text(
            f"#if !({HOST_CHECKS[host]})\n#error Unexpected native host compiler\n#endif\n"
            + POSITIVE_SOURCE,
            encoding="utf-8",
        )
        windows = host == WINDOWS
        binary = directory / ("behavior.exe" if windows else "behavior")
        includes = [f"/I{view}" if windows else f"-I{view}" for view in views]
        verify_result_probes(compiler, [*options, *mode, *includes], directory, windows)
        output = [f"/Fe{binary}"] if windows else ["-o", binary]
        run_probe(
            [
                compiler,
                *options,
                *mode,
                *includes,
                unit,
                *archives,
                *link_options,
                *output,
            ],
            directory,
        )
        run_probe([binary], directory)
