"""Repack a local APK before zipalign and signing."""

import argparse
from pathlib import Path
import re
import shutil
import struct
import zipfile


SIGNATURE = re.compile(r"^META-INF/(?:[^/]+\.(?:RSA|DSA|EC|SF)|MANIFEST\.MF)$", re.I)


def repack(source, destination, additions):
    if source.resolve() == destination.resolve():
        raise ValueError("APK input and output must be different files")
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(destination, "w") as result:
        for item in original.infolist():
            name = item.filename
            if SIGNATURE.fullmatch(name) or name in additions:
                continue
            copy = zipfile.ZipInfo(name, item.date_time)
            copy.external_attr = item.external_attr
            copy.compress_type = zipfile.ZIP_STORED if name == "resources.arsc" or name.startswith("lib/") else item.compress_type
            with original.open(item) as inputs, result.open(copy, "w") as outputs:
                shutil.copyfileobj(inputs, outputs)
        for name, path in additions.items():
            result.write(path, name, compress_type=zipfile.ZIP_STORED)


def verify(apk):
    with zipfile.ZipFile(apk) as archive, apk.open("rb") as raw:
        resources = archive.getinfo("resources.arsc")
        libraries = [item for item in archive.infolist() if item.filename.startswith("lib/") and item.filename.endswith(".so")]
        if not libraries:
            raise ValueError("APK is missing its native libraries")
        for item in [resources, *libraries]:
            raw.seek(item.header_offset)
            signature, *_, name_length, extra_length = struct.unpack("<4s5H3I2H", raw.read(30))
            if signature != b"PK\x03\x04":
                raise ValueError(f"{item.filename}: invalid ZIP local header")
            offset = item.header_offset + 30 + name_length + extra_length
            alignment = 4 if item is resources else 16384
            if item.compress_type != zipfile.ZIP_STORED or offset % alignment:
                raise ValueError(f"{item.filename}: expected ZIP_STORED with {alignment}-byte alignment")
        for item in libraries:
            with archive.open(item) as library:
                header = library.read(64)
                if header[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", header, 18)[0] != 183:
                    raise ValueError(f"{item.filename}: expected little-endian ARM64 ELF")
                table_offset = struct.unpack_from("<Q", header, 32)[0]
                entry_size, entry_count = struct.unpack_from("<HH", header, 54)
                library.seek(table_offset)
                loads = 0
                for index in range(entry_count):
                    entry = library.read(entry_size)
                    segment_type, _, file_offset, address, _, _, _, alignment = struct.unpack_from("<II6Q", entry)
                    if segment_type == 1:
                        loads += 1
                        if alignment < 16384 or (file_offset - address) % 16384:
                            raise ValueError(f"{item.filename}: PT_LOAD {index} is not 16 KB compatible")
                if not loads:
                    raise ValueError(f"{item.filename}: no PT_LOAD segments")
        print(f"Stored resources.arsc (4-byte aligned) and {len(libraries)} ARM64 libraries (16 KB ZIP and ELF alignment)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", nargs="?", type=Path)
    parser.add_argument("--add", action="append", default=[], metavar="ENTRY=FILE")
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if args.verify:
        verify(args.source)
    elif args.destination is not None:
        additions = {entry: Path(path) for entry, path in (assignment.split("=", 1) for assignment in args.add)}
        repack(args.source, args.destination, additions)
    else:
        parser.error("specify a destination or --verify")


if __name__ == "__main__":
    main()
