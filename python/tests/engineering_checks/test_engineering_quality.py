"""Positive and negative fixtures for the engineering gate."""

from datetime import date

import pytest

from python.engineering.architecture import (
    architecture,
    architecture_policy,
)
from python.engineering.debt import (
    Disposition,
    approval_issues,
    compare,
    validate_register,
)
from python.engineering.includes import FIXTURE, TEST_ACCESS, IncludeInventory
from python.engineering.metrics import analyze, duplicates
from python.engineering.policy import (
    DUPLICATE_LINES,
    DUPLICATE_TOKENS,
    Finding,
    LIMITS,
    Rule,
)


def test_python_methods_lambdas_and_nested_decisions():
    source = """class Example:
    def run(self, a, b):
        if a and b:
            while b:
                break
        return lambda x: x if a else b
"""
    findings, functions, _ = analyze("python/nested/example.py", source)
    assert not findings
    assert [
        (item.line, item.span, item.complexity, item.nesting) for item in functions
    ] == [(2, 5, 4, 2), (6, 1, 2, 1)]


@pytest.mark.parametrize(
    ("path", "text"),
    [
        ("src/broken.cpp", "int broken( { return 1; }"),
        ("scripts/broken.ps1", "function Broken {"),
        ("scripts/broken.sh", "f() { if true; then"),
    ],
)
def test_parse_errors_fail_closed(path, text):
    with pytest.raises(ValueError, match="syntax"):
        analyze(path, text)


@pytest.mark.parametrize(
    ("path", "source", "complexities"),
    [
        (
            "tests/nested/native.cpp",
            "TEST_CLASS(Demo) { TEST_METHOD(Check) { auto f = [] { if (true) return 1; return 0; }; } };",
            [1, 2],
        ),
        (
            "fixtures/example.cs",
            "class Demo { int F(bool a) { System.Func<int> f = () => a ? 1 : 0; return f(); } }",
            [1, 2],
        ),
        (
            "tools/config.kts",
            "fun config(a: Boolean) { val f = { if (a) 1 else 0 }; f() }",
            [1, 2],
        ),
        ("tools/check.ps1", "function Check { & { if ($true) { 1 } } }", [1, 2]),
        ("tools/check.sh", "check() { if test -d .; then echo yes; fi; }", [2]),
        (
            ".github/workflows/fixture.yml",
            "jobs:\n  quality:\n    runs-on: ubuntu-24.04\n    steps:\n      - run: |\n          check() { if true; then echo yes; fi; }\n",
            [2],
        ),
    ],
)
def test_syntax_callable_dispatch(path, source, complexities):
    findings, functions, _ = analyze(path, source)
    assert not findings
    assert [item.complexity for item in functions] == complexities


def test_thresholds_distinguish_advisories_and_ceilings():
    span = LIMITS[Rule.SPAN][1]
    lines = LIMITS[Rule.FILE][1]
    decisions = LIMITS[Rule.COMPLEXITY][1]
    depth = LIMITS[Rule.NESTING][1] + 1
    source = "def long(a):\n" + "    if a: pass\n" * decisions
    source += "    pass\n" * span
    source += "def deep(a):\n" + "".join(
        "    " * level + "if a:\n" for level in range(1, depth + 1)
    )
    source += "    " * (depth + 1) + "pass\n"
    source += "def advisory(a):\n" + "    pass\n" * LIMITS[Rule.SPAN][0]
    source += "# physical lines include comments\n" * lines
    findings, _, advisories = analyze("python/nested/sample.py", source)
    assert {item.rule for item in findings} == {
        Rule.FILE,
        Rule.SPAN,
        Rule.COMPLEXITY,
        Rule.NESTING,
    }
    assert {item.rule for item in advisories} == {Rule.SPAN}


def test_duplicate_reports_both_locations_and_ignores_trivia():
    statements = "".join(
        f"    value += {index}  # comment\n"
        for index in range(max(DUPLICATE_LINES, DUPLICATE_TOKENS))
    )
    _, first, _ = analyze("python/a.py", f"def first(value):\n{statements}")
    _, second, _ = analyze(
        "python/nested/b.py",
        f"\ndef second(value):\n{statements.replace('# comment', '# other')}",
    )
    _, different, _ = analyze(
        "python/c.py", f"def third(value):\n{statements}    return value\n"
    )
    matches = list(
        duplicates(
            [
                ("python/a.py", first[0]),
                ("python/nested/b.py", second[0]),
                ("python/c.py", different[0]),
            ]
        )
    )
    assert len(matches) == 1
    assert matches[0].rule == Rule.DUPLICATE
    assert matches[0].path == "python/a.py"
    assert matches[0].detail.endswith("python/nested/b.py:2")


def test_allowed_architecture():
    files = {
        "src/models/public/fact.hpp": "struct Fact {};",
        "src/language/private/nested/reader.cpp": "#include <models/fact.hpp>\n",
        "src/platform_services/process.cpp": "#include <windows.h>\nHANDLE running;",
        "build/nested/models.vcxproj": "<Project/>",
        "build/nested/language.vcxproj": '<Project><ProjectReference Include="models.vcxproj"/></Project>',
    }
    assert architecture(files, architecture_policy()) == []


def test_workflow_test_can_exercise_execution_without_a_reverse_production_edge():
    files = {
        "src/execution/public/step_execution.hpp": "struct Result {};",
        "tests/workflow_test/private/engine_contract_fixture.hpp": "#include <execution/step_execution.hpp>\n",
        "src/workflow/private/planning.cpp": "#include <execution/step_execution.hpp>\n",
    }

    findings = architecture(files, architecture_policy())
    assert [(item.rule, item.path) for item in findings] == [
        (Rule.INCLUDE, "src/workflow/private/planning.cpp")
    ]


def test_new_nested_sources_expose_architecture_violations():
    files = {
        "src/models/public/fact.hpp": (
            "#if defined(_WIN32)\n#include <windows.h>\n#endif\n"
            '#include "../../../../unreal/nested/private.hpp"\n'
            '#include "private.hpp"\n'
            "#include <unreal/config.hpp>\n"
            "UnrealTools make_tools();\nHANDLE handle;\n"
        ),
        "src/unreal/public/config.hpp": "#include <models/fact.hpp>\n",
        "src/unreal/private/private.hpp": "struct Private {};",
        "src/application/nested/application.cpp": "#include DEPENDENCY\n",
        "build/nested/models.vcxproj": '<Project><ProjectReference Include="unreal.vcxproj"/></Project>',
        "build/nested/unreal.vcxproj": '<Project><ProjectReference Include="models.vcxproj"/></Project>',
    }
    findings = architecture(files, architecture_policy())
    assert {item.rule for item in findings} == {
        Rule.INCLUDE,
        Rule.REFERENCE,
        Rule.PRIVATE,
        Rule.ESCAPE,
        Rule.UNRESOLVED,
        Rule.INCLUDE_CYCLE,
        Rule.PROJECT_CYCLE,
        Rule.OS,
        Rule.PROVIDER,
    }
    assert any(item.rule == Rule.OS and item.line == 2 for item in findings)


@pytest.mark.parametrize(
    ("operand", "rule"),
    [
        ("<Models/fact.hpp>", Rule.UNRESOLVED),
        ("<phantom/fact.hpp>", Rule.UNRESOLVED),
        ("<models/fact.hpp>", Rule.INCLUDE),
        ('"models/fact.hpp"', Rule.UNRESOLVED),
        ('"../models/private/hidden.hpp"', Rule.ESCAPE),
        ('"hidden.hpp"', Rule.PRIVATE),
    ],
)
def test_include_resolution_uses_direct_edges_and_exact_keys(operand, rule):
    files = {
        "build/native-include-edges.props": (
            '<Project><NativeIncludeEdge Include="application" Owner="cli" />'
            '<NativeIncludeEdge Include="models" Owner="application" Public="true" />'
            "</Project>"
        ),
        "src/cli/private/entry.cpp": f"#include {operand}\n",
        "src/application/public/report.hpp": "#include <models/fact.hpp>\n",
        "src/models/public/fact.hpp": "",
        "src/models/private/hidden.hpp": "",
    }
    findings = architecture(files, architecture_policy())
    assert [(item.rule, item.path) for item in findings] == [
        (rule, "src/cli/private/entry.cpp")
    ]


@pytest.mark.parametrize(
    ("consumer", "operand", "issue"),
    [
        ("tests/artifacts_test/private/zip_test.cpp", f"<{FIXTURE}>", None),
        ("tests/directory_test/private/publication_fixture.hpp", f"<{FIXTURE}>", None),
        ("tests/http_test/private/delivery_test.cpp", f"<{FIXTURE}>", None),
        ("tests/workflow_test/private/planning_test.cpp", f"<{FIXTURE}>", Rule.PRIVATE),
        ("src/artifacts_test/private/entry.cpp", f"<{FIXTURE}>", Rule.PRIVATE),
        ("tests/artifacts_test/support/helper.hpp", f"<{FIXTURE}>", Rule.PRIVATE),
        ("tests/artifacts_test/private/zip_test.cpp", f'"{FIXTURE}"', Rule.UNRESOLVED),
        (
            "tests/artifacts_test/private/zip_test.cpp",
            f"<{FIXTURE.upper()}>",
            Rule.UNRESOLVED,
        ),
    ],
)
def test_archive_support_requires_its_canonical_key_and_authorized_test(
    consumer, operand, issue
):
    archive, _ = TEST_ACCESS[FIXTURE]
    findings = []
    inventory = IncludeInventory({}, {archive}, findings)
    assert not findings
    assert inventory.resolve(consumer, operand) == (None if issue else archive, issue)


def test_unregistered_public_and_test_support_headers_are_rejected():
    exported = "src/models/public/supplement.hpp"
    support = "tests/directory_test/support/fake_fixture.hpp"
    files = {
        "build/native-inventory.props": "<Project />",
        exported: "",
        support: "",
    }
    findings = architecture(files, architecture_policy())
    assert {(item.rule, item.path) for item in findings} == {
        (Rule.VISIBILITY, exported),
        (Rule.VISIBILITY, support),
    }


def test_archive_membership_keeps_provider_out_of_unreal():
    files = {
        "build/native-inventory.props": (
            '<Project><ItemGroup><NativeSource Include="../src/unreal/private/perforce_source.cpp" '
            'Owner="unreal" /></ItemGroup></Project>'
        ),
        "build/unreal.vcxproj": "<Project />",
        "src/unreal/private/perforce_source.cpp": "",
    }
    assert [item.rule for item in architecture(files, architecture_policy())] == [
        Rule.ARCHIVE
    ]


@pytest.mark.parametrize(
    ("host", "inventory_path", "registered_owner", "permitted"),
    [
        ("windows-x64", True, "provisioning", True),
        ("posix", True, "provisioning", False),
        ("windows-x64", False, "provisioning", False),
        ("windows-x64", True, "unreal", False),
    ],
)
def test_native_provisioning_effect_requires_verified_private_windows_membership(
    host, inventory_path, registered_owner, permitted
):
    unit = "src/provisioning/private/installer_windows.cpp"
    files = {
        unit: "#include <windows.h>\nHANDLE installer;\n",
        "build/provisioning.vcxproj": "<Project />",
        "build/unreal.vcxproj": "<Project />",
        "build/native-inventory.props": (
            f'<Project><NativeSource Include="../{unit}" Owner="{registered_owner}" '
            f'Host="{host}" Reason="Owns installer launch" /></Project>'
            if inventory_path
            else "<Project />"
        ),
    }
    assert (
        any(f.rule == Rule.OS for f in architecture(files, architecture_policy()))
        != permitted
    )


def test_mixed_host_provisioning_cannot_include_the_native_security_backend():
    header = "src/provisioning/private/machine_security_windows.hpp"
    files = {
        header: "#include <windows.h>\n",
        "src/provisioning/private/preparation_preview.cpp": '#include "machine_security_windows.hpp"\n',
        "build/provisioning.vcxproj": "<Project />",
        "build/native-inventory.props": (
            f'<Project><NativeHeader Include="../{header}" Owner="provisioning" '
            'Host="windows-x64" Reason="Owns native ACL checks" /></Project>'
        ),
    }
    assert [(f.rule, f.path) for f in architecture(files, architecture_policy())] == [
        (Rule.OS, "src/provisioning/private/preparation_preview.cpp")
    ]


def test_linked_contract_archive_cannot_refer_back_to_implementation():
    files = {
        "build/workflow.vcxproj": '<Project><ProjectReference Include="environment_contracts.vcxproj"/></Project>',
        "build/environment_contracts.vcxproj": '<Project><ProjectReference Include="environment.vcxproj"/></Project>',
        "build/environment.vcxproj": "<Project />",
    }
    assert [(f.rule, f.path) for f in architecture(files, architecture_policy())] == [
        (Rule.REFERENCE, "build/environment_contracts.vcxproj")
    ]


def test_candidate_cannot_replace_unrelated_debt_or_reintroduce_a_retired_key():
    original = Finding(Rule.FILE, "src/old.cpp", 1, "file", 601)
    replacement = Finding(Rule.FILE, "src/new.cpp", 1, "file", 601)
    old = {original.key: {"value": 601}}
    new = {replacement.key: {"value": 601}}
    assert compare([replacement], old, new, {}, False) == [
        (Disposition.NEW, replacement.key)
    ]
    assert compare([original], {}, old, {}, False) == [(Disposition.NEW, original.key)]


def test_decrease_must_be_recorded_and_increase_cannot_be_regenerated():
    large = Finding(Rule.FILE, "src/old.cpp", 1, "file", 605)
    smaller = Finding(Rule.FILE, large.path, 1, "file", 602)
    base = {large.key: {"value": large.value}}
    decreased = {smaller.key: {"value": smaller.value}}
    assert compare([smaller], base, decreased, {}, False) == []
    assert compare([smaller], base, base, {}, False) == [(Disposition.STALE, large.key)]
    assert compare([large], decreased, base, {}, False) == [
        (Disposition.INCREASED, large.key)
    ]
    assert compare([], decreased, {}, {}, True) == []
    assert compare([smaller], decreased, decreased, {}, True) == [
        (Disposition.RELEASE, smaller.key)
    ]


def test_expired_exception_fails_and_reviewed_exception_has_a_cap():
    current = date(2026, 12, 19)
    finding = Finding(Rule.FILE, "src/exception.cpp", 1, "file", 601)
    active = {finding.key: {"expires": "2026-12-19", "value": 601}}
    expired = {finding.key: {"expires": "2026-12-18", "value": 601}}
    assert compare([finding], {}, {}, active, False, current) == []
    assert compare(
        [finding], {}, {finding.key: {"value": 601}}, expired, False, current
    ) == [(Disposition.NEW, finding.key)]
    assert list(approval_issues(expired, expired, {}, {}, current, False)) == [
        (Disposition.EXPIRED, finding.key)
    ]
    assert list(approval_issues(active, active, {finding.key}, {}, current, False)) == [
        (Disposition.USED, finding.key)
    ]
    assert list(approval_issues(active, active, {}, {}, current, True)) == [
        (Disposition.RELEASE, finding.key)
    ]


def test_unix_link_and_msbuild_private_include_directory():
    files = {
        "build/native-inventory.props": (
            '<Project><ItemGroup><NativeEdge Include="workflow.vcxproj" '
            'Owner="darkhephy"/></ItemGroup></Project>'
        ),
        "build/darkhephy.vcxproj": "<Project />",
        "build/workflow.vcxproj": "<Project />",
        "src/workflow/private/planning.cpp": "",
        "build/nested/models.vcxproj": (
            "<Project><ItemDefinitionGroup><ClCompile>"
            "<AdditionalIncludeDirectories>../../src/unreal/private;"
            "%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>"
            "</ClCompile></ItemDefinitionGroup></Project>"
        ),
    }
    assert {item.rule for item in architecture(files, architecture_policy())} == {
        Rule.VISIBILITY,
        Rule.REFERENCE,
    }


def test_shared_msbuild_properties_reject_global_include_roots():
    files = {
        "build/native-common.props": (
            "<Project><ItemDefinitionGroup><ClCompile>"
            "<AdditionalIncludeDirectories>../src/models/public;"
            "../src/models/private;%(AdditionalIncludeDirectories)"
            "</AdditionalIncludeDirectories></ClCompile></ItemDefinitionGroup></Project>"
        )
    }
    findings = architecture(files, architecture_policy())
    assert [(finding.rule, finding.subject) for finding in findings] == [
        (Rule.VISIBILITY, "../src/models/public"),
        (Rule.VISIBILITY, "../src/models/private"),
    ]


def test_exception_requires_review_metadata():
    key = Finding(Rule.FILE, "src/exception.cpp", 1, "file", 601).key
    entry = {
        "line": 1,
        "value": 601,
        "reason": "fixture",
        "owner": "test",
        "task": "QA-03",
        "reviewer": "test-reviewer",
        "expires": "2026-12-31",
        "review": "pending",
    }
    with pytest.raises(ValueError, match="review permalink"):
        validate_register({key: entry}, exceptions=True)

    entry["review"] = "https://github.com/ocarizr/dark-hephy/pull/1#pullrequestreview-2"
    validate_register({key: entry}, exceptions=True)


def test_groovy_closure_counts_control_in_its_own_body():
    source = "pipeline {\n if (ready) {\n echo 'yes'\n }\n}\n"
    _, functions, _ = analyze("examples/ci/jenkins/Jenkinsfile", source)
    assert [(item.complexity, item.nesting) for item in functions] == [(2, 1)]
