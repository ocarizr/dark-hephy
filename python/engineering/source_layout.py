"""Check source naming and placement in the engineering quality gate."""

from pathlib import PurePosixPath
import re

from python.engineering.metrics import CPP_SUFFIXES, GRAMMARS
from python.engineering.policy import Finding, Rule


SNAKE_CASE = re.compile(r"[a-z][a-z0-9]*(?:_[a-z0-9]+)*")
SOURCE_SUFFIXES = set(GRAMMARS) | {".py", ".ps1", ".psm1", ".dh"}
PYTHON_SUFFIXES = {".py", ".ps1", ".psm1", ".bash", ".sh", ".json"}
NATIVE_HEADERS = {".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp"}
FRAMEWORK_FILES = {"__init__.py", "__main__.py", "conftest.py"}
ROOT_CONFIG = {"python/pytest.ini"}
EVIDENCE_FILES = {
    "python/tests/characterization/directory-receipt-win32.json",
    "python/tests/characterization/environment-win32.json",
    "python/tests/characterization/execution-win32.json",
}
SYNTHETIC_ENGINE_FILES = {
    "tests/synthetic_engine_test/private/synthetic_engine.cpp",
    "tests/synthetic_engine_test/private/synthetic_engine.hpp",
}
# CPP-01 retained these module identities for test discovery and existing selectors.
RETAINED_SUITE_NAMES = {
    "python/tests/build_checks": {"test_build_parity.py"},
    "python/tests/characterization": {
        "test_characterization.py",
        "test_characterization_performance.py",
    },
    "python/tests/cli": {
        f"test_cli_{name}.py"
        for name in (
            "build_bindings content_policy directory_binding entry environment_execution "
            "environment_language environment_planning installer language managed_source_install "
            "package_naming plan store_grants target_discovery typed_parameters unreal_binding "
            "unreal_build unreal_execution unreal_packages unreal_readiness unreal_source_readiness variables"
        ).split()
    },
    "python/tests/engineering_checks": {"test_engineering_quality.py"},
    "python/tests/release_checks": {"test_release.py", "test_release_packages.py"},
    "python/tests/unreal_qualification_checks": {
        f"test_unreal_{name}.py"
        for name in (
            "container_qualification content_qualification environment_cli launcher lyra "
            "package_evidence qualification_fixture scene_cli source_build source_package strict_qualification"
        ).split()
    },
}
QUALIFIED_SUPPORT_NAMES = {
    "python/tests/qualification_support/qualification_prerequisites.py",
    "python/tests/qualification_support/qualification_publication_evidence.py",
}


def path_collisions(files):
    spellings = {}
    for path in sorted(files):
        item = PurePosixPath(path)
        for entry in (item, *item.parents[:-1]):
            exact = entry.as_posix()
            folded = exact.casefold()
            previous = spellings.setdefault(folded, exact)
            if exact != previous:
                yield Finding(
                    Rule.PATH_COLLISION, path, 1, f"{exact} conflicts with {previous}"
                )
                break

            if entry != item and exact in files:
                yield Finding(Rule.PATH_COLLISION, path, 1, f"{exact} is also a file")
                break


def placement_issue(item, policy):
    area, *parts = item.parts
    if not parts:
        if item.suffix in SOURCE_SUFFIXES or item.name == "Jenkinsfile":
            return "place source in its owning directory"

        return None

    if area in {"src", "tests"}:
        return native_placement(item, parts, policy)

    if area == "python":
        if len(parts) < 2 or (parts[0] == "tests" and len(parts) < 3):
            return "use a Python purpose directory or owning test suite"

        if item.suffix not in PYTHON_SUFFIXES and item.name != "requirements.txt":
            return "use requirements.txt for dependencies in the owning directory"

    return None


def native_placement(item, parts, policy):
    area = item.parts[0]
    exposed = "public" if area == "src" else "support"
    if len(parts) < 3 or parts[1] not in {"private", exposed}:
        return f"use {area}/<project>/private or {area}/<project>/{exposed}"

    project, visibility, *_ = parts
    if (
        area == "tests"
        and project not in policy["test_subjects"]
        and not project.endswith("_test")
    ):
        return "use an owning MSTest project or registered fixture"

    suffixes = NATIVE_HEADERS if visibility == exposed else CPP_SUFFIXES
    if item.suffix not in suffixes:
        return f"use {'native headers' if visibility == exposed else 'native code'} in {visibility}"

    return None


def owning_prefixes(item):
    area, owner, *_ = item.parts
    if area == "src":
        project = owner
    elif area == "tests":
        project = owner.removesuffix("_test").removesuffix("_fixture")
    else:
        project = item.parent.name
        project = project.removesuffix("_checks").removesuffix("_support")
        prefixes = {project, project.removesuffix("_qualification")}
        if owner not in {"tests", "qualification"}:
            prefixes.add(owner)

        return prefixes

    return {project, "artifact"} if project == "artifacts" else {project}


def naming_issue(item):
    path = item.as_posix()
    if not all(SNAKE_CASE.fullmatch(part) for part in item.parts[1:-1]):
        return "use lowercase snake_case directories"

    if item.name in FRAMEWORK_FILES or path in EVIDENCE_FILES:
        return None

    if not SNAKE_CASE.fullmatch(item.stem):
        return "use a lowercase snake_case filename"

    if item.parts[0] == "python" and item.stem.endswith("_test"):
        return "start pytest modules with test_"

    if (
        item.name in RETAINED_SUITE_NAMES.get(item.parent.as_posix(), set())
        or path in SYNTHETIC_ENGINE_FILES | QUALIFIED_SUPPORT_NAMES
    ):
        return None

    stem = item.stem.removeprefix("test_")
    if any(stem.startswith(prefix + "_") for prefix in owning_prefixes(item)):
        return "name the responsibility without repeating its owner"

    return None


def source_layout(paths, policy):
    files = set(paths)
    yield from path_collisions(files)
    for path in sorted(files):
        if path in ROOT_CONFIG:
            continue

        item = PurePosixPath(path)
        issue = placement_issue(item, policy)
        if issue:
            yield Finding(Rule.SOURCE_LAYOUT, path, 1, issue)
        elif item.parts[0] in {"src", "tests", "python"}:
            issue = naming_issue(item)
            if issue:
                yield Finding(Rule.SOURCE_NAME, path, 1, issue)
