"""Directory worker qualification."""

from contextlib import ExitStack
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import pytest
from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from python.qualification.unreal.package_evidence import (
    write_json,
)
from qualification_support.qualification_publication_evidence import (
    committed_drop,
    qualification_share,
    sha256,
    source_digests,
)


def prepare_directory_workers(destination):
    mounted = destination == "mounted"
    if mounted:
        requested = os.environ.get("DARKHEPHY_QA_TEST_SHARE")
        hint = "Set DARKHEPHY_QA_TEST_SHARE for the mounted directory qualification"
    else:
        requested = os.environ.get("DARKHEPHY_QUALIFY_DIRECTORY") or (
            os.environ.get("DARKHEPHY_QUALIFY_VSTEST")
            and os.environ.get("DARKHEPHY_QUALIFICATION_OUT")
        )
        hint = "Set DARKHEPHY_QUALIFY_DIRECTORY for the local directory qualification"

    require_request(requested, hint)
    require(
        sys.platform == "win32", "The directory worker qualification requires Windows"
    )
    runner = require_path("DARKHEPHY_QUALIFY_VSTEST", "the native MSTest console")
    binary = require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    suite = binary.with_name("directory_test.dll")
    require(suite.is_file(), f"Build the native MSTest suite at {suite}")
    scratch = require_path(
        "DARKHEPHY_QUALIFICATION_OUT", "a disposable root", directory=True
    )
    share = qualification_share() if mounted else None
    work = Path(tempfile.mkdtemp(prefix="provider-", dir=scratch))
    target = (
        Path(tempfile.mkdtemp(prefix="darkhephy-qa-", dir=share)) if share else work
    )
    store = target / "qa"
    print(f"QA provider evidence at {work}, store at {store}", flush=True)
    file = work / "stage" / "artifact.pak"
    file.parent.mkdir()
    chunk = 1024 * 1024
    file.write_bytes(b"x" * (3 * chunk))
    staged = source_digests(file.parent)
    staging = store / ".darkhephy-staging-v1"
    return runner, suite, work, target, store, file, chunk, staged, staging


def start_worker(role, stack, work, runner, suite, target):
    control = work / role
    control.mkdir()
    log = stack.enter_context((control / "mstest.log").open("wb"))
    process = subprocess.Popen(
        [
            runner,
            str(suite),
            "/Tests:QualificationPublisherWorker",
            "/Platform:x64",
            f"/ResultsDirectory:{control}",
        ],
        env={
            **os.environ,
            "DARKHEPHY_TEST_PUBLISH_WORKER": str(control),
            "DARKHEPHY_TEST_PUBLISH_ROOT": str(target),
        },
        stdout=log,
        stderr=subprocess.STDOUT,
    )
    stack.callback(stop_worker, control, process)
    return control, process


def stop_worker(control, process):
    # Let the worker leave its checkpoint even if a parent assertion fails.
    (control / "release").mkdir(exist_ok=True)
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=10)


def wait_for_checkpoint(control, process):
    deadline = time.monotonic() + 60
    while not (control / "ready").is_dir():
        assert process.poll() is None, (control / "mstest.log").read_text(
            encoding="utf-8", errors="replace"
        )
        assert time.monotonic() < deadline, f"No checkpoint reached in {control.name}"
        time.sleep(0.05)


@pytest.mark.parametrize("destination", ["local", "mounted"])
def test_directory_store_interruption_and_competing_publishers(destination):
    runner, suite, work, target, store, file, chunk, staged, staging = (
        prepare_directory_workers(destination)
    )

    def private_copy():
        assert all(path.name.startswith(".") for path in store.iterdir())
        (private,) = [
            directory for directory in staging.iterdir() if directory.is_dir()
        ]
        return private

    def incomplete_copy():
        partial = private_copy()
        assert (partial / "files" / file.name).stat().st_size == chunk
        assert not (partial / "receipt.json").exists()
        return partial

    with ExitStack() as stack:
        interrupted, process = start_worker(
            "interrupt", stack, work, runner, suite, target
        )
        wait_for_checkpoint(interrupted, process)
        orphan = private_copy()
        (interrupted / "release").mkdir()
        interrupted_status = process.wait(timeout=60)
        assert interrupted_status != 0
        assert not (interrupted / "key").exists()
        assert incomplete_copy() == orphan
        (orphan / "interrupted.marker").touch()

        retry, publisher = start_worker("retry", stack, work, runner, suite, target)
        wait_for_checkpoint(retry, publisher)
        assert private_copy() == orphan
        assert not (orphan / "interrupted.marker").exists()
        identity = {
            "engine": "unreal",
            "role": "game",
            "configuration": "development",
            "platform": "windows",
            "architecture": "x64",
            "target": "Harbor",
            "engine_build": "fixture-engine-build",
        }
        prepared = committed_drop(
            staging, staged, "unreal-selected-scene-pak", identity
        )
        prepared_digests = source_digests(prepared)
        contender, competitor = start_worker(
            "contender", stack, work, runner, suite, target
        )
        wait_for_checkpoint(contender, competitor)
        assert private_copy() == prepared
        assert source_digests(prepared) == prepared_digests
        assert competitor.poll() is None

        (retry / "release").mkdir()
        for control, process in ((retry, publisher), (contender, competitor)):
            assert process.wait(timeout=60) == 0, (control / "mstest.log").read_text(
                encoding="utf-8", errors="replace"
            )

    drop = committed_drop(store, staged, "unreal-selected-scene-pak", identity)
    assert drop.name == orphan.name
    assert source_digests(drop) == prepared_digests
    assert not orphan.exists()
    assert [path.name for path in staging.iterdir()] == [".owner-v1"]
    workers = [interrupted, retry, contender]
    process_ids = [int((worker / "pid").read_text()) for worker in workers]
    assert len(set(process_ids)) == len(workers)
    assert all((worker / "key").read_text() == drop.name for worker in workers[1:])
    write_json(
        work / "provider-result.json",
        {
            "destination": destination,
            "client_hosts": 1,
            "worker_process_ids": process_ids,
            "partial_bytes": chunk,
            "interrupted_runner_status": interrupted_status,
            "committed_key": drop.name,
            "receipt_sha256": sha256(drop / "receipt.json"),
        },
    )
