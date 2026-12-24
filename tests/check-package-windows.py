"""Validate the distributable Windows x64 ZIP and its plugin binary."""

import argparse
from pathlib import Path
import re
import struct
import zipfile


ROOT = Path(__file__).resolve().parents[1]
EXPECTED_FILES = {
    "LICENSE.txt",
    "stream-share/bin/64bit/stream-share.dll",
    "stream-share/data/locale/en-US.ini",
    "stream-share/data/locale/ja-JP.ini",
}


def check_package(path: Path) -> None:
    with zipfile.ZipFile(path) as archive:
        files = [entry.filename for entry in archive.infolist() if not entry.is_dir()]
        if len(files) != len(EXPECTED_FILES) or set(files) != EXPECTED_FILES:
            raise ValueError(f"Unexpected ZIP contents: {files}")
        if archive.testzip() is not None:
            raise ValueError("ZIP contains a corrupted file")
        license_text = archive.read("LICENSE.txt").decode("utf-8").replace("\r\n", "\n")
        if "GPL-2.0-or-later" not in license_text or not license_text.endswith(
            (ROOT / "LICENSE").read_text(encoding="utf-8")
        ):
            raise ValueError("Missing license notice or GPL text")

        for language in ("en-US", "ja-JP"):
            locale = f"data/locale/{language}.ini"
            packaged_text = archive.read(f"stream-share/{locale}").decode("utf-8")
            source_text = (ROOT / locale).read_text(encoding="utf-8")
            if packaged_text.replace("\r\n", "\n") != source_text:
                raise ValueError(f"ZIP locale does not match the source: {language}")

        dll = archive.read("stream-share/bin/64bit/stream-share.dll")
        if len(dll) < 64 or dll[:2] != b"MZ":
            raise ValueError("Plugin is not a Windows executable")
        pe_offset = struct.unpack_from("<I", dll, 0x3C)[0]
        if pe_offset < 64 or pe_offset + 26 > len(dll):
            raise ValueError("Invalid PE header offset")
        if dll[pe_offset : pe_offset + 4] != b"PE\0\0":
            raise ValueError("Invalid PE signature")
        machine = struct.unpack_from("<H", dll, pe_offset + 4)[0]
        characteristics = struct.unpack_from("<H", dll, pe_offset + 22)[0]
        optional_magic = struct.unpack_from("<H", dll, pe_offset + 24)[0]
        if machine != 0x8664 or optional_magic != 0x20B or not characteristics & 0x2000:
            raise ValueError("Plugin must be a 64-bit x86 Windows DLL")


def main() -> None:
    version = re.search(
        r"project\(stream-share VERSION ([\d.]+)",
        (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"),
    )
    if not version:
        raise ValueError("Project version not found in CMakeLists.txt")
    default_zip = (
        ROOT
        / "build-release-windows-x64"
        / "packages"
        / f"stream-share-{version.group(1)}-windows-x64-preview.zip"
    )
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", nargs="?", type=Path, default=default_zip)
    args = parser.parse_args()
    check_package(args.archive)
    print(f"Windows x64 package verified: {args.archive}")


if __name__ == "__main__":
    main()
