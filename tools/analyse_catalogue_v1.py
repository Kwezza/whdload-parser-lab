#!/usr/bin/env python3
"""Reproducible byte-level analysis of the unreleased catalogue v1 format."""

from __future__ import annotations

import argparse
import collections
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
FIELDS = [
    "Language", "Chipset", "Platform", "Media", "Contributor",
    "Modification", "Variant", "CPU", "Memory", "Video", "Disks",
    "Display", "Audio", "Compilation", "CoverDisk", "CrackGroup",
    "DemoGroup", "Publisher", "Layout", "ArchiveForm", "Magazine",
    "Edition", "Version", "SPS",
]
SECTION_NAMES = [
    "prefix", "titles", "aliases", "variants", "archives", "definitions",
    "dictionaries", "extensions",
]
PACK_FILES = {
    "Games": "Game(2026-04-17).dat",
    "Demos": "Demo(2026-03-23).dat",
    "Magazines": "Mags(2025-07-24).dat",
    "GamesBeta": "GamB(2026-04-26).dat",
    "DemosBeta": "DemB(2026-04-20).dat",
}
IGNORED = b" -'"
MISSING16 = 0xFFFF


class FormatError(ValueError):
    pass


def be16(data: bytes | bytearray, offset: int) -> int:
    require(data, offset, 2)
    return int.from_bytes(data[offset:offset + 2], "big")


def be32(data: bytes | bytearray, offset: int) -> int:
    require(data, offset, 4)
    return int.from_bytes(data[offset:offset + 4], "big")


def require(data: bytes | bytearray, offset: int, length: int) -> None:
    if offset < 0 or length < 0 or offset + length > len(data):
        raise FormatError(
            f"bounds: need [{offset}, {offset + length}) in {len(data)} bytes")


def crc32(data: bytes | bytearray) -> int:
    value = 0xFFFFFFFF
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
    return value ^ 0xFFFFFFFF


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def repository_path(path: Path) -> str:
    try:
        return path.resolve().relative_to(ROOT.resolve()).as_posix()
    except ValueError:
        return path.resolve().as_posix()


def ascii_fold(byte: int) -> int:
    return byte - 32 if 97 <= byte <= 122 else byte


def normalise(text: bytes) -> bytes:
    return bytes(ascii_fold(byte) for byte in text if byte not in IGNORED)


def raw_prefix(text: bytes) -> bytes:
    values = (text + b"\0\0")[:2]
    return bytes(ascii_fold(byte) for byte in values)


def insert_spaces_candidate(raw: bytes, display: bytes) -> tuple[bool, list[int]]:
    raw_index = 0
    positions: list[int] = []
    for index, byte in enumerate(display):
        if raw_index < len(raw) and byte == raw[raw_index]:
            raw_index += 1
        elif byte == 0x20:
            positions.append(index)
        else:
            return False, []
    return raw_index == len(raw), positions


def percent(count: int, total: int) -> float:
    return round(100.0 * count / total, 6) if total else 0.0


def length_stats(values: list[int]) -> dict:
    if not values:
        return {
            "count": 0, "min": None, "median": None, "p95": None,
            "max": None, "mean": None, "total": 0,
        }
    ordered = sorted(values)
    p95 = ordered[min(len(ordered) - 1, math.ceil(0.95 * len(ordered)) - 1)]
    return {
        "count": len(values),
        "min": ordered[0],
        "median": statistics.median(ordered),
        "p95": p95,
        "max": ordered[-1],
        "mean": round(statistics.mean(ordered), 6),
        "total": sum(ordered),
    }


def frequency_table(values, limit: int | None = None) -> list[dict]:
    counter = collections.Counter(values)
    rows = [
        {"value": value, "count": count}
        for value, count in counter.most_common()
    ]
    if limit is not None:
        rows = rows[:limit]
    return rows


def text(value: bytes) -> str:
    return value.decode("latin1")


def parse_dat(path: Path) -> list[dict]:
    records = []
    for rom in ET.parse(path).iter("rom"):
        crc = rom.attrib.get("crc")
        records.append({
            "name": rom.attrib["name"].encode("latin1"),
            "size": int(rom.attrib["size"]),
            "crc": int(crc, 16) if crc else 0,
            "crc_present": crc is not None,
            "crc_valid": crc is not None and len(crc) == 8 and
                         all(ch in "0123456789abcdefABCDEF" for ch in crc),
        })
    return records


def parse_sections(data: bytes) -> list[tuple[int, int]]:
    return [
        (be32(data, 64 + index * 8), be32(data, 68 + index * 8))
        for index in range(8)
    ]


def decode_header(data: bytes, label: str) -> dict:
    if len(data) < 128:
        raise FormatError(f"{label}: truncated fixed header")
    if data[:8] != b"WHDFCAT\0":
        raise FormatError(f"{label}: bad magic")
    version = be16(data, 8)
    if version != 1:
        raise FormatError(f"{label}: unsupported version {version}")
    if be16(data, 10) != 128 or be32(data, 12) != 0:
        raise FormatError(f"{label}: invalid header contract")
    if be16(data, 28) != 8 or data[30:32] != b"\0\0":
        raise FormatError(f"{label}: invalid section directory header")
    if be32(data, 20) != len(data):
        raise FormatError(f"{label}: file size mismatch")
    checked = bytearray(data)
    checked[60:64] = b"\0\0\0\0"
    calculated_crc = crc32(checked)
    stored_crc = be32(data, 60)
    sections = parse_sections(data)
    end = 128
    reconciliation = []
    for index, (offset, length) in enumerate(sections):
        gap = offset - end
        if offset & 3 or gap < 0 or offset + length > len(data):
            raise FormatError(f"{label}: invalid section {SECTION_NAMES[index]}")
        reconciliation.append({
            "name": SECTION_NAMES[index], "start": offset, "length": length,
            "end": offset + length, "gap_before": gap,
        })
        end = offset + length
    if end != len(data):
        raise FormatError(f"{label}: trailing bytes after sections")
    if calculated_crc != stored_crc:
        raise FormatError(
            f"{label}: catalogue CRC mismatch stored={stored_crc:08x} "
            f"calculated={calculated_crc:08x}")
    return {
        "magic": text(data[:8]),
        "format_version": version,
        "header_size": be16(data, 10),
        "feature_flags": be32(data, 12),
        "pack_id": be32(data, 16),
        "total_file_size": len(data),
        "release_id": be32(data, 24),
        "section_count": be16(data, 28),
        "reserved_16": be16(data, 30),
        "source_id": be32(data, 32),
        "definition_id": be32(data, 36),
        "build_id": be32(data, 40),
        "title_count": be32(data, 44),
        "variant_count": be32(data, 48),
        "archive_count": be32(data, 52),
        "prefix_count": be32(data, 56),
        "stored_crc": f"{stored_crc:08x}",
        "calculated_crc": f"{calculated_crc:08x}",
        "crc_matches": True,
        "sections": reconciliation,
    }


def section(data: bytes, decoded: dict, index: int) -> bytes:
    entry = decoded["sections"][index]
    start = entry["start"]
    length = entry["length"]
    return data[start:start + length]


def decode_titles(data: bytes) -> list[dict]:
    offset = 0
    rows = []
    while offset < len(data):
        if len(data) - offset <= 3 and not any(data[offset:]):
            break
        require(data, offset, 8)
        if offset & 1:
            raise FormatError(f"title offset {offset} is not even")
        first_variant = be32(data, offset)
        key_length = be16(data, offset + 4)
        variant_count = be16(data, offset + 6)
        raw_length = 8 + key_length
        padded_length = (raw_length + 1) & ~1
        require(data, offset, padded_length)
        if not key_length or not variant_count:
            raise FormatError("empty title or title with no variants")
        key = data[offset + 8:offset + raw_length]
        if 0 in key or any(data[offset + raw_length:offset + padded_length]):
            raise FormatError("invalid title payload or padding")
        rows.append({
            "index": len(rows),
            "offset": offset,
            "first_variant": first_variant,
            "variant_count": variant_count,
            "key": key,
            "key_length": key_length,
            "raw_record_length": raw_length,
            "record_length": padded_length,
            "padding": padded_length - raw_length,
        })
        offset += padded_length
    if any(data[offset:]):
        raise FormatError("non-zero title tail")
    return rows


def decode_aliases(data: bytes, title_count: int) -> list[dict]:
    offset = 0
    rows = []
    previous = 0
    while offset < len(data):
        require(data, offset, 6)
        title_index = be32(data, offset)
        length = be16(data, offset + 4)
        raw_length = 6 + length
        record_length = (raw_length + 3) & ~3
        require(data, offset, record_length)
        if (title_index >= title_count or title_index < previous or
                not length or 0 in data[offset + 6:offset + raw_length] or
                any(data[offset + raw_length:offset + record_length])):
            raise FormatError("invalid alias record")
        rows.append({
            "index": len(rows), "title_index": title_index, "offset": offset,
            "text": data[offset + 6:offset + raw_length],
            "text_length": length, "raw_record_length": raw_length,
            "record_length": record_length, "padding": record_length - raw_length,
        })
        previous = title_index + 1
        offset += record_length
    return rows


def decode_variants(data: bytes) -> list[dict]:
    if len(data) % 12:
        raise FormatError("variants section is not a multiple of 12 bytes")
    rows = []
    for index, offset in enumerate(range(0, len(data), 12)):
        rows.append({
            "index": index,
            "archive_offset": be32(data, offset),
            "language_mask": be16(data, offset + 4),
            "hardware_flags": be16(data, offset + 6),
            "version_index": be16(data, offset + 8),
            "extension_index": be16(data, offset + 10),
            "record_length": 12,
        })
        if rows[-1]["hardware_flags"] != 0:
            raise FormatError("reserved variant hardware field is non-zero")
    return rows


def decode_dictionaries(data: bytes) -> dict:
    require(data, 0, 4)
    suffix_count = be16(data, 0)
    version_count = be16(data, 2)
    if suffix_count > 32:
        raise FormatError("suffix dictionary exceeds 32 entries")
    table_length = 4 + (suffix_count + version_count) * 6
    require(data, 0, table_length)
    entries = []
    payload_offset = table_length
    for index in range(suffix_count + version_count):
        offset = be32(data, 4 + index * 6)
        length = be16(data, 8 + index * 6)
        require(data, payload_offset + offset, length)
        if not length:
            raise FormatError("empty dictionary entry")
        entry_bytes = data[payload_offset + offset:payload_offset + offset + length]
        entries.append({
            "index": index, "kind": "suffix" if index < suffix_count else "version",
            "offset": offset, "length": length, "text": entry_bytes,
        })
    suffixes = entries[:suffix_count]
    versions = entries[suffix_count:]
    return {
        "suffix_count": suffix_count, "version_count": version_count,
        "table_length": table_length, "entries": entries,
        "suffixes": suffixes, "versions": versions,
        "payload_bytes": len(data) - table_length,
        "tail_padding": len(data) - (
            table_length + max(
                (entry["offset"] + entry["length"] for entry in entries),
                default=0,
            )
        ),
    }


def decode_archives(data: bytes, variants: list[dict],
                    dictionaries: dict, titles: list[dict]) -> list[dict]:
    suffixes = [entry["text"] for entry in dictionaries["suffixes"]]
    title_by_variant = {}
    for title in titles:
        for variant_index in range(
                title["first_variant"],
                title["first_variant"] + title["variant_count"]):
            title_by_variant[variant_index] = title
    rows = []
    expected_offset = 0
    for variant in variants:
        if variant["archive_offset"] != expected_offset:
            raise FormatError("archive offsets are not consecutive")
        require(data, expected_offset, 14)
        flags = be16(data, expected_offset + 8)
        encoded_length = be16(data, expected_offset + 10)
        expanded_length = be16(data, expected_offset + 12)
        require(data, expected_offset + 14, encoded_length)
        if flags > 7 or ((flags & 2) and not (flags & 1)):
            raise FormatError("invalid archive flags")
        encoded = data[expected_offset + 14:expected_offset + 14 + encoded_length]
        name_parts = []
        title_index = title_by_variant[variant["index"]]["index"]
        if flags & 4:
            name_parts.append(titles[title_index]["key"])
        cursor = 0
        suffix_tokens = []
        escaped_bytes = 0
        while cursor < len(encoded):
            token = encoded[cursor]
            cursor += 1
            if 0x80 <= token <= 0x9F:
                if token - 0x80 >= len(suffixes):
                    raise FormatError("archive suffix index out of range")
                name_parts.append(suffixes[token - 0x80])
                suffix_tokens.append(token - 0x80)
            elif token == 0xFE:
                require(encoded, cursor, 1)
                name_parts.append(encoded[cursor:cursor + 1])
                cursor += 1
                escaped_bytes += 1
            elif token >= 0xA0:
                raise FormatError("reserved archive token")
            else:
                name_parts.append(bytes([token]))
        name = b"".join(name_parts)
        if len(name) != expanded_length:
            raise FormatError("expanded archive name length mismatch")
        raw_length = 14 + encoded_length
        record_length = raw_length + (raw_length & 1)
        require(data, expected_offset, record_length)
        if record_length != raw_length and data[expected_offset + raw_length] != 0:
            raise FormatError("archive padding is non-zero")
        rows.append({
            "index": len(rows), "variant_index": variant["index"],
            "title_index": title_index, "offset": expected_offset,
            "size": be32(data, expected_offset), "crc": be32(data, expected_offset + 4),
            "flags": flags, "crc_present": bool(flags & 1),
            "crc_valid": bool(flags & 2), "title_stripped": bool(flags & 4),
            "encoded": encoded, "encoded_length": encoded_length,
            "expanded_length": expanded_length, "name": name,
            "raw_record_length": raw_length, "record_length": record_length,
            "padding": record_length - raw_length,
            "suffix_tokens": suffix_tokens, "escaped_bytes": escaped_bytes,
        })
        expected_offset += record_length
    if expected_offset > len(data) or any(data[expected_offset:]):
        raise FormatError("invalid archive section tail")
    return rows


def decode_definitions(data: bytes) -> list[dict]:
    require(data, 0, 2)
    declared = be16(data, 0)
    offset = 2
    rows = []
    for index in range(declared):
        require(data, offset, 8)
        field = data[offset]
        arcade = data[offset + 1]
        definition_id = be16(data, offset + 2)
        description_length = be16(data, offset + 4)
        base_length = be16(data, offset + 6)
        raw_length = 8 + description_length + base_length
        record_length = raw_length + (raw_length & 1)
        require(data, offset, record_length)
        if field >= len(FIELDS) or definition_id == 0:
            raise FormatError("invalid definition identity")
        description = data[offset + 8:offset + 8 + description_length]
        base = data[offset + 8 + description_length:offset + raw_length]
        if 0 in description or 0 in base:
            raise FormatError("NUL in definition string")
        if record_length != raw_length and data[offset + raw_length] != 0:
            raise FormatError("definition padding is non-zero")
        rows.append({
            "index": index, "offset": offset, "field": field,
            "field_name": FIELDS[field], "id": definition_id, "arcade": arcade,
            "description": description, "base": base,
            "description_length": description_length, "base_length": base_length,
            "raw_record_length": raw_length, "record_length": record_length,
            "padding": record_length - raw_length,
        })
        offset += record_length
    if len(data) - offset > 3 or any(data[offset:]):
        raise FormatError("invalid definition section tail")
    return rows


def decode_extensions(data: bytes) -> list[dict]:
    offset = 0
    rows = []
    while offset < len(data):
        if len(data) - offset <= 3 and not any(data[offset:]):
            break
        require(data, offset, 6)
        fact_count = be16(data, offset)
        source_platform = be16(data, offset + 2)
        resolved_platform = be16(data, offset + 4)
        raw_length = 6 + fact_count * 13
        record_length = raw_length + (raw_length & 1)
        require(data, offset, record_length)
        facts = []
        for fact_index in range(fact_count):
            fact_offset = offset + 6 + fact_index * 13
            require(data, fact_offset, 13)
            field = data[fact_offset]
            if field >= len(FIELDS):
                raise FormatError("extension fact field out of range")
            facts.append({
                "field": field, "field_name": FIELDS[field],
                "id": be16(data, fact_offset + 1),
                "qualifier": be16(data, fact_offset + 3),
                "number": be32(data, fact_offset + 5),
                "strength": data[fact_offset + 9],
                "conflict": data[fact_offset + 10],
                "occurrences": be16(data, fact_offset + 11),
            })
        if record_length != raw_length and data[offset + raw_length] != 0:
            raise FormatError("extension padding is non-zero")
        raw_payload = data[offset:offset + raw_length]
        rows.append({
            "index": len(rows), "offset": offset, "fact_count": fact_count,
            "source_platform": source_platform,
            "resolved_platform": resolved_platform, "facts": facts,
            "raw_record_length": raw_length, "record_length": record_length,
            "padding": record_length - raw_length, "payload": raw_payload,
            "payload_sha256": hashlib.sha256(raw_payload).hexdigest(),
        })
        offset += record_length
    if any(data[offset:]):
        raise FormatError("invalid extension tail")
    return rows


def decode_prefixes(data: bytes, prefix_count: int,
                    title_rows: list[dict]) -> list[dict]:
    key_bytes = (prefix_count * 2 + 3) & ~3
    require(data, 0, key_bytes + (prefix_count + 1) * 4)
    if any(data[prefix_count * 2:key_bytes]):
        raise FormatError("prefix key padding is non-zero")
    if len(data) != key_bytes + (prefix_count + 1) * 4:
        raise FormatError("prefix section length mismatch")
    rows = []
    for index in range(prefix_count):
        rows.append({
            "index": index, "key": be16(data, index * 2),
            "start_offset": be32(data, key_bytes + index * 4),
            "end_offset": be32(data, key_bytes + (index + 1) * 4),
        })
    if rows != sorted(rows, key=lambda row: row["key"]):
        raise FormatError("prefix directory keys out of order")
    for title in title_rows:
        folded = raw_prefix(title["key"])
        key = int.from_bytes(folded, "big")
        ranges = [row for row in rows if row["key"] == key]
        if not ranges or not (
                ranges[0]["start_offset"] <= title["offset"] <
                ranges[0]["end_offset"]):
            raise FormatError("title not covered by matching prefix")
    return rows


def classify_display(titles: list[dict], aliases: list[dict]) -> dict:
    categories = {
        "identical": [], "space_insertion_only": [],
        "normalisation_equivalent_other": [], "genuinely_distinct_alias": [],
    }
    insertion_counts = collections.Counter()
    examples = {key: [] for key in categories}
    all_unusual = []
    remove_spaces_equal = 0
    searchable = 0
    for alias in aliases:
        title = titles[alias["title_index"]]
        raw = title["key"]
        display = alias["text"]
        if raw == display:
            category = "identical"
        else:
            possible, positions = insert_spaces_candidate(raw, display)
            if possible:
                category = "space_insertion_only"
                insertion_counts[len(positions)] += 1
                all_unusual.append({
                    "title_index": title["index"], "raw": text(raw),
                    "display": text(display), "insertions": len(positions),
                    "positions": positions,
                })
            elif normalise(raw) == normalise(display):
                category = "normalisation_equivalent_other"
                all_unusual.append({
                    "title_index": title["index"], "raw": text(raw),
                    "display": text(display), "reason": "normalisation-equivalent",
                })
            else:
                category = "genuinely_distinct_alias"
                searchable += 1
                all_unusual.append({
                    "title_index": title["index"], "raw": text(raw),
                    "display": text(display), "reason": "searchable",
                })
        categories[category].append({
            "title_index": title["index"], "raw": text(raw),
            "display": text(display),
        })
        if raw.replace(b" ", b"") == display.replace(b" ", b""):
            remove_spaces_equal += 1
        for key, value in examples.items():
            if len(value) < 8 and category == key:
                value.append(categories[key][-1])
    return {
        "groups_total": len(titles),
        "stored_display_records": len(aliases),
        "titles_without_stored_display_record": len(titles) - len(aliases),
        "category_counts": {key: len(value) for key, value in categories.items()},
        "category_examples": examples,
        "space_insertion": {
            "records": len(categories["space_insertion_only"]),
            "inserted_space_count": sum(
                count * number for count, number in insertion_counts.items()),
            "count_distribution": [
                {"insertions": count, "records": number}
                for count, number in sorted(insertion_counts.items())
            ],
            "maximum_positions_recorded": max(
                (len(item.get("positions", [])) for item in all_unusual), default=0),
            "exceptions": [
                item for item in all_unusual
                if item.get("reason") == "normalisation-equivalent"
            ],
            "all_non_identical_unusual_cases": all_unusual,
        },
        "normalisation_searchable_aliases": searchable,
        "aliases_in_display_records_searchable": searchable,
        "display_equal_raw_after_removing_spaces_diagnostic": remove_spaces_equal,
    }


def search_analysis(titles: list[dict], aliases: list[dict],
                    prefix_rows: list[dict]) -> dict:
    alias_by_title = {alias["title_index"]: alias["text"] for alias in aliases}
    normalised_raw = [normalise(title["key"]) for title in titles]
    raw_prefixes = set()
    raw_prefix_exceptions = []
    ascii_only_changes = 0
    for title, norm in zip(titles, normalised_raw):
        key = title["key"]
        if normalise(key) != bytes(ascii_fold(byte) for byte in key):
            ascii_only_changes += 1
        for length in range(1, len(key) + 1):
            raw_prefixes.add(key[:length])
        folded = raw_prefix(key)
        if folded != normalise(key)[:2].ljust(2, b"\0"):
            raw_prefix_exceptions.append({
                "title_index": title["index"], "raw": text(key),
                "raw_prefix": text(folded),
                "normalised_prefix": text(normalise(key)[:2]),
            })
    directory = {row["key"] for row in prefix_rows}
    alias_details = []
    absent_alias_prefixes = set()
    for alias in aliases:
        raw = titles[alias["title_index"]]["key"]
        if normalise(raw) != normalise(alias["text"]):
            norm_prefix = normalise(alias["text"])[:2].ljust(2, b"\0")
            prefix = int.from_bytes(norm_prefix, "big")
            alias_details.append({
                "alias_index": alias["index"],
                "title_index": alias["title_index"],
                "raw": text(raw), "display": text(alias["text"]),
                "normalised_raw": text(normalise(raw)),
                "normalised_alias": text(normalise(alias["text"])),
                "normalised_prefix_hex": f"{prefix:04x}",
                "absent_from_ordinary_directory": prefix not in directory,
            })
            if prefix not in directory:
                absent_alias_prefixes.add(prefix)
    collision_groups = collections.defaultdict(list)
    for title, norm in zip(titles, normalised_raw):
        collision_groups[norm].append(title)
    folded_groups = []
    case_only_groups = []
    for norm, group in collision_groups.items():
        if len(group) > 1:
            folded_groups.append({
                "normalised_key": text(norm),
                "title_indexes": [item["index"] for item in group],
                "raw_keys": [text(item["key"]) for item in group],
            })
            if len({bytes(ascii_fold(byte) for byte in item["key"])
                    for item in group}) == 1:
                case_only_groups.append(folded_groups[-1])
    alias_spellings = collections.defaultdict(list)
    for title_index, alias in alias_by_title.items():
        alias_spellings[normalise(alias)].append(title_index)
    shared = [
        {"normalised_alias": text(key), "title_indexes": indexes}
        for key, indexes in sorted(alias_spellings.items())
        if len(indexes) > 1
    ]
    duplicate_spellings = len(folded_groups)
    return {
        "normalisation_rules": {
            "ascii_case_fold": "a-z only to A-Z",
            "ignored_bytes": ["0x20 space", "0x2d hyphen", "0x27 apostrophe"],
            "all_other_bytes_preserved": True,
        },
        "raw_bytes": sum(len(title["key"]) for title in titles),
        "raw_lengths": length_stats([len(title["key"]) for title in titles]),
        "normalised_raw_bytes": sum(len(value) for value in normalised_raw),
        "normalised_raw_bytes_with_terminator": sum(
            len(value) + 1 for value in normalised_raw),
        "distinct_raw_prefixes": len(raw_prefixes),
        "populated_directory_prefixes": len(prefix_rows),
        "prefix_exceptions": raw_prefix_exceptions,
        "raw_prefix_exception_count": len(raw_prefix_exceptions),
        "searchable_aliases": alias_details,
        "searchable_alias_count": len(alias_details),
        "alias_prefixes_absent_from_directory": [
            f"{value:04x}" for value in sorted(absent_alias_prefixes)
        ],
        "folded_key_collisions": folded_groups,
        "folded_key_collision_count": duplicate_spellings,
        "case_only_groups": case_only_groups,
        "case_only_group_count": len(case_only_groups),
        "aliases_shared_across_groups": shared,
        "raw_keys_requiring_more_than_ascii_uppercasing": ascii_only_changes,
        "duplicate_normalised_spelling_groups": len(folded_groups),
        "display_bytes": sum(len(alias["text"]) for alias in aliases),
        "display_length_stats": length_stats(
            [len(alias["text"]) for alias in aliases]),
        "extra_distinct_alias_bytes": sum(
            len(alias["text"]) for alias in aliases
            if normalise(alias["text"]) !=
               normalise(titles[alias["title_index"]]["key"])
        ),
    }


def definition_analysis(definitions: list[dict], extensions: list[dict]) -> dict:
    identities = [(row["field"], row["id"]) for row in definitions]
    duplicate_ids = [
        {"field": FIELDS[field], "id": identity}
        for (field, identity), count in collections.Counter(identities).items()
        if count > 1
    ]
    reference_counts = collections.Counter()
    reference_origin = collections.Counter()
    references = []
    calls = records_visited = 0
    scan_lengths = []
    definition_index = {
        (row["field"], row["id"]): row["index"] for row in definitions
    }

    def lookup(field, definition_id, origin):
        nonlocal calls, records_visited
        calls += 1
        visited = definition_index[(field, definition_id)] + 1
        records_visited += visited
        scan_lengths.append(visited)
        reference_counts[(field, definition_id)] += 1
        reference_origin[(FIELDS[field], origin)] += 1
        references.append({
            "field": FIELDS[field], "id": definition_id, "origin": origin,
        })

    for extension in extensions:
        if extension["source_platform"]:
            lookup(2, extension["source_platform"], "extension.source_platform")
        if extension["resolved_platform"]:
            lookup(2, extension["resolved_platform"], "extension.resolved_platform")
        for fact in extension["facts"]:
            if fact["id"]:
                lookup(fact["field"], fact["id"], "fact.id")
            if fact["qualifier"]:
                if FIELDS[fact["field"]] == "Contributor":
                    lookup(5, fact["qualifier"], "fact.contributor_qualifier")
                elif FIELDS[fact["field"]] != "Memory":
                    raise FormatError("qualifier on unsupported field")
                else:
                    reference_origin[("MemoryPoolTag", "fact.memory_qualifier")] += 1
    by_field = {}
    for field_index, field_name in enumerate(FIELDS):
        rows = [row for row in definitions if row["field"] == field_index]
        ids = [row["id"] for row in rows]
        present = set(ids)
        maximum = max(ids, default=0)
        gaps = [value for value in range(1, maximum + 1) if value not in present]
        refs = sum(
            count for (ref_field, _), count in reference_counts.items()
            if ref_field == field_index
        )
        referenced_ids = {
            identity for (ref_field, identity) in reference_counts
            if ref_field == field_index
        }
        by_field[field_name] = {
            "records": len(rows), "distinct_ids": len(present),
            "highest_id": maximum, "id_gaps": gaps,
            "duplicate_ids": [
                item for item, count in collections.Counter(ids).items()
                if count > 1
            ],
            "reference_frequency": refs,
            "referenced_distinct_ids": len(referenced_ids),
            "unused_records": sum(row["id"] not in referenced_ids for row in rows),
        }
    duplicate_checks = sum(range(len(definitions)))
    referenced = set(reference_counts)
    return {
        "record_count": len(definitions),
        "distinct_id_pairs": len(set(identities)),
        "highest_id_overall": max((row["id"] for row in definitions), default=0),
        "by_field": by_field,
        "duplicates": duplicate_ids,
        "unused_records": len(definitions) - len(referenced),
        "unused_identities": [
            {"field": FIELDS[field], "id": definition_id}
            for field, definition_id in sorted(
                set(identities) - referenced,
            )
        ],
        "lookup_operations": {
            "definition_lookup_calls": calls,
            "definition_records_visited": records_visited,
            "average_scan_length": round(records_visited / calls, 6) if calls else 0,
            "worst_scan_length": max(scan_lengths, default=0),
            "duplicate_definition_comparisons": duplicate_checks,
            "reference_frequency": [
                {"field": FIELDS[field], "id": identity, "count": count}
                for (field, identity), count in sorted(reference_counts.items())
            ],
            "references_by_origin": [
                {"field_or_tag": field, "origin": origin, "count": count}
                for (field, origin), count in sorted(reference_origin.items())
            ],
        },
        "access_need": {
            "validation": "membership and duplicate (field,id) rejection",
            "fact_accessor_lookup": "membership",
            "definition_accessor": "complete record description/base/arcade",
            "stable_external_ids": True,
        },
        "definition_order": [
            {"index": row["index"], "field": row["field_name"], "id": row["id"]}
            for row in definitions
        ],
    }


def extension_analysis(extensions: list[dict], variants: list[dict]) -> dict:
    exact_payloads = collections.Counter(
        row["payload_sha256"] for row in extensions)
    combinations = collections.Counter()
    fact_types = collections.Counter()
    strengths = collections.Counter()
    conflicts = collections.Counter()
    occurrences = []
    for extension in extensions:
        signature = (
            extension["source_platform"], extension["resolved_platform"],
            tuple(
                (fact["field"], fact["id"], fact["qualifier"], fact["number"],
                 fact["strength"], fact["conflict"], fact["occurrences"])
                for fact in extension["facts"]
            ),
        )
        combinations[signature] += 1
        for fact in extension["facts"]:
            fact_types[fact["field_name"]] += 1
            strengths[fact["strength"]] += 1
            conflicts[fact["conflict"]] += 1
            occurrences.append(fact["occurrences"])
    repeated_raw = sum(count - 1 for count in exact_payloads.values())
    repeated_raw_bytes = sum(
        (count - 1) *
        next(row["record_length"] for row in extensions
             if row["payload_sha256"] == digest)
        for digest, count in exact_payloads.items()
    )
    repeated_combinations = sum(count - 1 for count in combinations.values())
    extension_refs = [
        variant["extension_index"] for variant in variants
        if variant["extension_index"] != MISSING16
    ]
    access = []
    if extensions:
        for label, index in (
                ("first", 0), ("middle", len(extensions) // 2),
                ("last", len(extensions) - 1)):
            access.append({
                "target": label, "extension_index": index,
                "records_visited_sequentially": index + 1,
                "bytes_crossed_to_record": extensions[index]["offset"],
                "record_bytes": extensions[index]["record_length"],
            })
    return {
        "record_count": len(extensions),
        "referenced_extension_indexes": len(extension_refs),
        "absent_variant_extension_count": len(variants) - len(extension_refs),
        "explicit_extension_count": len(extension_refs),
        "extension_start_offsets": [
            {"index": row["index"], "offset": row["offset"],
             "aligned_size": row["record_length"]}
            for row in extensions
        ],
        "fact_counts": length_stats([row["fact_count"] for row in extensions]),
        "fact_count_frequency": frequency_table(
            [row["fact_count"] for row in extensions]),
        "fact_type_frequency": [
            {"field": field, "count": count}
            for field, count in sorted(fact_types.items())
        ],
        "strength_states": {
            "unknown": strengths[0], "hint_or_inferred": strengths[1],
            "required_or_explicit": strengths[2],
        },
        "conflict_states": {
            "no_conflict": conflicts[0], "conflict": conflicts[1],
        },
        "occurrences": length_stats(occurrences),
        "common_field_combinations": [
            {
                "fields": [FIELDS[field] for field in fields],
                "count": count,
            }
            for fields, count in collections.Counter(
                tuple(fact["field"] for fact in row["facts"])
                for row in extensions
            ).most_common(20)
        ],
        "byte_identical_payloads": {
            "comparison_fields": [
                "fact_count", "source_platform", "resolved_platform",
                "every raw fact byte; record alignment padding excluded",
            ],
            "distinct": len(exact_payloads),
            "duplicate_records_beyond_first": repeated_raw,
            "duplicate_aligned_payload_bytes_beyond_first": repeated_raw_bytes,
            "groups_with_repetition": [
                {"payload_sha256": digest, "count": count}
                for digest, count in exact_payloads.most_common()
                if count > 1
            ],
        },
        "compatibility_fact_combinations": {
            "comparison_fields": [
                "source_platform", "resolved_platform", "ordered field", "id",
                "qualifier", "number", "strength", "conflict", "occurrences",
            ],
            "distinct": len(combinations),
            "duplicate_records_beyond_first": repeated_combinations,
            "groups_with_repetition": sum(
                count > 1 for count in combinations.values()),
        },
        "sequential_access_cost": access,
    }


def numeric_limits(header: dict, titles: list[dict], aliases: list[dict],
                   variants: list[dict], archives: list[dict],
                   definitions: list[dict], dictionaries: dict,
                   extensions: list[dict]) -> dict:
    values = collections.defaultdict(list)
    values["header.title_count"].append(header["title_count"])
    values["header.variant_count"].append(header["variant_count"])
    values["header.archive_count"].append(header["archive_count"])
    values["header.prefix_count"].append(header["prefix_count"])
    values["header.total_file_size"].append(header["total_file_size"])
    values["header.section_offset"].extend(
        row["start"] for row in header["sections"])
    values["header.section_length"].extend(
        row["length"] for row in header["sections"])
    values["title.first_variant"].extend(row["first_variant"] for row in titles)
    values["title.key_length"].extend(row["key_length"] for row in titles)
    values["title.variant_count"].extend(row["variant_count"] for row in titles)
    values["alias.title_index"].extend(row["title_index"] for row in aliases)
    values["alias.text_length"].extend(row["text_length"] for row in aliases)
    values["variant.archive_offset"].extend(
        row["archive_offset"] for row in variants)
    values["variant.language_mask"].extend(row["language_mask"] for row in variants)
    values["variant.version_index"].extend(
        row["version_index"] for row in variants)
    values["variant.extension_index"].extend(
        row["extension_index"] for row in variants)
    values["archive.size"].extend(row["size"] for row in archives)
    values["archive.crc32"].extend(row["crc"] for row in archives)
    values["archive.encoded_length"].extend(
        row["encoded_length"] for row in archives)
    values["archive.expanded_length"].extend(
        row["expanded_length"] for row in archives)
    values["definition.id"].extend(row["id"] for row in definitions)
    values["dictionary.entry_offset"].extend(
        row["offset"] for row in dictionaries["entries"])
    values["dictionary.entry_length"].extend(
        row["length"] for row in dictionaries["entries"])
    values["extension.fact_count"].extend(row["fact_count"] for row in extensions)
    values["extension.source_platform"].extend(
        row["source_platform"] for row in extensions if row["source_platform"])
    values["extension.resolved_platform"].extend(
        row["resolved_platform"] for row in extensions
        if row["resolved_platform"])
    for row in extensions:
        values["fact.field"].extend(fact["field"] for fact in row["facts"])
        values["fact.id"].extend(
            fact["id"] for fact in row["facts"] if fact["id"])
        values["fact.qualifier"].extend(
            fact["qualifier"] for fact in row["facts"] if fact["qualifier"])
        values["fact.number"].extend(fact["number"] for fact in row["facts"])
        values["fact.occurrences"].extend(
            fact["occurrences"] for fact in row["facts"])
    rows = []
    for name, observed in values.items():
        maximum = max(observed, default=0)
        bits, width = unsigned_width(maximum)
        sentinel_field = name in (
            "variant.version_index", "variant.extension_index")
        rows.append({
            "field": name, "maximum_observed": maximum,
            "minimum_bits_including_zero": bits,
            "smallest_observed_unsigned_width": width,
            "fits_8": bits <= 8, "fits_16": bits <= 16, "fits_32": bits <= 32,
            "absence_marker_present": sentinel_field and maximum == MISSING16,
            "near_stored_limit": not sentinel_field and (
                maximum >= 0.75 * (255 if width == 8 else 65535 if width == 16
                                   else 0xFFFFFFFF)
            ),
        })
    rows.sort(key=lambda row: row["field"])
    return {
        "observations": rows,
        "sentinels": {
            "variant.version_index": "0xffff absent",
            "variant.extension_index": "0xffff absent",
            "fact.number": "0 is a valid observed numeric value",
            "extension.source_platform": "0 absent",
            "extension.resolved_platform": "0 absent",
        },
        "offset_units": {
            "header section offsets": "bytes, 4-byte aligned",
            "prefix boundaries": "title-section byte offsets",
            "variant archive offsets": "archive-section bytes",
            "variant version/extension indexes": "record indexes",
            "dictionary entry offsets": "dictionary payload bytes",
        },
    }


def unsigned_width(maximum: int) -> tuple[int, int]:
    if maximum < 0:
        raise ValueError("unsigned widths require non-negative values")
    bits = max(1, maximum.bit_length())
    return bits, 8 if bits <= 8 else 16 if bits <= 16 else 32


def decode_catalogue_bytes(data: bytes, label: str) -> dict:
    header = decode_header(data, label)
    titles = decode_titles(section(data, header, 1))
    if len(titles) != header["title_count"]:
        raise FormatError("decoded title count differs from header")
    aliases = decode_aliases(section(data, header, 2), len(titles))
    variants = decode_variants(section(data, header, 3))
    if len(variants) != header["variant_count"] != header["archive_count"]:
        raise FormatError("variant/archive count mismatch")
    dictionaries = decode_dictionaries(section(data, header, 6))
    archives = decode_archives(
        section(data, header, 4), variants, dictionaries, titles)
    definitions = decode_definitions(section(data, header, 5))
    extensions = decode_extensions(section(data, header, 7))
    prefixes = decode_prefixes(section(data, header, 0),
                                header["prefix_count"], titles)
    # The writer references every extension consecutively.
    expected_extensions = [
        variant["extension_index"] for variant in variants
        if variant["extension_index"] != MISSING16
    ]
    if expected_extensions != list(range(len(extensions))):
        raise FormatError("extension indexes are not consecutive")
    return {
        "label": label, "header": header, "titles": titles, "aliases": aliases,
        "variants": variants, "archives": archives, "definitions": definitions,
        "dictionaries": dictionaries, "extensions": extensions, "prefixes": prefixes,
    }


def analyse_decoded(decoded: dict) -> dict:
    header = decoded["header"]
    titles = decoded["titles"]
    aliases = decoded["aliases"]
    variants = decoded["variants"]
    archives = decoded["archives"]
    definitions = decoded["definitions"]
    dictionaries = decoded["dictionaries"]
    extensions = decoded["extensions"]
    prefixes = decoded["prefixes"]
    classification = classify_display(titles, aliases)
    search = search_analysis(titles, aliases, prefixes)
    definitions_result = definition_analysis(definitions, extensions)
    extension_result = extension_analysis(extensions, variants)
    resident_payload = sum(row["length"] for row in header["sections"])
    index_arrays = {
        "title_offsets_4_bytes_each": len(titles) * 4,
        "variant_titles_4_bytes_each": len(variants) * 4,
        "alias_offsets_4_bytes_each": len(aliases) * 4,
    }
    section_rows = []
    for row in header["sections"]:
        section_rows.append({
            **row, "percentage": percent(row["length"], header["total_file_size"]),
        })
    archive_states = collections.Counter()
    for archive in archives:
        if not archive["crc_present"]:
            archive_states["crc_absent"] += 1
        elif not archive["crc_valid"]:
            archive_states["crc_present_invalid"] += 1
        elif archive["crc"] == 0:
            archive_states["crc_valid_zero"] += 1
        else:
            archive_states["crc_valid_nonzero"] += 1
    suffix_use = collections.Counter(
        token for archive in archives for token in archive["suffix_tokens"])
    suffix_repeat_values = [
        text(entry["text"]) for entry in dictionaries["suffixes"]
        for _ in range(suffix_use[entry["index"]])
    ]
    suffix_payload_bytes = sum(
        row["length"] for row in dictionaries["suffixes"])
    version_payload_bytes = sum(
        row["length"] for row in dictionaries["versions"])
    section_record_stats = {
        "titles": length_stats([row["record_length"] for row in titles]),
        "aliases": length_stats([row["record_length"] for row in aliases]),
        "archives": length_stats([row["record_length"] for row in archives]),
        "definitions": length_stats(
            [row["record_length"] for row in definitions]),
        "extensions": length_stats(
            [row["record_length"] for row in extensions]),
        "variants": length_stats([row["record_length"] for row in variants]),
    }
    variants_per_title = [title["variant_count"] for title in titles]
    return {
        "format": {
            "version": header["format_version"],
            "feature_flags": header["feature_flags"],
            "reserved_bytes_30_31_hex": f"{header['reserved_16']:04x}",
            "header_bytes": 128,
            "stored_crc": header["stored_crc"],
            "calculated_crc": header["calculated_crc"],
            "identities": {
                "pack_id": header["pack_id"], "release_id": header["release_id"],
                "source_id": header["source_id"],
                "definition_id": header["definition_id"],
                "build_id": header["build_id"],
            },
        },
        "storage": {
            "file_bytes": header["total_file_size"],
            "header_bytes": 128, "directory_bytes_in_header": 64,
            "section_bytes": resident_payload,
            "gap_bytes": sum(row["gap_before"] for row in section_rows),
            "reconciliation": section_rows,
            "largest_contiguous_section": max(
                section_rows, key=lambda row: row["length"]),
            "record_length_stats": section_record_stats,
            "padding_bytes": sum(
                sum(row.get("padding", 0) for row in decoded[name])
                for name in ("titles", "aliases", "archives", "definitions",
                             "extensions")
            ),
        },
        "resident_memory": {
            "calculated_catalogue_payload_bytes": resident_payload,
            "calculated_fixed_catalogue_object_68000_bytes": 156,
            "calculated_open_index_arrays": index_arrays,
            "calculated_index_total_bytes": sum(index_arrays.values()),
            "required_resident_after_open_bytes": (
                resident_payload + 156 + sum(index_arrays.values())),
            "temporary_open_validation_bytes": 4096,
            "temporary_archive_name_capacity_contract_bytes": 1024,
            "optional_search_session": {
                "fixed_search_session_68000_bytes": 1604,
                "search_exception_count": search["raw_prefix_exception_count"],
                "search_exception_bytes_at_8_bytes_each": (
                    search["raw_prefix_exception_count"] * 8),
                "alias_exception_count": search["searchable_alias_count"],
                "alias_exception_bytes_at_4_bytes_each": (
                    search["searchable_alias_count"] * 4),
                "current_single_pass_alias_capacity": (
                    min(8, len(aliases)) if search["searchable_alias_count"] else 0),
                "current_single_pass_alias_allocated_bytes": (
                    min(8, len(aliases)) * 4
                    if search["searchable_alias_count"] else 0),
                "candidate_cache_capacity": len(titles),
                "candidate_cache_bytes_at_4_bytes_each": len(titles) * 4,
                "lifetimes": "search session; all are optional/fallback-capable",
            },
            "calculated_open_plus_search_setup_peak_bytes": (
                resident_payload + 156 + sum(index_arrays.values()) + 1604 +
                search["raw_prefix_exception_count"] * 8 +
                (min(8, len(aliases)) * 4
                 if search["searchable_alias_count"] else 0) +
                len(titles) * 4),
            "measurement_scope": {
                "these_are_calculated_payload_and_known_68000_element_widths": True,
                "host_pointer_sizes_not_used": True,
                "peak_project_memory": "not measured by this analyser",
            },
        },
        "titles_and_search": {
            **search,
            "display_classification": classification,
            "title_bytes": sum(title["record_length"] for title in titles),
        },
        "definitions": definitions_result,
        "variants": {
            "variants_per_title": length_stats(variants_per_title),
            "singleton_title_groups": sum(value == 1 for value in variants_per_title),
            "multi_variant_title_groups": sum(
                value > 1 for value in variants_per_title),
            "variant_count": len(variants),
            "extension_coverage": {
                "with_extensions": sum(
                    row["extension_index"] != MISSING16 for row in variants),
                "without_extensions": sum(
                    row["extension_index"] == MISSING16 for row in variants),
            },
            "version_dictionary_coverage": {
                "present": sum(row["version_index"] != MISSING16 for row in variants),
                "absent": sum(row["version_index"] == MISSING16 for row in variants),
                "dictionary_references": frequency_table([
                    row["version_index"] for row in variants
                    if row["version_index"] != MISSING16
                ]),
            },
            **extension_result,
        },
        "archives": {
            "record_count": len(archives), "header_bytes": len(archives) * 14,
            "encoded_suffix_bytes": sum(
                archive["encoded_length"] for archive in archives),
            "padding_bytes": sum(archive["padding"] for archive in archives),
            "exact_title_stripping": {
                "count": sum(archive["title_stripped"] for archive in archives),
                "percentage": percent(
                    sum(archive["title_stripped"] for archive in archives),
                    len(archives)),
            },
            "crc_states": dict(sorted(archive_states.items())),
            "escaped_literal_count": sum(
                archive["escaped_bytes"] for archive in archives),
            "suffix_dictionary": {
                "entries": len(dictionaries["suffixes"]),
                "version_entries": len(dictionaries["versions"]),
                "table_bytes": 4 + (
                    len(dictionaries["suffixes"]) +
                    len(dictionaries["versions"])) * 6,
                "payload_bytes": suffix_payload_bytes,
                "version_payload_bytes": version_payload_bytes,
                "total_payload_bytes": (
                    suffix_payload_bytes + version_payload_bytes),
                "tail_padding_bytes": dictionaries["tail_padding"],
                "utilisation": [
                    {
                        "index": entry["index"], "suffix": text(entry["text"]),
                        "references": suffix_use[entry["index"]],
                    }
                    for entry in dictionaries["suffixes"]
                ],
                "unused_entries": sum(
                    suffix_use[entry["index"]] == 0
                    for entry in dictionaries["suffixes"]),
                "repeated_suffixes": [
                    {"suffix": value, "count": count}
                    for value, count in collections.Counter(
                        text(entry["text"])
                        for entry in dictionaries["suffixes"]).items()
                    if count > 1
                ],
                "token_references": sum(suffix_use.values()),
            },
            "record_lengths": length_stats(
                [archive["record_length"] for archive in archives]),
            "expanded_name_lengths": length_stats(
                [archive["expanded_length"] for archive in archives]),
        },
        "numeric_limits": numeric_limits(
            header, titles, aliases, variants, archives, definitions,
            dictionaries, extensions),
        "access_patterns": [
            {
                "operation": "catalogue structural validation",
                "source": "src/catalogue/reader.c:validate_structure",
                "frequency": "once per open",
                "classification": "mandatory safe-open validation",
                "data_dependency": "all record bounds, references and canonical padding",
                "build_time_movable_without_layout_change": "no",
            },
            {
                "operation": "definition duplicate checks",
                "source": "src/catalogue/reader.c:validate_structure",
                "frequency": "sum(0..definition_count-1)",
                "classification": "mandatory safe-open validation",
                "calculated_comparisons": definitions_result[
                    "lookup_operations"]["duplicate_definition_comparisons"],
                "build_time_movable_without_layout_change": "ordering/uniqueness can be writer-guaranteed only with trusted files",
            },
            {
                "operation": "definition reference lookup traversal",
                "source": "src/catalogue/reader.c:find_definition",
                "frequency": definitions_result[
                    "lookup_operations"]["definition_lookup_calls"],
                "classification": "mandatory safe-open validation",
                "calculated_records_visited": definitions_result[
                    "lookup_operations"]["definition_records_visited"],
                "build_time_movable_without_layout_change": "encode or index references in a format revision",
            },
            {
                "operation": "raw-prefix and searchable-alias preparation",
                "source": "src/catalogue/search.c:prepare_exceptions/prepare_alias_exceptions",
                "frequency": "once per search session",
                "classification": "query-time preparation",
                "build_time_movable_without_layout_change": "yes if validated and stored outside v1",
            },
            {
                "operation": "extension individual record retrieval",
                "source": "src/catalogue/reader.c:extension_record",
                "frequency": "per extension accessor call",
                "classification": "query-time sequential walk",
                "build_time_movable_without_layout_change": "direct offsets require a format/data-structure change",
            },
            {
                "operation": "whole-image CRC and exact-name reconstruction",
                "source": "src/catalogue/reader.c:whdf_catalogue_verify_controlled",
                "frequency": "full verification only",
                "classification": "full verification",
                "build_time_movable_without_layout_change": "not for untrusted inputs",
            },
        ],
    }


def verify_against_dat(decoded: dict, dat_path: Path) -> dict:
    expected = parse_dat(dat_path)
    actual = decoded["archives"]
    actual_rows = [
        (row["name"], row["size"], row["crc"],
         row["crc_present"], row["crc_valid"])
        for row in actual
    ]
    expected_rows = [
        (row["name"], row["size"], row["crc"],
         row["crc_present"], row["crc_valid"])
        for row in expected
    ]
    matches = sorted(actual_rows) == sorted(expected_rows)
    if not matches:
        raise FormatError(
            f"{decoded['label']}: filename/size/CRC-state mismatch against DAT")
    return {
        "dat_records": len(expected),
        "decoded_records": len(actual_rows),
        "exact_name_size_crc_state_round_trips": len(expected),
        "all_match": True,
        "multiset_comparison": "independent XML DAT oracle",
    }


def definition_manifest(directory: Path) -> dict:
    rows = []
    for path in sorted(directory.glob("*.csv")):
        rows.append({
            "path": repository_path(path), "bytes": path.stat().st_size,
            "sha256": sha256(path),
        })
    return {
        "directory": repository_path(directory), "files": rows,
        "manifest_sha256": hashlib.sha256(
            "\n".join(
                f"{row['path']} {row['bytes']} {row['sha256']}"
                for row in rows
            ).encode("ascii")
        ).hexdigest(),
    }


def run_checked(args, cwd=ROOT, capture=False):
    result = subprocess.run(
        [str(value) for value in args], cwd=cwd, check=False,
        capture_output=capture, text=capture,
    )
    if result.returncode:
        detail = (
            f"\n{result.stdout}{result.stderr}" if capture else ""
        )
        raise RuntimeError(f"command failed ({result.returncode}): {args}{detail}")
    return result


def source_revision() -> dict:
    revision = subprocess.run(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True,
        text=True, check=True,
    ).stdout.strip()
    status = subprocess.run(
        ["git", "status", "--short"], cwd=ROOT, capture_output=True,
        text=True, check=True,
    ).stdout
    dirty = [line for line in status.splitlines() if line]
    return {
        "revision": revision, "branch": subprocess.run(
            ["git", "branch", "--show-current"], cwd=ROOT,
            capture_output=True, text=True, check=True,
        ).stdout.strip(),
        "working_tree_entries": dirty,
    }


def cross_pack_summary(packs: list[dict]) -> dict:
    totals = {
        "archives": sum(item["analysis"]["archives"]["record_count"] for item in packs),
        "titles": sum(
            item["analysis"]["titles_and_search"]["raw_lengths"]["count"]
            for item in packs),
        "bytes": sum(item["analysis"]["storage"]["file_bytes"] for item in packs),
        "search_aliases": sum(
            item["analysis"]["titles_and_search"]["searchable_alias_count"]
            for item in packs),
        "definition_lookup_calls": sum(
            item["analysis"]["definitions"]["lookup_operations"][
                "definition_lookup_calls"] for item in packs),
        "definition_records_visited": sum(
            item["analysis"]["definitions"]["lookup_operations"][
                "definition_records_visited"] for item in packs),
    }
    maxima = {}
    for pack in packs:
        for row in pack["analysis"]["numeric_limits"]["observations"]:
            field = row["field"]
            if field not in maxima or (
                    row["maximum_observed"] > maxima[field]["maximum_observed"]):
                maxima[field] = {
                    **row, "pack": pack["pack"],
                }
    return {
        "pack_count": len(packs), "totals": totals,
        "packs": [
            {
                "pack": item["pack"],
                "archives": item["analysis"]["archives"]["record_count"],
                "titles": item["analysis"]["titles_and_search"]["raw_lengths"]["count"],
                "bytes": item["analysis"]["storage"]["file_bytes"],
                "catalogue_crc": item["analysis"]["format"]["stored_crc"],
                "display_records": item["analysis"]["titles_and_search"][
                    "display_classification"]["stored_display_records"],
                "searchable_aliases": item["analysis"]["titles_and_search"][
                    "searchable_alias_count"],
                "definition_lookups": item["analysis"]["definitions"][
                    "lookup_operations"]["definition_lookup_calls"],
                "definition_records_visited": item["analysis"]["definitions"][
                    "lookup_operations"]["definition_records_visited"],
                "extension_records": item["analysis"]["variants"]["record_count"],
                "extension_bytes": next(
                    row["length"] for row in
                    item["analysis"]["storage"]["reconciliation"]
                    if row["name"] == "extensions"),
            }
            for item in packs
        ],
        "numeric_maxima_across_packs": [
            maxima[key] for key in sorted(maxima)
        ],
    }


def build_inputs(builder: Path, reader: Path, pack: str, dat: Path,
                 catalogue: Path, definitions_dir: Path) -> list[str]:
    args = [
        str(builder.resolve()), str(definitions_dir.relative_to(ROOT)),
        pack, str(dat.resolve()), str(catalogue.resolve()),
    ]
    run_checked(args)
    run_checked([str(reader.resolve()), "--full", str(catalogue.resolve())])
    return [repository_path(Path(str(value))) if (
        isinstance(value, str) and Path(value).is_absolute()) else str(value)
        for value in args]


def analyse_pack(pack: str, args) -> dict:
    dat = ROOT / "assets/dats" / PACK_FILES[pack]
    definitions_dir = ROOT / "assets/defs"
    output_dir = args.output_dir.resolve()
    catalogue_dir = output_dir / "catalogues"
    catalogue_dir.mkdir(parents=True, exist_ok=True)
    catalogue = catalogue_dir / f"{pack}.cat"
    command = None
    if args.no_build:
        source = args.catalogue.resolve() if args.catalogue else catalogue
        catalogue = source
    else:
        builder = args.builder.resolve()
        reader = args.reader.resolve()
        if not builder.is_file() or not reader.is_file():
            raise RuntimeError(
                "catalogue_build.exe and catalogue_read.exe are required; "
                "run 'make TARGET=host catalogue-test' first")
        command = build_inputs(
            builder, reader, pack, dat, catalogue, definitions_dir)
    raw = catalogue.read_bytes()
    decoded = decode_catalogue_bytes(raw, repository_path(catalogue))
    analysis = analyse_decoded(decoded)
    archive_verification = verify_against_dat(decoded, dat)
    # Reuse the independent production oracle as a second semantic path.
    sys.path.insert(0, str(ROOT / "tools"))
    try:
        from catalogue_verify import decode as oracle_decode, parse_source
        oracle = oracle_decode(
            catalogue, parse_source(dat), len(parse_source(dat)))
    finally:
        sys.path.pop(0)
    provenance = {
        "source_revision": args.source_revision,
        "catalogue_path": repository_path(catalogue),
        "catalogue_sha256": hashlib.sha256(raw).hexdigest(),
        "stored_catalogue_crc": analysis["format"]["stored_crc"],
        "recomputed_catalogue_crc": analysis["format"]["calculated_crc"],
        "build_command": command,
        "full_verify_command": (
            [repository_path(args.reader.resolve()), "--full",
             repository_path(catalogue)] if command else None),
        "dat_path": repository_path(dat), "dat_bytes": dat.stat().st_size,
        "dat_sha256": sha256(dat),
        "definition_set": definition_manifest(definitions_dir),
        "archive_verification": archive_verification,
        "existing_independent_oracle": oracle,
    }
    output_path = output_dir / f"{pack}.json"
    output_path.write_text(
        json.dumps({
            "schema": "whdfetch.catalogue-v1.stage1.pack/1",
            "pack": pack, "provenance": provenance, "analysis": analysis,
        }, indent=2, ensure_ascii=True, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    return {
        "pack": pack, "provenance": provenance, "analysis": analysis,
        "output_path": repository_path(output_path),
    }


def write_cross_pack(output_dir: Path, packs: list[dict], revision: dict) -> None:
    summary = cross_pack_summary(packs)
    result = {
        "schema": "whdfetch.catalogue-v1.stage1.summary/1",
        "source_revision": revision,
        "analysis_method": {
            "catalogue_crc": "standard reflected CRC32; zero bytes 60-63",
            "archive_crc": "DAT CRC states kept separate from catalogue CRC",
            "ordering": "packs in Games, Demos, Magazines, GamesBeta, DemosBeta",
            "deterministic": True,
            "timings": "none; calculated work counts only",
        },
        **summary,
    }
    (output_dir / "summary.json").write_text(
        json.dumps(result, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    fields = [
        "pack", "archives", "titles", "bytes", "catalogue_crc",
        "display_records", "searchable_aliases", "definition_lookups",
        "definition_records_visited", "extension_records", "extension_bytes",
    ]
    with (output_dir / "summary.csv").open(
            "w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        writer.writerows(result["packs"])


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description="Build and analyse Version 1 WHDFetch catalogues.")
    result.add_argument(
        "--output-dir", type=Path,
        default=ROOT / "build/catalogue-analysis/stage1")
    result.add_argument(
        "--builder", type=Path,
        default=ROOT / "build/host/release/catalogue_build.exe")
    result.add_argument(
        "--reader", type=Path,
        default=ROOT / "build/host/release/catalogue_read.exe")
    result.add_argument("--pack", choices=list(PACK_FILES),
                        help="analyse only one pack")
    result.add_argument("--catalogue", type=Path,
                        help="with --pack and --no-build, analyse this image")
    result.add_argument("--no-build", action="store_true",
                        help="decode an existing catalogue instead of rebuilding")
    return result


def main(argv=None) -> int:
    args = parser().parse_args(argv)
    revision = source_revision()
    args.source_revision = revision["revision"]
    args.output_dir = args.output_dir.resolve()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    packs = list(PACK_FILES) if not args.pack else [args.pack]
    analysed = [analyse_pack(pack, args) for pack in packs]
    if not args.pack:
        write_cross_pack(args.output_dir, analysed, revision)
    manifest = {
        "source_revision": revision, "packs": [
            {"pack": item["pack"], "json": item["output_path"]}
            for item in analysed
        ],
        "run_environment": {
            "python": platform.python_version(),
            "platform": platform.platform(),
            "pid": os.getpid(),
        },
    }
    # Keep machine-specific metadata separate from comparable result JSON.
    (args.output_dir / "run-metadata.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    print(json.dumps({
        "packs": packs, "output": repository_path(args.output_dir),
        "deterministic": True,
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (FormatError, OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
