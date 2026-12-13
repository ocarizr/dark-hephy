import hashlib
import json

import pytest

import microsoft_toolchain_layout as toolchain
from microsoft_toolchain_layout import (
    BUILD_VERSION,
    CATALOG,
    CHANNEL,
    COMPONENTS,
    PRODUCT,
    check_catalog,
    check_instance,
    layout_identity,
    operator_profile,
)


def test_exact_compiler_package_is_required_even_in_the_same_family(tmp_path):
    compiler_package = "Microsoft.VC.14.50.18.0.Tools.HostX64.TargetX64"
    (tmp_path / "Layout.json").write_text(
        json.dumps({"productId": PRODUCT, "channelId": CHANNEL}), encoding="utf-8"
    )
    packages = [{"id": component, "version": "18.11.1"} for component in COMPONENTS]
    packages += [
        {"id": "Win11SDK_10.0.26100", "version": "10.0.26100.18"},
        {"id": compiler_package, "version": "14.50.35739"},
    ]
    catalog = tmp_path / "Catalog.json"
    catalog.write_text(
        json.dumps({"info": {"id": CATALOG}, "packages": packages}), encoding="utf-8"
    )
    check_catalog(tmp_path)
    packages[-1]["version"] = "14.50.35740"
    catalog.write_text(
        json.dumps({"info": {"id": CATALOG}, "packages": packages}), encoding="utf-8"
    )
    with pytest.raises(
        ValueError, match=r"expected 14\.50\.35739.*observed 14\.50\.35740"
    ):
        check_catalog(tmp_path)


def test_layout_identity_includes_every_path_and_byte(tmp_path):
    packages = tmp_path / "Packages"
    packages.mkdir()
    payload = packages / "part.cab"
    payload.write_bytes(b"one")
    original = layout_identity(tmp_path)
    assert (
        original
        == hashlib.sha256(
            (
                '"Packages" \n"Packages/part.cab" 3 '
                + hashlib.sha256(b"one").hexdigest()
                + "\n"
            ).encode()
        ).hexdigest()
    )
    payload.write_bytes(b"two")
    assert layout_identity(tmp_path) != original
    payload.unlink()
    assert layout_identity(tmp_path) != original
    payload.write_bytes(b"one")
    (tmp_path / "extra").mkdir()
    assert layout_identity(tmp_path) != original


def test_profile_grants_both_components_for_one_offline_invocation(tmp_path):
    payload = tmp_path / "vs_BuildTools.exe"
    payload.write_bytes(b"bootstrapper")
    measured = layout_identity(tmp_path)
    instance = tmp_path / "DH-UE59-BuildTools"
    profile = operator_profile(payload, measured, instance)["managedInstall"]
    recipes = {recipe["component"]: recipe for recipe in profile["recipes"].values()}
    msvc, sdk = recipes["msvc"], recipes["windows_sdk"]
    assert (msvc["version"], sdk["version"]) == ("14.50.35739", "10.0.26100.0")
    for key in ("payload", "sha256", "layoutSha256", "arguments"):
        assert msvc[key] == sdk[key]

    assert msvc["layoutSha256"] == measured
    assert "--noWeb" in msvc["arguments"]
    assert "--norestart" in msvc["arguments"]
    assert len(profile["grants"]) == 2
    with pytest.raises(ValueError, match="approved layout"):
        operator_profile(payload, "0" * 64, instance)


def test_new_and_existing_instances_respect_build_tools_coexistence(tmp_path):
    instance = tmp_path / "DH-UE59-BuildTools"
    stable = {
        "channelId": CHANNEL,
        "installationPath": str(instance),
        "installationVersion": BUILD_VERSION,
    }
    preview = {
        **stable,
        "channelId": "VisualStudio.18.Insiders",
        "installationPath": str(tmp_path / "Insiders"),
    }
    check_instance([preview], instance)
    check_instance([stable], instance, modify=True)
    with pytest.raises(ValueError, match="unused path"):
        check_instance([stable], instance)

    with pytest.raises(ValueError, match="pinned version"):
        check_instance(
            [{**stable, "installationVersion": "18.12.0"}], instance, modify=True
        )

    with pytest.raises(ValueError, match="dedicated"):
        check_instance(
            [{**stable, "installationPath": str(tmp_path / "Other")}],
            instance,
            modify=True,
        )


def test_profile_composes_independently_pinned_netfx_pack_and_shared_build_tools(
    tmp_path, monkeypatch
):
    layout = tmp_path / "layout"
    layout.mkdir()
    bootstrapper = layout / "vs_BuildTools.exe"
    bootstrapper.write_bytes(b"bootstrapper")
    pack = tmp_path / "ndp48-devpack-enu.exe"
    pack.write_bytes(b"pack")
    measured = layout_identity(layout)
    instance = tmp_path / "DH-UE59-BuildTools"
    approved = hashlib.sha256(b"pack").hexdigest()
    monkeypatch.setattr(toolchain, "NETFX_DEVELOPER_PACK_SHA256", approved)
    install = operator_profile(bootstrapper, measured, instance, netfx_pack=pack)[
        "managedInstall"
    ]
    scope = {"revision": "1", "platform": "Win64", "component": "netfx_sdk"}
    assert install["grants"]["ue59-netfx_sdk"] == scope
    assert install["recipes"]["ue59-netfx_sdk"] == {
        **scope,
        "version": "4.8",
        "payload": pack.as_posix(),
        "sha256": approved,
        "arguments": ["/install", "/quiet", "/norestart"],
    }
    unchanged = operator_profile(bootstrapper, measured, instance)["managedInstall"]
    for key in ("recipes", "grants"):
        assert {
            k: v for k, v in install[key].items() if k != "ue59-netfx_sdk"
        } == unchanged[key]

    pack.write_bytes(b"changed pack")
    with pytest.raises(ValueError, match="approved executable SHA-256"):
        operator_profile(bootstrapper, measured, instance, netfx_pack=pack)
