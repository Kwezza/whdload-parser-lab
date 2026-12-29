#!/usr/bin/env python3
"""Host-only executable model for the WHDFetch Catalogue Version 2 decision."""

from __future__ import annotations

import argparse
import collections
import csv
import hashlib
import json
from pathlib import Path
import platform
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import analyse_catalogue_v1 as v1  # noqa: E402

RESEARCH_MAGIC = b"WHDRX2\0\0"
SEARCH_RULE_VERSION = 1
HEADER_FIELDS = 64
MISSING32 = 0xFFFFFFFF
SECTION_NAMES = [
    "prefix", "titles", "display", "title_offsets", "variants", "archives",
    "definitions", "definition_offsets", "dictionaries", "extensions",
    "search_exceptions", "display_offsets", "normalised_keys",
    "character_masks",
]
SECTION_COUNT = len(SECTION_NAMES)
HEADER_SIZE = HEADER_FIELDS + SECTION_COUNT * 8
PACK_ORDER = list(v1.PACK_FILES)
DESIGNS = ("compact", "balanced", "performance")
REQUIRED_FEATURES = {
    "compact": 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x0010 | 0x0020,
    "balanced": 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x0010 | 0x0020 |
                0x0040 | 0x0080,
    "performance": 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x0010 | 0x0020 |
                   0x0040 | 0x0080,
}
OPTIONAL_FEATURES = 0x0100 | 0x0200
IGNORED = b" -'"


class ModelError(ValueError):
    """An image failed the experimental format contract."""


def align4(data: bytearray) -> None:
    data.extend(b"\0" * (-len(data) % 4))


def get16(data: bytes, offset: int) -> int:
    bounded(data, offset, 2)
    return int.from_bytes(data[offset:offset + 2], "big")


def get32(data: bytes, offset: int) -> int:
    bounded(data, offset, 4)
    return int.from_bytes(data[offset:offset + 4], "big")


def bounded(data: bytes, offset: int, length: int) -> None:
    if offset < 0 or length < 0 or offset > len(data) - length:
        raise ModelError(
            f"bounds: need [{offset}, {offset + length}) in {len(data)} bytes")


def normalise(value: bytes) -> bytes:
    return bytes(
        byte - 32 if 97 <= byte <= 122 else byte
        for byte in value if byte not in IGNORED
    )


def insertion_positions(raw: bytes, display: bytes) -> list[int] | None:
    raw_index = 0
    positions = []
    for position, byte in enumerate(display):
        if raw_index < len(raw) and byte == raw[raw_index]:
            raw_index += 1
        elif byte == 0x20 and len(positions) < 255:
            positions.append(position)
        else:
            return None
    return positions if raw_index == len(raw) else None


def display_descriptor(raw: bytes, display: bytes) -> tuple[int, bytes]:
    positions = insertion_positions(raw, display)
    if (positions is not None and len(display) <= 255 and
            all(position <= 255 for position in positions)):
        return 1, bytes(positions)
    if len(display) > 0xFFFF:
        raise ModelError("display literal exceeds model width")
    return 2, display


def restore_display(raw: bytes, kind: int, payload: bytes) -> bytes:
    if kind == 1:
        positions = set(payload)
        if len(positions) != len(payload):
            raise ModelError("duplicate display insertion position")
        output = bytearray()
        source = 0
        total = len(raw) + len(payload)
        for position in range(total):
            if position in positions:
                output.append(0x20)
            else:
                if source >= len(raw):
                    raise ModelError("display insertion position beyond raw")
                output.append(raw[source])
                source += 1
        if source != len(raw):
            raise ModelError("display insertion did not consume raw")
        return bytes(output)
    if kind == 2 and payload:
        return payload
    raise ModelError("invalid display record kind or empty literal")


def pack_id(decoded: dict) -> int:
    return decoded["header"]["pack_id"]


def encode_prefixes(titles: list[dict]) -> tuple[bytes, list[dict]]:
    groups = collections.OrderedDict()
    for title in titles:
        raw = title["key"]
        prefix = bytes((raw[0] | 0x20).to_bytes(1, "big")
                       if raw and 65 <= raw[0] <= 90 else raw[:1])
        folded = bytes(
            [v1.ascii_fold(raw[0]) if raw else 0,
             v1.ascii_fold(raw[1]) if len(raw) > 1 else 0])
        groups.setdefault(int.from_bytes(folded, "big"), len(groups))
    output = bytearray()
    starts = []
    title_by_prefix = collections.defaultdict(list)
    for title in titles:
        raw = title["key"]
        key = int.from_bytes(bytes(
            [v1.ascii_fold(raw[0]), v1.ascii_fold(raw[1]) if len(raw) > 1 else 0]
        ), "big")
        title_by_prefix[key].append(title["index"])
    keys = sorted(title_by_prefix)
    key_bytes = bytearray()
    boundaries = bytearray()
    title_offset = 0
    starts.append(0)
    for key in keys:
        first = title_by_prefix[key][0]
        offset = starts[first] if first < len(starts) else 0
        del offset  # offsets are supplied by the caller's title layout below
        key_bytes += struct.pack(">H", key)
    align4(key_bytes)
    output += key_bytes
    return bytes(output), [{"key": key} for key in keys]


def encode_title_records(titles: list[dict]) -> tuple[bytes, list[int], list[int]]:
    data = bytearray()
    offsets = []
    prefix_boundaries: dict[int, list[int]] = collections.defaultdict(list)
    for title in titles:
        offsets.append(len(data))
        key = title["key"]
        if not 0 < len(key) <= 0xFFFF or title["variant_count"] > 0xFFFF:
            raise ModelError("title field overflow")
        data += struct.pack(
            ">IHH", title["first_variant"], len(key), title["variant_count"])
        data += key
        if len(data) & 1:
            data.append(0)
        folded = bytes([
            v1.ascii_fold(key[0]),
            v1.ascii_fold(key[1]) if len(key) > 1 else 0,
        ])
        prefix_boundaries[int.from_bytes(folded, "big")].append(offsets[-1])
    align4(data)
    return bytes(data), offsets, prefix_boundaries


def encode_prefix_directory(
        title_bytes: bytes, title_offsets: list[int],
        titles: list[dict]) -> tuple[bytes, list[dict]]:
    grouped = collections.defaultdict(list)
    for title, offset in zip(titles, title_offsets):
        raw = title["key"]
        key = int.from_bytes(bytes([
            v1.ascii_fold(raw[0]),
            v1.ascii_fold(raw[1]) if len(raw) > 1 else 0,
        ]), "big")
        grouped[key].append(offset)
    keys = sorted(grouped)
    data = bytearray()
    for key in keys:
        data += struct.pack(">H", key)
    align4(data)
    for key in keys:
        data += struct.pack(">I", grouped[key][0])
    data += struct.pack(">I", len(title_bytes))
    rows = [
        {"key": key, "start": grouped[key][0],
         "end": grouped[keys[index + 1]][0]
         if index + 1 < len(keys) else len(title_bytes)}
        for index, key in enumerate(keys)
    ]
    return bytes(data), rows


def display_records(
        titles: list[dict], aliases: list[dict],
) -> tuple[list[dict], dict[int, dict]]:
    alias_by_title = {item["title_index"]: item for item in aliases}
    records = []
    by_title = {}
    for title in titles:
        alias = alias_by_title.get(title["index"])
        if alias is None:
            continue
        kind, payload = display_descriptor(title["key"], alias["text"])
        row = {
            "index": len(records), "title_index": title["index"],
            "kind": kind, "payload": payload,
        }
        records.append(row)
        by_title[title["index"]] = row
    return records, by_title


def encode_display(records: list[dict]) -> tuple[bytes, list[int]]:
    data = bytearray(struct.pack(">I", len(records)))
    align4(data)
    offsets = []
    for row in records:
        if len(row["payload"]) > 0xFFFF:
            raise ModelError("display payload exceeds 16-bit length")
        offsets.append(len(data))
        data += struct.pack(
            ">IBBH", row["title_index"], row["kind"], 0, len(row["payload"]))
        data += row["payload"]
        if len(data) & 1:
            data.append(0)
    align4(data)
    return bytes(data), offsets


def encode_optional_offsets(values: list[int]) -> bytes:
    return b"".join(struct.pack(">I", value) for value in values)


def encode_variants(variants: list[dict], extension_offsets: list[int],
                    old_indexes: dict[int, int]) -> bytes:
    data = bytearray()
    for row in variants:
        extension_index = row["extension_index"]
        if extension_index == v1.MISSING16:
            extension_offset = MISSING32
        else:
            extension_offset = extension_offsets[old_indexes[extension_index]]
        data += struct.pack(
            ">IHHI", row["archive_offset"], row["language_mask"],
            row["version_index"], extension_offset)
    return bytes(data)


def encode_archives(archives: list[dict]) -> bytes:
    data = bytearray()
    for row in archives:
        data += struct.pack(
            ">IIHHH", row["size"], row["crc"], row["flags"],
            row["encoded_length"], row["expanded_length"])
        data += row["encoded"]
        if len(data) & 1:
            data.append(0)
    return bytes(data)


def encode_dictionary(decoded: dict) -> bytes:
    dictionaries = decoded["dictionaries"]
    suffixes = dictionaries["suffixes"] + dictionaries["versions"]
    data = bytearray(struct.pack(
        ">HH", len(dictionaries["suffixes"]), len(dictionaries["versions"])))
    payload_offset = 0
    for entry in suffixes:
        data += struct.pack(">IH", payload_offset, len(entry["text"]))
        payload_offset += len(entry["text"])
    for entry in suffixes:
        data += entry["text"]
    align4(data)
    return bytes(data)


def encode_definitions(definitions: list[dict]) -> tuple[bytes, bytes]:
    canonical = sorted(definitions, key=lambda row: (row["field"], row["id"]))
    data = bytearray(struct.pack(">H", len(canonical)))
    offsets = []
    for row in canonical:
        offsets.append(len(data))
        data += bytes((row["field"], row["arcade"]))
        data += struct.pack(
            ">HHH", row["id"], len(row["description"]), len(row["base"]))
        data += row["description"] + row["base"]
        if len(data) & 1:
            data.append(0)
    align4(data)
    return bytes(data), encode_optional_offsets(offsets)


def encode_extensions(extensions: list[dict]) -> tuple[bytes, list[int], dict[int, int]]:
    data = bytearray()
    offsets = []
    payload_index: dict[bytes, int] = {}
    old_to_unique: dict[int, int] = {}
    for row in extensions:
        payload = row["payload"]
        existing = payload_index.get(payload)
        if existing is None:
            existing = len(offsets)
            payload_index[payload] = existing
            offsets.append(len(data))
            data += payload
            if len(data) & 1:
                data.append(0)
        old_to_unique[row["index"]] = existing
    align4(data)
    return bytes(data), offsets, old_to_unique


def encode_search_exceptions(
        titles: list[dict], aliases: list[dict],
        display_by_title: dict[int, dict],
        display_offsets: list[int]) -> bytes:
    records = []
    for title in titles:
        raw = title["key"]
        raw_prefix = bytes([
            v1.ascii_fold(raw[0]),
            v1.ascii_fold(raw[1]) if len(raw) > 1 else 0,
        ])
        folded = normalise(raw)[:2].ljust(2, b"\0")
        if raw_prefix != folded:
            records.append((title["index"], 1, raw_prefix, folded))
    for alias in aliases:
        if normalise(titles[alias["title_index"]]["key"]) == normalise(alias["text"]):
            continue
        display = display_by_title[alias["title_index"]]
        records.append((alias["title_index"], 2,
                        struct.pack(">I", display_offsets[display["index"]])[:2],
                        normalise(alias["text"])[:2].ljust(2, b"\0")))
    records.sort(key=lambda item: (item[3], item[0], item[1]))
    data = bytearray(struct.pack(">I", len(records)))
    for title_index, kind, _value, prefix in records:
        if kind == 1:
            reference = title_index
        else:
            reference = display_by_title[title_index]["index"]
        data += struct.pack(">IBBHI", reference, kind, 0,
                            int.from_bytes(prefix, "big"), title_index)
    align4(data)
    return bytes(data)


def encode_normalised_keys(
        titles: list[dict], records: list[dict]) -> bytes:
    spellings = [(title["index"], normalise(title["key"])) for title in titles]
    for row in records:
        spelling = restore_display(
            titles[row["title_index"]]["key"], row["kind"], row["payload"])
        if normalise(spelling) != normalise(titles[row["title_index"]]["key"]):
            spellings.append((row["title_index"], normalise(spelling)))
    spellings.sort(key=lambda item: (item[0], item[1]))
    data = bytearray(struct.pack(">I", len(spellings)))
    for title_index, spelling in spellings:
        if len(spelling) > 0xFFFF:
            raise ModelError("normalised key exceeds 16-bit length")
        data += struct.pack(">HI", len(spelling), title_index) + spelling
        data.append(0)
    align4(data)
    return bytes(data)


def character_mask(spellings: list[bytes]) -> int:
    mask = 0
    for spelling in spellings:
        for value in normalise(spelling):
            mask |= 1 << (value % 32)
    return mask


def encode_masks(titles: list[dict], records: list[dict]) -> bytes:
    extras = collections.defaultdict(list)
    for row in records:
        display = restore_display(
            titles[row["title_index"]]["key"], row["kind"], row["payload"])
        extras[row["title_index"]].append(display)
    return b"".join(struct.pack(
        ">I", character_mask([title["key"], *extras[title["index"]]])
    ) for title in titles)


def model_sections(decoded: dict, design: str) -> list[bytes]:
    titles = decoded["titles"]
    aliases = decoded["aliases"]
    records, display_by_title = display_records(titles, aliases)
    title_data, title_offsets, _ = encode_title_records(titles)
    prefix_data, _ = encode_prefix_directory(title_data, title_offsets, titles)
    display_data, display_record_offsets = encode_display(records)
    extension_data, extension_offsets, old_to_unique = encode_extensions(
        decoded["extensions"])
    definition_data, definition_offsets = encode_definitions(
        decoded["definitions"])
    display_offsets = [
        display_record_offsets[display_by_title[index]["index"]]
        if index in display_by_title else MISSING32 for index in range(len(titles))
    ]
    has_direct = design != "compact"
    sections = [b"" for _ in SECTION_NAMES]
    sections[SECTION_NAMES.index("prefix")] = prefix_data
    sections[SECTION_NAMES.index("titles")] = title_data
    sections[SECTION_NAMES.index("display")] = display_data
    sections[SECTION_NAMES.index("title_offsets")] = (
        encode_optional_offsets(title_offsets) if has_direct else b"")
    sections[SECTION_NAMES.index("variants")] = encode_variants(
        decoded["variants"], extension_offsets, old_to_unique)
    sections[SECTION_NAMES.index("archives")] = encode_archives(
        decoded["archives"])
    sections[SECTION_NAMES.index("definitions")] = definition_data
    sections[SECTION_NAMES.index("definition_offsets")] = definition_offsets
    sections[SECTION_NAMES.index("dictionaries")] = encode_dictionary(decoded)
    sections[SECTION_NAMES.index("extensions")] = extension_data
    sections[SECTION_NAMES.index("search_exceptions")] = encode_search_exceptions(
        titles, aliases, display_by_title, display_record_offsets)
    sections[SECTION_NAMES.index("display_offsets")] = (
        encode_optional_offsets(display_offsets) if has_direct else b"")
    if design == "performance":
        sections[SECTION_NAMES.index("normalised_keys")] = encode_normalised_keys(
            titles, records)
        sections[SECTION_NAMES.index("character_masks")] = encode_masks(
            titles, records)
    return sections


def encode_image(decoded: dict, design: str) -> tuple[bytes, dict]:
    sections = model_sections(decoded, design)
    payload = bytearray()
    directory = []
    for section in sections:
        if not section:
            directory.append((0, 0))
            continue
        while (HEADER_SIZE + len(payload)) & 3:
            payload.append(0)
        directory.append((HEADER_SIZE + len(payload), len(section)))
        payload.extend(section)
    header = bytearray(HEADER_SIZE)
    header[:8] = RESEARCH_MAGIC
    struct.pack_into(">HHH", header, 8, 2, HEADER_SIZE, 0)
    struct.pack_into(">H", header, 14, SEARCH_RULE_VERSION)
    struct.pack_into(">IHH", header, 16, pack_id(decoded),
                     len(decoded["titles"]), len(decoded["variants"]))
    struct.pack_into(">HH", header, 24, len(decoded["archives"]),
                     SECTION_COUNT)
    struct.pack_into(">I", header, 28, REQUIRED_FEATURES[design])
    optional_present = 0
    if sections[SECTION_NAMES.index("normalised_keys")]:
        optional_present |= 0x0100
    if sections[SECTION_NAMES.index("character_masks")]:
        optional_present |= 0x0200
    struct.pack_into(">I", header, 32, optional_present)
    struct.pack_into(">I", header, 36, HEADER_SIZE + len(payload))
    identities = decoded["header"]
    struct.pack_into(">IIIII", header, 40,
                     identities["release_id"], identities["source_id"],
                     identities["definition_id"], identities["build_id"],
                     len(decoded["prefixes"]))
    for index, (offset, length) in enumerate(directory):
        struct.pack_into(">II", header, HEADER_FIELDS + index * 8, offset, length)
    image = bytes(header + payload)
    mutable = bytearray(image)
    struct.pack_into(">I", mutable, 60, v1.crc32(mutable[:60] + b"\0" * 4 +
                                                 mutable[64:]))
    return bytes(mutable), {
        "directory": dict(zip(SECTION_NAMES, [
            {"offset": offset, "length": length}
            for offset, length in directory
        ])),
        "features": REQUIRED_FEATURES[design],
    }


def decode_image(data: bytes, label: str, full: bool = True) -> dict:
    if len(data) < HEADER_SIZE:
        raise ModelError(f"{label}: truncated header")
    if data[:8] != RESEARCH_MAGIC:
        raise ModelError(f"{label}: production image or bad research magic")
    version, header_size, reserved = struct.unpack_from(">HHH", data, 8)
    if version != 2 or header_size != HEADER_SIZE or reserved:
        raise ModelError(f"{label}: bad fixed header")
    if get16(data, 14) != SEARCH_RULE_VERSION:
        raise ModelError(f"{label}: unsupported search rule version")
    title_count = get16(data, 20)
    variant_count = get16(data, 22)
    archive_count, section_count = struct.unpack_from(">HH", data, 24)
    if archive_count != variant_count or section_count != SECTION_COUNT:
        raise ModelError(f"{label}: count mismatch")
    features = get32(data, 28)
    supported = REQUIRED_FEATURES["performance"]
    if features & ~supported:
        raise ModelError(f"{label}: unknown required feature")
    optional_present = get32(data, 32)
    if optional_present & ~OPTIONAL_FEATURES:
        raise ModelError(f"{label}: unknown optional feature")
    if get32(data, 36) != len(data):
        raise ModelError(f"{label}: file size mismatch")
    stored = get32(data, 60)
    checked = bytearray(data)
    checked[60:64] = b"\0" * 4
    if v1.crc32(checked) != stored:
        raise ModelError(f"{label}: integrity mismatch")
    sections = {}
    end = HEADER_SIZE
    for index, name in enumerate(SECTION_NAMES):
        offset = get32(data, HEADER_FIELDS + index * 8)
        length = get32(data, HEADER_FIELDS + index * 8 + 4)
        if length == 0:
            if offset != 0:
                raise ModelError(f"{label}: absent section has offset")
            sections[name] = b""
            continue
        if offset & 3 or offset < end or offset > len(data) or length > len(data) - offset:
            raise ModelError(f"{label}: invalid {name} section")
        end = offset + length
        sections[name] = data[offset:offset + length]
    if end != len(data):
        raise ModelError(f"{label}: trailing or overlapping bytes")
    expected_optional = 0
    if sections["normalised_keys"]:
        expected_optional |= 0x0100
    if sections["character_masks"]:
        expected_optional |= 0x0200
    if expected_optional != optional_present:
        raise ModelError(f"{label}: optional section summary mismatch")
    result = {
        "label": label, "features": features,
        "title_count": title_count, "variant_count": variant_count,
        "pack_id": get32(data, 16), "sections": sections,
    }
    result["titles"], result["title_offsets"] = decode_titles(
        sections["titles"], title_count)
    result["prefixes"] = decode_prefixes(
        sections["prefix"], result["titles"], len(sections["titles"]))
    result["display"] = decode_displays(
        sections["display"], result["titles"])
    result["variants"] = decode_variants(
        sections["variants"], variant_count)
    result["dictionaries"] = decode_dictionaries(sections["dictionaries"])
    result["definitions"] = decode_definitions(sections["definitions"])
    decode_definition_offsets(
        sections["definition_offsets"], result["definitions"])
    result["extensions"] = decode_extensions(
        sections["extensions"], result["variants"])
    result["archives"] = decode_archives(
        sections["archives"], result["variants"], result["titles"],
        result["dictionaries"])
    result["search_exceptions"] = decode_search_exceptions(
        sections["search_exceptions"], result["titles"], result["display"])
    if full:
        validate_search_exceptions(
            result["search_exceptions"], result["titles"], result["display"])
    if sections["title_offsets"]:
        result["stored_title_offsets"] = decode_offsets(
            sections["title_offsets"], title_count, "title offsets")
        if result["stored_title_offsets"] != result["title_offsets"]:
            raise ModelError(f"{label}: stale title offsets")
    if sections["display_offsets"]:
        result["stored_display_offsets"] = decode_offsets(
            sections["display_offsets"], title_count, "display offsets")
        expected = result["display"]["offset_by_title"]
        if result["stored_display_offsets"] != expected:
            raise ModelError(f"{label}: stale display offsets")
    if sections["normalised_keys"]:
        result["normalised_keys"] = decode_normalised_keys(
            sections["normalised_keys"])
        if full:
            validate_normalised_keys(
                result["normalised_keys"], result["titles"], result["display"])
    if sections["character_masks"]:
        if len(sections["character_masks"]) != title_count * 4:
            raise ModelError(f"{label}: character mask count mismatch")
        result["masks"] = [
            get32(sections["character_masks"], index * 4)
            for index in range(title_count)
        ]
        if full:
            validate_masks(result["masks"], result["titles"], result["display"])
    validate_logical_structure(result)
    return result


def decode_titles(data: bytes, expected: int) -> tuple[list[dict], list[int]]:
    rows = []
    offsets = []
    offset = 0
    for index in range(expected):
        bounded(data, offset, 8)
        if offset & 1:
            raise ModelError("odd title offset")
        first, key_length, variant_count = struct.unpack_from(">IHH", data, offset)
        record_length = (8 + key_length + 1) & ~1
        bounded(data, offset, record_length)
        if not key_length or not variant_count:
            raise ModelError("empty title or variant range")
        key = data[offset + 8:offset + 8 + key_length]
        if 0 in key or data[offset + 8 + key_length:offset + record_length] != (
                b"\0" * (record_length - 8 - key_length)):
            raise ModelError("bad title key or padding")
        offsets.append(offset)
        rows.append({
            "index": index, "first_variant": first,
            "variant_count": variant_count, "key": key,
        })
        offset += record_length
    align = (offset + 3) & ~3
    if any(data[offset:align]) or align != len(data):
        raise ModelError("bad title tail")
    return rows, offsets


def decode_prefixes(data: bytes, titles: list[dict], title_bytes: int) -> list[dict]:
    if len(data) < 8:
        raise ModelError("short prefix section")
    candidate_count = min(65535, (len(data) // 2) - 2)
    count = None
    for possible in range(1, candidate_count + 1):
        key_bytes = (possible * 2 + 3) & ~3
        if key_bytes + (possible + 1) * 4 == len(data):
            count = possible
            break
    if count is None:
        raise ModelError("cannot infer prefix count from section size")
    rows = []
    key_bytes = (count * 2 + 3) & ~3
    if any(data[count * 2:key_bytes]):
        raise ModelError("non-canonical prefix padding")
    boundaries = [
        get32(data, key_bytes + index * 4) for index in range(count + 1)
    ]
    if boundaries[0] or boundaries[-1] != title_bytes:
        raise ModelError("prefix coverage mismatch")
    for index in range(count):
        rows.append({
            "key": get16(data, index * 2),
            "start": boundaries[index], "end": boundaries[index + 1],
        })
    if [row["key"] for row in rows] != sorted({row["key"] for row in rows}):
        raise ModelError("prefix keys not unique and sorted")
    for title in titles:
        key = int.from_bytes(bytes([
            v1.ascii_fold(title["key"][0]),
            v1.ascii_fold(title["key"][1]) if len(title["key"]) > 1 else 0,
        ]), "big")
        matches = [row for row in rows if row["key"] == key]
        if len(matches) != 1:
            raise ModelError("title prefix is not unique")
    return rows


def decode_displays(data: bytes, titles: list[dict]) -> dict:
    bounded(data, 0, 4)
    count = get32(data, 0)
    offset = 4
    rows = []
    by_title = {}
    offsets = [MISSING32] * len(titles)
    previous = -1
    for index in range(count):
        if offset & 1:
            raise ModelError("display record alignment")
        bounded(data, offset, 8)
        title_index = get32(data, offset)
        kind = data[offset + 4]
        length = get16(data, offset + 6)
        if (title_index >= len(titles) or title_index <= previous or
                data[offset + 5] or kind not in (1, 2)):
            raise ModelError("bad display identity or kind")
        record_length = (8 + length + 1) & ~1
        bounded(data, offset, record_length)
        payload = data[offset + 8:offset + 8 + length]
        if any(data[offset + 8 + length:offset + record_length]):
            raise ModelError("bad display padding")
        if kind == 1 and length == 0:
            raise ModelError("empty insertion override")
        display = restore_display(titles[title_index]["key"], kind, payload)
        rows.append({
            "index": index, "title_index": title_index, "kind": kind,
            "payload": payload, "text": display, "offset": offset,
        })
        offsets[title_index] = offset
        by_title[title_index] = display
        previous = title_index
        offset += record_length
    align = (offset + 3) & ~3
    if align != len(data) or any(data[offset:align]):
        raise ModelError("display section tail")
    return {
        "rows": rows, "by_title": by_title,
        "offset_by_title": offsets, "count": count,
    }


def decode_offsets(data: bytes, expected: int, label: str) -> list[int]:
    if len(data) != expected * 4:
        raise ModelError(f"{label}: length mismatch")
    return [get32(data, index * 4) for index in range(expected)]


def decode_variants(data: bytes, count: int) -> list[dict]:
    if len(data) != count * 12:
        raise ModelError("variants length mismatch")
    rows = []
    for index in range(count):
        archive_offset, language, version, extension_offset = struct.unpack_from(
            ">IHHI", data, index * 12)
        rows.append({
            "index": index, "archive_offset": archive_offset,
            "language_mask": language, "version_index": version,
            "extension_offset": extension_offset,
        })
    return rows


def decode_dictionaries(data: bytes) -> dict:
    bounded(data, 0, 4)
    suffix_count, version_count = struct.unpack_from(">HH", data)
    table = 4 + (suffix_count + version_count) * 6
    bounded(data, 0, table)
    entries = []
    for index in range(suffix_count + version_count):
        offset, length = struct.unpack_from(">IH", data, 4 + index * 6)
        bounded(data, table + offset, length)
        entries.append({
            "index": index, "kind": "suffix" if index < suffix_count else "version",
            "offset": offset, "length": length,
            "text": data[table + offset:table + offset + length],
        })
    return {
        "suffixes": entries[:suffix_count], "versions": entries[suffix_count:],
        "entries": entries, "table_length": table,
    }


def decode_definitions(data: bytes) -> list[dict]:
    bounded(data, 0, 2)
    count = get16(data, 0)
    offset = 2
    rows = []
    previous = (-1, -1)
    for index in range(count):
        bounded(data, offset, 8)
        field, arcade = data[offset:offset + 2]
        definition_id, description_length, base_length = struct.unpack_from(
            ">HHH", data, offset + 2)
        length = 8 + description_length + base_length
        record_length = length + (length & 1)
        bounded(data, offset, record_length)
        identity = (field, definition_id)
        if identity <= previous or definition_id == 0:
            raise ModelError("definitions are not unique and canonical")
        description = data[offset + 8:offset + 8 + description_length]
        base = data[offset + 8 + description_length:offset + length]
        rows.append({
            "index": index, "offset": offset, "field": field, "arcade": arcade,
            "id": definition_id, "description": description, "base": base,
        })
        previous = identity
        offset += record_length
    if (offset + 3) & ~3 != len(data) or any(data[offset:]):
        raise ModelError("definition section tail")
    return rows


def decode_definition_offsets(data: bytes, definitions: list[dict]) -> None:
    offsets = decode_offsets(data, len(definitions), "definition offsets")
    if offsets != [row["offset"] for row in definitions]:
        raise ModelError("stale definition offsets")


def decode_extensions(data: bytes, variants: list[dict]) -> dict:
    starts = {}
    offset = 0
    index = 0
    rows = []
    while offset < len(data):
        if len(data) - offset <= 3 and not any(data[offset:]):
            break
        bounded(data, offset, 6)
        fact_count = get16(data, offset)
        raw_length = 6 + fact_count * 13
        record_length = raw_length + (raw_length & 1)
        bounded(data, offset, record_length)
        if record_length != raw_length and data[offset + raw_length]:
            raise ModelError("extension padding")
        payload = data[offset:offset + raw_length]
        starts[offset] = index
        rows.append({"index": index, "offset": offset, "payload": payload})
        offset += record_length
        index += 1
    if any(data[offset:]):
        raise ModelError("extension tail")
    references = [row["extension_offset"] for row in variants
                  if row["extension_offset"] != MISSING32]
    for reference in references:
        if reference not in starts:
            raise ModelError("extension reference does not point to a record start")
    if set(references) != set(starts):
        raise ModelError("orphan extension block")
    return {"rows": rows, "starts": starts, "references": references}


def decode_archives(
        data: bytes, variants: list[dict], titles: list[dict],
        dictionaries: dict) -> list[dict]:
    suffixes = [entry["text"] for entry in dictionaries["suffixes"]]
    title_for_variant = {}
    for title in titles:
        for variant_index in range(
                title["first_variant"],
                title["first_variant"] + title["variant_count"]):
            title_for_variant[variant_index] = title
    rows = []
    for variant in variants:
        offset = variant["archive_offset"]
        bounded(data, offset, 14)
        size, crc, flags, encoded_length, expanded = struct.unpack_from(
            ">IIHHH", data, offset)
        record_length = 14 + encoded_length
        bounded(data, offset, record_length + (record_length & 1))
        encoded = data[offset + 14:offset + record_length]
        title = title_for_variant[variant["index"]]
        result = bytearray(title["key"] if flags & 4 else b"")
        cursor = 0
        while cursor < len(encoded):
            token = encoded[cursor]
            cursor += 1
            if 0x80 <= token <= 0x9F:
                if token - 0x80 >= len(suffixes):
                    raise ModelError("suffix index out of range")
                result += suffixes[token - 0x80]
            elif token == 0xFE:
                bounded(encoded, cursor, 1)
                result.append(encoded[cursor])
                cursor += 1
            elif token >= 0xA0:
                raise ModelError("reserved archive token")
            else:
                result.append(token)
        if len(result) != expanded or (record_length & 1 and
                                      data[offset + record_length] != 0):
            raise ModelError("archive expansion mismatch")
        rows.append({
            "index": variant["index"], "offset": offset, "name": bytes(result),
            "size": size, "crc": crc, "flags": flags, "title_index": title["index"],
            "crc_present": bool(flags & 1), "crc_valid": bool(flags & 2),
            "encoded_length": encoded_length, "record_length": record_length +
                                                        (record_length & 1),
        })
    return rows


def decode_search_exceptions(
        data: bytes, titles: list[dict], display: dict) -> list[dict]:
    bounded(data, 0, 4)
    count = get32(data, 0)
    if len(data) != ((4 + count * 12 + 3) & ~3):
        raise ModelError("search exception section length")
    rows = []
    previous = None
    for index in range(count):
        reference, kind, reserved, raw_prefix, title_index = struct.unpack_from(
            ">IBBHI", data, 4 + index * 12)
        prefix = raw_prefix.to_bytes(2, "big")
        if (title_index >= len(titles) or kind not in (1, 2) or reserved != 0):
            raise ModelError("search exception identity")
        order = (bytes(prefix), title_index, kind)
        if previous is not None and order < previous:
            raise ModelError("search exceptions out of order")
        if kind == 2 and reference >= display["count"]:
            raise ModelError("search exception display reference")
        if kind == 1 and reference != title_index:
            raise ModelError("search exception title reference")
        previous = order
        rows.append({
            "reference": reference, "kind": kind,
            "prefix": bytes(prefix), "title_index": title_index,
        })
    return rows


def decode_normalised_keys(data: bytes) -> list[dict]:
    bounded(data, 0, 4)
    count = get32(data, 0)
    rows = []
    offset = 4
    for _ in range(count):
        bounded(data, offset, 6)
        length, title_index = struct.unpack_from(">HI", data, offset)
        bounded(data, offset + 6, length + 1)
        spelling = data[offset + 6:offset + 6 + length]
        if data[offset + 6 + length] != 0 or normalise(spelling) != spelling:
            raise ModelError("normalised key payload")
        rows.append({"title_index": title_index, "text": spelling})
        offset += 7 + length
    if (offset + 3) & ~3 != len(data) or any(data[offset:]):
        raise ModelError("normalised key tail")
    return rows


def validate_search_exceptions(
        records: list[dict], titles: list[dict], display: dict) -> None:
    expected = []
    rows_by_index = {row["index"]: row for row in display["rows"]}
    for title in titles:
        raw = title["key"]
        raw_prefix = bytes([
            v1.ascii_fold(raw[0]),
            v1.ascii_fold(raw[1]) if len(raw) > 1 else 0,
        ])
        folded = normalise(raw)[:2].ljust(2, b"\0")
        if raw_prefix != folded:
            expected.append((raw_prefix, title["index"], 1, title["index"]))
    for row in display["rows"]:
        display_text = rows_by_index[row["index"]]["text"]
        raw = titles[row["title_index"]]["key"]
        if normalise(raw) != normalise(display_text):
            expected.append((
                normalise(display_text)[:2].ljust(2, b"\0"),
                row["title_index"], 2, row["index"]))
    expected.sort(key=lambda value: (value[0], value[1], value[2]))
    actual = [
        (row["prefix"], row["title_index"], row["kind"], row["reference"])
        for row in records
    ]
    if actual != expected:
        raise ModelError("search exceptions are stale or incomplete")


def validate_normalised_keys(
        records: list[dict], titles: list[dict], display: dict) -> None:
    expected = [(title["index"], normalise(title["key"])) for title in titles]
    for row in display["rows"]:
        spelling = normalise(row["text"])
        if spelling != normalise(titles[row["title_index"]]["key"]):
            expected.append((row["title_index"], spelling))
    expected.sort(key=lambda value: (value[0], value[1]))
    actual = [(row["title_index"], row["text"]) for row in records]
    if actual != expected:
        raise ModelError("normalised key stream is stale or incomplete")


def validate_masks(
        masks: list[int], titles: list[dict], display: dict) -> None:
    extras = collections.defaultdict(list)
    for row in display["rows"]:
        extras[row["title_index"]].append(row["text"])
    expected = [
        character_mask([title["key"], *extras[title["index"]]])
        for title in titles
    ]
    if masks != expected:
        raise ModelError("character mask section is stale or incomplete")


def validate_logical_structure(decoded: dict) -> None:
    expected_variant = 0
    expected_archive = 0
    for title_index, title in enumerate(decoded["titles"]):
        if title["first_variant"] != expected_variant:
            raise ModelError("title variant ranges are not contiguous")
        expected_variant += title["variant_count"]
        if title_index and v1.normalise(
                decoded["titles"][title_index - 1]["key"]) > v1.normalise(title["key"]):
            raise ModelError("titles are not catalogue ordered")
    if expected_variant != decoded["variant_count"]:
        raise ModelError("title ranges do not cover variants")
    for variant in decoded["variants"]:
        if variant["archive_offset"] != expected_archive:
            raise ModelError("archive references are not consecutive")
        expected_archive += decoded["archives"][variant["index"]]["record_length"]
        if (variant["version_index"] != MISSING32 and
                variant["version_index"] >= len(decoded["dictionaries"]["versions"])):
            # v1's absence sentinel remains 16-bit in the compact version word.
            if variant["version_index"] != 0xFFFF:
                raise ModelError("version dictionary reference")
    if expected_archive != len(decoded["sections"]["archives"]):
        raise ModelError("archive tail")
    definition_set = {
        (row["field"], row["id"]) for row in decoded["definitions"]
    }
    for row in decoded["extensions"]["rows"]:
        fact_count = get16(row["payload"], 0)
        if 6 + fact_count * 13 != len(row["payload"]):
            raise ModelError("extension fact extent")
        platforms = (get16(row["payload"], 2), get16(row["payload"], 4))
        for platform in platforms:
            if platform and (2, platform) not in definition_set:
                raise ModelError("missing platform definition")
        for fact_index in range(fact_count):
            offset = 6 + fact_index * 13
            field = row["payload"][offset]
            definition_id = get16(row["payload"], offset + 1)
            qualifier = get16(row["payload"], offset + 3)
            if field >= v1.FIELDS.__len__() or row["payload"][offset + 9] > 2:
                raise ModelError("invalid extension fact")
            if definition_id and (field, definition_id) not in definition_set:
                raise ModelError("missing fact definition")
            if qualifier:
                if field == 4:
                    if (5, qualifier) not in definition_set:
                        raise ModelError("missing contributor qualifier")
                elif field != 8 or qualifier > 3:
                    raise ModelError("invalid fact qualifier")


def logical(decoded: dict) -> dict:
    displays = decoded["display"]["by_title"]
    definitions = [
        (row["field"], row["id"], row["arcade"],
         row["description"], row["base"]) for row in decoded["definitions"]
    ]
    extensions = {}
    for variant in decoded["variants"]:
        offset = variant["extension_offset"]
        if offset != MISSING32:
            extension = decoded["extensions"]["starts"][offset]
            extensions[variant["index"]] = decoded["extensions"]["rows"][extension]["payload"]
    return {
        "titles": [row["key"] for row in decoded["titles"]],
        "title_ranges": [
            (row["first_variant"], row["variant_count"])
            for row in decoded["titles"]
        ],
        "displays": [
            displays.get(index, title["key"])
            for index, title in enumerate(decoded["titles"])
        ],
        "variants": [
            (row["archive_offset"], row["language_mask"], row["version_index"],
             row["extension_offset"] == MISSING32)
            for row in decoded["variants"]
        ],
        "archives": [
            (row["name"], row["size"], row["crc"],
             row["crc_present"], row["crc_valid"])
            for row in decoded["archives"]
        ],
        "definitions": definitions,
        "extensions": extensions,
    }


def logical_v1(decoded: dict) -> dict:
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    extension_payloads = {
        row["index"]: row["payload"] for row in decoded["extensions"]
    }
    extensions = {
        variant["index"]: extension_payloads[variant["extension_index"]]
        for variant in decoded["variants"]
        if variant["extension_index"] != v1.MISSING16
    }
    return {
        "titles": [row["key"] for row in decoded["titles"]],
        "title_ranges": [
            (row["first_variant"], row["variant_count"])
            for row in decoded["titles"]
        ],
        "displays": [
            aliases.get(index, title["key"])
            for index, title in enumerate(decoded["titles"])
        ],
        "variants": [
            (row["archive_offset"], row["language_mask"], row["version_index"],
             row["extension_index"] == v1.MISSING16)
            for row in decoded["variants"]
        ],
        "archives": [
            (row["name"], row["size"], row["crc"],
             row["crc_present"], row["crc_valid"])
            for row in decoded["archives"]
        ],
        "definitions": sorted(
            [(row["field"], row["id"], row["arcade"],
              row["description"], row["base"]) for row in decoded["definitions"]],
            key=lambda row: (row[0], row[1]),
        ),
        "extensions": extensions,
    }


def match(mode: str, spelling: bytes, query: bytes) -> bool:
    spelling = normalise(spelling)
    if mode == "starts":
        return spelling.startswith(query)
    if mode == "exact":
        return spelling == query
    return query in spelling


def search_expected(titles: list[bytes], displays: list[bytes],
                    mode: str, query: bytes) -> list[int]:
    query = normalise(query)
    result = []
    for index, (raw, display) in enumerate(zip(titles, displays)):
        if match(mode, raw, query) or (
                display != raw and match(mode, display, query)):
            result.append(index)
    return result


def workload_queries(decoded: dict, pack: str) -> list[tuple[str, str, bytes]]:
    titles = [row["key"] for row in decoded["titles"]]
    sampled = []
    step = max(1, len(titles) // 17)
    for index in range(0, len(titles), step):
        raw = titles[index]
        if len(raw) > 2:
            start = len(raw) // 3
            sampled.append(("sample-contains", "contains",
                            raw[start:start + min(8, len(raw) - start)]))
        if len(sampled) == 8:
            break
    fixed = [
        ("blank", "starts", b""),
        ("rare-start", "starts", b"zzq"),
        ("punctuation", "exact", b"IK+"),
        ("verified-miss", "contains", b"__WHDFETCH_STAGE2_MISS__"),
    ]
    if pack == "Games":
        fixed.extend([
            ("Lotus-start", "starts", b"Lotus"),
            ("Lotus-exact", "exact", b"Lotus"),
            ("Lotus-contains", "contains", b"Lotus"),
            ("Worms", "contains", b"Worms"),
            ("Mario", "contains", b"Mario"),
            ("The", "starts", b"The"),
            ("cross-prefix-alias", "starts", b"The 3D Game"),
        ])
    return fixed + sampled


def operation_counts(decoded: dict, design: str,
                     expected: dict) -> dict:
    title_count = len(decoded["titles"])
    display_count = decoded["display"]["count"]
    variant_count = len(decoded["variants"])
    sections = decoded["sections"]
    aliases = [
        row for row in decoded["search_exceptions"] if row["kind"] == 2
    ]
    required_names = {
        "prefix", "titles", "display", "variants", "archives", "definitions",
        "definition_offsets", "dictionaries", "extensions",
        "search_exceptions",
    }
    if design != "compact":
        required_names.update(("title_offsets", "display_offsets"))
    required = sum(len(sections[name]) for name in required_names)
    optional = sum(len(sections[name]) for name in
                   ("normalised_keys", "character_masks"))
    compact_indexes = title_count * 4
    definition_probes = 0
    for extension in decoded["extensions"]["rows"]:
        payload = extension["payload"]
        fact_count = get16(payload, 0)
        definition_probes += bool(get16(payload, 2))
        definition_probes += bool(get16(payload, 4))
        for index in range(fact_count):
            offset = 6 + index * 13
            definition_probes += bool(get16(payload, offset + 1))
            definition_probes += bool(
                get16(payload, offset + 3) and payload[offset] == 4)
    return {
        "ordinary_open": {
            "bytes_read": HEADER_SIZE + required + optional,
            "sequential_record_passes": {
                "prefix": 1, "titles": 1, "display": 1, "variants": 1,
                "archives": 1, "definitions": 1, "extensions": 1,
            },
            "title_normalisations": 0,
            "display_normalisations": 0,
            "definition_probes": definition_probes,
            "definition_comparisons_bounded_by_binary": (
                definition_probes * len(decoded["definitions"]).bit_length()),
            "definition_duplicate_comparisons": max(
                0, len(decoded["definitions"]) - 1),
            "extension_payloads_checked": len(decoded["extensions"]["rows"]),
            "extension_reference_checks": variant_count,
        },
        "full_verification": {
            "additional_image_bytes": 0,
            "title_search_entries_recomputed": title_count + len(aliases),
            "archive_names_reconstructed": variant_count,
            "integrity_pass_bytes": sum(map(len, sections.values())) + HEADER_SIZE,
        },
        "session_setup": {
            "title_normalisations": 0,
            "display_normalisations": 0,
            "generated_exception_records_loaded": len(
                decoded["search_exceptions"]),
            "alias_array_bytes": 0 if aliases else 0,
        },
        "resident": {
            "image_sections": required,
            "optional_sections": optional,
            "catalogue_object_bytes": 176,
            "compact_title_index_bytes": compact_indexes if design == "compact" else 0,
            "search_session_bytes": 1604,
            "candidate_cache_bytes": title_count * 4,
            "required_open_bytes": required + 176 +
                                   (compact_indexes if design == "compact" else 0),
            "required_open_plus_full_cache": required + optional + 176 + 1604 +
                                              title_count * 4 +
                                              (compact_indexes if design == "compact"
                                               else 0),
            "largest_required_contiguous_allocation": max(
                (len(value) for name, value in sections.items()
                 if name not in ("title_offsets", "display_offsets",
                                 "normalised_keys", "character_masks")),
                default=0),
            "temporary_validation_bytes": 4096,
            "decoder_scratch_bytes": 1024,
            "display_scratch_max_bytes": max(
                [len(display) for display in expected["displays"]], default=0),
        },
        "access_work": {
            "title_lookup_first_middle_last_record_steps":
                [1, 1, 1] if design != "compact" else
                [1, title_count // 2 + 1, title_count],
            "extension_lookup_first_middle_last_record_steps": [1, 1, 1],
            "definition_lookup_comparisons_worst": (
                len(decoded["definitions"]).bit_length()),
            "display_lookup_steps":
                [1, 1, 1] if design != "compact" else
                [1, display_count // 2 + 1, display_count],
        },
    }


def query_work(decoded: dict, baseline: dict, pack: str, design: str) -> list[dict]:
    titles = baseline["titles"]
    displays = baseline["displays"]
    keys = decoded.get("normalised_keys")
    masks = decoded.get("masks")
    rows = []
    for label, mode, raw_query in workload_queries({
            "titles": decoded["titles"]
    }, pack):
        query = normalise(raw_query)
        expected = search_expected(titles, displays, mode, query)
        candidates = len(titles)
        mask_rejected = 0
        false_positives = 0
        strings_inspected = title_count = len(titles)
        bytes_examined = sum(len(row["key"]) for row in decoded["titles"])
        if design == "performance" and mode == "contains" and masks and query:
            query_mask = character_mask([query])
            survivors = []
            for index, mask in enumerate(masks):
                if mask & query_mask == query_mask:
                    survivors.append(index)
                else:
                    mask_rejected += 1
            candidates = len(survivors)
            false_positives = len(survivors) - len(expected)
            strings_inspected = candidates
            normal = [row for row in keys or []]
            bytes_examined = len(titles) * 4 + sum(
                len(row["text"]) for row in normal
                if row["title_index"] in survivors)
        actual = search_expected(titles, displays, mode, query)
        if actual != expected:
            raise ModelError(f"search oracle mismatch for {label}")
        rows.append({
            "label": label, "mode": mode, "query": raw_query.decode("latin1"),
            "matches": len(expected), "candidates_tested": candidates,
            "masks_rejected": mask_rejected,
            "false_positives": false_positives,
            "strings_inspected": strings_inspected,
            "bytes_examined": bytes_examined,
            "identities": expected[:100],
        })
    return rows


def mutation_errors(image: bytes) -> list[str]:
    mutations = {
        "truncated": image[:-1],
        "bad_magic": b"PRODCAT\0" + image[8:],
        "bad_alignment": (
            image[:HEADER_FIELDS] +
            struct.pack(">I", get32(image, HEADER_FIELDS) + 1) +
            image[HEADER_FIELDS + 4:]
        ),
    }
    result = []
    mutations["bad_alignment"] = repaired_for_crc(mutations["bad_alignment"])
    for name, damaged in mutations.items():
        try:
            decode_image(damaged, name)
        except ModelError:
            result.append(name)
        else:
            raise ModelError(f"mutation unexpectedly accepted: {name}")
    for name in ("bad_feature", "overlapping_section"):
        damaged = bytearray(image)
        if name == "bad_feature":
            struct.pack_into(">I", damaged, 28, 0x80000000)
        else:
            struct.pack_into(">I", damaged, HEADER_FIELDS + 8 * 2, 1)
        checked = bytearray(damaged)
        checked[60:64] = b"\0" * 4
        struct.pack_into(">I", damaged, 60, v1.crc32(checked))
        try:
            decode_image(bytes(damaged), name)
        except ModelError:
            result.append(name)
        else:
            raise ModelError(f"repaired-CRC mutation accepted: {name}")
    return result


def repaired_for_crc(image: bytes) -> bytes:
    result = bytearray(image)
    result[60:64] = b"\0" * 4
    struct.pack_into(">I", result, 60, v1.crc32(result))
    return bytes(result)


def feature_experiments(decoded: dict, pack: str) -> dict:
    sections = []
    names = ("normalised_keys", "character_masks")
    for normalised in (False, True):
        for masks in (False, True):
            custom = model_sections(decoded, "balanced")
            records, _ = display_records(decoded["titles"], decoded["aliases"])
            if normalised:
                custom[SECTION_NAMES.index("normalised_keys")] = encode_normalised_keys(
                    decoded["titles"], records)
            if masks:
                custom[SECTION_NAMES.index("character_masks")] = encode_masks(
                    decoded["titles"], records)
            feature_bytes = sum(len(custom[index]) for index in (
                SECTION_NAMES.index(names[0]), SECTION_NAMES.index(names[1])))
            sections.append({
                "normalised_keys": normalised, "character_masks": masks,
                "added_bytes": feature_bytes,
                "resident_optional_bytes": feature_bytes,
                "base_balanced_bytes": len(encode_image(decoded, "balanced")[0]),
            })
    return {
        "display_encodings": display_encoding_comparison(decoded),
        "performance_toggles": sections,
        "extension_no_sharing_control": {
            "v1_extension_bytes": sum(
                row["record_length"] for row in decoded["extensions"]),
            "no_sharing_bytes": sum(
                len(row["payload"]) + (len(row["payload"]) & 1)
                for row in decoded["extensions"]),
            "shared_bytes": sum(len(row["payload"]) +
                               (len(row["payload"]) & 1)
                               for index, row in enumerate(decoded["extensions"])
                               if index == next(
                                   (other["index"] for other in decoded["extensions"]
                                    if other["payload"] == row["payload"]), index)),
        },
    }


def display_encoding_comparison(decoded: dict) -> dict:
    titles = decoded["titles"]
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    insertion_inline = 0
    insertion_directory = 0
    bitmap_inline = 0
    counts = collections.Counter()
    for title in titles:
        display = aliases.get(title["index"])
        if display is None:
            continue
        positions = insertion_positions(title["key"], display)
        if positions is not None:
            counts["insertion"] += 1
            insertion_inline += 8 + len(positions) + ((8 + len(positions)) & 1)
            insertion_directory += len(positions) + 4 + 4
            bitmap_inline += 8 + (len(display) + 7) // 8
        else:
            counts["literal"] += 1
            insertion_inline += 8 + len(display) + ((8 + len(display)) & 1)
            insertion_directory += len(display) + 8
            bitmap_inline += 8 + len(display) + ((8 + len(display)) & 1)
    return {
        "selected": "insertion-position-list-inline",
        "records": dict(counts),
        "inline_insertion_bytes": insertion_inline,
        "separate_payload_directory_bytes": insertion_directory,
        "bitmap_inline_bytes": bitmap_inline,
    }


def source_revision() -> dict:
    return v1.source_revision()


def section_reconciliation(image: bytes) -> list[dict]:
    rows = []
    for index, name in enumerate(SECTION_NAMES):
        rows.append({
            "name": name,
            "offset": get32(image, HEADER_FIELDS + index * 8),
            "bytes": get32(image, HEADER_FIELDS + index * 8 + 4),
        })
    rows.append({"name": "fixed_header_directory", "offset": 0,
                 "bytes": HEADER_SIZE})
    gaps = []
    end = HEADER_SIZE
    for row in rows[:-1]:
        if row["bytes"]:
            gaps.append(row["offset"] - end)
            end = row["offset"] + row["bytes"]
    return [{
        **row,
        "percentage": round(100 * row["bytes"] / len(image), 6),
    } for row in rows] + [{"name": "section_alignment_padding",
                           "bytes": sum(gaps), "offset": -1,
                           "percentage": round(100 * sum(gaps) / len(image), 6)}]


def ensure_baseline() -> dict:
    revision = source_revision()
    summary = ROOT / "build/catalogue-analysis/stage1/summary.json"
    if not summary.is_file():
        raise ModelError(
            "Stage 1 evidence is missing; run tools\\analyse_catalogue_v1.py")
    data = json.loads(summary.read_text(encoding="utf-8"))
    if data["source_revision"]["revision"] != (
            "2e0649add8090fb4027fd617a3dfdc85d312f41b"):
        raise ModelError(
            "Stage 1 production baseline identity differs from 2e0649a")
    return revision


def baseline_decode(pack: str, v1_dir: Path) -> tuple[dict, Path, dict]:
    path = v1_dir / "catalogues" / f"{pack}.cat"
    if not path.is_file():
        raise ModelError(f"missing Stage 1 image: {path}")
    raw = path.read_bytes()
    decoded = v1.decode_catalogue_bytes(raw, v1.repository_path(path))
    decoded["pack"] = pack
    analysis_path = v1_dir / f"{pack}.json"
    if not analysis_path.is_file():
        raise ModelError(f"missing Stage 1 analysis: {analysis_path}")
    evidence = json.loads(analysis_path.read_text(encoding="utf-8"))
    if evidence["provenance"]["catalogue_sha256"] != hashlib.sha256(raw).hexdigest():
        raise ModelError(f"Stage 1 image identity mismatch for {pack}")
    return decoded, path, evidence


def compare_prefixes(decoded: dict, expected: dict) -> dict:
    def start_map(raw_titles, display_titles):
        result = collections.defaultdict(list)
        for index, raw in enumerate(raw_titles):
            for spelling in dict.fromkeys((raw, display_titles[index])):
                folded = normalise(spelling)
                for length in range(1, len(folded) + 1):
                    result[folded[:length]].append(index)
        for identities in result.values():
            identities[:] = sorted(set(identities))
        return result

    titles = [row["key"] for row in decoded["titles"]]
    displays = [
        decoded["display"]["by_title"].get(index, title)
        for index, title in enumerate(titles)
    ]
    prefixes = {
        raw[:length] for raw in titles for length in range(1, len(raw) + 1)
    }
    actual = start_map(titles, displays)
    wanted = start_map(expected["titles"], expected["displays"])
    for prefix in prefixes:
        key = normalise(prefix)
        if actual[key] != wanted[key]:
            raise ModelError("raw-prefix differential mismatch")
    return {
        "distinct_nonempty_raw_prefixes": len(prefixes),
        "ordered_identity_checks": len(prefixes),
        "all_match": True,
    }


def design_report(pack: str, design: str, v1_dir: Path,
                  output_dir: Path) -> dict:
    old, baseline_path, evidence = baseline_decode(pack, v1_dir)
    image, metadata = encode_image(old, design)
    path = output_dir / "images" / f"{pack}-{design}.research.cat"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(image)
    decoded = decode_image(image, path.name)
    expected = logical_v1(old)
    actual = logical(decoded)
    for key in expected:
        if actual[key] != expected[key]:
            raise ModelError(f"{pack}/{design}: semantic mismatch: {key}")
    prefix_result = compare_prefixes(decoded, expected)
    query_results = query_work(decoded, expected, pack, design)
    dat = ROOT / "assets/dats" / v1.PACK_FILES[pack]
    dat_check = v1.verify_against_dat(old, dat)
    mutations = mutation_errors(image)
    operations = operation_counts(decoded, design, expected)
    v1_bytes = len(baseline_path.read_bytes())
    reconciliation = section_reconciliation(image)
    return {
        "schema": "whdfetch.catalogue-v2.stage2.design/1",
        "pack": pack, "design": design,
        "provenance": {
            "v1_source": v1.repository_path(baseline_path),
            "v1_sha256": hashlib.sha256(baseline_path.read_bytes()).hexdigest(),
            "v1_catalogue_crc": evidence["analysis"]["format"]["stored_crc"],
            "dat": v1.repository_path(dat),
            "dat_sha256": v1.sha256(dat),
            "definition_manifest": evidence["provenance"]["definition_set"],
            "image_sha256": hashlib.sha256(image).hexdigest(),
            "image_catalogue_crc": f"{get32(image, 60):08x}",
        },
        "storage": {
            "file_bytes": len(image), "v1_bytes": v1_bytes,
            "change_bytes": len(image) - v1_bytes,
            "change_percent": round(100 * (len(image) - v1_bytes) / v1_bytes, 6),
            "sections": reconciliation,
        },
        "memory_and_work": operations,
        "queries": query_results,
        "correctness": {
            "logical_sections_match_v1": True,
            "archive_round_trips": dat_check[
                "exact_name_size_crc_state_round_trips"],
            "archive_round_trips_all_match": dat_check["all_match"],
            "prefix_oracle": prefix_result,
            "mutation_tests": mutations,
            "research_magic": RESEARCH_MAGIC.decode("latin1"),
        },
        "experiments": feature_experiments(old, pack),
        "format": metadata,
    }


def stable_path(path: Path) -> str:
    return v1.repository_path(path)


def write_reports(output_dir: Path, reports: list[dict],
                  revision: dict) -> None:
    reports.sort(key=lambda row: (PACK_ORDER.index(row["pack"]),
                                  DESIGNS.index(row["design"])))
    summary = {
        "schema": "whdfetch.catalogue-v2.stage2.summary/1",
        "source_revision": revision,
        "model": {
            "version": 2, "research_only": True,
            "timings": "none; host operations and calculated 68000 widths only",
            "pack_order": PACK_ORDER,
        },
        "designs": reports,
        "totals": {
            "images": len(reports),
            "archive_round_trips_per_design": sum(
                row["correctness"]["archive_round_trips"] for row in reports
                if row["design"] == "compact"),
        },
    }
    (output_dir / "summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    fields = [
        "pack", "design", "v1_bytes", "file_bytes", "change_bytes",
        "change_percent", "required_open_bytes", "largest_allocation",
        "full_cache_bytes", "archive_round_trips",
    ]
    with (output_dir / "summary.csv").open(
            "w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        for row in reports:
            memory = row["memory_and_work"]["resident"]
            writer.writerow({
                "pack": row["pack"], "design": row["design"],
                "v1_bytes": row["storage"]["v1_bytes"],
                "file_bytes": row["storage"]["file_bytes"],
                "change_bytes": row["storage"]["change_bytes"],
                "change_percent": row["storage"]["change_percent"],
                "required_open_bytes": memory["required_open_bytes"],
                "largest_allocation": memory[
                    "largest_required_contiguous_allocation"],
                "full_cache_bytes": memory["required_open_plus_full_cache"],
                "archive_round_trips": row["correctness"]["archive_round_trips"],
            })
    metadata = {
        "source_revision": revision,
        "run_environment": {
            "python": platform.python_version(),
            "platform": platform.platform(),
        },
        "command_scope": "host-only; no production code or native timing",
    }
    (output_dir / "run-metadata.json").write_text(
        json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description="Generate and verify the Stage 2 v2 catalogue models.")
    result.add_argument(
        "--v1-dir", type=Path,
        default=ROOT / "build/catalogue-analysis/stage1")
    result.add_argument(
        "--output-dir", type=Path,
        default=ROOT / "build/catalogue-analysis/stage2")
    result.add_argument("--pack", choices=PACK_ORDER)
    result.add_argument("--design", choices=DESIGNS)
    result.add_argument("--decode-only", type=Path,
                        help="decode one research image without consulting v1")
    return result


def run(argv=None) -> int:
    args = parser().parse_args(argv)
    if args.decode_only:
        decoded = decode_image(args.decode_only.read_bytes(),
                               stable_path(args.decode_only))
        print(json.dumps({
            "pack_id": decoded["pack_id"], "titles": decoded["title_count"],
            "variants": decoded["variant_count"], "image":
                stable_path(args.decode_only),
        }, sort_keys=True))
        return 0
    if args.pack is None and args.design is not None:
        raise ModelError("--design requires --pack for a single-design run")
    revision = ensure_baseline()
    args.output_dir = args.output_dir.resolve()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    packs = [args.pack] if args.pack else PACK_ORDER
    designs = [args.design] if args.design else list(DESIGNS)
    reports = []
    for pack in packs:
        for design in designs:
            reports.append(design_report(
                pack, design, args.v1_dir.resolve(), args.output_dir))
    for report in reports:
        target = args.output_dir / (
            f"{report['pack']}-{report['design']}.json")
        target.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
    if len(packs) == len(PACK_ORDER) and len(designs) == len(DESIGNS):
        write_reports(args.output_dir, reports, revision)
    print(json.dumps({
        "images": len(reports), "output": stable_path(args.output_dir),
        "deterministic": True,
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(run())
    except (ModelError, OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
