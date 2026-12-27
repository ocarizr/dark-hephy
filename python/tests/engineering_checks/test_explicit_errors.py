"""Behavioral fixtures for the required explicit-error gate."""

from argparse import Namespace
from collections import Counter

import pytest

from python.engineering import check_engineering
from python.engineering.explicit_errors import production_issues, source_issues


def test_engineering_rejects_internal_throw_in_new_production_source(
    monkeypatch, capsys
):
    path = "src/models/private/new_operation.cpp"
    monkeypatch.setattr(
        check_engineering, "files_at", lambda _: {path: "void fail() { throw 1; }\n"}
    )
    monkeypatch.setattr(check_engineering, "measure", lambda *args: ([], []))
    monkeypatch.setattr(check_engineering, "candidate_paths", lambda _: [path])
    monkeypatch.setattr(
        check_engineering, "trusted_state", lambda *args: ({}, {}, set())
    )
    monkeypatch.setattr(check_engineering, "read_register", lambda *args, **kwargs: {})

    result = check_engineering.run(
        Namespace(base="origin/main", revision=None, inventory=False, release=True)
    )
    captured = capsys.readouterr()
    assert result == 1, captured.out
    assert f"{path}:1:" in captured.err
    assert "return dh::Result" in captured.err


def issues(source):
    return list(source_issues("src/example/private/fixture.cpp", source, Counter()))


@pytest.mark.parametrize(
    "source",
    [
        r"""void f() {
    // throw unexpected; catch (...) {} noexcept
    const auto *words = R"raw(try { throw 1; } catch (...) { std::current_exception(); })raw";
    const char *include_name = "<result/throwing_boundary.hpp>";
}""",
        "int zero() noexcept { return 0; }",
        "void f() noexcept(false) { dependent(); }",
        """template <class T>
decltype(auto) delegate(T &value) noexcept(noexcept(value.read())) { return value.read(); }
""",
        """Result<int> f() {
    auto r = load();
    if (auto *error = r.error_if()) { return Result<int>::failure(*error); }
    return Result<int>::success(*r.value_if());
}""",
        """int f(Result<int> r) {
    if (auto *read = r.value_if()) { return *read; }
    return static_cast<int>(r.error_if()->code);
}""",
        """bool f(Result<Read> r) { return r && r.value_if()->available; }""",
        """auto probe(const fs::path &p) {
    std::error_code status;
    const auto type = std::filesystem::status(p, status);
    if (status) { return Result<bool>::failure(io_error(status)); }
    return Result<bool>::success(fs::exists(type));
}""",
        """auto write_file(const fs::path &path) {
    std::ofstream file(path);
    file << "data";
    file.close();
    if (!file) { return Result<void>::failure(io_error()); }
    return Result<void>::success();
}""",
        """auto write_file(const fs::path &path) {
    std::ofstream file(path);
    file << "data";
    file.close();
    return file ? Result<void>::success() : Result<void>::failure(io_error());
}""",
        """void cleanup(void *handle) { (void)handle; }""",
    ],
)
def test_accepts_checked_flows_and_ignores_lexical_lookalikes(source):
    assert issues(source) == []


@pytest.mark.parametrize(
    ("source", "message"),
    [
        ("void f() { throw 1; }", "internal throw or rethrow"),
        (
            "void f() { try { dependency(); } catch (...) { throw; } }",
            "internal throw or rethrow",
        ),
        (
            "void f() { try { dependency(); } catch (...) {} }",
            "single specific dependency",
        ),
        (
            """void f() { try { dependency(); } catch (const std::exception &e) {
    return Result<void>::failure(classify(e)); } }""",
            "single specific dependency",
        ),
        (
            "#include <result/throwing_boundary.hpp>",
            "retired result-to-exception include",
        ),
        ("auto f() { return std::current_exception(); }", "exception bridge"),
        ("#define FAIL throw 1", "lexer and syntax tree disagree"),
        ("void f() noexcept { may_allocate(); }", "unreviewed noexcept"),
        (
            """template <class T>
decltype(auto) f(T &x) noexcept(noexcept(x.safe())) { return x.unsafe(); }
""",
            "unreviewed noexcept",
        ),
        (
            "auto f() { auto r = load(); return *r.value_if(); }",
            "unchecked result access",
        ),
        (
            "auto f() { auto r = load(); return *r.error_if(); }",
            "unchecked result access",
        ),
        (
            "int f(Result<int> r) { if (r) { return r.error_if()->code; } return 0; }",
            "unchecked result access",
        ),
        (
            "int f(Result<int> r) { if (r) { record(); } return *r.value_if(); }",
            "unchecked result access",
        ),
        ("void f() { auto r = load(); r.has_value(); }", "ignored result observation"),
        ("void f() { static_cast<void>(load()); }", "explicitly discarded call"),
        ("void f() { (void)(load()); }", "explicitly discarded call"),
        ("void f() { std::ignore = load(); }", "explicitly discarded call"),
        (
            """auto f(Result<int> r) {
    if (r) {
        auto r = load();
        return *r.value_if();
    }
    return 0;
}""",
            "unchecked result access",
        ),
        (
            "auto f(const fs::path &p) { return fs::file_size(p); }",
            "filesystem effect can throw",
        ),
        (
            "auto f(const fs::path &p) { return fs::is_regular_file(p); }",
            "filesystem effect can throw",
        ),
        (
            """auto f(const fs::path &p) {
    fs::directory_iterator first(p), end;
    for (; first != end; ++first) {}
}""",
            "directory iterator construction can throw",
        ),
        (
            "void f(FILE *out) { std::fwrite(data, 1, count, out); }",
            "ignored C file I/O result",
        ),
        (
            "void f(Stream &out) { out.exceptions(std::ios::badbit); }",
            "stream exception mode setter",
        ),
        (
            "void f(const Path &path) { std::ofstream out(path); out << data; }",
            "check the final stream state",
        ),
    ],
)
def test_rejects_unsafe_native_patterns(source, message):
    assert any(message in finding for finding in issues(source))


def test_review_covers_only_the_conversion_and_translation():
    path = "src/cli/private/render_names.hpp"
    source = (check_engineering.ROOT / path).read_text(encoding="utf-8")
    approved = Counter()
    assert list(source_issues(path, source, approved)) == []
    assert sum(approved.values()) == 2

    unsafe = source.replace(
        "return Result<std::string>::success(path.string());",
        "internal_effect();\n        return Result<std::string>::success(path.string());",
    )
    findings = list(source_issues(path, unsafe, Counter()))
    assert len(findings) == 1
    assert "unreviewed try region" in findings[0]

    other_function = source + "\nvoid attempt() { throw 1; }"
    findings = list(source_issues(path, other_function, Counter()))
    assert len(findings) == 1
    assert "internal throw" in findings[0]


def test_test_sources_can_keep_deliberate_throwing_compiler_controls(monkeypatch):
    monkeypatch.setattr("python.engineering.explicit_errors.BOUNDARIES", {})
    monkeypatch.setattr("python.engineering.explicit_errors.GUARANTEES", {})
    assert (
        list(
            production_issues(
                {"tests/result_test/private/control.cpp": "void f() { throw 1; }"}
            )
        )
        == []
    )
