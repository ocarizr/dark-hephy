"""Unreal native fixtures."""

import json
import os
from pathlib import Path
import sys
import tempfile
from qualification_support.qualification_prerequisites import (
    require,
    require_path,
    require_request,
)
from python.qualification.unreal.package_evidence import (
    invoke,
)


def qualification_paths(engine_variable, *, requested=False):
    require_request(
        requested or os.environ.get(engine_variable), f"Set {engine_variable} to opt in"
    )
    require(sys.platform == "win32", "The execution qualification requires Win64")
    engine = require_path(
        engine_variable, "the provisioned Unreal engine root", directory=True
    )
    require_path("DARKHEPHY_BINARY", "the built Dark Hephy binary")
    scratch = require_path(
        "DARKHEPHY_QUALIFICATION_OUT", "a short disposable root", directory=True
    )
    work = Path(tempfile.mkdtemp(prefix="h3-", dir=scratch))
    print(f"Unreal qualification evidence at {work}", flush=True)
    return engine, work


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def run_cli(engine, work, name, *args, timeout=7200, overrides=None):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    environment = os.environ.copy()
    environment.pop("DARKHEPHY_PROFILE", None)
    environment.update(overrides or {})
    invoke(
        work,
        name,
        [binary, *args, "--engine", engine],
        env=environment,
        timeout=timeout,
    )
