"""Independent catalogue byte and semantic oracle for the five reference packs."""
from pathlib import Path
import csv
import hashlib
import json
import os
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
FIELDS = [
    "Language","Chipset","Platform","Media","Contributor","Modification",
    "Variant","CPU","Memory","Video","Disks","Display","Audio","Compilation",
    "CoverDisk","CrackGroup","DemoGroup","Publisher","Layout","ArchiveForm",
    "Magazine","Edition","Version","SPS"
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


def expected_records(path):
    with path.open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))

def expected_facts(text):
    result = []
    for item in text.rstrip(";").split(";"):
        if not item:
            continue
        values = item.split(":")
        result.append((values[0], int(values[1]), int(values[2]),
                       int(values[3]), int(values[6]), int(values[8]),
                       int(values[9])))
    return result

def decode(path, expected, expected_count, parser_rows=None):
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
    raw_keys = [row[0] for row in title_rows]
    fold_key = lambda key: bytes(
        value - 32 if ord("a") <= value <= ord("z") else value
        for value in key)
    if raw_keys != sorted(raw_keys, key=lambda key: (fold_key(key), key)):
        raise RuntimeError(f"{path}: independent title ordering mismatch")

    aliases = data[sections[2][0]:sum(sections[2])]
    displays = {}
    alias_offset = 0
    while alias_offset < len(aliases):
        title_index = be32(aliases, alias_offset)
        length = be16(aliases, alias_offset + 4)
        displays[title_index] = aliases[alias_offset + 6:
                                       alias_offset + 6 + length]
        alias_offset += (6 + length + 3) & ~3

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
    definitions = data[sections[5][0]:sum(sections[5])]
    definition_set = set()
    definition_offset = 2
    for _ in range(be16(definitions, 0)):
        field = definitions[definition_offset]
        definition_id = be16(definitions, definition_offset + 2)
        description_length = be16(definitions, definition_offset + 4)
        base_length = be16(definitions, definition_offset + 6)
        definition_set.add((field, definition_id))
        definition_offset += (
            8 + description_length + base_length +
            ((8 + description_length + base_length) & 1))
    extension_data = data[sections[7][0]:sum(sections[7])]
    extension_rows = []
    extension_offset = 0
    while extension_offset < len(extension_data) and len(extension_data) - extension_offset > 3:
        fact_count = be16(extension_data, extension_offset)
        source_platform = be16(extension_data, extension_offset + 2)
        resolved_platform = be16(extension_data, extension_offset + 4)
        facts = []
        for i in range(fact_count):
            fact = extension_offset + 6 + i * 13
            facts.append((FIELDS[extension_data[fact]],
                          be16(extension_data, fact + 1),
                          be16(extension_data, fact + 3),
                          be32(extension_data, fact + 5),
                          be16(extension_data, fact + 11),
                          extension_data[fact + 9],
                          extension_data[fact + 10]))
        extension_rows.append((source_platform, resolved_platform, facts))
        raw_length = 6 + fact_count * 13
        extension_offset += raw_length
        if raw_length & 1:
            if extension_data[extension_offset] != 0:
                raise RuntimeError(f"{path}: non-canonical extension padding")
            extension_offset += 1
    decoded = []
    semantic = []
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
        extension_index = be16(variants, variant_offset + 10)
        platforms_and_facts = ((0, 0, []) if extension_index == 0xffff
                              else extension_rows[extension_index])
        source_platform, resolved_platform, facts = platforms_and_facts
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
        required_definitions = [(fact[0], fact[1]) for fact in facts
                                if fact[1]]
        for field, _, qualifier, _, _, _, _ in facts:
            if not qualifier:
                continue
            if field == "Contributor":
                required_definitions.append(("Modification", qualifier))
            elif field == "Memory":
                if qualifier > 3:
                    raise RuntimeError(
                        f"{path}: invalid Memory pool tag {qualifier}")
            else:
                raise RuntimeError(
                    f"{path}: qualifier on non-qualifying field {field}")
        for field, value_id in required_definitions:
            field_index = FIELDS.index(field)
            if (field_index, value_id) not in definition_set:
                raise RuntimeError(f"{path}: missing definition {field}:{value_id}")
        for platform in (source_platform, resolved_platform):
            if platform and (FIELDS.index("Platform"), platform) not in definition_set:
                raise RuntimeError(f"{path}: missing platform definition {platform}")
        display = displays.get(title_index, key)
        semantic.append((bytes(name), key, display,
                         be16(variants, variant_offset + 4),
                         source_platform, resolved_platform, facts))

    source = sorted((r["name"], r["size"], r["crc"], r["present"], r["valid"])
                    for r in expected)
    if sorted(decoded) != source or len(decoded) != expected_count:
        raise RuntimeError(f"{path}: archive semantic mismatch")
    for _, first, count in title_rows:
        names = [row[0] for row in decoded[first:first + count]]
        if names != sorted(names):
            raise RuntimeError(f"{path}: archive ordering mismatch within title")
    if parser_rows is not None:
        expected_semantic = []
        for row in parser_rows:
            expected_semantic.append((
                row["Archive"].encode(), row["RawKey"].encode(),
                row["DisplayTitle"].encode(), int(row["LanguageMask"]),
                int(row["OriginalPlatform"]), int(row["ResolvedPlatform"]),
                expected_facts(row["Facts"])))
        actual_sorted = sorted(semantic, key=repr)
        expected_sorted = sorted(expected_semantic, key=repr)
        if actual_sorted != expected_sorted:
            for actual_row, expected_row in zip(actual_sorted, expected_sorted):
                if actual_row != expected_row:
                    raise RuntimeError(
                        f"{path}: typed mismatch actual={actual_row!r} "
                        f"expected={expected_row!r}")
            raise RuntimeError(f"{path}: typed metadata count mismatch")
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
        ("archive-length", 0, 0, True),
        ("variant-count", 48, 0xff, True),
        ("wrong-prefix", 0, 0, True),
        ("nul-title", 0, 0, True),
        ("invalid-fact-field", 0, 0, True),
        ("extension-padding", 0, 0, True),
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
        elif name == "archive-length":
            archive = be32(data, 64 + 4 * 8)
            data[archive + 10:archive + 12] = struct.pack(">H", 0xffff)
        elif name == "variant-count":
            data[offset:offset + 4] = struct.pack(">I", 0x40000000)
        elif name == "wrong-prefix":
            prefix = be32(data, 64)
            data[prefix:prefix + 2] = struct.pack(">H", 0xffff)
        elif name == "nul-title":
            title = be32(data, 72)
            data[title + 8] = 0
        elif name == "invalid-fact-field":
            extension = be32(data, 120)
            data[extension + 6] = 255
        elif name == "extension-padding":
            extension = be32(data, 120)
            length = be32(data, 124)
            cursor = 0
            changed = False
            while cursor + 6 <= length:
                raw = 6 + be16(data, extension + cursor) * 13
                padded = raw + (raw & 1)
                if padded != raw and cursor + padded <= length:
                    data[extension + cursor + raw] = 0x7f
                    changed = True
                    break
                cursor += padded
            if not changed:
                raise RuntimeError("fixture has no odd extension block")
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

def recovery_checks(build, reader, source, pack, dat):
    active = Path(str(source) + ".recovery")
    backup = Path(str(active) + ".backup")
    shutil.copyfile(source, active)
    os.replace(active, backup)
    subprocess.run([str(reader.resolve()), str(active)], cwd=ROOT, check=True)
    if not active.exists() or backup.exists():
        raise RuntimeError("verified backup was not restored to active path")
    shutil.copyfile(source, backup)
    active.write_bytes(b"broken-active")
    subprocess.run([str(reader.resolve()), str(active)], cwd=ROOT, check=True)
    if active.read_bytes() != source.read_bytes():
        raise RuntimeError("corrupt active catalogue was not replaced by backup")
    invalid = b"invalid-backup"
    backup.write_bytes(invalid)
    subprocess.run([str(reader.resolve()), str(active)], cwd=ROOT, check=True)
    if backup.read_bytes() != invalid:
        raise RuntimeError("valid active catalogue lost unrelated backup data")
    backup.unlink()
    active.write_bytes(b"broken-active")
    shutil.copyfile(source, backup)
    subprocess.run([str(build.resolve()), "assets/defs", pack, str(dat),
                    str(active)], cwd=ROOT, check=True)
    if backup.read_bytes() != source.read_bytes():
        raise RuntimeError("corrupt active replacement discarded verified backup")
    subprocess.run([str(reader.resolve()), "--full", str(active)],
                   cwd=ROOT, check=True)
    active.unlink()
    backup.unlink()
    previous = Path(str(active) + ".previous")
    if previous.exists():
        previous.unlink()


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
        audit = ROOT / "build" / "host" / mode / "parser_audit.exe"
        audit_prefix = output / f"{pack}-audit"
        subprocess.run([str(audit.resolve()), "assets/defs", pack, str(source),
                        str(audit_prefix), "--quiet"], cwd=ROOT, check=True)
        evidence[pack] = decode(
            catalogue, parse_source(source), count,
            expected_records(Path(str(audit_prefix) + ".records.csv")))
        subprocess.run([str(test.resolve()), "assets/defs", pack, str(source),
                        str(output / f"{pack}-test.cat")], cwd=ROOT, check=True,
                       stdout=subprocess.DEVNULL)
        if pack == "Games":
            corruption_checks(reader, catalogue, output)
            recovery_checks(build, reader, catalogue, pack, source)
    wrong = subprocess.run(
        [str(build.resolve()), "assets/defs", "Games",
         str(ROOT / "assets/dats/DemB(2026-04-20).dat"),
         str(output / "wrong-pack.cat")], cwd=ROOT,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if wrong.returncode != 20:
        raise RuntimeError("wrong DAT pack was accepted")
    from parser_verify import prepare
    prepare()
    custom_defs = ROOT / "build/parser-fixtures/custom-pack"
    custom_dat = ROOT / "build/parser-fixtures/Bonus.dat"
    subprocess.run([str(build.resolve()), str(custom_defs), "Bonus",
                    str(custom_dat), str(output / "Bonus.cat")],
                   cwd=ROOT, check=True)
    decode(output / "Bonus.cat", parse_source(custom_dat), 1)
    changed_dat = output / "Changed-DemosBeta.dat"
    changed_text = (ROOT / "assets/dats/DemB(2026-04-20).dat").read_text(
        encoding="utf-8")
    changed_text = changed_text.replace('size="', 'size="1', 1)
    changed_dat.write_text(changed_text, encoding="utf-8")
    changed_cat = output / "Changed-DemosBeta.cat"
    subprocess.run([str(build.resolve()), "assets/defs", "DemosBeta",
                    str(changed_dat), str(changed_cat)], cwd=ROOT, check=True)
    baseline = (output / "DemosBeta.cat").read_bytes()
    changed = changed_cat.read_bytes()
    if be32(baseline, 32) == be32(changed, 32):
        raise RuntimeError("source identity did not change with archive size")
    if be32(baseline, 24) != be32(changed, 24):
        raise RuntimeError("release identity changed with content-only DAT edit")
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
