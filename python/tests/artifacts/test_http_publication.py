"""Offline CLI authorization for format 2 HTTP publication."""

import base64
from email import policy
from email.parser import BytesParser
from hashlib import sha256
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
import json
import os
from pathlib import Path
import socket
import subprocess
from threading import Thread
from zipfile import ZipFile

import pytest


def test_http_check_requires_an_exact_operator_grant(tmp_path):
    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)
    (tmp_path / "Build.dh").write_text(
        """format 2
engine unreal { project = "Harbor.uproject" scenes = { quay = "/Game/Quay" } }
parameter build_number { type = integer default = 42 }
store studio {
    provider = http
    endpoint = "https://studio.example/drops"
    method = post
    body = { project = $project build = $build_number stable = true }
    file_field = "artifact"
}
pipeline release {
    package { scenes = [@quay] strict = true archive = zip }
    publish { to = @studio archive = zip }
}
""",
        encoding="utf-8",
    )
    checkout = tmp_path / "checkout"
    checkout.mkdir()
    (tmp_path / "Build.dh").rename(checkout / "Build.dh")
    profile = tmp_path / "profile.json"
    env = {**os.environ, "DARKHEPHY_PROFILE": str(profile)}

    def check():
        return subprocess.run(
            [binary, "check"],
            cwd=checkout,
            env=env,
            capture_output=True,
            stdin=subprocess.DEVNULL,
            text=True,
            timeout=15,
        )

    grant = {"endpoint": "https://studio.example/drops", "method": "post"}
    policy = {"schema": 1, "effects": ["publish"], "stores": {"studio": grant}}
    profile.write_text(json.dumps(policy), encoding="utf-8")
    result = check()
    assert result.returncode == 0, result.stderr
    grant["method"] = "put"
    profile.write_text(json.dumps(policy), encoding="utf-8")
    denied = check()
    assert denied.returncode == 2
    assert "denies HTTP publication" in denied.stderr
    assert "studio.example" not in denied.stderr
    grant["method"] = "post"
    grant["headers"] = {"x-release-channel": "qa"}
    profile.write_text(json.dumps(policy), encoding="utf-8")
    assert "denies HTTP publication" in check().stderr
    assert not (checkout / ".darkhephy").exists()


def http_test_runner():
    if os.name != "nt":
        pytest.skip("Windows HTTP provider")

    vstest = os.environ.get("DARKHEPHY_QUALIFY_VSTEST")
    if not vstest:
        locator = (
            Path(os.environ["ProgramFiles(x86)"])
            / "Microsoft Visual Studio/Installer/vswhere.exe"
        )
        if locator.is_file():
            vstest = subprocess.check_output(
                [
                    locator,
                    "-latest",
                    "-version",
                    "[18.0,19.0)",
                    "-find",
                    "Common7/IDE/Extensions/TestPlatform/vstest.console.exe",
                ],
                stdin=subprocess.DEVNULL,
                text=True,
                timeout=15,
            ).strip()

    if not vstest:
        pytest.skip("Set DARKHEPHY_QUALIFY_VSTEST to the native MSTest console")

    suite = Path(os.environ["DARKHEPHY_BINARY"]).resolve().with_name("http_test.dll")
    return vstest, suite


def studio_handler(scenario, requests, archives):
    class Studio(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_PUT(self):
            self.do_POST()

        def do_POST(self):
            requests.append((self.command, self.path, dict(self.headers.items())))
            first = len(requests) == 1
            size = int(self.headers["Content-Length"])
            if first and scenario in {"interrupt", "interrupt-retry"}:
                self.rfile.read(1024)
                self.connection.shutdown(socket.SHUT_RDWR)
                self.connection.close()
                return

            data = self.rfile.read(size)
            content_type = self.headers["Content-Type"]
            if content_type == "application/json":
                metadata = json.loads(data)
                archive = base64.b64decode(metadata.pop("asset"), validate=True)
                assert metadata == {
                    "project": 'Harbor "å¤œ"',
                    "build": 42,
                    "release": True,
                }
            elif content_type.startswith("multipart/form-data"):
                message = BytesParser(policy=policy.default).parsebytes(
                    f"Content-Type: {content_type}\r\n\r\n".encode() + data
                )
                meta, file = tuple(message.iter_parts())
                assert (
                    meta.get_param("name", header="content-disposition") == "build_data"
                )
                assert json.loads(meta.get_payload(decode=True)) == {
                    "project": 'Harbor "å¤œ"',
                    "build": 42,
                    "release": True,
                }
                assert file.get_param("name", header="content-disposition") == "asset"
                assert file.get_filename() == "Harbor-Custom.zip"
                archive = file.get_payload(decode=True)
            else:
                assert content_type == "application/zip"
                archive = data

            archives.append(archive)
            status = {"redirect": 307, "conflict": 409}.get(scenario, 201)
            if scenario == "retry" and first:
                status = 503

            self.send_response(status)
            if scenario == "redirect":
                self.send_header("Location", "/forbidden")

            if scenario != "missing":
                self.send_header("X-Verified-Sha", sha256(archive).hexdigest())
                self.send_header(
                    "X-Verified-Size", str(len(archive) - (scenario == "mismatch"))
                )

            self.end_headers()

    return Studio


def run_wire_fixture(tmp_path, fixture, scenario, handler):
    vstest, suite = fixture
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as service:
        thread = Thread(target=service.serve_forever, daemon=True)
        thread.start()
        endpoint = f"http://127.0.0.1:{service.server_port}/upload"
        receipts = tmp_path / "receipts"
        receipts.mkdir()
        try:
            result = subprocess.run(
                [
                    vstest,
                    str(suite),
                    "/TestCaseFilter:Name=HttpPublicationFixture",
                    "/Platform:x64",
                ],
                env={
                    **os.environ,
                    "DARKHEPHY_TEST_HTTP_ENDPOINT": endpoint,
                    "DARKHEPHY_TEST_HTTP_RECEIPTS": str(receipts),
                    "DARKHEPHY_TEST_HTTP_SCENARIO": scenario,
                },
                capture_output=True,
                stdin=subprocess.DEVNULL,
                text=True,
                timeout=90,
            )
        finally:
            service.shutdown()
            thread.join()

    return result, endpoint, receipts


def verify_wire_requests(requests, scenario, count):
    assert len(requests) == count
    for method, path, headers in requests:
        assert method == ("PUT" if scenario == "raw" else "POST")
        assert path == "/upload"
        assert headers["Authorization"] == "Bearer fake-test-secret"
        assert headers["x-studio-test"] == "fixture"

    if scenario in {"retry", "interrupt-retry"}:
        assert requests[0][2]["Idempotency-Key"] == requests[1][2]["Idempotency-Key"]


def verify_wire_receipts(receipts, endpoint, requests, archives, scenario):
    committed = list(receipts.glob("*.json"))
    if scenario == "policy":
        assert archives[0] == archives[1]
        first, second = (headers for _, _, headers in requests)
        assert first["Idempotency-Key"] != second["Idempotency-Key"]
        for headers, policy_bytes, warnings, explained in (
            (first, b"QA", 2, 1),
            (second, b"release", 0, 0),
        ):
            digest = sha256(policy_bytes).hexdigest()
            assert {name.lower(): value for name, value in headers.items()}[
                "x-darkhephy-content-report-sha256"
            ] == digest
            doc = json.loads(
                (receipts / f"{headers['Idempotency-Key']}.json").read_text()
            )
            assert doc["content_policy"] == {
                "report_sha256": digest,
                "warnings": warnings,
                "explained_unexpected": explained,
            }

        assert len(committed) == 2
        return

    if scenario not in {"raw", "multipart", "json", "retry", "interrupt-retry"}:
        assert committed == []
        return

    (receipt,) = committed
    raw_receipt = receipt.read_text()
    assert "fake-test-secret" not in raw_receipt
    assert endpoint not in raw_receipt
    doc = json.loads(raw_receipt)
    assert doc["destination_sha256"] == sha256(endpoint.encode()).hexdigest()
    assert doc["archive"]["sha256"] == sha256(archives[-1]).hexdigest()
    assert doc["archive"]["bytes"] == len(archives[-1])
    with ZipFile(BytesIO(archives[-1])) as zipped:
        assert zipped.read("game/artifact.pak") == b"abc"
        assert zipped.read("game/large.pak") == b"\x9a" * (3 * 1024 * 1024 + 2)


@pytest.mark.parametrize(
    "scenario,count",
    [
        ("raw", 1),
        ("multipart", 1),
        ("json", 1),
        ("retry", 2),
        ("interrupt-retry", 2),
        ("interrupt", 1),
        ("redirect", 1),
        ("conflict", 1),
        ("mismatch", 1),
        ("missing", 1),
        ("tamper", 0),
        ("policy", 2),
    ],
)
def test_http_wire_and_replay(tmp_path, scenario, count):
    fixture = http_test_runner()
    requests = []
    archives = []
    handler = studio_handler(scenario, requests, archives)
    result, endpoint, receipts = run_wire_fixture(tmp_path, fixture, scenario, handler)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "fake-test-secret" not in result.stdout + result.stderr
    verify_wire_requests(requests, scenario, count)
    verify_wire_receipts(receipts, endpoint, requests, archives, scenario)
