"""Bundle the binaries tested for one SHA with that revision's notices."""

import gzip
import hashlib
from pathlib import Path
import sys
import tarfile
import zipfile


ARCHIVES = {
    "windows-x64": "darkhephy-windows-x64.zip",
    "linux": "darkhephy-linux.tar.gz",
    "macos": "darkhephy-macos.tar.gz",
}


def write_zip(output, files):
    with zipfile.ZipFile(output, "w") as archive:
        for path in files:
            info = zipfile.ZipInfo(path.name)
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(
                info, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED
            )


def write_tar(output, files, binary):
    with (
        output.open("wb") as raw,
        gzip.GzipFile(filename="", fileobj=raw, mode="wb", mtime=0) as stream,
    ):
        with tarfile.open(fileobj=stream, mode="w|") as archive:
            for path in files:
                member = tarfile.TarInfo(path.name)
                member.mode = 0o755 if path.name == binary else 0o644
                member.size = path.stat().st_size
                with path.open("rb") as content:
                    archive.addfile(member, content)


def package(sha, source, bundles, assets):
    assets.mkdir()
    checksums = {}
    for host, name in ARCHIVES.items():
        binary = "darkhephy.exe" if host == "windows-x64" else "darkhephy"
        files = [
            bundles / f"darkhephy-{sha}-{host}" / binary,
            source / "LICENSE",
            source / "credits.txt",
        ]
        output = assets / name
        # Fixed archive metadata keeps a publish retry byte-identical for the same tested files.
        if host == "windows-x64":
            write_zip(output, files)
        else:
            write_tar(output, files, binary)

        checksums[name] = hashlib.sha256(output.read_bytes()).hexdigest()

    manifest = "".join(f"{checksums[name]}  {name}\n" for name in sorted(checksums))
    (assets / "SHA256SUMS").write_text(manifest, encoding="ascii", newline="\n")


if __name__ == "__main__":
    package(sys.argv[1], Path.cwd(), Path("bundles"), Path("assets"))
