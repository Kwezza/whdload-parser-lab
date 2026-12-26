"""Independent catalogue byte and semantic oracle for the five reference packs."""
from pathlib import Path
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
PACKS = [
    ("Games", "Game(2026-04-17).dat", 3973),
    ("Demos", "Demo(2026-03-23).dat", 904),
    ("Magazines", "Mags(2025-07-24).dat", 104),
    ("GamesBeta", "GamB(2026-04-26).dat", 128),
    ("DemosBeta", "DemB(2026-04-20).dat", 12),
]


def be16(data, offset):
    return struct.unpack_from(">H", data, offset)[0]


def be32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def crc32(data):
    value = 0xffffffff
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xedb88320 if value & 1 else 0)
    return value ^ 0xffffffff


def parse_source(path):
    rows = []
    for rom in ET.parse(path).iter("rom"):
        name = rom.attrib["name"].encode()
        crc = rom.attrib.get("crc")
        rows.append({
            "name": name,
            "size": int(rom.attrib["size"]),
            "crc": int(crc, 16) if crc else 0,
            "present": crc is not None,
            "valid": crc is not None and len(crc) == 8 and
                     all(c in "0123456789abcdefABCDEF" for c in crc),
        })
    return rows


def decode(path, expected, expected_count):
    data = path.read_bytes()
    if data[:8] != b"WHDFCAT\0" or be16(data, 8) != 1 or be16(data, 10) != 128:
        raise RuntimeError(f"{path}: invalid fixed header")
    if be32(data, 20) != len(data):
        raise RuntimeError(f"{path}: invalid file size")
    stored = be32(data, 60)
    checked = bytearray(data)
    checked[60:64] = b"\0\0\0\0"
    if crc32(checked) != stored:
        raise RuntimeError(f"{path}: integrity mismatch")
    sections = [(be32(data, 64 + i * 8), be32(data, 68 + i * 8))
                for i in range(8)]
    end = 128
    for offset, length in sections:
        if offset & 3 or offset < end or offset + length > len(data):
            raise RuntimeError(f"{path}: invalid section")
        end = offset + length
    if end != len(data):
        raise RuntimeError(f"{path}: trailing bytes")

    prefix = data[sections[0][0]:sum(sections[0])]
    key_count = be32(data, 56)
    key_bytes = (key_count * 2 + 3) & ~3
    keys = [be16(prefix, i * 2) for i in range(key_count)]
    boundaries = [be32(prefix, key_bytes + i * 4)
                  for i in range(key_count + 1)]
    if keys != sorted(keys) or len(set(keys)) != len(keys):
        raise RuntimeError(f"{path}: invalid prefix ordering")
    if boundaries[0] != 0 or boundaries[-1] != sections[1][1]:
        raise RuntimeError(f"{path}: invalid prefix coverage")

    titles = data[sections[1][0]:sum(sections[1])]
    title_rows = []
    offset = 0
    for _ in range(be32(data, 44)):
        if offset & 1:
            raise RuntimeError(f"{path}: odd title")
        variant = be32(titles, offset)
        length = be16(titles, offset + 4)
        count = be16(titles, offset + 6)
        raw = titles[offset + 8:offset + 8 + length]
        padded = (8 + length + 1) & ~1
        if any(titles[offset + 8 + length:offset + padded]):
            raise RuntimeError(f"{path}: non-canonical title padding")
        title_rows.append((raw, variant, count))
        offset += padded
    if len(titles) - offset > 3 or any(titles[offset:]):
        raise RuntimeError(f"{path}: invalid title extent")

    dictionaries = data[sections[6][0]:sum(sections[6])]
    suffix_count, version_count = be16(dictionaries, 0), be16(dictionaries, 2)
    payload = 4 + (suffix_count + version_count) * 6
    suffixes = []
    for i in range(suffix_count):
        start = 4 + i * 6
        rel, length = be32(dictionaries, start), be16(dictionaries, start + 4)
        suffixes.append(dictionaries[payload + rel:payload + rel + length])

    variants = data[sections[3][0]:sum(sections[3])]
    archives = data[sections[4][0]:sum(sections[4])]
    decoded = []
    title_index = 0
    for variant_index in range(be32(data, 48)):
        variant_offset = variant_index * 12
        archive_offset = be32(variants, variant_offset)
        while (title_index + 1 < len(title_rows) and
               variant_index >= title_rows[title_index + 1][1]):
            title_index += 1
        if variant_index < title_rows[title_index][1] or \
           variant_index >= title_rows[title_index][1] + title_rows[title_index][2]:
            raise RuntimeError(f"{path}: variant/title grouping")
        key = title_rows[title_index][0]
        size = be32(archives, archive_offset)
        crc = be32(archives, archive_offset + 4)
        flags = be16(archives, archive_offset + 8)
        encoded_length = be16(archives, archive_offset + 10)
        expanded_length = be16(archives, archive_offset + 12)
        encoded = archives[archive_offset + 14:
                           archive_offset + 14 + encoded_length]
        name = bytearray(key if flags & 4 else b"")
        i = 0
        while i < len(encoded):
            token = encoded[i]
            i += 1
            if 0x80 <= token <= 0x9f:
                name.extend(suffixes[token - 0x80])
            elif token == 0xfe:
                if i == len(encoded):
                    raise RuntimeError(f"{path}: truncated literal escape")
                name.append(encoded[i])
                i += 1
            else:
                name.append(token)
        if len(name) != expanded_length:
            raise RuntimeError(f"{path}: expanded name length")
        decoded.append((bytes(name), size, crc, bool(flags & 1), bool(flags & 2)))

    source = sorted((r["name"], r["size"], r["crc"], r["present"], r["valid"])
                    for r in expected)
    if sorted(decoded) != source or len(decoded) != expected_count:
        raise RuntimeError(f"{path}: archive semantic mismatch")
    return {
        "archives": len(decoded),
        "titles": len(title_rows),
        "prefixes": key_count,
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }

def reject(reader, path, full=False):
    args = [str(reader.resolve())]
    if full:
        args.append("--full")
    args.append(str(path))
    result = subprocess.run(args, cwd=ROOT, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)
    if result.returncode != 20:
        raise RuntimeError(f"{path}: malformed catalogue was accepted")


def repair_integrity(data):
    checked = bytearray(data)
    checked[60:64] = b"\0\0\0\0"
    checked[60:64] = struct.pack(">I", crc32(checked))
    return checked


def corruption_checks(reader, source, folder):
    original = source.read_bytes()
    cases = []
    for name, offset, value, repaired in [
        ("magic", 0, 0, False),
        ("version", 9, 2, False),
        ("section-offset", 64, 1, False),
        ("prefix-padding", 0, 0, True),
        ("archive-flags", 0, 0, True),
    ]:
        data = bytearray(original)
        if name == "prefix-padding":
            count = be32(data, 56)
            keys = (count * 2 + 3) & ~3
            if count * 2 != keys:
                data[be32(data, 64) + count * 2] = 1
        elif name == "archive-flags":
            archive = be32(data, 64 + 4 * 8)
            data[archive + 8:archive + 10] = struct.pack(">H", 8)
        else:
            data[offset] = value
        if repaired:
            data = repair_integrity(data)
        cases.append((name, data, False))
    truncated = original[:-1]
    cases.append(("truncated", truncated, False))
    integrity = bytearray(original)
    integrity[-1] ^= 1
    cases.append(("integrity", integrity, True))
    for name, data, full in cases:
        path = folder / f"corrupt-{name}.cat"
        path.write_bytes(data)
        reject(reader, path, full)


def main(mode):
    build = ROOT / "build" / "host" / mode / "catalogue_build.exe"
    test = ROOT / "build" / "host" / mode / "catalogue_test.exe"
    reader = ROOT / "build" / "host" / mode / "catalogue_read.exe"
    output = ROOT / "build" / "catalogue-runtime" / mode
    output.mkdir(parents=True, exist_ok=True)
    evidence = {}
    for pack, filename, count in PACKS:
        source = ROOT / "assets/dats" / filename
        catalogue = output / f"{pack}.cat"
        args = [str(build.resolve()), "assets/defs", pack, str(source), str(catalogue)]
        subprocess.run(args, cwd=ROOT, check=True)
        subprocess.run([str(reader.resolve()), "--full", str(catalogue)],
                       cwd=ROOT, check=True)
        evidence[pack] = decode(catalogue, parse_source(source), count)
        subprocess.run([str(test.resolve()), "assets/defs", pack, str(source),
                        str(output / f"{pack}-test.cat")], cwd=ROOT, check=True,
                       stdout=subprocess.DEVNULL)
        if pack == "Games":
            corruption_checks(reader, catalogue, output)
    missing = output / "defs-missing-ignore"
    missing.mkdir(exist_ok=True)
    for path in (ROOT / "assets/defs").glob("*.csv"):
        shutil.copyfile(path, missing / path.name)
    (missing / "ignore_tokens.csv").unlink(missing_ok=True)
    equivalent = output / "Games-missing-ignore.cat"
    subprocess.run([str(build.resolve()), str(missing), "Games",
                    str(ROOT / "assets/dats/Game(2026-04-17).dat"),
                    str(equivalent)], cwd=ROOT, check=True)
    if equivalent.read_bytes() != (output / "Games.cat").read_bytes():
        raise RuntimeError("missing and absent ignore definitions changed catalogue bytes")
    print("PASS catalogue " + mode + ": all five packs/5121 exact names, sizes, CRCs")
    return evidence


if __name__ == "__main__":
    try:
        print(json.dumps(main(sys.argv[1]), indent=2))
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
