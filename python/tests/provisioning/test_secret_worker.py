"""Offline contracts for the operator-installed secret worker."""

import sys
from types import ModuleType, SimpleNamespace
from unittest.mock import MagicMock
from uuid import uuid4

import pytest

from python.worker import secret_worker


@pytest.mark.parametrize(
    "token", ["", "bad\r\nHeader: value", "bad token", "x" * 1023, "夜"]
)
def test_http_worker_rejects_invalid_bearer_token(token):
    with pytest.raises(ValueError, match="Invalid HTTP bearer token"):
        secret_worker.bearer_response(token)


def test_http_worker_encodes_token_for_private_pipe():
    assert secret_worker.bearer_response("test.token-42+/=") == (
        "test.token-42+/=\0".encode("utf-16-le")
    )


@pytest.mark.parametrize("provider", ["azure_key_vault", "aws_secrets_manager"])
def test_passes_text_to_one_silent_consumer(provider, tmp_path, monkeypatch, capfd):
    canary = str(uuid4())
    script = (
        "import os, sys; value = os.environ['DARKHEPHY_SECRET']; "
        "print(value); print(value, file=sys.stderr); "
        f"assert value == {canary!r} and 'AWS_PROFILE' not in os.environ"
    )
    monkeypatch.setenv("AWS_PROFILE", "worker")
    monkeypatch.delenv("DARKHEPHY_SECRET", raising=False)
    monkeypatch.setattr(secret_worker, "read_secret", lambda *args: canary)
    monkeypatch.setattr(
        secret_worker,
        "consumer_command",
        lambda _: [sys.executable, "-I", "-c", script],
    )
    assert secret_worker.consume(provider, "", "", "", tmp_path / "approved") == 0
    assert "DARKHEPHY_SECRET" not in secret_worker.os.environ
    assert capfd.readouterr() == ("", "")


def test_read_failure_does_not_expose_sdk_error(tmp_path, monkeypatch, capfd):
    def fail(*args):
        raise RuntimeError("fixture-only SDK response")

    monkeypatch.setattr(secret_worker, "read_secret", fail)
    assert (
        secret_worker.consume("azure_key_vault", "", "", "", tmp_path / "approved") == 2
    )
    assert capfd.readouterr() == ("", "")


def test_azure_reads_exact_vault_and_version(monkeypatch):
    identifier, version = "test-release-token", "a" * 32
    credential = MagicMock()
    client = MagicMock()
    client.return_value.__enter__.return_value.get_secret.return_value = (
        SimpleNamespace(
            name=identifier,
            properties=SimpleNamespace(version=version),
            value="fixture",
        )
    )
    identity_module = ModuleType("azure.identity")
    identity_module.ManagedIdentityCredential = credential
    secrets_module = ModuleType("azure.keyvault.secrets")
    secrets_module.SecretClient = client
    monkeypatch.setitem(sys.modules, identity_module.__name__, identity_module)
    monkeypatch.setitem(sys.modules, secrets_module.__name__, secrets_module)

    assert (
        secret_worker.read_secret(
            secret_worker.AZURE, "sandbox-vault", identifier, version, ""
        )
        == "fixture"
    )
    credential.assert_called_once_with(client_id=None)
    assert (
        client.call_args.kwargs["vault_url"] == "https://sandbox-vault.vault.azure.net"
    )
    assert client.call_args.kwargs["verify_challenge_resource"]
    client.return_value.__enter__.return_value.get_secret.assert_called_once_with(
        identifier, version=version
    )
    with pytest.raises(ValueError):
        secret_worker.read_azure("evil.example", identifier, version, "")

    assert client.call_count == 1


def test_aws_uses_only_workload_credentials_and_a_pinned_text_read(monkeypatch):
    region, version = "us-east-1", "a" * 32
    arn = f"arn:aws:secretsmanager:{region}:123456789012:secret:test-token-A1B2C3"
    session = MagicMock()
    config = MagicMock()
    client = session.create_client.return_value.__enter__.return_value
    client.get_secret_value.return_value = {
        "ARN": arn,
        "VersionId": version,
        "SecretString": "fixture",
    }
    resolver = session.get_component.return_value
    resolver.providers = [
        SimpleNamespace(METHOD=method)
        for method in ("env", "iam-role", "container-role", "shared-credentials-file")
    ]
    session_module = ModuleType("botocore.session")
    session_module.get_session = lambda: session
    config_module = ModuleType("botocore.config")
    config_module.Config = config
    monkeypatch.setitem(sys.modules, session_module.__name__, session_module)
    monkeypatch.setitem(sys.modules, config_module.__name__, config_module)

    assert (
        secret_worker.read_secret(secret_worker.AWS, region, arn, version, "")
        == "fixture"
    )
    assert [call.args[0] for call in resolver.remove.call_args_list] == [
        "env",
        "shared-credentials-file",
    ]
    assert session.create_client.call_args.args == ("secretsmanager",)
    assert session.create_client.call_args.kwargs["region_name"] == region
    assert config.call_args.kwargs["ignore_configured_endpoint_urls"]
    client.get_secret_value.assert_called_once_with(SecretId=arn, VersionId=version)

    client.get_secret_value.return_value = {
        "ARN": arn,
        "VersionId": version,
        "SecretBinary": b"fixture",
    }
    with pytest.raises(ValueError):
        secret_worker.read_secret(secret_worker.AWS, region, arn, version, "")

    with pytest.raises(ValueError):
        secret_worker.read_aws("us-west-2", arn, version, "")

    assert client.get_secret_value.call_count == 2


def test_consumer_failure_is_a_fixed_status(tmp_path, monkeypatch, capfd):
    monkeypatch.setattr(secret_worker, "read_secret", lambda *args: "fixture")
    monkeypatch.setattr(
        secret_worker,
        "consumer_command",
        lambda _: [
            sys.executable,
            "-I",
            "-c",
            "import os; print(os.environ['DARKHEPHY_SECRET']); raise SystemExit(9)",
        ],
    )
    assert (
        secret_worker.consume("aws_secrets_manager", "", "", "", tmp_path / "approved")
        == 3
    )
    assert capfd.readouterr() == ("", "")


@pytest.mark.parametrize(
    ("value", "expected"),
    [
        (
            '{"username":"HOST\\\\publisher","password":"fixture-é"}',
            "publisher\0HOST\0fixture-é\0",
        ),
        (
            '{"username":"publisher@example.test","password":"fixture"}',
            "publisher@example.test\0\0fixture\0",
        ),
    ],
)
def test_smb_secret_response_has_only_the_three_null_terminated_fields(value, expected):
    assert secret_worker.smb_credential_response(value) == expected.encode("utf-16-le")


@pytest.mark.parametrize(
    "value",
    [
        '{"username":"first","password":"x","extra":0}',
        '{"username":"first","password":null}',
        '{"username":"","password":"x"}',
        '{"username":"first","password":"before\\u0000after"}',
        '{"username":"first","password":' + '"' + ("x" * 1024) + '"}',
    ],
)
def test_smb_secret_response_rejects_unusable_or_oversize_values(value):
    with pytest.raises(ValueError):
        secret_worker.smb_credential_response(value)
