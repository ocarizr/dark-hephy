import hashlib

import pytest

from microsoft_toolchain_layout import (
    BUILD_VERSION,
    CHANNEL,
    check_instance,
    layout_identity,
    operator_profile,
)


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
