"""Exercise source conventions on newly introduced paths."""

import pytest

from python.engineering.architecture import architecture_policy
from python.engineering.source_layout import source_layout


@pytest.mark.parametrize(
    ("path", "rule"),
    [
        ("lost.cpp", "source-layout"),
        ("src/lost.cpp", "source-layout"),
        ("src/models/helpers/stamp.hpp", "source-layout"),
        ("src/models/public/stamp.cpp", "source-layout"),
        ("tests/lost.hpp", "source-layout"),
        ("tests/workflow_test/public/plan.hpp", "source-layout"),
        ("tests/workflow_test/support/driver.cpp", "source-layout"),
        ("python/lost.py", "source-layout"),
        ("python/engineering/lost.txt", "source-layout"),
        ("python/tests/test_unsorted.py", "source-layout"),
        ("src/models/private/new-Stamp.hpp", "source-name"),
        ("src/models/private/NewGroup/stamp.hpp", "source-name"),
        ("src/models/private/models_stamp.hpp", "source-name"),
        ("tests/workflow_test/private/workflow_stamp_test.cpp", "source-name"),
        ("python/engineering/engineering_stamp.py", "source-name"),
        ("python/tests/cli/test_cli_new_command.py", "source-name"),
        ("python/tests/build_checks/contract_test.py", "source-name"),
        (
            "tests/synthetic_engine_test/private/synthetic_engine_extra.hpp",
            "source-name",
        ),
    ],
)
def test_rejects_misplaced_or_redundant_source(path, rule):
    findings = list(source_layout([path], architecture_policy()))
    assert any(item.rule == rule and item.path == path for item in findings)


@pytest.mark.parametrize(
    "paths",
    [
        ("build/Artifacts/one.txt", "build/artifacts/two.txt"),
        ("python/worker/helper.py", "python/worker/Helper.py"),
        ("build/example", "build/Example/config.xml"),
    ],
)
def test_rejects_case_aliased_paths_and_ancestors(paths):
    findings = list(source_layout(paths, architecture_policy()))
    assert any(item.rule == "path-collision" for item in findings)


def test_accepts_qualified_names_and_framework_paths():
    paths = [
        "src/unreal/private/source_package_expectations.cpp",
        "src/unreal/private/package_report_windows.cpp",
        "src/artifacts/private/archive_publication.cpp",
        "src/result/public/result.hpp",
        "tests/directory_test/private/artifact_archive_delivery_test.cpp",
        "tests/synthetic_engine_test/private/synthetic_engine.hpp",
        "tests/artifacts_test/support/archive_fixture.hpp",
        "python/tests/cli/test_cli_plan.py",
        "python/tests/cli/test_new_command.py",
        "python/tests/characterization/environment-win32.json",
        "python/tests/release_checks/test_notes.py",
        "python/worker/requirements.txt",
        "python/pytest.ini",
        "build/DarkHephy.natvis",
        ".github/scripts/run-windows-cli-tests.ps1",
        "fixtures/unreal/Example.Target.cs",
    ]
    assert not list(source_layout(paths, architecture_policy()))
