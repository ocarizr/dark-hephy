"""Private, bounded HTTPS receiver for the ART-06 qualification."""

import argparse
import base64
from email.parser import BytesHeaderParser
from hashlib import file_digest
from hmac import compare_digest
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import mmap
import os
from pathlib import Path
import re
import shutil
import socket
import ssl
from tempfile import TemporaryDirectory

BLOCK = 1024 * 1024
METADATA_LIMIT = 64 * 1024
KEY_PATTERN = re.compile(r"[a-f0-9]{64}")
CHANNEL = "harbor-qa"
FILE_FIELD = "package_file"
METADATA_FIELD = "build_data"


def copy_bytes(source, destination, size):
    while size:
        chunk = source.read(min(BLOCK, size))
        if not chunk:
            raise ValueError("truncated upload")

        destination.write(chunk)
        size -= len(chunk)


def digest(path):
    with path.open("rb") as stream:
        return file_digest(stream, "sha256").hexdigest()


def multipart_part(data, offset):
    end = data.find(b"\r\n\r\n", offset, offset + METADATA_LIMIT)
    if end < 0:
        raise ValueError("missing part headers")

    return BytesHeaderParser().parsebytes(data[offset:end]), end + 4


def decode_upload(wire, archive, headers):
    content_type = headers.get_content_type()
    if content_type == "application/zip":
        wire.rename(archive)
        return headers.get_filename(), {}

    with (
        wire.open("rb") as source,
        mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data,
        archive.open("wb") as destination,
    ):
        if content_type == "application/json":
            tail = ('"' + FILE_FIELD + '":"').encode()
            start = data.find(tail, 0, METADATA_LIMIT)
            if start < 0 or data[-2:] != b'"}':
                raise ValueError("unexpected JSON upload layout")

            metadata = json.loads(data[:start] + tail + b'"}')
            del metadata[FILE_FIELD]
            for offset in range(start + len(tail), len(data) - 2, BLOCK):
                chunk = data[offset : min(offset + BLOCK, len(data) - 2)]
                destination.write(base64.b64decode(chunk, validate=True))

            return headers.get_filename(), metadata

        if content_type != "multipart/form-data":
            raise ValueError("unsupported upload type")

        boundary = b"--" + headers.get_boundary().encode("ascii")
        prefix = boundary + b"\r\n"
        middle = b"\r\n" + prefix
        suffix = b"\r\n" + boundary + b"--\r\n"
        if data[: len(prefix)] != prefix or data[-len(suffix) :] != suffix:
            raise ValueError("invalid multipart envelope")

        metadata_headers, start = multipart_part(data, len(prefix))
        end = data.find(middle, start, start + METADATA_LIMIT)
        if (
            end < 0
            or metadata_headers.get_content_type() != "application/json"
            or metadata_headers.get_param("name", header="content-disposition")
            != METADATA_FIELD
        ):
            raise ValueError("unexpected metadata part")

        file_headers, offset = multipart_part(data, end + len(middle))
        if (
            file_headers.get_content_type() != "application/zip"
            or file_headers.get_param("name", header="content-disposition")
            != FILE_FIELD
        ):
            raise ValueError("unexpected archive part")

        data.seek(offset)
        copy_bytes(data, destination, len(data) - len(suffix) - offset)
        return file_headers.get_filename(), json.loads(data[start:end])


class Receiver(BaseHTTPRequestHandler):
    def log_message(self, *_args):
        pass

    def reply(self, status, headers=()):
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, str(value))

        self.end_headers()

    def authorized(self):
        return compare_digest(
            self.headers.get("Authorization", "").encode(),
            self.server.authorization,
        )

    def do_GET(self):
        if self.path == "/health":
            self.reply(HTTPStatus.NO_CONTENT)
            return

        if not self.authorized():
            self.reply(HTTPStatus.UNAUTHORIZED)
            return

        route, _, key = self.path.rpartition("/")
        if route not in ("/download", "/record") or not KEY_PATTERN.fullmatch(key):
            self.reply(HTTPStatus.NOT_FOUND)
            return

        filename = "archive.zip" if route == "/download" else "request.json"
        path = self.server.root / key / filename
        if not path.is_file():
            self.reply(HTTPStatus.NOT_FOUND)
            return

        with path.open("rb") as stream:
            self.reply(HTTPStatus.OK, (("Content-Length", path.stat().st_size),))
            shutil.copyfileobj(stream, self.wfile, BLOCK)

    def do_PUT(self):
        self.do_POST()

    def do_POST(self):
        upload = self.validate_upload()
        if upload is None:
            return

        route, key, size = upload
        self.connection.settimeout(30)
        try:
            record, replay = self.store(key, size)
        except (ValueError, AttributeError, UnicodeError):
            self.reply(HTTPStatus.BAD_REQUEST)
            return
        except FileExistsError:
            self.reply(HTTPStatus.CONFLICT)
            return
        except (ConnectionError, TimeoutError):
            return

        if route == "/retry" and not replay:
            self.connection.shutdown(socket.SHUT_RDWR)
            return

        prefix = "X-Verified" if route == "/multipart" else "X-Artifact"
        confirmed_size = record["bytes"] - int(route == "/bad-confirmation")
        self.reply(
            HTTPStatus.OK if replay else HTTPStatus.CREATED,
            (
                (prefix + "-Sha256", record["sha256"]),
                (prefix + "-Size", confirmed_size),
            ),
        )

    def validate_upload(self):
        route = self.path
        if route not in ("/raw", "/multipart", "/json", "/retry", "/bad-confirmation"):
            self.reply(HTTPStatus.NOT_FOUND)
            return None

        expected_method = "POST" if route == "/multipart" else "PUT"
        if (
            self.command != expected_method
            or self.headers.get("X-Artifact-Channel") != CHANNEL
        ):
            self.reply(HTTPStatus.BAD_REQUEST)
            return None

        if not self.authorized():
            self.reply(HTTPStatus.UNAUTHORIZED)
            return None

        key = self.headers.get("Idempotency-Key", "")
        size = self.headers.get("Content-Length", "")
        if not KEY_PATTERN.fullmatch(key) or not re.fullmatch(r"[0-9]{1,12}", size):
            self.reply(HTTPStatus.BAD_REQUEST)
            return None

        size = int(size)
        if size == 0 or 2 * size + self.server.stored_bytes > self.server.budget:
            self.reply(HTTPStatus.REQUEST_ENTITY_TOO_LARGE)
            return None

        return route, key, size

    def store(self, key, size):
        target = self.server.root / key
        with TemporaryDirectory(dir=self.server.root) as scratch:
            stage = Path(scratch) / "commit"
            stage.mkdir()
            wire = Path(scratch) / "wire"
            with wire.open("wb") as stream:
                copy_bytes(self.rfile, stream, size)

            expected_type = {
                "/multipart": "multipart/form-data",
                "/json": "application/json",
            }.get(self.path, "application/zip")
            if self.headers.get_content_type() != expected_type:
                raise ValueError("unexpected route encoding")

            archive = stage / "archive.zip"
            filename, metadata = decode_upload(wire, archive, self.headers)
            if (
                not filename
                or not filename.endswith(".zip")
                or "/" in filename
                or "\\" in filename
            ):
                raise ValueError("missing or invalid archive filename")

            with archive.open("r+b") as stream:
                os.fsync(stream.fileno())

            record = {
                "method": self.command,
                "route": self.path,
                "filename": filename,
                "metadata": metadata,
                "bytes": archive.stat().st_size,
                "sha256": digest(archive),
            }
            if target.exists():
                existing = json.loads(
                    (target / "request.json").read_text(encoding="utf-8")
                )
                existing_archive = target / "archive.zip"
                if (
                    existing != record
                    or existing_archive.stat().st_size != record["bytes"]
                    or digest(existing_archive) != record["sha256"]
                ):
                    raise FileExistsError(target)

                return record, True

            with (stage / "request.json").open("w", encoding="utf-8") as stream:
                json.dump(record, stream)
                stream.flush()
                os.fsync(stream.fileno())

            stage.rename(target)
            self.server.stored_bytes += record["bytes"]
            return record, False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--certificate", type=Path, required=True)
    parser.add_argument("--key", type=Path, required=True)
    parser.add_argument("--token-file", type=Path, required=True)
    parser.add_argument("--port", type=int, default=18443)
    parser.add_argument("--budget", type=int, required=True)
    args = parser.parse_args()
    args.root.mkdir(exist_ok=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(args.certificate, args.key)
    with HTTPServer(("127.0.0.1", args.port), Receiver) as server:
        server.root = args.root
        server.authorization = b"Bearer " + args.token_file.read_bytes().strip()
        server.budget = args.budget
        server.stored_bytes = sum(
            path.stat().st_size for path in args.root.glob("*/archive.zip")
        )
        server.socket = context.wrap_socket(server.socket, server_side=True)
        server.serve_forever()


if __name__ == "__main__":
    main()
