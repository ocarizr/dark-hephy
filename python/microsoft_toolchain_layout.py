"""Prepare and pin the Win64 UE 5.9.0 Visual Studio Build Tools layout."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
from urllib.request import urlopen


BOOTSTRAPPER = "vs_BuildTools.exe"
BOOTSTRAPPER_SHA256 = "3b21743cfbd0458e7f4dba87981fb8b99602a974c7439b857878cfa3e9fba5f2"
BOOTSTRAPPER_URL = (
    "https://download.visualstudio.microsoft.com/download/pr/"
    f"e07fb79d-d4ec-45bc-b19d-200bc819ee8d/{BOOTSTRAPPER_SHA256}/{BOOTSTRAPPER}"
)
CATALOG = "VisualStudio/18.11.1+12315.225"
BUILD_VERSION = "18.11.12315.225"
PRODUCT = "Microsoft.VisualStudio.Product.BuildTools"
CHANNEL = "VisualStudio.18.Release"
VC_COMPONENT = "Microsoft.VisualStudio.Component.VC.14.50.18.0.x86.x64"
ATL_COMPONENT = "Microsoft.VisualStudio.Component.VC.14.50.18.0.ATL"
SDK_COMPONENT = "Microsoft.VisualStudio.Component.Windows11SDK.26100"
COMPONENTS = (VC_COMPONENT, ATL_COMPONENT, SDK_COMPONENT)
COMPILER_VERSION = "14.50.35739"
COMPILER_PACKAGE = "Microsoft.VC.14.50.18.0.Tools.HostX64.TargetX64"
SDK_VERSION = "10.0.26100.0"
SDK_PACKAGE = "Win11SDK_10.0.26100"
NETFX_DEVELOPER_PACK_SHA256 = (
    "b37882cda5610b291b2a984e4c2270f67a448f79d6b1f78337736c95b35c5a7f"
)
MAX_ENTRIES = 8192


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def layout_identity(root):
    """Match the native managed installer inventory, using UTF-8 relative paths."""
    entries = {}
    for directory, dirs, files in root.walk():
        for name in dirs + files:
            entry = directory / name
            info = entry.lstat()
            if (
                getattr(info, "st_file_attributes", 0)
                & stat.FILE_ATTRIBUTE_REPARSE_POINT
                or not (
                    stat.S_ISDIR(info.st_mode)
                    or (stat.S_ISREG(info.st_mode) and info.st_nlink == 1)
                )
                or any(ord(character) < 32 for character in name)
            ):
                raise ValueError(f"Unsupported entry in layout: {entry}")

            if len(entries) == MAX_ENTRIES:
                raise ValueError(f"Layout exceeds {MAX_ENTRIES} entries")

            relative = entry.relative_to(root).as_posix()
            contents = (
                "" if stat.S_ISDIR(info.st_mode) else f"{info.st_size} {sha256(entry)}"
            )
            entries[relative] = contents

    if not entries:
        raise ValueError("The layout is empty or unreadable")

    inventory = "".join(
        f"{json.dumps(name, ensure_ascii=False)} {entries[name]}\n"
        for name in sorted(entries)
    )
    return hashlib.sha256(inventory.encode("utf-8")).hexdigest()


def select_components():
    return [argument for component in COMPONENTS for argument in ("--add", component)]


def checked_bootstrapper(root):
    executable = root / BOOTSTRAPPER
    if sha256(executable) != BOOTSTRAPPER_SHA256:
        raise ValueError(
            "The Microsoft bootstrapper differs from the fixed download SHA-256"
        )

    return executable


def check_catalog(root):
    catalog = json.loads((root / "Catalog.json").read_text(encoding="utf-8-sig"))
    layout = json.loads((root / "Layout.json").read_text(encoding="utf-8-sig"))
    if (
        catalog["info"]["id"] != CATALOG
        or layout["productId"] != PRODUCT
        or layout["channelId"] != CHANNEL
    ):
        raise ValueError(f"Expected the {CATALOG} Build Tools layout")

    entries = {(package["id"], package["version"]) for package in catalog["packages"]}
    if not set(COMPONENTS).issubset({name for name, _ in entries}):
        raise ValueError(
            "Required component IDs are missing from the Build Tools catalog"
        )

    compiler_versions = {
        version for name, version in entries if name == COMPILER_PACKAGE
    }
    if COMPILER_VERSION not in compiler_versions:
        observed = ", ".join(sorted(compiler_versions)) or "missing"
        raise ValueError(
            f"The x64 compiler package differs: expected {COMPILER_VERSION}, observed {observed}"
        )

    if not any(
        name == SDK_PACKAGE and version.startswith("10.0.26100.")
        for name, version in entries
    ):
        raise ValueError("The catalog does not contain the pinned Windows SDK package")


def prepare(root):
    root.mkdir()
    with (
        urlopen(BOOTSTRAPPER_URL, timeout=60) as response,
        (root / BOOTSTRAPPER).open("xb") as output,
    ):
        shutil.copyfileobj(response, output)

    executable = checked_bootstrapper(root)
    subprocess.run(
        [
            executable,
            "--layout",
            root,
            "--lang",
            "en-US",
            *select_components(),
            "--quiet",
            "--wait",
        ],
        check=True,
    )
    return verify(root)


def verify(root):
    executable = checked_bootstrapper(root)
    check_catalog(root)
    subprocess.run(
        [executable, "--layout", root, "--verify", "--quiet", "--wait"], check=True
    )
    check_catalog(root)
    checked_bootstrapper(root)
    return layout_identity(root)


def instance_path():
    return (
        Path(os.environ["ProgramFiles(x86)"])
        / "Microsoft Visual Studio/18/DH-UE59-BuildTools"
    )


def check_instance(instances, instance, *, modify=False):
    stable = [entry for entry in instances if entry["channelId"] == CHANNEL]
    if modify:
        if len(stable) != 1 or (
            Path(stable[0]["installationPath"]) != instance
            or stable[0]["installationVersion"] != BUILD_VERSION
        ):
            raise ValueError(
                "Modify requires the dedicated Build Tools instance at the pinned version"
            )
    elif stable or instance.exists():
        raise ValueError(
            "The new instance requires an unused path and no VS 2026 Stable Build Tools instance"
        )


def verify_instance(modify):
    instance = instance_path()
    locator = instance.parents[1] / "Installer/vswhere.exe"
    instances = []
    if locator.is_file():
        report = subprocess.check_output(
            [
                locator,
                "-all",
                "-prerelease",
                "-products",
                PRODUCT,
                "-format",
                "json",
                "-utf8",
            ]
        )
        instances = json.loads(report)

    check_instance(instances, instance, modify=modify)
    return instance


def operator_profile(
    executable, approved_layout, instance, *, modify=False, netfx_pack=None
):
    if layout_identity(executable.parent) != approved_layout:
        raise ValueError("The staged files differ from the approved layout SHA-256")

    channel_manifest = executable.with_name("ChannelManifest.json")
    arguments = [
        *(["modify"] if modify else []),
        "--installPath",
        str(instance),
        "--noWeb",
        "--quiet",
        "--wait",
        "--norestart",
        "--addProductLang",
        "en-US",
        *(
            []
            if modify
            else [
                "--channelUri",
                str(channel_manifest),
                "--installChannelUri",
                str(channel_manifest),
            ]
        ),
        *select_components(),
    ]
    pin = sha256(executable)
    recipes, grants = {}, {}
    for component, version in (
        ("msvc", COMPILER_VERSION),
        ("windows_sdk", SDK_VERSION),
    ):
        name = f"ue59-{component}"
        scope = {"revision": "1", "platform": "Win64", "component": component}
        recipes[name] = {
            **scope,
            "version": version,
            "payload": executable.as_posix(),
            "sha256": pin,
            "layoutSha256": approved_layout,
            "arguments": arguments,
        }
        grants[name] = scope

    if netfx_pack is not None:
        if (
            netfx_pack.suffix != ".exe"
            or sha256(netfx_pack) != NETFX_DEVELOPER_PACK_SHA256
        ):
            raise ValueError(
                "The .NET Framework 4.8 Developer Pack does not match the approved executable SHA-256"
            )

        scope = {"revision": "1", "platform": "Win64", "component": "netfx_sdk"}
        recipes["ue59-netfx_sdk"] = {
            **scope,
            "version": "4.8",
            "payload": netfx_pack.absolute().as_posix(),
            "sha256": NETFX_DEVELOPER_PACK_SHA256,
            "arguments": ["/install", "/quiet", "/norestart"],
        }
        grants["ue59-netfx_sdk"] = scope

    return {"schema": 1, "managedInstall": {"recipes": recipes, "grants": grants}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("prepare", "verify", "profile"))
    parser.add_argument("layout", type=Path)
    parser.add_argument(
        "--approved-layout", help="SHA-256 recorded after verifying the original layout"
    )
    parser.add_argument(
        "--modify", action="store_true", help="Repair the dedicated existing instance"
    )
    parser.add_argument(
        "--netfx-developer-pack",
        type=Path,
        help="Add a grant for the pinned .NET Framework 4.8 Developer Pack",
    )
    options = parser.parse_args()
    if os.name != "nt":
        parser.error("Run this operator command on Windows")

    if options.netfx_developer_pack is not None and options.operation != "profile":
        parser.error("--netfx-developer-pack requires the profile operation")

    root = options.layout.absolute()
    try:
        if options.operation == "profile":
            executable = checked_bootstrapper(root)
            check_catalog(root)
            instance = verify_instance(options.modify)
            profile = operator_profile(
                executable,
                options.approved_layout,
                instance,
                modify=options.modify,
                netfx_pack=options.netfx_developer_pack,
            )
            print(json.dumps(profile, indent=2))
        else:
            print((prepare if options.operation == "prepare" else verify)(root))
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
