import hashlib
import json
import os
from pathlib import Path
import subprocess

import pytest
from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from python.provisioning.perforce_engine_import import REVISION, SCHEMA
from provisioning.test_perforce_source import server as server


@pytest.fixture
def binary():
    if os.name != "nt" or not os.environ.get("DARKHEPHY_BINARY"):
        pytest.skip("Requires the Windows native executable")

    return require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")


@pytest.fixture
def publication_worker(request):
    require_request(
        os.environ.get("DARKHEPHY_TEST_P4_BIN"), "Set DARKHEPHY_TEST_P4_BIN to opt in"
    )
    require(os.name == "nt", "The Perforce publication qualification requires Windows")
    runner = require_path("DARKHEPHY_TEST_VSTEST", "the native MSTest console")
    executable = require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    suite = executable.with_name("unreal_test.dll")
    require(suite.is_file(), f"Build the native MSTest suite at {suite}")
    return runner, suite, request.getfixturevalue("server")


def check(binary, tmp_path, text):
    definition = tmp_path / "publication.dh"
    definition.write_text(text, encoding="utf-8")
    return subprocess.run(
        [str(binary), "check", "--file", str(definition)],
        capture_output=True,
        text=True,
        check=False,
    )


EDITOR = """
format 2
engine unreal { project = "Game/Game.uproject" }
store artists { provider = perforce path = "//Binaries/Editor.zip" }
pipeline publish_editor {
    build { role = editor configuration = development }
    editor_bundle { format = ugs name = "Editor" }
    publish { to = @artists }
}
"""

UGS = """
format 2
store studio { provider = perforce path = "//Binaries/UGS" }
pipeline update_ugs {
    ugs_update { channel = preview }
    publish { to = @studio }
}
"""


@pytest.mark.parametrize("definition", [EDITOR, UGS])
def test_perforce_publication_definition(binary, tmp_path, definition):
    result = check(binary, tmp_path, definition)
    assert result.returncode == 0, result.stdout + result.stderr


@pytest.mark.parametrize(
    "definition",
    [
        EDITOR.replace("//Binaries/Editor.zip", "//Binaries/.../Editor.zip"),
        EDITOR.replace("//Binaries/Editor.zip", "//Binaries/Editor.zip#1"),
        EDITOR.replace('    editor_bundle { format = ugs name = "Editor" }', ""),
        UGS.replace("channel = preview", ""),
        UGS.replace("channel = preview", "channel = Release.zip"),
        UGS.replace("//Binaries/UGS", "//Binaries/UGS/Release.zip"),
    ],
)
def test_perforce_publication_rejects_ambiguous_effects(binary, tmp_path, definition):
    result = check(binary, tmp_path, definition)
    assert result.returncode != 0


@pytest.mark.parametrize("modern", [False, True])
def test_ugs_config_cli_proposes_and_exclusively_writes(binary, tmp_path, modern):
    source = tmp_path / "UnrealGameSync.ini"
    original = b"; existing settings\r\n[Options]\r\nTheme=Dark\r\n"
    source.write_bytes(original)
    output = tmp_path / "proposed.ini"
    project = "//Depot/Game/Game.uproject"
    path = "//Binaries/Editor.zip"
    args = [
        str(binary),
        "ugs-config",
        "--depot-project",
        project,
        "--editor-archive",
        path,
        "--config",
        str(source),
        "--out",
        str(output),
    ]
    if modern:
        args.append("--modern")

    result = subprocess.run(args, capture_output=True, text=True, check=False)
    assert result.returncode == 0, result.stdout + result.stderr
    entry = (
        f'+Archives=(Name="Editor", Type="Editor", DepotPath="{path}")'
        if modern
        else f"ZippedBinariesPath={path}"
    )
    assert output.read_bytes() == original + f"[{project}]\r\n{entry}\r\n".encode()
    assert source.read_bytes() == original

    existing = output.read_bytes()
    repeated = subprocess.run(args, capture_output=True, text=True, check=False)
    assert repeated.returncode == 0, repeated.stdout + repeated.stderr
    assert output.read_bytes() == existing

    output.write_bytes(b"; independently edited\r\n")
    conflict = subprocess.run(args, capture_output=True, text=True, check=False)
    assert conflict.returncode != 0
    assert output.read_bytes() == b"; independently edited\r\n"

    args[args.index(path)] = "//Binaries/.../Editor.zip"
    rejected_output = tmp_path / "rejected.ini"
    args[args.index(str(output))] = str(rejected_output)
    rejected = subprocess.run(args, capture_output=True, text=True, check=False)
    assert rejected.returncode != 0
    assert not rejected_output.exists()


@pytest.mark.parametrize(
    ("receipt", "pin", "code", "diagnostic"),
    [
        (None, None, 3, "Cannot verify Perforce workspace paths"),
        (
            "relative.json",
            None,
            2,
            "Set both the UGS resume receipt and its independent SHA-256 pin",
        ),
        (
            None,
            "0" * 64,
            2,
            "Set both the UGS resume receipt and its independent SHA-256 pin",
        ),
        (
            "relative.json",
            "0" * 64,
            2,
            "UGS resume requires a bounded receipt outside the source and run roots",
        ),
        (
            "retained",
            "0" * 64,
            2,
            "UGS resume receipt differs from the independent operator SHA-256 pin",
        ),
    ],
)
def test_ugs_update_selects_resume_only_with_both_inputs(
    binary, tmp_path, monkeypatch, receipt, pin, code, diagnostic
):
    definition = tmp_path / "update.dh"
    definition.write_text(
        "format 2\npipeline update_ugs { ugs_update { channel = preview } }\n",
        encoding="utf-8",
    )
    engine = tmp_path / "EngineRoot"
    engine.mkdir()
    output = tmp_path / "run"
    retained = tmp_path / "retained.json"
    retained.write_bytes(b"{}")
    monkeypatch.setenv("DARKHEPHY_P4_ROOT", str(tmp_path / "missing-workspace"))
    for key, value in (
        (
            "DARKHEPHY_UGS_RESUME_RECEIPT",
            str(retained.resolve()) if receipt == "retained" else receipt,
        ),
        ("DARKHEPHY_UGS_RESUME_SHA256", pin),
    ):
        if value is None:
            monkeypatch.delenv(key, raising=False)
        else:
            monkeypatch.setenv(key, value)

    result = subprocess.run(
        [
            binary,
            "run",
            "update_ugs",
            "--file",
            definition,
            "--engine",
            engine,
            "--out",
            output,
        ],
        capture_output=True,
        text=True,
        timeout=15,
        check=False,
    )
    assert result.returncode == code, (result.stdout, result.stderr)
    assert result.stderr == f"{diagnostic}\n"
    assert result.stdout == ""
    # The fresh-build path creates its output before finding the absent source workspace.
    assert [path.name for path in output.iterdir()] == (
        ["step-1"] if receipt is None and pin is None else []
    )


def prepare_publisher(server, tmp_path, relative):
    workspace, env, p4, executable = server
    publisher = "fixture-publisher"
    client = "fixture-publisher-work"
    user_root = tmp_path / "publisher"
    user_root.mkdir()
    ticket_file = tmp_path / "publisher-tickets"
    ticket_file.touch()
    host = json.loads(p4("-ztag", "-Mj", "info").stdout)["clientHost"]
    source = workspace / "OnlySource.txt"
    source.write_bytes(b"read-only source fixture")
    p4("add", "-t", "binary", str(source))
    p4("submit", "-d", "Initialize synthetic source")
    limited = relative == "App/UnstableRelease.zip"
    stream = relative == "Editor.zip" or limited
    if not stream:
        p4("depot", "-i", form="Depot: Delivery\nType: local\nMap: Delivery/...\n")

    depot = f"//Fixture/Binaries/{relative}" if stream else f"//Delivery/{relative}"
    mapping = (
        "Stream: //Fixture/Binaries\n"
        if stream
        else f"View:\n\t{depot} //{client}/{Path(relative).name}\n"
    )
    if limited:
        mapping += f"LimitView:\n\t{depot}\n"

    extra_path = "//Fixture/Binaries/Editor.zip" if limited else ""

    def publication(level):
        p4(
            "protect",
            "-i",
            form=(
                "Protections:\n"
                "\tsuper user fixture * //...\n"
                f"\t{level} user {publisher} * {depot}\n"
                + (f"\twrite user {publisher} * {extra_path}\n" if extra_path else "")
            ),
        )

    p4(
        "user",
        "-f",
        "-i",
        form=f"User: {publisher}\nEmail: fixture@example.test\nFullName: Publisher\n",
    )
    publication("list")
    password = "Fixture-Standalone-Aa1\n"
    p4("passwd", publisher, form=password * 2)
    original_ticket_file = env["P4TICKETS"]
    env["P4TICKETS"] = str(ticket_file)
    try:
        replacement = "Fixture-Final-Aa2\n"
        p4("-u", publisher, "passwd", form=password + replacement * 2)
        p4("-u", publisher, "login", form=replacement)
    finally:
        env["P4TICKETS"] = original_ticket_file

    p4(
        "client",
        "-f",
        "-i",
        form=(
            f"Client: {client}\nOwner: {publisher}\nHost: {host}\nRoot: {user_root}\n"
            "Options: noallwrite noclobber nocompress locked nomodtime normdir\n"
            + mapping
        ),
    )

    process_env = {
        **env,
        "DARKHEPHY_TEST_P4_PUBLICATION_ROOT": str(tmp_path),
        "DARKHEPHY_P4_ROOT": str(workspace),
        "DARKHEPHY_P4_EXE": str(executable),
        "DARKHEPHY_P4_PUBLISH_ROOT": str(user_root),
        "DARKHEPHY_P4_PUBLISH_PATH": depot,
        "DARKHEPHY_P4_PUBLISH_PORT": env["P4PORT"],
        "DARKHEPHY_P4_PUBLISH_CLIENT": client,
        "DARKHEPHY_P4_PUBLISH_USER": publisher,
        "DARKHEPHY_P4_PUBLISH_TICKETS": str(ticket_file),
        "DARKHEPHY_P4_PUBLISH_ADDITIONAL_PATHS": "",
    }

    return process_env, publication


def verify_publisher_access(p4, env, process_env, relative, run_native):
    publisher = process_env["DARKHEPHY_P4_PUBLISH_USER"]
    depot = process_env["DARKHEPHY_P4_PUBLISH_PATH"]
    client = process_env["DARKHEPHY_P4_PUBLISH_CLIENT"]
    user_root = Path(process_env["DARKHEPHY_P4_PUBLISH_ROOT"])
    ticket_file = process_env["DARKHEPHY_P4_PUBLISH_TICKETS"]
    original_ticket_file = env["P4TICKETS"]
    env["P4TICKETS"] = str(ticket_file)
    try:
        assert p4("-u", publisher, "login", "-s").returncode == 0
        denied = p4(
            "-u", publisher, "print", "-q", "//Fixture/Main/OnlySource.txt", check=False
        )
        assert not denied.stdout
        assert (
            "access denied" in denied.stderr or "must refer to client" in denied.stderr
        )
        if relative == "Editor.zip":
            head = json.loads(
                p4("-u", publisher, "-ztag", "-Mj", "changes", "-m", "1", depot).stdout
            )
            prior = json.loads(
                p4(
                    "-u", publisher, "-ztag", "-Mj", "describe", "-s", head["change"]
                ).stdout
            )
            p4("-u", publisher, "-c", client, "edit", depot)
            (user_root / Path(relative).name).write_bytes(
                b"wrong archive bytes from disposable fixture"
            )
            p4(
                "-u",
                publisher,
                "-c",
                client,
                "submit",
                "-d",
                prior["desc"].strip(),
                depot,
            )
            run_native(DARKHEPHY_TEST_P4_TAMPERED="1")
    finally:
        env["P4TICKETS"] = original_ticket_file


@pytest.mark.parametrize(
    "relative", ["Editor.zip", "App/Release.zip", "App/UnstableRelease.zip"]
)
def test_native_perforce_publication(publication_worker, tmp_path, relative):
    runner, suite, server = publication_worker
    _, env, p4, _ = server
    process_env, publication = prepare_publisher(server, tmp_path, relative)
    depot = process_env["DARKHEPHY_P4_PUBLISH_PATH"]
    client = process_env["DARKHEPHY_P4_PUBLISH_CLIENT"]

    def run_native(**extra):
        native = subprocess.run(
            [
                runner,
                str(suite),
                "/Tests:PerforceArchivePublicationCommitsAndReusesRealServerRevisions",
                "/Logger:Console;Verbosity=detailed",
            ],
            cwd=tmp_path,
            env={**process_env, **extra},
            capture_output=True,
            text=True,
            timeout=120,
            check=False,
        )
        assert native.returncode == 0, native.stdout + native.stderr

    if relative == "Editor.zip":
        publication("open")
        run_native(DARKHEPHY_TEST_P4_FAIL_SUBMIT="1")
        pending = p4(
            "-ztag", "-Mj", "changes", "-s", "pending", "-c", client
        ).stdout.strip()
        assert json.loads(pending)["status"] == "pending"
        assert not p4(
            "-ztag", "-Mj", "changes", "-s", "submitted", depot
        ).stdout.strip()

    publication("write")
    run_native()
    for rev, name in [(1, "first"), (2, "next")]:
        downloaded = tmp_path / f"history-{rev}.zip"
        p4("print", "-q", "-o", str(downloaded), f"{depot}#{rev}")
        root = (
            tmp_path / "failed-attempt"
            if relative == "Editor.zip" and rev == 1
            else tmp_path
        )
        expected = root / name / "exports" / Path(relative).name
        assert downloaded.read_bytes() == expected.read_bytes()

    verify_publisher_access(p4, env, process_env, relative, run_native)


def test_ugs_studio_source_and_unrelated_changes(publication_worker, tmp_path):
    runner, suite, (workspace, env, p4, executable) = publication_worker

    def add(relative, contents):
        path = workspace / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents)
        p4("add", "-t", "binary", str(path))
        return path

    app = "Source/Programs/UnrealGameSync/UnrealGameSync/Program.cs"
    engine = {
        "Build/Build.version": b'{"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0}',
        app: b"// synthetic pinned main\n",
    }
    for relative, contents in engine.items():
        add(f"Engine/{relative}", contents)

    p4("submit", "-d", "Synthetic pinned Unreal import")

    def latest(scope):
        return int(
            json.loads(p4("-ztag", "-Mj", "changes", "-m", "1", scope).stdout)["change"]
        )

    build_change = latest("//Fixture/Main/Engine/...")
    attest = tmp_path / "engine-import.tsv"
    lines = [
        SCHEMA,
        REVISION,
        env["P4PORT"],
        "//Fixture/Main/Engine/",
        str(build_change),
        *(
            f"{hashlib.sha256(content).hexdigest()}\t-\t{relative}"
            for relative, content in sorted(engine.items())
        ),
    ]
    attest.write_bytes(("\n".join(lines) + "\n").encode())
    override = add("StudioUGS/UnrealGameSync/Program.cs", b"// reviewed studio v1\n")
    p4("submit", "-d", "Studio UGS v1")
    absolute_test = (
        Path(os.environ["DARKHEPHY_BINARY"]).resolve().with_name("unreal_test.dll")
    )

    def qualify(name, **extra):
        scratch = tmp_path / name
        pin = hashlib.sha256(
            f"{hashlib.sha256(override.read_bytes()).hexdigest()}\tUnrealGameSync/Program.cs\n".encode()
        ).hexdigest()
        result = subprocess.run(
            [
                runner,
                str(absolute_test),
                "/Tests:PerforceUgsApplicationSourceUsesOnlyReviewedStudioInputs",
            ],
            text=True,
            capture_output=True,
            check=False,
            env={
                **env,
                "DARKHEPHY_P4_ROOT": str(workspace),
                "DARKHEPHY_P4_EXE": str(executable),
                "DARKHEPHY_P4_IMPORT": str(attest),
                "DARKHEPHY_P4_IMPORT_SHA256": hashlib.sha256(
                    attest.read_bytes()
                ).hexdigest(),
                "DARKHEPHY_P4_UGS_SOURCE": "StudioUGS",
                "DARKHEPHY_P4_UGS_SOURCE_SHA256": pin,
                "DARKHEPHY_TEST_UGS_SOURCE_OUTPUT": str(scratch),
                **extra,
            },
            timeout=90,
        )
        assert result.returncode == 0, result.stdout + result.stderr
        if "DARKHEPHY_TEST_UGS_BAD_PIN" in extra:
            assert not scratch.exists()
            return None

        assert (scratch / "Engine" / app).read_bytes() == override.read_bytes()
        assert (workspace / "Engine" / app).read_bytes() == engine[app]
        return (scratch / "source-evidence.txt").read_text().splitlines()

    initial = qualify("initial")
    assert int(initial[0]) == latest("//Fixture/Main/StudioUGS/...")
    add("Game/Content/Map.umap", b"unrelated project content")
    p4("submit", "-d", "Unrelated project content")
    assert qualify("unrelated") == initial
    p4("edit", str(override))
    override.write_bytes(b"// reviewed studio v2\n")
    p4("submit", "-d", "Studio UGS v2")
    updated = qualify("updated")
    assert int(updated[0]) == latest("//Fixture/Main/StudioUGS/...")
    assert int(updated[0]) > int(initial[0]) and updated[1] != initial[1]
    assert updated[2] == initial[2]
    qualify(
        "bad-pin",
        DARKHEPHY_P4_UGS_SOURCE_SHA256="0" * 64,
        DARKHEPHY_TEST_UGS_BAD_PIN="1",
    )
