"""Local Perforce qualification with disposable private, synthetic inputs."""

import hashlib
import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path
from uuid import uuid4

import pytest

from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from python.provisioning.perforce_engine_import import REVISION, SCHEMA, inventory


def tree_row(path, mode="100644"):
    return (f"{mode} blob {'a' * 40} 12\tEngine/{path}\0").encode()


def test_import_tree_has_a_stable_allowlist_and_reports_review_paths():
    blobs, exclusions = inventory(
        tree_row("Source/B.cpp")
        + tree_row("Build/Script.sh", "100755")
        + tree_row("Source/Unsupported@Name.txt")
        + tree_row("DerivedDataCache/Artifact.txt")
        + tree_row("Source/Developer/DerivedDataCache/DerivedDataCache.Build.cs")
    )
    assert [(blob.path, blob.mode) for blob in blobs] == [
        ("Build/Script.sh", "100755"),
        ("Source/B.cpp", "100644"),
        ("Source/Developer/DerivedDataCache/DerivedDataCache.Build.cs", "100644"),
    ]
    assert set(exclusions) == {
        "Source/Unsupported@Name.txt",
        "DerivedDataCache/Artifact.txt",
    }


def test_import_rejects_case_aliases_and_symlinks():
    with pytest.raises(ValueError, match="case aliases"):
        inventory(tree_row("Source/A.cpp") + tree_row("source/B.cpp"))

    with pytest.raises(ValueError, match="file mode"):
        inventory(tree_row("Source/A.cpp", "120000"))


def vendor_binaries():
    require_request(
        os.environ.get("DARKHEPHY_TEST_P4_BIN"), "Set DARKHEPHY_TEST_P4_BIN to opt in"
    )
    require(sys.platform == "win32", "The P4 fixture qualification requires Windows")
    vendor = require_path(
        "DARKHEPHY_TEST_P4_BIN",
        "the verified P4 CLI and server directory",
        directory=True,
    )
    p4 = vendor / "p4.exe"
    p4d = vendor / "p4d.exe"
    require(p4.is_file() and p4d.is_file(), f"Provide p4.exe and p4d.exe in {vendor}")

    return p4, p4d


def wait_for_fixture_server(daemon, port):
    for _ in range(100):
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                break
        except OSError:
            if daemon.poll() is not None:
                pytest.fail("Disposable P4D exited on startup")

        time.sleep(0.1)
    else:
        pytest.fail("Disposable P4D did not start on loopback")


@pytest.fixture
def server(tmp_path):
    p4, p4d = vendor_binaries()
    require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    db = tmp_path / "db"
    db.mkdir()
    workspace = tmp_path / "workspace"
    workspace.mkdir()
    env = {
        key: value
        for key, value in os.environ.items()
        if not key.startswith(("P4", "DARKHEPHY_P4_", "DARKHEPHY_SOURCE"))
    }
    env.update(
        P4USER="fixture",
        P4CLIENT="fixture-work",
        P4CONFIG=".darkhephy-unused-fixture-config",
        P4ENVIRO=str(tmp_path / "unused-p4-settings"),
        P4TICKETS=str(tmp_path / "tickets"),
    )
    password = f"Fixture-Aa1-{uuid4().hex}\n"

    def run(*args, form=None, check=True):
        try:
            result = subprocess.run(
                [p4, "-p", env["P4PORT"], *args],
                input=form,
                check=False,
                capture_output=True,
                text=True,
                cwd=tmp_path,
                env=env,
                timeout=10,
            )
        except subprocess.TimeoutExpired:
            pytest.fail(f"Disposable P4 fixture timed out in {args[0]}", pytrace=False)

        if check:
            assert result.returncode == 0, (args, result.stderr)

        return result

    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]

    env["P4PORT"] = f"127.0.0.1:{port}"
    with subprocess.Popen(
        [p4d, "-r", db, "-p", f"tcp4:{env['P4PORT']}"],
        cwd=tmp_path,
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    ) as daemon:
        try:
            wait_for_fixture_server(daemon, port)
            run("info")
            run(
                "user",
                "-i",
                form="User: fixture\nEmail: fixture@example.invalid\nFullName: Fixture Operator\n",
            )
            run("passwd", form=password * 2)
            run("login", form=password)
            run(
                "protect",
                "-i",
                form="Protections:\n\tsuper user fixture 127.0.0.1 //...\n",
            )
            run(
                "depot",
                "-i",
                form="Depot: Fixture\nType: stream\nStreamDepth: //Fixture/1\nMap: Fixture/...\n",
            )
            for stream in ("Main", "Binaries"):
                run(
                    "stream",
                    "-i",
                    form=(
                        f"Stream: //Fixture/{stream}\nOwner: fixture\nName: {stream}\n"
                        "Parent: none\nType: mainline\nParentView: noinherit\nPaths:\n\tshare ...\n"
                    ),
                )

            run(
                "client",
                "-i",
                form=f"Client: fixture-work\nRoot: {workspace}\nStream: //Fixture/Main\n",
            )
            yield workspace, env, run, p4
        finally:
            daemon.terminate()


def verify_initial_import(
    report, env, workspace, tmp_path, engine_paths, imported_change, expected_project
):
    project_change = expected_project["changelist"]
    unsigned = report()
    assert unsigned["project_source"] == expected_project
    assert unsigned["engine_lifecycle"]["changelist"] == 0
    assert "source_revision" not in unsigned["engine_lifecycle"]
    manifest = tmp_path / "engine-import.tsv"
    content = f"{SCHEMA}\n{REVISION}\n{env['P4PORT']}\n//Fixture/Main/Engine/\n{imported_change}\n"
    for relative, payload in sorted(engine_paths.items()):
        content += f"{hashlib.sha256(payload).hexdigest()}\t-\t{relative}\n"

    manifest.write_bytes(content.encode())
    pin = hashlib.sha256(manifest.read_bytes()).hexdigest()
    env.update(DARKHEPHY_P4_IMPORT=str(manifest), DARKHEPHY_P4_IMPORT_SHA256=pin)
    signed = report("doctor")
    assert signed["engine_lifecycle"].get("source_revision") == REVISION, signed[
        "engine_lifecycle"
    ]["blockers"]
    assert signed["engine_lifecycle"]["import_changelist"] == imported_change
    assert signed["engine_lifecycle"]["attestation_sha256"] == pin
    assert not (workspace / ".git").exists()
    assert f"test-{project_change}-{project_change}" in json.dumps(
        report(pipeline="named")
    )

    manifest.write_bytes(manifest.read_bytes() + b"tamper\n")
    assert "source_revision" not in report()["engine_lifecycle"]
    manifest.write_bytes(content.encode())

    self_asserted = workspace / "self-asserted.tsv"
    self_asserted.write_bytes(manifest.read_bytes())
    env["DARKHEPHY_P4_IMPORT"] = str(self_asserted)
    assert "source_revision" not in report()["engine_lifecycle"]
    env["DARKHEPHY_P4_IMPORT"] = str(manifest)
    self_asserted.unlink()

    return manifest


def verify_project_source(
    p4, latest, report, invoke, env, game, descriptor, imported_change, expected_project
):
    project_change = expected_project["changelist"]
    code = expected_project["code_changelist"]
    project_scope = "//Fixture/Main/Game/..."
    p4("edit", str(descriptor))
    descriptor.write_bytes(b'{"FileVersion":3}\n')
    p4("submit", "-d", "Newer code revision of the same file")
    newer_code = latest(project_scope)
    assert newer_code > imported_change
    assert report()["project_source"]["code_changelist"] == newer_code

    p4("sync", f"//fixture-work/Game/...@{project_change}")
    assert report()["project_source"] == expected_project
    p4("sync", f"//fixture-work/Game/...@{code}")
    earlier = report()
    assert earlier["project_source"]["changelist"] == code
    assert earlier["project_source"]["code_changelist"] == code
    p4("sync", f"//fixture-work/Game/...@{project_change}")

    git_marker = game / ".git"
    git_marker.mkdir()
    (git_marker / "HEAD").write_text("a" * 40 + "\n", encoding="ascii")
    env.pop("DARKHEPHY_SOURCE")
    assert "Both Git and Perforce were detected" in invoke().stderr
    env["DARKHEPHY_SOURCE"] = "perforce"
    (git_marker / "HEAD").unlink()
    git_marker.rmdir()

    extra = game / "Untracked.txt"
    extra.write_bytes(b"untracked")
    assert report()["project_source"]["state"] == "modified"
    assert invoke(pipeline="named").returncode == 2
    extra.unlink()

    p4("edit", str(descriptor))
    assert report()["project_source"]["state"] == "modified"
    p4("revert", str(descriptor))
    descriptor.chmod(0o600)
    original_stat = descriptor.stat()
    original_bytes = descriptor.read_bytes()
    replacement = original_bytes.replace(b'"FileVersion":3', b'"FileVersion":4')
    assert replacement != original_bytes and len(replacement) == len(original_bytes)
    descriptor.write_bytes(replacement)
    os.utime(descriptor, ns=(original_stat.st_atime_ns, original_stat.st_mtime_ns))
    outside_edit = report()["project_source"]
    assert outside_edit["state"] == "modified", outside_edit
    p4("sync", "-f", str(descriptor))

    missing = game / "Map.umap"
    missing.chmod(0o600)
    missing.unlink()
    assert report()["project_source"]["state"] == "modified"
    p4("sync", "//fixture-work/Game/Map.umap#none")
    env["DARKHEPHY_P4_PROJECT_CHANGE"] = str(project_change)
    assert report()["project_source"]["state"] == "inconsistent"
    env.pop("DARKHEPHY_P4_PROJECT_CHANGE")
    p4("sync", "//fixture-work/Game/...")

    return newer_code


def verify_editor_source(
    p4, latest, report, invoke, workspace, game, runtime, newer_code, imported_change
):
    project_scope = "//Fixture/Main/Game/..."

    def editor_bundle():
        return report(pipeline="artists")["steps"][-1]["editor_bundle"]

    original = editor_bundle()
    assert original["stream_changelist"] == newer_code
    assert original["code_changelist"] == newer_code
    assert original["filename"] == "Editor.zip"

    texture = game / "Texture.uasset"
    texture.write_bytes(b"Blueprint and texture update")
    p4("add", "-t", "binary", str(texture))
    p4("submit", "-d", "Content-only update")
    assert editor_bundle()["code_changelist"] == newer_code

    config = game / "Build" / "UnrealGameSync.ini"
    config.parent.mkdir()
    config.write_text(
        "[Options]\nUseFastModularVersioningV2=1\n"
        "[//Fixture/Main/Game/Game.uproject]\nZippedBinariesPath=//Fixture/Binaries/Editor.zip\n",
        encoding="utf-8",
    )
    p4("add", "-t", "binary", str(config))
    p4("submit", "-d", "Configure archive discovery")
    assert editor_bundle()["code_changelist"] == newer_code

    p4("edit", str(runtime))
    runtime.write_text("// Changed runtime module\n", encoding="utf-8")
    p4("submit", "-d", "Game runtime C++")
    runtime_code = latest(project_scope)
    assert editor_bundle()["code_changelist"] == runtime_code

    tools = workspace / "Tools"
    tools.mkdir()
    helper = tools / "EditorTool.cs"
    helper.write_text("// Build tool\n", encoding="utf-8")
    p4("add", "-t", "binary", str(helper))
    p4("submit", "-d", "Stream-wide editor tool")
    assert editor_bundle()["code_changelist"] == latest("//Fixture/Main/...")
    assert editor_bundle()["filename"] == original["filename"]

    p4("sync", f"//fixture-work/...@{imported_change}")
    older = editor_bundle()
    assert older["stream_changelist"] == imported_change
    assert older["code_changelist"] == imported_change
    assert older["filename"] == original["filename"]
    p4("sync", "//fixture-work/Tools/...")
    mixed = invoke(pipeline="artists")
    assert mixed.returncode == 3
    assert "complete, clean submitted stream snapshot" in mixed.stderr
    p4("sync", f"//fixture-work/...@{imported_change}")

    return editor_bundle


def verify_supplemental_import(
    p4,
    latest,
    report,
    invoke,
    editor_bundle,
    workspace,
    env,
    manifest,
    engine_paths,
    imported_change,
):
    p4("sync", "//fixture-work/...")
    supplement = "Source/Developer/DerivedDataCache/DerivedDataCache.Build.cs"
    supplement_bytes = b"// Restored pinned code\n"
    restored = workspace / "Engine" / supplement
    restored.parent.mkdir(parents=True)
    restored.write_bytes(supplement_bytes)
    p4("add", "-t", "binary", str(restored))
    p4("submit", "-d", "Additional pinned Engine source")
    restored_change = latest("//Fixture/Main/Engine/...")
    assert "source_revision" not in report()["engine_lifecycle"]

    def bind_import(bytes_):
        manifest.write_bytes(bytes_)
        env["DARKHEPHY_P4_IMPORT_SHA256"] = hashlib.sha256(bytes_).hexdigest()

    combined = (
        f"darkhephy-engine-import-v2\n{REVISION}\n{env['P4PORT']}\n"
        f"//Fixture/Main/Engine/\n{restored_change}\n"
    )
    for relative, payload in sorted(
        (engine_paths | {supplement: supplement_bytes}).items()
    ):
        change = restored_change if relative == supplement else imported_change
        combined += f"{hashlib.sha256(payload).hexdigest()}\t-\t{change}\t{relative}\n"

    bind_import(combined.encode())
    assert report()["engine_lifecycle"]["import_changelist"] == restored_change
    assert editor_bundle()["code_changelist"] == restored_change
    default_recipe = report(pipeline="default_artists")
    assert default_recipe["engine_lifecycle"]["source_revision"] == REVISION
    assert default_recipe["engine_lifecycle"]["import_changelist"] == restored_change
    assert "has no source recipe" not in json.dumps(default_recipe)
    bind_import(
        combined.replace(f"\t{imported_change}\t", f"\t{restored_change}\t").encode()
    )
    assert "source_revision" not in report()["engine_lifecycle"]
    bind_import(combined.encode())

    tampered = (
        workspace / "Engine/Source/Programs/UnrealBuildTool/UnrealBuildTool.csproj"
    )
    untracked_engine = restored.parent / "Untracked.cpp"
    untracked_engine.write_bytes(b"// Unknown engine input\n")
    assert invoke(pipeline="artists").returncode == 3
    untracked_engine.unlink()

    tampered.chmod(0o600)
    tampered.write_bytes(b"<Project><!-- changed --></Project>")
    assert "source_revision" not in report()["engine_lifecycle"]
    rejected = invoke(pipeline="artists")
    assert rejected.returncode == 3
    assert "local content differs from attested evidence" in rejected.stderr


def submitted_source_fixture(workspace, env, p4, tmp_path):
    game = workspace / "Game"
    game.mkdir()
    descriptor = game / "Game.uproject"
    descriptor.write_bytes(b'{"FileVersion":3,"Description":"Initial revision"}\n')
    source = game / "Source"
    source.mkdir()
    for name, role in (("Game", "Game"), ("GameEditor", "Editor")):
        (source / f"{name}.Target.cs").write_text(
            f"using UnrealBuildTool; public class {name}Target : TargetRules "
            f"{{ public {name}Target(TargetInfo Target) : base(Target) "
            f"{{ Type = TargetType.{role}; }} }}\n",
            encoding="utf-8",
        )

    runtime = source / "Game.cpp"
    runtime.write_text("// Initial runtime module\n", encoding="utf-8")
    p4("add", "-t", "binary", "//fixture-work/Game/...")
    p4("submit", "-d", "Initial code")

    def latest(scope):
        output = p4("-ztag", "-Mj", "changes", "-s", "submitted", "-m", "1", scope)
        return int(json.loads(output.stdout)["change"])

    project_scope = "//Fixture/Main/Game/..."
    code = latest(project_scope)
    content = game / "Map.umap"
    content.write_bytes(b"map")
    p4("add", "-t", "binary", str(content))
    p4("submit", "-d", "Content only")
    project_change = latest(project_scope)
    assert project_change > code

    engine_paths = {
        "Build/Build.version": b'{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}',
        "Source/Programs/UnrealBuildTool/UnrealBuildTool.csproj": b"<Project/>",
    }
    for relative, contents in engine_paths.items():
        path = workspace / "Engine" / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents)

    p4("add", "-t", "binary", "//fixture-work/Engine/...")
    p4("submit", "-d", "Synthetic engine import")
    imported_change = latest("//Fixture/Main/Engine/...")
    assert imported_change > project_change
    binaries = tmp_path / "binaries"
    binaries.mkdir()
    env["P4CLIENT"] = "fixture-binaries"
    p4(
        "client",
        "-i",
        form=f"Client: fixture-binaries\nRoot: {binaries}\nStream: //Fixture/Binaries\n",
    )
    archive = binaries / "Editor.zip"
    archive.write_bytes(b"synthetic archive")
    p4("add", "-t", "binary", str(archive))
    p4("submit", "-d", "Unrelated binary submission")
    assert latest("//Fixture/Binaries/...") > imported_change
    env["P4CLIENT"] = "fixture-work"
    expected_project = {
        "provider": "perforce",
        "state": "verified",
        "changelist": project_change,
        "code_changelist": code,
    }
    return (
        game,
        descriptor,
        runtime,
        latest,
        imported_change,
        engine_paths,
        expected_project,
    )


def source_command_fixture(binary, workspace, env, tmp_path):
    definition = tmp_path / "Build.dh"
    definition.write_text(
        'format 2\nengine unreal { project = "workspace/Game/Game.uproject" }\n'
        "environment inspection {}\n"
        "pipeline inspect { environment = @inspection validate }\n"
        "pipeline artists { environment = @inspection build { role = editor configuration = development } "
        'editor_bundle { format = ugs name = "Editor" } }\n'
        "pipeline default_artists { build { role = editor configuration = development } "
        'editor_bundle { format = ugs name = "Editor" } }\n'
        'pipeline named { environment = @inspection package { name = "test-${revision}-${changelist}" } }\n',
        encoding="utf-8",
    )

    def invoke(command="plan", pipeline="inspect"):
        return subprocess.run(
            [
                binary,
                command,
                pipeline,
                "--file",
                definition,
                "--engine",
                workspace,
                "--json",
            ],
            check=False,
            capture_output=True,
            text=True,
            cwd=tmp_path,
            env=env,
            timeout=40,
        )

    def report(command="plan", pipeline="inspect"):
        result = invoke(command, pipeline)
        assert result.returncode in (0, 3) and result.stdout, (
            result.stdout,
            result.stderr,
        )
        return json.loads(result.stdout)

    return invoke, report


def test_perforce_plan_and_engine_attestation(server, tmp_path):
    workspace, env, p4, executable = server
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve()
    env.update(
        DARKHEPHY_SOURCE="perforce",
        DARKHEPHY_P4_ROOT=str(workspace),
        DARKHEPHY_P4_EXE=str(executable),
    )
    (
        game,
        descriptor,
        runtime,
        latest,
        imported_change,
        engine_paths,
        expected_project,
    ) = submitted_source_fixture(workspace, env, p4, tmp_path)
    invoke, report = source_command_fixture(binary, workspace, env, tmp_path)
    manifest = verify_initial_import(
        report,
        env,
        workspace,
        tmp_path,
        engine_paths,
        imported_change,
        expected_project,
    )
    newer_code = verify_project_source(
        p4,
        latest,
        report,
        invoke,
        env,
        game,
        descriptor,
        imported_change,
        expected_project,
    )
    editor_bundle = verify_editor_source(
        p4,
        latest,
        report,
        invoke,
        workspace,
        game,
        runtime,
        newer_code,
        imported_change,
    )
    verify_supplemental_import(
        p4,
        latest,
        report,
        invoke,
        editor_bundle,
        workspace,
        env,
        manifest,
        engine_paths,
        imported_change,
    )
