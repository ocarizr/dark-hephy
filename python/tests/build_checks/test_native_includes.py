"""Exercise the shared generator and audit the production header map."""

from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

import pytest

from native_inventory import ROOT, parse_inventory, public_key


def test_all_public_paths_and_keys_match_the_audit():
    audit = (ROOT / "docs/cpp-01-migration-inventory.md").read_text(encoding="utf-8")
    column = r"\x60(src/[^\x60]+)\x60<br>\x60([^\x60]+)\x60"
    rows = re.findall(rf"^\| {column} \| {column} \| {column}", audit, re.MULTILINE)
    assert len(rows) == 73
    assert all(
        len({value.casefold() for value in column}) == 73 for column in zip(*rows)
    )
    assert not (ROOT / "src/source_evidence/public/proof.hpp").exists()
    headers = {
        declaration.identity[3:]: public_key(declaration.identity)
        for declaration in parse_inventory(ROOT)
        if declaration.kind == "header" and declaration.detail == "true"
    }
    _, _, additions = audit.partition("## Exports added after CPP-04\n")
    added = dict(
        re.findall(rf"^\| {column} \|", additions.split("\n## ", 1)[0], re.MULTILINE)
    )
    assert added == {
        "src/result/public/result.hpp": "result/result.hpp",
        "src/application/public/publication_metadata.hpp": "application/publication_metadata.hpp",
    }
    migrated = {path: key for _, _, _, _, path, key in rows}
    assert migrated.keys().isdisjoint(added)
    assert headers == migrated | added
    assert len({key.casefold() for key in headers.values()}) == len(headers)
    assert all((ROOT / path).is_file() for path in headers)
    assert sum(intermediate != path for _, _, intermediate, _, path, _ in rows) == 28
    for old, old_key, intermediate, intermediate_key, path, _ in rows:
        assert old_key == f"darkhephy/{intermediate_key}"
        assert Path(old).name == Path(intermediate).name
        assert (ROOT / path).is_file()
        assert not (ROOT / old).exists()
        assert intermediate == path or not (ROOT / intermediate).exists()


@pytest.fixture
def include_project(tmp_path):
    if not shutil.which("dotnet"):
        pytest.skip("The shared MSBuild generator fixture requires a .NET SDK")

    checkout = tmp_path / "native include fixture"
    build = checkout / "build"
    build.mkdir(parents=True)
    for name in (
        "native-include-map.cs",
        "native-include-map.targets",
        "native-include-settings.props",
        "prepare-includes.proj",
    ):
        shutil.copyfile(ROOT / "build" / name, build / name)

    (build / "native-include-edges.props").write_text(
        """<Project><ItemGroup>
        <NativeIncludeEdge Include="producer" Owner="consumer" Scope="contracts" />
        <NativeIncludeEdge Include="facts" Owner="producer" Public="true" ContractPublic="true" />
        <NativeIncludeEdge Include="implementation" Owner="producer" />
        </ItemGroup></Project>""",
        encoding="utf-8",
    )
    for owner, name in (
        ("producer", "contracts/contract.hpp"),
        ("producer", "concrete.hpp"),
        ("facts", "fact.hpp"),
        ("implementation", "detail.hpp"),
    ):
        header = checkout / "src" / owner / "public" / name
        header.parent.mkdir(parents=True, exist_ok=True)
        header.write_text("#pragma once\n", encoding="utf-8")

    inventory = build / "native-inventory.props"
    inventory.write_text(
        """<Project><ItemGroup>
        <NativeTarget Include="producer" />
        <NativeTarget Include="consumer" />
        <NativeTarget Include="facts" />
        <NativeTarget Include="implementation" />
        <NativeHeader Include="../src/producer/public/contracts/contract.hpp" Owner="producer" Public="true" />
        <NativeHeader Include="../src/producer/public/concrete.hpp" Owner="producer" Public="true" />
        <NativeHeader Include="../src/facts/public/fact.hpp" Owner="facts" Public="true" />
        <NativeHeader Include="../src/implementation/public/detail.hpp" Owner="implementation" Public="true" />
        </ItemGroup></Project>""",
        encoding="utf-8",
    )
    return checkout, inventory


def prepare(checkout, *, host="linux", configuration="Debug", error=None):
    result = subprocess.run(
        [
            "dotnet",
            "msbuild",
            "build/prepare-includes.proj",
            "-nologo",
            f"-p:Host={host}",
            f"-p:Configuration={configuration}",
            "-p:NativeIncludeEntry=consumer",
            "-getItem:NativeIncludeView",
            "-t:PrepareNativeIncludes",
        ],
        cwd=checkout,
        env={
            **os.environ,
            # The standard Windows worker cannot write to the runner's profile.
            "DOTNET_CLI_HOME": str(checkout / ".dotnet-cli"),
            "DOTNET_NOLOGO": "1",
            "DOTNET_ADD_GLOBAL_TOOLS_TO_PATH": "0",
            "DOTNET_GENERATE_ASPNET_CERTIFICATE": "0",
        },
        capture_output=True,
        text=True,
        timeout=60,
    )
    if error:
        assert result.returncode and error in result.stdout + result.stderr
        return None

    assert result.returncode == 0, result.stdout + result.stderr
    (view,) = json.loads(result.stdout)["Items"]["NativeIncludeView"]
    return Path(view["Path"])


def test_publish_parallel_then_replace_membership(include_project):
    checkout, inventory = include_project
    with ThreadPoolExecutor(max_workers=2) as pool:
        roots = list(pool.map(prepare, (checkout, checkout)))

    root, peer = roots
    assert root == peer == prepare(checkout)
    assert {path.relative_to(root).as_posix() for path in root.rglob("*.hpp")} == {
        "producer/contracts/contract.hpp",
        "facts/fact.hpp",
    }
    contract = root / "producer/contracts/contract.hpp"
    relative = re.search(r'#include "(.*)"', contract.read_text(encoding="utf-8"))[1]
    assert (contract.parent / relative).resolve() == (
        checkout / "src/producer/public/contracts/contract.hpp"
    )

    physical = checkout / "src/facts/public/fact.hpp"
    physical.rename(physical.with_name("renamed.hpp"))
    inventory.write_text(
        inventory.read_text(encoding="utf-8").replace("fact.hpp", "renamed.hpp"),
        encoding="utf-8",
    )
    updated = prepare(checkout)
    assert updated != root
    assert not (updated / "facts/fact.hpp").exists()
    assert (updated / "facts/renamed.hpp").is_file()
    assert prepare(checkout, host="macos").parent.parent != updated.parent.parent
    assert (
        prepare(checkout, configuration="Release").parent.parent
        != updated.parent.parent
    )


@pytest.mark.parametrize("mutation", ["forge", "extra", "missing", "wrong-case"])
def test_invalid_include_view_fails_closed(include_project, mutation):
    checkout, inventory = include_project
    if mutation == "wrong-case":
        inventory.write_text(
            inventory.read_text(encoding="utf-8").replace(
                "/public/fact.hpp", "/public/Fact.hpp"
            ),
            encoding="utf-8",
        )
        prepare(checkout, error="Invalid native include mapping")
        return

    root = prepare(checkout)
    forwarder = root / "facts/fact.hpp"
    if mutation == "missing":
        forwarder.unlink()
        prepare(checkout, error="Incomplete native include view")
        return

    if mutation == "extra":
        forwarder = root / "facts/stale.hpp"

    forwarder.write_text('#include "unexpected.hpp"\n', encoding="utf-8")
    prepare(checkout, error="Unexpected native include forwarder")


def test_checkout_paths_are_rechecked_after_view_generation(include_project):
    checkout, _ = include_project
    prepare(checkout)
    public = checkout / "src/facts/public"
    renamed = public.with_name("ordinary")
    public.rename(renamed)
    wrong_case = public.with_name("Public")
    renamed.rename(wrong_case)
    prepare(checkout, error="Missing, wrong-case or redirected native path")
    wrong_case.rename(renamed)

    if os.name == "nt":
        subprocess.run(
            ["cmd", "/d", "/c", "mklink", "/J", str(public), str(renamed)],
            check=True,
            capture_output=True,
            timeout=10,
        )
    else:
        public.symlink_to(renamed, target_is_directory=True)

    prepare(checkout, error="Missing, wrong-case or redirected native path")
