"""Exercise the production private bearer pipe with a disposable local secret."""

from pathlib import Path
import sys

from importlib.util import module_from_spec, spec_from_file_location

# The production launcher uses Python isolated mode.
worker_file = Path(__file__).with_name("secret_worker.py")
spec = spec_from_file_location("secret_worker", worker_file)
secret_worker = module_from_spec(spec)
spec.loader.exec_module(secret_worker)


def read_test_secret(provider, scope, identifier, version, identity):
    expected = (
        "azure_key_vault",
        "harbor-qualification",
        "upload-token",
        "0123456789abcdef0123456789abcdef",
        "",
    )
    if (provider, scope, identifier, version, identity) != expected:
        raise ValueError("unexpected qualification secret grant")

    return Path(__file__).with_name("token.txt").read_text(encoding="ascii").strip()


if __name__ == "__main__":
    secret_worker.read_secret = read_test_secret
    sys.exit(secret_worker.main(sys.argv[1:]))
