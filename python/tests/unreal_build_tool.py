"""Engine-free stand-in for the bundled dotnet invocation used by the CLI tests."""

import json
import os
from pathlib import Path
import shlex
import sys
import time
from xml.sax.saxutils import escape


args = [
    arg
    for arg in sys.argv[1:]
    if arg != "-WaitForUATMutex" and not arg.startswith("uebp_")
]
if args[0] == "BuildCookRun":
    archive = next(
        arg.split("=", 1)[1] for arg in args if arg.startswith("-archivedirectory=")
    )
    output = Path(archive)
    stage = next(
        (arg.split("=", 1)[1] for arg in args if arg.startswith("-stagingdirectory=")),
        None,
    )
    if stage:
        mode = os.environ.get("PACKAGE_FIXTURE_MODE")
        if mode == "fail":
            sys.exit(47)

        if mode == "no-output":
            sys.exit(0)

        staged = Path(stage)
        if mode == "cancel":
            project = Path(
                next(
                    arg.split("=", 1)[1] for arg in args if arg.startswith("-project=")
                )
            )
            (staged.parent / "child.json").write_text(
                json.dumps(args), encoding="utf-8"
            )
            gate = project.parent / "release"
            deadline = time.monotonic() + 10
            while not gate.exists() and time.monotonic() < deadline:
                time.sleep(0.02)

        staged.mkdir()
        (staged / "packaged.bin").write_bytes(b"package")

    output.mkdir()
    (output / "packaged.bin").write_bytes(b"package")
    if stage:
        (output / "child.json").write_text(json.dumps(args), encoding="utf-8")

    sys.exit(0)

project = Path(
    next(arg.split("=", 1)[1] for arg in args if arg.lower().startswith("-project="))
)
if args[0] == "BuildTarget":
    assert args[1] == "-target=Editor"
    name, platform, configuration, role = (
        "HarborClient",
        os.environ["BUILD_FIXTURE_PLATFORM"],
        "Development",
        "Editor",
    )
    flags = shlex.split(
        next(arg.split("=", 1)[1] for arg in args if arg.startswith("-ubtargs="))
    )
else:
    name, platform, configuration = args[:3]
    role = {
        "HarborClient": "Editor",
        "Marina": "Game",
        "Breakwater": "Client",
        "Lighthouse": "Server",
    }[name]
    flags = args[3:]

manifest = Path(
    next(arg.split("=", 1)[1] for arg in flags if arg.startswith("-Manifest="))
)
(manifest.parent / "child.json").write_text(
    json.dumps({"args": args, "sdk": os.environ.get("DARKHEPHY_SDK_CONSOLE")}),
    encoding="utf-8",
)
mode = os.environ.get("BUILD_FIXTURE_MODE", "")
if mode == "cancel":
    gate = project.parent / "release"
    deadline = time.monotonic() + 10
    while not gate.exists() and time.monotonic() < deadline:
        time.sleep(0.02)

if mode == "fail":
    sys.exit(47)

if mode == "no-manifest":
    sys.exit(0)

root = project.parent / "Binaries" / platform
root.mkdir(parents=True, exist_ok=True)
binary = root / f"{name}-{configuration}.bin"
receipt = binary.with_suffix(".target")
if not binary.exists():
    binary.write_bytes(name.encode("utf-8"))

receipt.write_text(
    json.dumps(
        {
            "TargetName": name,
            "Platform": platform,
            "TargetType": role,
            "Configuration": "Debug" if mode == "wrong-receipt" else configuration,
            "Project": f"../../{project.name}",
            "BuildProducts": [
                {
                    "Path": f"$(ProjectDir)/Binaries/{platform}/{binary.name}",
                    "Type": "DynamicLibrary",
                }
            ],
        }
    ),
    encoding="utf-8",
)
entries = [receipt, binary]
if mode == "missing-binary":
    binary.unlink()

if mode == "unlisted-binary":
    entries.remove(binary)

manifest.write_text(
    "<BuildManifest><BuildProducts>"
    + "".join(f"<string>{escape(str(path))}</string>" for path in entries)
    + "</BuildProducts></BuildManifest>",
    encoding="utf-16",
)
