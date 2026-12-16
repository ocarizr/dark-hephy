"""Operator-installed read-only secret retrieval and isolated child invocation."""

import json
import logging
import os
from pathlib import Path
import re
import subprocess
import sys

AZURE = "azure_key_vault"
AWS = "aws_secrets_manager"
SECRET_ENVIRONMENT = "DARKHEPHY_SECRET"
READ_FAILURE = 2
CONSUMER_FAILURE = 3
AWS_WORKLOAD_METHODS = frozenset(
    {"assume-role-with-web-identity", "container-role", "iam-role"}
)


def read_azure(vault, identifier, version, identity):
    if (
        not re.fullmatch(r"[a-z][a-z0-9-]{1,22}[a-z0-9]", vault)
        or "--" in vault
        or not re.fullmatch(r"[a-zA-Z0-9-]{1,127}", identifier)
        or not re.fullmatch(r"[0-9a-f]{32}", version)
        or (
            identity
            and not re.fullmatch(
                r"[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}", identity
            )
        )
    ):
        raise ValueError("Invalid Azure secret grant")

    from azure.identity import ManagedIdentityCredential
    from azure.keyvault.secrets import SecretClient

    with (
        ManagedIdentityCredential(client_id=identity or None) as credential,
        SecretClient(
            vault_url=f"https://{vault}.vault.azure.net",
            credential=credential,
            verify_challenge_resource=True,
            logging_enable=False,
            connection_timeout=10,
            read_timeout=15,
            retry_total=1,
        ) as client,
    ):
        result = client.get_secret(identifier, version=version)
        if (
            result.properties.version != version
            or result.name.lower() != identifier.lower()
        ):
            raise ValueError("Azure secret response does not match the grant")

        return result.value


def read_aws(region, identifier, version, identity):
    if (
        identity
        or not re.fullmatch(r"[a-z]{2}(?:-[a-z]+)+-[0-9]+", region)
        or not re.fullmatch(
            rf"arn:aws:secretsmanager:{region}:[0-9]{{12}}:secret:[a-zA-Z0-9/_+=.@-]+-[a-zA-Z0-9]{{6}}",
            identifier,
        )
        or not re.fullmatch(r"[a-zA-Z0-9-]{32,64}", version)
    ):
        raise ValueError("Invalid AWS secret grant")

    from botocore.config import Config
    from botocore.session import get_session

    session = get_session()
    session.set_config_variable("ignore_configured_endpoint_urls", True)
    resolver = session.get_component("credential_provider")
    for provider in tuple(resolver.providers):
        if provider.METHOD not in AWS_WORKLOAD_METHODS:
            resolver.remove(provider.METHOD)

    with session.create_client(
        "secretsmanager",
        region_name=region,
        config=Config(
            ignore_configured_endpoint_urls=True,
            connect_timeout=10,
            read_timeout=15,
            retries={"total_max_attempts": 2, "mode": "standard"},
        ),
    ) as client:
        result = client.get_secret_value(SecretId=identifier, VersionId=version)
        if result["VersionId"] != version or result["ARN"] != identifier:
            raise ValueError("AWS secret response does not match the grant")

        return result.get("SecretString")


def read_secret(provider, scope, identifier, version, identity):
    if provider == AZURE:
        value = read_azure(scope, identifier, version, identity)
    elif provider == AWS:
        value = read_aws(scope, identifier, version, identity)
    else:
        raise ValueError("Unknown secret provider")

    if not isinstance(value, str) or not value or chr(0) in value:
        raise ValueError("Secret cannot be passed as environment text")

    return value


def consumer_command(executable):
    return [executable]


def consume(provider, scope, identifier, version, consumer, identity=""):
    try:
        value = read_secret(provider, scope, identifier, version, identity)
    except Exception:
        return READ_FAILURE

    try:
        environment = {SECRET_ENVIRONMENT: value}
        if os.name == "nt" and "SystemRoot" in os.environ:
            environment["SystemRoot"] = os.environ["SystemRoot"]

        result = subprocess.run(
            consumer_command(consumer),
            cwd=consumer.parent,
            env=environment,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=60,
            check=False,
        )
        return 0 if result.returncode == 0 else CONSUMER_FAILURE
    except Exception:
        return CONSUMER_FAILURE


def smb_credential_response(value):
    credentials = json.loads(value)
    if not isinstance(credentials, dict) or set(credentials) != {
        "username",
        "password",
    }:
        raise ValueError("Invalid SMB credential object")

    account = credentials["username"]
    password = credentials["password"]
    if not all(
        isinstance(field, str) and field and "\0" not in field
        for field in (account, password)
    ):
        raise ValueError("Invalid SMB credential fields")

    domain, separator, user = account.partition("\\")
    if not separator:
        user, domain = domain, ""

    if not user or "\\" in user or (separator and not domain):
        raise ValueError("Invalid Windows account")

    response = f"{user}\0{domain}\0{password}\0".encode("utf-16-le")
    if len(response) >= 2048:
        raise ValueError("SMB credential exceeds the private channel limit")

    return response


def bearer_response(value):
    alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/="
    if not 0 < len(value) < 1023 or any(char not in alphabet for char in value):
        raise ValueError("Invalid HTTP bearer token")

    return (value + "\0").encode("utf-16-le")


def respond_private(encode, provider, scope, identifier, version, identity):
    if os.name != "nt":
        return READ_FAILURE

    import ctypes
    import msvcrt

    get_file_type = ctypes.windll.kernel32.GetFileType
    get_file_type.argtypes = [ctypes.c_void_p]
    get_file_type.restype = ctypes.c_uint32
    file_type_pipe = 3
    if get_file_type(msvcrt.get_osfhandle(sys.stdout.fileno())) != file_type_pipe:
        return READ_FAILURE

    try:
        response = encode(read_secret(provider, scope, identifier, version, identity))
        sys.stdout.buffer.write(response)
        sys.stdout.buffer.flush()
        return 0
    except Exception:
        return READ_FAILURE


def main(args):
    logging.disable(logging.CRITICAL)
    os.chdir(Path(__file__).resolve().parent)
    if len(args) == 6 and args[0] == "--probe":
        try:
            read_secret(*args[1:])
        except Exception:
            print("Secret read probe failed", file=sys.stderr)
            return READ_FAILURE

        print("Secret read probe passed")
        return 0

    private_modes = {"--smb": smb_credential_response, "--http": bearer_response}
    if len(args) == 6 and args[0] in private_modes:
        return respond_private(private_modes[args[0]], *args[1:])

    if len(args) != 6:
        return READ_FAILURE

    provider, scope, identifier, version, identity, path = args
    return consume(provider, scope, identifier, version, Path(path), identity)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
