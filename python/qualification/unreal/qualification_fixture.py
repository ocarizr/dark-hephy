"""Materialize original Unreal qualification projects and generate disposable maps."""

import argparse
from enum import StrEnum
import json
import os
from pathlib import Path
import shutil
import sys

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[3]))

from python.qualification.unreal.package_evidence import (
    REQUESTED,
    SECOND,
    SHARED,
    UNRELATED,
    invoke,
    project,
)


FIXTURES = Path(__file__).resolve().parents[3] / "fixtures/unreal"


class Variant(StrEnum):
    NATIVE = "native"
    CONTENT = "content"
    NAMED = "named"
    MISSING = "missing"
    AMBIGUOUS = "ambiguous"
    INVALID = "invalid"
    PROGRAM = "program"


def materialize(
    destination: Path, variant: Variant = Variant.NATIVE, *, engine: Path | None = None
) -> Path:
    destination = destination.resolve()
    if variant is Variant.CONTENT:
        return project(destination, engine)

    if variant is Variant.PROGRAM:
        shutil.copytree(FIXTURES / "HarborTool", destination)
        return destination / "HarborTool.uproject"

    shutil.copytree(FIXTURES / "HarborGame", destination)
    source = destination / "Source"
    if variant is Variant.NAMED:
        (source / "HarborGame.Target.cs").unlink()
        (source / "HarborGameClient.Target.cs").unlink()
    elif variant is Variant.MISSING:
        (source / "HarborGameServer.Target.cs").unlink()

    if variant in (Variant.NAMED, Variant.AMBIGUOUS, Variant.INVALID):
        shutil.copytree(
            FIXTURES / "variants" / variant, destination, dirs_exist_ok=True
        )

    descriptor = destination / "HarborGame.uproject"
    if engine is not None:
        enable_map_dependencies(descriptor, engine)

    return descriptor


def enable_map_dependencies(descriptor: Path, engine: Path) -> None:
    data = json.loads(descriptor.read_text(encoding="utf-8"))
    plugins = data.setdefault("Plugins", [])
    configured = {item["Name"] for item in plugins}
    original_count = len(plugins)
    cascade = engine / "Engine/Plugins/FX/Cascade/Cascade.uplugin"
    sequencer = (
        engine
        / "Engine/Plugins/MovieScene/SequencerScripting/SequencerScripting.uplugin"
    )
    if cascade.is_file() and "Cascade" not in configured:
        plugins.append({"Name": "Cascade", "Enabled": True})

    if sequencer.is_file() and "SequencerScripting" not in configured:
        plugins.append(
            {
                "Name": "SequencerScripting",
                "Enabled": True,
                "TargetAllowList": ["Editor"],
            }
        )

    if len(plugins) != original_count:
        descriptor.write_text(json.dumps(data, indent=4) + "\n", encoding="utf-8")


def generate_maps(descriptor: Path, engine: Path, evidence: Path) -> None:
    """Run the map recipe after building the matching Editor target."""
    editor = engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    script = Path(__file__).with_name("package_fixture.py").resolve()
    assets = [
        descriptor.parent / "Content" / f"{package.removeprefix('/Game/')}{extension}"
        for package, extension in (
            (REQUESTED, ".umap"),
            (SECOND, ".umap"),
            (UNRELATED, ".umap"),
            (SHARED, ".uasset"),
        )
    ]
    if any(path.exists() for path in assets):
        raise FileExistsError("Generate maps in a fresh disposable project")

    evidence.mkdir()
    environment = os.environ.copy()
    environment.pop("DARKHEPHY_UE_SOURCE", None)
    invoke(
        evidence,
        "maps",
        [
            editor,
            descriptor,
            "-run=pythonscript",
            f"-script={script}",
            "-unattended",
            "-nullrhi",
            "-nop4",
            "-stdout",
            f"-abslog={evidence / 'maps.editor.log'}",
        ],
        env=environment,
    )
    missing = [path for path in assets if not path.is_file()]
    if missing:
        raise RuntimeError(f"Editor did not generate the fixture assets: {missing}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    create = commands.add_parser("materialize")
    create.add_argument("directory", type=Path)
    create.add_argument(
        "--variant", choices=list(Variant), type=Variant, default=Variant.NATIVE
    )
    create.add_argument(
        "--engine", type=Path, help="Enable map dependencies present in this engine"
    )
    maps = commands.add_parser("maps")
    maps.add_argument("project", type=Path)
    maps.add_argument("engine", type=Path)
    maps.add_argument("evidence", type=Path)

    args = parser.parse_args()
    if args.command == "materialize":
        engine = args.engine.resolve(strict=True) if args.engine else None
        print(materialize(args.directory, args.variant, engine=engine))
    else:
        generate_maps(
            args.project.resolve(strict=True),
            args.engine.resolve(strict=True),
            args.evidence.resolve(),
        )


if __name__ == "__main__":
    main()
