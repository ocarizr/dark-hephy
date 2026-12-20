import hashlib
import tarfile
import zipfile

import pytest

from package_release import package


def test_packages_include_tested_bytes_and_notices_and_are_repeatable(tmp_path):
    sha = "a" * 40
    source = tmp_path / "source"
    source.mkdir()
    notices = {"LICENSE": b"license text", "credits.txt": b"applicable credits"}
    for name, content in notices.items():
        (source / name).write_bytes(content)

    bundles = tmp_path / "bundles"
    for host in ("windows-x64", "linux", "macos"):
        bundle = bundles / f"darkhephy-{sha}-{host}"
        bundle.mkdir(parents=True)
        binary = "darkhephy.exe" if host == "windows-x64" else "darkhephy"
        (bundle / binary).write_bytes(host.encode())

    assets = tmp_path / "assets"
    package(sha, source, bundles, assets)
    with zipfile.ZipFile(assets / "darkhephy-windows-x64.zip") as archive:
        assert {name: archive.read(name) for name in archive.namelist()} == {
            "darkhephy.exe": b"windows-x64",
            **notices,
        }

    for host in ("linux", "macos"):
        with tarfile.open(assets / f"darkhephy-{host}.tar.gz") as archive:
            assert {
                name: archive.extractfile(name).read() for name in archive.getnames()
            } == {
                "darkhephy": host.encode(),
                **notices,
            }
            assert archive.getmember("darkhephy").mode == 0o755

    sums = (assets / "SHA256SUMS").read_text().splitlines()
    assert sums == [
        f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}"
        for path in sorted(assets.glob("darkhephy-*"))
    ]
    repeat = tmp_path / "repeat"
    package(sha, source, bundles, repeat)
    assert (repeat / "SHA256SUMS").read_text().splitlines() == sums

    (bundles / f"darkhephy-{sha}-macos" / "darkhephy").unlink()
    with pytest.raises(FileNotFoundError):
        package(sha, source, bundles, tmp_path / "incomplete")
