#!/usr/bin/env python3
"""Independent byte-only verifier and reader for WHDFetch catalogue v2."""

from __future__ import annotations

import argparse
import bisect
import json
from pathlib import Path
import struct
import sys


MAGIC = b"WHDFV2\0\0"
FORMAT_VERSION = 2
SEARCH_RULE_VERSION = 1
FIXED_HEADER_SIZE = 72
DIRECTORY_ENTRY_SIZE = 12
MISSING32 = 0xFFFFFFFF
REQUIRED_FEATURES = 0x00000001
SECTION_REQUIRED = 0x0001
SECTION_UNKNOWN_FLAGS = 0xFFFF
IGNORED = b" -'"
SECTION_NAMES = {
    0x0001: "prefix",
    0x0002: "titles",
    0x0003: "title_offsets",
    0x0004: "variants",
    0x0005: "archives",
    0x0006: "definitions",
    0x0007: "definition_offsets",
    0x0008: "dictionaries",
    0x0009: "extensions",
    0x000A: "search_exceptions",
}


class VerifyError(ValueError):
    """A catalogue image does not satisfy the v2 byte contract."""


def need(data: bytes, offset: int, length: int, label: str) -> None:
    if offset < 0 or length < 0 or offset > len(data) - length:
        raise VerifyError(
            f"{label}: bounds [{offset}, {offset + length}) in {len(data)} bytes"
        )


def u16(data: bytes, offset: int) -> int:
    need(data, offset, 2, "u16")
    return struct.unpack_from(">H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    need(data, offset, 4, "u32")
    return struct.unpack_from(">I", data, offset)[0]


def crc32(data: bytes | bytearray) -> int:
    value = 0xFFFFFFFF
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
    return value ^ 0xFFFFFFFF


def ascii_fold(byte: int) -> int:
    return byte - 32 if 97 <= byte <= 122 else byte


def normalise(value: bytes) -> bytes:
    return bytes(ascii_fold(byte) for byte in value if byte not in IGNORED)


def fold_raw(value: bytes) -> bytes:
    return bytes(ascii_fold(byte) for byte in value)


def raw_prefix(value: bytes) -> bytes:
    padded = (value + b"\0\0")[:2]
    return bytes(ascii_fold(byte) for byte in padded)


def significant_prefix(value: bytes, counters: dict | None = None) -> bytes:
    result = bytearray()
    for byte in value:
        if counters is not None:
            counters["prefix_bytes_read"] += 1
        if byte in IGNORED:
            continue
        result.append(ascii_fold(byte))
        if len(result) == 2:
            break
    return bytes(result).ljust(2, b"\0")


def descriptor(raw: bytes, display: bytes) -> tuple[int, bytes]:
    if raw == display:
        return 0, b""
    source = 0
    positions: list[int] = []
    for position, byte in enumerate(display):
        if source < len(raw) and raw[source] == byte:
            source += 1
        elif byte == 0x20:
            positions.append(position)
        else:
            source = -1
            break
    if source == len(raw) and all(position <= 0xFF for position in positions):
        return 1, bytes(positions)
    return (2 if normalise(raw) == normalise(display) else 3), display


def restore_display(raw: bytes, kind: int, payload: bytes) -> bytes:
    if kind == 0:
        if payload:
            raise VerifyError("raw title descriptor carries a payload")
        return raw
    if kind in (2, 3):
        if not payload:
            raise VerifyError("literal title descriptor is empty")
        return payload
    if kind != 1:
        raise VerifyError("unknown display descriptor kind")
    if not payload or payload != bytes(sorted(payload)) or len(set(payload)) != len(payload):
        raise VerifyError("insertion positions are not ascending and unique")
    output = bytearray()
    insertion = 0
    for position in range(len(raw) + len(payload)):
        if insertion < len(payload) and payload[insertion] == position:
            output.append(0x20)
            insertion += 1
            continue
        raw_index = position - insertion
        if raw_index >= len(raw):
            raise VerifyError("insertion coordinate falls after output")
        output.append(raw[raw_index])
    return bytes(output)


def parse_directory(data: bytes) -> tuple[dict, dict]:
    need(data, 0, FIXED_HEADER_SIZE, "header")
    if data[:8] != MAGIC:
        raise VerifyError("bad magic")
    format_version, rules, header_size, section_count = struct.unpack_from(
        ">HHHH", data, 8
    )
    if format_version != FORMAT_VERSION:
        raise VerifyError(f"unsupported format version {format_version}")
    if rules != SEARCH_RULE_VERSION:
        raise VerifyError(f"unsupported search-rule version {rules}")
    expected_size = FIXED_HEADER_SIZE + section_count * DIRECTORY_ENTRY_SIZE
    if header_size != expected_size or header_size > len(data):
        raise VerifyError("header size/section count mismatch")
    if section_count < len(SECTION_NAMES):
        raise VerifyError("mandatory sections missing")
    if u32(data, 16) != len(data):
        raise VerifyError("file size mismatch")
    required, optional = struct.unpack_from(">II", data, 56)
    if required != REQUIRED_FEATURES or optional != 0:
        raise VerifyError("unsupported required or optional feature")
    if u32(data, 68):
        raise VerifyError("reserved header field is nonzero")
    checked = bytearray(data)
    checked[64:68] = b"\0" * 4
    if crc32(checked) != u32(data, 64):
        raise VerifyError("catalogue CRC mismatch")
    entries = []
    all_entries = []
    seen = set()
    for index in range(section_count):
        offset = FIXED_HEADER_SIZE + index * DIRECTORY_ENTRY_SIZE
        identifier, flags, file_offset, length = struct.unpack_from(
            ">HHII", data, offset
        )
        if not identifier or identifier in seen:
            raise VerifyError("zero or duplicate section ID")
        seen.add(identifier)
        if flags & ~SECTION_REQUIRED:
            raise VerifyError("unknown section flags")
        entry = {
            "id": identifier, "name": SECTION_NAMES.get(identifier),
            "flags": flags, "offset": file_offset, "length": length,
        }
        all_entries.append(entry)
        if identifier not in SECTION_NAMES:
            if flags & SECTION_REQUIRED:
                raise VerifyError(f"unknown required section 0x{identifier:04x}")
            continue
        if not flags & SECTION_REQUIRED:
            raise VerifyError("known core section is marked optional")
        entries.append(entry)
    if sorted(row["id"] for row in entries) != sorted(SECTION_NAMES):
        raise VerifyError("core section set differs")
    present = sorted(
        all_entries, key=lambda row: (row["offset"], row["id"])
    )
    cursor = header_size
    for row in present:
        if row["offset"] != (cursor + 3) & ~3:
            raise VerifyError("non-canonical inter-section padding or overlap")
        if any(data[cursor:row["offset"]]):
            raise VerifyError("nonzero inter-section padding")
        if row["offset"] > len(data) - row["length"]:
            raise VerifyError(f"{row['name']}: invalid section extent")
        cursor = row["offset"] + row["length"]
    if cursor != len(data):
        raise VerifyError("trailing, uncovered or overlapping bytes")
    for row in present:
        start = row["offset"]
        end = start + row["length"]
        row["data"] = data[start:end]
    expected_order = sorted(all_entries, key=lambda row: row["id"])
    if all_entries != expected_order:
        raise VerifyError("directory entries are not in canonical section-ID order")
    sections = {row["name"]: row for row in entries}
    header = {
        "magic": MAGIC.decode("latin1"),
        "format_version": format_version,
        "search_rules_version": rules,
        "header_size": header_size,
        "section_count": section_count,
        "file_size": len(data),
        "pack_id": u32(data, 20),
        "release_id": u32(data, 24),
        "source_id": u32(data, 28),
        "definition_id": u32(data, 32),
        "build_id": u32(data, 36),
        "title_count": u32(data, 40),
        "variant_count": u32(data, 44),
        "archive_count": u32(data, 48),
        "prefix_count": u32(data, 52),
        "required_features": required,
        "optional_features": optional,
        "crc32": f"{u32(data, 64):08x}",
    }
    return header, sections


def decode_titles(data: bytes, count: int, counters: dict,
                  exceptions: list[dict]) -> tuple[list[dict], list[int]]:
    rows = []
    offsets = []
    cursor = 0
    exception_cursor = 0
    for index in range(count):
        counters["title_visits"] += 1
        need(data, cursor, 12, "title header")
        first, key_length, variant_count, kind, reserved, display_length = (
            struct.unpack_from(">IHHBBH", data, cursor)
        )
        if not key_length or not variant_count or reserved or kind > 3:
            raise VerifyError("invalid title header")
        raw_length = 12 + key_length + display_length
        record_length = (raw_length + 1) & ~1
        need(data, cursor, record_length, "title record")
        raw = data[cursor + 12:cursor + 12 + key_length]
        payload = data[
            cursor + 12 + key_length:cursor + 12 + key_length + display_length
        ]
        if b"\0" in raw or any(data[cursor + raw_length:cursor + record_length]):
            raise VerifyError("title contains NUL or nonzero padding")
        display = restore_display(raw, kind, payload)
        canonical_kind, canonical_payload = descriptor(raw, display)
        if (canonical_kind, canonical_payload) != (kind, payload):
            raise VerifyError("non-canonical display descriptor")
        if kind == 1:
            counters["insertion_records_checked"] += 1
            counters["insertion_positions_checked"] += len(payload)
        elif kind in (2, 3):
            counters["full_equivalence_comparisons"] += 1
            counters["normalisation_calls"] += 2
        raw_normalised = significant_prefix(raw, counters)
        expected = []
        if raw_prefix(raw) != raw_normalised:
            expected.append((1, raw_normalised))
        if kind == 3:
            expected.append((2, significant_prefix(display, counters)))
        for expected_kind, expected_prefix in expected:
            if exception_cursor >= len(exceptions):
                raise VerifyError("search exception is missing")
            actual = exceptions[exception_cursor]
            counters["exception_visits"] += 1
            if (actual["title_index"], actual["kind"], actual["prefix"]) != (
                    index, expected_kind, expected_prefix):
                raise VerifyError("search exception is stale or misclassified")
            exception_cursor += 1
        offsets.append(cursor)
        rows.append({
            "index": index, "offset": cursor, "first_variant": first,
            "variant_count": variant_count, "raw": raw,
            "display_kind": kind, "display_payload": payload, "display": display,
            "search_prefix": raw_normalised,
        })
        cursor += record_length
    tail = (cursor + 3) & ~3
    if tail != len(data) or any(data[cursor:tail]):
        raise VerifyError("title section tail")
    if exception_cursor != len(exceptions):
        raise VerifyError("extra search exception")
    return rows, offsets


def catalogue_key(value: bytes) -> tuple[bytes, int, bytes]:
    return fold_raw(value), len(value), value


def decode_offsets(data: bytes, count: int, label: str) -> list[int]:
    if len(data) != count * 4:
        raise VerifyError(f"{label}: expected {count * 4} bytes")
    return [u32(data, index * 4) for index in range(count)]


def decode_prefixes(data: bytes, count: int, titles: list[dict],
                    title_size: int) -> list[dict]:
    key_bytes = (count * 2 + 3) & ~3
    expected = key_bytes + (count + 1) * 4
    if len(data) != expected:
        raise VerifyError("prefix section length mismatch")
    if any(data[count * 2:key_bytes]):
        raise VerifyError("prefix key padding is nonzero")
    keys = [u16(data, index * 2) for index in range(count)]
    if keys != sorted(set(keys)):
        raise VerifyError("prefix keys are not unique and sorted")
    boundaries = [
        u32(data, key_bytes + index * 4) for index in range(count + 1)
    ]
    if boundaries[0] != 0 or boundaries[-1] != title_size:
        raise VerifyError("prefix boundaries do not cover the title section")
    rows = [
        {"key": key, "start": boundaries[index], "end": boundaries[index + 1]}
        for index, key in enumerate(keys)
    ]
    row_by_key = {row["key"]: row for row in rows}
    grouped = {}
    for title in titles:
        key = int.from_bytes(raw_prefix(title["raw"]), "big")
        grouped.setdefault(key, title["offset"])
    if list(grouped) != keys or len(grouped) != count:
        raise VerifyError("prefix groups differ from title keys or count")
    for index, key in enumerate(keys):
        expected_end = grouped[keys[index + 1]] if index + 1 < len(keys) else title_size
        if row_by_key[key]["start"] != grouped[key] or (
                row_by_key[key]["end"] != expected_end):
            raise VerifyError("prefix boundary does not identify a title range")
    last_by_key = None
    for title in titles:
        key = int.from_bytes(raw_prefix(title["raw"]), "big")
        if key not in row_by_key:
            raise VerifyError("title has no prefix directory entry")
        if row_by_key[key]["start"] > title["offset"] or title["offset"] >= row_by_key[key]["end"]:
            raise VerifyError("title falls outside its prefix range")
        if last_by_key is not None and key < last_by_key:
            raise VerifyError("titles do not follow prefix directory order")
        last_by_key = key
    return rows


def decode_variants(data: bytes, count: int) -> list[dict]:
    if len(data) != count * 12:
        raise VerifyError("variant section length mismatch")
    return [
        {
            "index": index,
            "archive_offset": u32(data, index * 12),
            "language_mask": u16(data, index * 12 + 4),
            "version_index": u16(data, index * 12 + 6),
            "extension_offset": u32(data, index * 12 + 8),
        }
        for index in range(count)
    ]


def decode_dictionaries(data: bytes) -> dict:
    need(data, 0, 4, "dictionary header")
    suffix_count, version_count = struct.unpack_from(">HH", data, 0)
    table_length = 4 + (suffix_count + version_count) * 6
    need(data, 0, table_length, "dictionary table")
    entries = []
    expected_offset = 0
    for index in range(suffix_count + version_count):
        offset, length = struct.unpack_from(">IH", data, 4 + index * 6)
        if not length or offset != expected_offset:
            raise VerifyError("dictionary entries are not canonical")
        need(data, table_length + offset, length, "dictionary payload")
        entries.append({
            "index": index,
            "kind": "suffix" if index < suffix_count else "version",
            "offset": offset,
            "length": length,
            "text": data[table_length + offset:table_length + offset + length],
        })
        expected_offset += length
    tail = (table_length + expected_offset + 3) & ~3
    if tail != len(data) or any(data[table_length + expected_offset:tail]):
        raise VerifyError("dictionary payload padding")
    return {
        "suffixes": entries[:suffix_count],
        "versions": entries[suffix_count:],
        "entries": entries,
    }


def decode_definitions(data: bytes) -> list[dict]:
    need(data, 0, 2, "definition count")
    count = u16(data, 0)
    cursor = 2
    rows = []
    previous = (-1, -1)
    for index in range(count):
        need(data, cursor, 8, "definition header")
        field, arcade = data[cursor:cursor + 2]
        definition_id, description_length, base_length = struct.unpack_from(
            ">HHH", data, cursor + 2
        )
        identity = (field, definition_id)
        if identity <= previous or definition_id == 0 or field >= 24:
            raise VerifyError("definition keys are invalid or non-canonical")
        raw_length = 8 + description_length + base_length
        record_length = (raw_length + 1) & ~1
        need(data, cursor, record_length, "definition record")
        description = data[cursor + 8:cursor + 8 + description_length]
        base = data[
            cursor + 8 + description_length:
            cursor + 8 + description_length + base_length
        ]
        if 0 in description or 0 in base or any(
                data[cursor + raw_length:cursor + record_length]):
            raise VerifyError("definition string or padding")
        rows.append({
            "index": index, "offset": cursor, "field": field, "arcade": arcade,
            "id": definition_id, "description": description, "base": base,
        })
        previous = identity
        cursor += record_length
    tail = (cursor + 3) & ~3
    if tail != len(data) or any(data[cursor:tail]):
        raise VerifyError("definition section tail")
    return rows


def decode_extensions(data: bytes, variants: list[dict]) -> dict:
    need(data, 0, 4, "extension count")
    count = u32(data, 0)
    cursor = 4
    rows = []
    even_positions = (len(data) + 1) >> 1
    start_bitmap = bytearray((even_positions + 7) >> 3)
    start_count = 0
    starts = {}
    for index in range(count):
        need(data, cursor, 6, "extension header")
        fact_count = u16(data, cursor)
        if fact_count > (0xffffffff - 6) // 13:
            raise VerifyError("extension fact count overflows layout")
        raw_length = 6 + fact_count * 13
        record_length = (raw_length + 1) & ~1
        need(data, cursor, record_length, "extension record")
        payload = data[cursor:cursor + raw_length]
        if any(data[cursor + raw_length:cursor + record_length]):
            raise VerifyError("extension padding")
        if cursor & 1:
            raise VerifyError("extension record starts on an odd offset")
        bit = cursor >> 1
        start_bitmap[bit >> 3] |= 1 << (bit & 7)
        start_count += 1
        starts[cursor] = index
        rows.append({"index": index, "offset": cursor, "payload": payload})
        cursor += record_length
    tail = (cursor + 3) & ~3
    if tail != len(data) or any(data[cursor:tail]):
        raise VerifyError("extension section tail")
    references = [
        row["extension_offset"] for row in variants
        if row["extension_offset"] != MISSING32
    ]
    if any(reference & 1 or reference >= len(data) or
           not (start_bitmap[(reference >> 1) >> 3] &
                (1 << ((reference >> 1) & 7)))
           for reference in references):
        raise VerifyError("extension reference does not point to record start")
    if start_count != count or len(set(references)) != count:
        raise VerifyError("orphan extension block")
    payloads = [row["payload"] for row in rows]
    if len(payloads) != len(set(payloads)):
        raise VerifyError("shared extensions are not deduplicated")
    seen = set()
    next_index = 0
    for reference in references:
        if reference in seen:
            continue
        if starts[reference] != next_index:
            raise VerifyError("extensions are not in variant first-use order")
        seen.add(reference)
        next_index += 1
    return {
        "rows": rows, "starts": starts, "references": references,
        "start_bitmap_bytes": len(start_bitmap),
    }


def validate_extension(payload: bytes, definitions: list[dict]) -> None:
    fact_count = u16(payload, 0)
    if len(payload) != 6 + fact_count * 13:
        raise VerifyError("extension payload length mismatch")
    for offset in (2, 4):
        reference = u16(payload, offset)
        if reference:
            if reference > len(definitions):
                raise VerifyError("platform local reference out of range")
            definition = definitions[reference - 1]
            if definition["field"] != 2:
                raise VerifyError("platform local reference has wrong domain")
    for index in range(fact_count):
        offset = 6 + index * 13
        field = payload[offset]
        reference = u16(payload, offset + 1)
        qualifier = u16(payload, offset + 3)
        strength = payload[offset + 9]
        if field >= 24 or strength > 2:
            raise VerifyError("extension fact field or strength")
        if reference:
            if reference > len(definitions) or definitions[reference - 1]["field"] != field:
                raise VerifyError("fact local reference has wrong domain")
        if qualifier:
            if field == 4:
                if (qualifier > len(definitions) or
                        definitions[qualifier - 1]["field"] != 5):
                    raise VerifyError("Contributor qualifier has wrong domain")
            elif field == 8:
                if qualifier not in (1, 2, 3):
                    raise VerifyError("Memory qualifier must be a pool tag")
            else:
                raise VerifyError("unexpected fact qualifier")


def decode_archives(data: bytes, variants: list[dict], titles: list[dict],
                    dictionaries: dict) -> list[dict]:
    title_by_variant = {}
    next_variant = 0
    for title in titles:
        if title["first_variant"] != next_variant:
            raise VerifyError("title variant ranges are not contiguous")
        for index in range(next_variant, next_variant + title["variant_count"]):
            title_by_variant[index] = title
        next_variant += title["variant_count"]
    if next_variant != len(variants):
        raise VerifyError("title ranges do not cover all variants")
    suffixes = [entry["text"] for entry in dictionaries["suffixes"]]
    rows = []
    expected_offset = 0
    for variant in variants:
        if variant["archive_offset"] != expected_offset:
            raise VerifyError("archive references are not consecutive")
        need(data, expected_offset, 14, "archive header")
        size, crc, flags, encoded_length, expanded = struct.unpack_from(
            ">IIHHH", data, expected_offset
        )
        if flags > 7 or ((flags & 2) and not (flags & 1)):
            raise VerifyError("invalid archive flags")
        raw_length = 14 + encoded_length
        record_length = (raw_length + 1) & ~1
        need(data, expected_offset, record_length, "archive record")
        encoded = data[expected_offset + 14:expected_offset + raw_length]
        if any(data[expected_offset + raw_length:expected_offset + record_length]):
            raise VerifyError("archive padding")
        title = title_by_variant[variant["index"]]
        name = bytearray(title["raw"] if flags & 4 else b"")
        cursor = 0
        while cursor < len(encoded):
            token = encoded[cursor]
            cursor += 1
            if 0x80 <= token <= 0x9F:
                suffix_index = token - 0x80
                if suffix_index >= len(suffixes):
                    raise VerifyError("archive suffix token out of range")
                name += suffixes[suffix_index]
            elif token == 0xFE:
                if cursor >= len(encoded):
                    raise VerifyError("archive escape is truncated")
                name.append(encoded[cursor])
                cursor += 1
            elif token >= 0xA0:
                raise VerifyError("reserved archive token")
            else:
                name.append(token)
        if len(name) != expanded:
            raise VerifyError("archive expanded length mismatch")
        rows.append({
            "index": variant["index"], "offset": expected_offset,
            "name": bytes(name), "size": size, "crc": crc,
            "crc_present": bool(flags & 1), "crc_valid": bool(flags & 2),
            "flags": flags, "record_length": record_length,
            "title_index": title["index"],
        })
        expected_offset += record_length
    if expected_offset != len(data):
        raise VerifyError("archive section tail")
    return rows


def decode_exceptions(
        data: bytes, title_count: int, counters: dict | None = None) -> list[dict]:
    need(data, 0, 4, "exception count")
    count = u32(data, 0)
    if len(data) != (4 + count * 8 + 3) & ~3:
        raise VerifyError("exception section length mismatch")
    rows = []
    previous = None
    for index in range(count):
        kind, reserved, prefix, title_index = struct.unpack_from(
            ">BBHI", data, 4 + index * 8
        )
        if counters is not None:
            counters["exception_visits"] += 1
        order = (title_index, kind)
        if (kind not in (1, 2) or reserved or title_index >= title_count or
                previous is not None and order <= previous):
            raise VerifyError("invalid or misordered search exception")
        rows.append({
            "kind": kind, "prefix": prefix.to_bytes(2, "big"),
            "title_index": title_index,
        })
        previous = order
    return rows


def counters() -> dict:
    return {
        "title_visits": 0,
        "prefix_bytes_read": 0,
        "insertion_records_checked": 0,
        "insertion_positions_checked": 0,
        "full_equivalence_comparisons": 0,
        "normalisation_calls": 0,
        "exception_visits": 0,
        "workspace_bytes": 0,
        "allocations": 0,
    }


class ImageReader:
    """Allocation-free resident search model over decoded v2 image structures."""

    def __init__(self, decoded: dict):
        self.titles = decoded["titles"]
        self.prefixes = decoded["prefixes"]
        self.exceptions = decoded["search_exceptions"]
        self.title_offsets = decoded["title_offsets"]

    def range_rows(self, query: bytes) -> set[int]:
        normal = normalise(query)
        if not normal:
            return set(range(len(self.titles)))
        padded = normal[:2].ljust(2, b"\0")
        value = int.from_bytes(padded, "big")
        if len(normal) == 1:
            minimum, maximum = value, value | 0xFF
        else:
            minimum = maximum = value
        keys = [row["key"] for row in self.prefixes]
        low = bisect.bisect_left(keys, minimum)
        high = bisect.bisect_right(keys, maximum)
        result = set()
        for row in self.prefixes[low:high]:
            first = bisect.bisect_left(self.title_offsets, row["start"])
            last = bisect.bisect_left(self.title_offsets, row["end"])
            result.update(range(first, last))
        result.update(
            row["title_index"] for row in self.exceptions
            if minimum <= int.from_bytes(row["prefix"], "big") <= maximum
        )
        return result

    @staticmethod
    def matches(mode: str, spelling: bytes, query: bytes) -> bool:
        if mode == "starts":
            return spelling.startswith(query)
        if mode == "exact":
            return spelling == query
        if mode == "contains":
            return query in spelling
        raise VerifyError(f"unknown search mode {mode}")

    def query(self, mode: str, query: bytes) -> list[int]:
        normal = normalise(query)
        candidates = (
            range(len(self.titles)) if mode == "contains"
            else sorted(self.range_rows(query))
        )
        result = []
        for index in candidates:
            title = self.titles[index]
            spellings = [normalise(title["raw"])]
            if title["display_kind"] == 3:
                spellings.append(normalise(title["display"]))
            if any(self.matches(mode, spelling, normal) for spelling in spellings):
                result.append(index)
        return result

    def pages(self, mode: str, query: bytes, size: int) -> list[list[int]]:
        if size <= 0:
            raise VerifyError("page size must be positive")
        complete = self.query(mode, query)
        return [complete[index:index + size]
                for index in range(0, len(complete), size)]


def decode_image(data: bytes, label: str, collect_search: bool = False) -> dict:
    header, sections = parse_directory(data)
    work = counters()
    exceptions = decode_exceptions(
        sections["search_exceptions"]["data"], header["title_count"]
    )
    titles, actual_offsets = decode_titles(
        sections["titles"]["data"], header["title_count"], work, exceptions
    )
    if len(titles):
        previous = catalogue_key(titles[0]["raw"])
        for title in titles[1:]:
            current = catalogue_key(title["raw"])
            if current < previous:
                raise VerifyError("raw title comparator order is violated")
            previous = current
    stored_offsets = decode_offsets(
        sections["title_offsets"]["data"], header["title_count"], "title offsets"
    )
    if stored_offsets != actual_offsets:
        raise VerifyError("stale title offsets")
    prefixes = decode_prefixes(
        sections["prefix"]["data"], header["prefix_count"], titles,
        len(sections["titles"]["data"])
    )
    variants = decode_variants(
        sections["variants"]["data"], header["variant_count"]
    )
    if header["archive_count"] != header["variant_count"]:
        raise VerifyError("archive and variant counts differ")
    dictionaries = decode_dictionaries(sections["dictionaries"]["data"])
    if variants and any(
            row["version_index"] >= len(dictionaries["versions"]) and
            row["version_index"] != 0xFFFF for row in variants
    ):
        raise VerifyError("variant version dictionary reference")
    definitions = decode_definitions(sections["definitions"]["data"])
    definition_offsets = decode_offsets(
        sections["definition_offsets"]["data"], len(definitions),
        "definition offsets"
    )
    if definition_offsets != [row["offset"] for row in definitions]:
        raise VerifyError("stale definition offsets")
    extensions = decode_extensions(sections["extensions"]["data"], variants)
    for row in extensions["rows"]:
        validate_extension(row["payload"], definitions)
    archives = decode_archives(
        sections["archives"]["data"], variants, titles, dictionaries
    )
    result = {
        "label": label,
        "header": header,
        "sections": {
            name: {
                "id": row["id"], "flags": row["flags"],
                "offset": row["offset"], "length": row["length"],
            }
            for name, row in sections.items()
        },
        "titles": titles,
        "title_offsets": stored_offsets,
        "prefixes": prefixes,
        "variants": variants,
        "dictionaries": dictionaries,
        "definitions": definitions,
        "extensions": extensions,
        "archives": archives,
        "search_exceptions": exceptions,
        "proof": work,
    }
    if collect_search:
        result["reader"] = ImageReader(result)
    return result


def public_summary(decoded: dict) -> dict:
    kinds = [0, 0, 0, 0]
    for title in decoded["titles"]:
        kinds[title["display_kind"]] += 1
    return {
        "label": decoded["label"],
        "header": decoded["header"],
        "sections": decoded["sections"],
        "counts": {
            "titles": len(decoded["titles"]),
            "variants": len(decoded["variants"]),
            "archives": len(decoded["archives"]),
            "definitions": len(decoded["definitions"]),
            "extensions": len(decoded["extensions"]["rows"]),
            "search_exceptions": len(decoded["search_exceptions"]),
        },
        "display_kinds": {
            "raw": kinds[0], "inserted": kinds[1],
            "equivalent_literal": kinds[2], "distinct_literal": kinds[3],
        },
        "proof": decoded["proof"],
    }


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description="Independently verify and decode a catalogue v2 image."
    )
    result.add_argument("image", type=Path)
    result.add_argument(
        "--query-mode", choices=("starts", "exact", "contains")
    )
    result.add_argument("--query")
    return result


def run(argv=None) -> int:
    args = parser().parse_args(argv)
    decoded = decode_image(
        args.image.read_bytes(), args.image.name, collect_search=True
    )
    result = public_summary(decoded)
    if args.query_mode:
        query = (args.query or "").encode("latin1")
        result["query"] = {
            "mode": args.query_mode,
            "query": args.query or "",
            "title_indexes": decoded["reader"].query(args.query_mode, query),
        }
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(run())
    except (VerifyError, OSError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
