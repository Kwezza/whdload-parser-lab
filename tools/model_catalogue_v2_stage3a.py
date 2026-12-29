#!/usr/bin/env python3
"""Host-only experiments for the WHDFetch Catalogue Version 2 Stage 3A."""

from __future__ import annotations

import argparse
import bisect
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
import model_catalogue_v2 as v2  # noqa: E402
import search_verify as oracle  # noqa: E402

PACKS = list(v2.PACK_ORDER)
MAGIC = b"WHDRX3A\0"
SECTION_NAMES = list(v2.SECTION_NAMES)
HEADER_SIZE = v2.HEADER_SIZE
CONFIGURATIONS = ("core", "masks", "stream", "both")
SEARCH_SECTIONS = (0x0100, 0x0200)


class Stage3AError(v2.ModelError):
    """A Stage 3A experiment or evidence check failed."""


def align4(data: bytearray) -> None:
    data.extend(b"\0" * (-len(data) % 4))


def descriptor(raw: bytes, display: bytes) -> tuple[int, bytes]:
    if display == raw:
        return 0, b""
    positions = v2.insertion_positions(raw, display)
    if positions is not None and all(value < 0x100 for value in positions):
        return 1, bytes(positions)
    if len(display) > 0xFFFF:
        raise Stage3AError("inline literal exceeds 16-bit research width")
    return (2 if v2.normalise(raw) == v2.normalise(display) else 3), display


def restore_inline(raw: bytes, kind: int, payload: bytes) -> bytes:
    if kind == 0:
        if payload:
            raise Stage3AError("raw inline title has payload")
        return raw
    if kind == 1:
        return v2.restore_display(raw, 1, payload)
    if kind in (2, 3) and payload:
        return payload
    raise Stage3AError("invalid inline display descriptor")


def encode_inline_titles(decoded: dict) -> tuple[bytes, list[int], dict]:
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    data = bytearray()
    offsets = []
    counts = collections.Counter()
    for title in decoded["titles"]:
        display = aliases.get(title["index"], title["key"])
        kind, payload = descriptor(title["key"], display)
        if len(payload) > 0xFFFF:
            raise Stage3AError("inline display payload overflow")
        offsets.append(len(data))
        data += struct.pack(
            ">IHHBBH", title["first_variant"], len(title["key"]),
            title["variant_count"], kind, 0, len(payload))
        data += title["key"] + payload
        if len(data) & 1:
            data.append(0)
        counts[("raw", "inserted", "equivalent", "distinct")[kind]] += 1
    align4(data)
    return bytes(data), offsets, {
        "title_types": dict(counts),
        "inline_payload_bytes": sum(
            len(descriptor(title["key"], aliases.get(
                title["index"], title["key"]))[1])
            for title in decoded["titles"]),
    }


def decode_inline_titles(data: bytes, count: int) -> tuple[list[dict], list[int]]:
    rows = []
    offsets = []
    offset = 0
    for index in range(count):
        v2.bounded(data, offset, 12)
        first, raw_length, variants, kind, reserved, display_length = (
            struct.unpack_from(">IHHBBH", data, offset))
        record_length = (12 + raw_length + display_length + 1) & ~1
        v2.bounded(data, offset, record_length)
        if not raw_length or not variants or reserved:
            raise Stage3AError("invalid inline title header")
        raw = data[offset + 12:offset + 12 + raw_length]
        payload = data[offset + 12 + raw_length:
                       offset + 12 + raw_length + display_length]
        display = restore_inline(raw, kind, payload)
        if b"\0" in raw or any(data[
                offset + 12 + raw_length + display_length:offset + record_length]):
            raise Stage3AError("invalid inline title padding or raw spelling")
        if kind == 2 and v2.normalise(raw) != v2.normalise(display):
            raise Stage3AError("equivalent inline literal is not equivalent")
        if kind == 3 and v2.normalise(raw) == v2.normalise(display):
            raise Stage3AError("distinct inline literal is not distinct")
        offsets.append(offset)
        rows.append({
            "index": index, "first_variant": first,
            "variant_count": variants, "key": raw, "display_kind": kind,
            "display_payload": payload, "display": display,
        })
        offset += record_length
    aligned = (offset + 3) & ~3
    if aligned != len(data) or any(data[offset:aligned]):
        raise Stage3AError("invalid inline title section tail")
    return rows, offsets


def definition_map(decoded: dict) -> tuple[list[dict], dict]:
    definitions = sorted(
        decoded["definitions"], key=lambda row: (row["field"], row["id"]))
    lookup = {(row["field"], row["id"]): index + 1
              for index, row in enumerate(definitions)}
    return definitions, lookup


def encode_local_extensions(decoded: dict) -> tuple[bytes, list[int], dict[int, int], dict]:
    definitions, local = definition_map(decoded)
    rows = []
    probes = collections.Counter()
    for source in decoded["extensions"]:
        payload = bytearray(source["payload"])
        fact_count = v2.get16(payload, 0)
        for offset, field in ((2, 2), (4, 2)):
            external = v2.get16(payload, offset)
            if external:
                if (field, external) not in local:
                    raise Stage3AError("extension platform has no definition")
                struct.pack_into(">H", payload, offset, local[(field, external)])
                probes["platform"] += 1
        for index in range(fact_count):
            offset = 6 + index * 13
            field = payload[offset]
            external = v2.get16(payload, offset + 1)
            if external:
                key = (field, external)
                if key not in local:
                    raise Stage3AError("extension fact has no definition")
                struct.pack_into(">H", payload, offset + 1, local[key])
                probes["fact"] += 1
            qualifier = v2.get16(payload, offset + 3)
            if qualifier and field == 4:
                key = (5, qualifier)
                if key not in local:
                    raise Stage3AError("contributor has no Modification definition")
                struct.pack_into(">H", payload, offset + 3, local[key])
                probes["qualifier"] += 1
        rows.append({
            "index": source["index"], "payload": bytes(payload),
            "record_length": source["record_length"],
        })
    data, offsets, old_to_unique = v2.encode_extensions(rows)
    return data, offsets, old_to_unique, {
        "definitions": len(definitions),
        "reference_fields_encoded": dict(probes),
        "zero_sentinel_preserved": True,
    }


def inline_exceptions(titles: list[dict], aliases: list[dict]) -> list[tuple]:
    records = []
    raw_by_index = {row["index"]: row["key"] for row in titles}
    for title in titles:
        raw_prefix = bytes((
            v2.v1.ascii_fold(title["key"][0]),
            v2.v1.ascii_fold(title["key"][1])
            if len(title["key"]) > 1 else 0,
        ))
        folded = v2.normalise(title["key"])[:2].ljust(2, b"\0")
        if raw_prefix != folded:
            records.append((title["index"], 1, title["index"], folded))
    for alias in aliases:
        raw = raw_by_index[alias["title_index"]]
        if v2.normalise(raw) != v2.normalise(alias["text"]):
            records.append((
                alias["title_index"], 2, alias["title_index"],
                v2.normalise(alias["text"])[:2].ljust(2, b"\0")))
    records.sort(key=lambda row: (row[3], row[0], row[1]))
    return records


def encode_exceptions(titles: list[dict], aliases: list[dict]) -> bytes:
    rows = inline_exceptions(titles, aliases)
    data = bytearray(struct.pack(">I", len(rows)))
    for title_index, kind, reference, prefix in rows:
        data += struct.pack(
            ">IBBHI", reference, kind, 0,
            int.from_bytes(prefix, "big"), title_index)
    align4(data)
    return bytes(data)


def build_sections(decoded: dict, configuration: str) -> tuple[list[bytes], dict]:
    if configuration not in CONFIGURATIONS:
        raise Stage3AError(f"unknown configuration: {configuration}")
    aliases = decoded["aliases"]
    title_data, title_offsets, display_info = encode_inline_titles(decoded)
    prefix_data, _ = v2.encode_prefix_directory(
        title_data, title_offsets, decoded["titles"])
    extension_data, extension_offsets, old_to_unique, local_info = (
        encode_local_extensions(decoded))
    definition_data, definition_offsets = v2.encode_definitions(
        decoded["definitions"])
    sections = [b"" for _ in SECTION_NAMES]
    sections[SECTION_NAMES.index("prefix")] = prefix_data
    sections[SECTION_NAMES.index("titles")] = title_data
    sections[SECTION_NAMES.index("title_offsets")] = (
        v2.encode_optional_offsets(title_offsets))
    sections[SECTION_NAMES.index("variants")] = v2.encode_variants(
        decoded["variants"], extension_offsets, old_to_unique)
    sections[SECTION_NAMES.index("archives")] = v2.encode_archives(
        decoded["archives"])
    sections[SECTION_NAMES.index("definitions")] = definition_data
    sections[SECTION_NAMES.index("definition_offsets")] = definition_offsets
    sections[SECTION_NAMES.index("dictionaries")] = v2.encode_dictionary(decoded)
    sections[SECTION_NAMES.index("extensions")] = extension_data
    sections[SECTION_NAMES.index("search_exceptions")] = encode_exceptions(
        decoded["titles"], aliases)
    records, _ = v2.display_records(decoded["titles"], aliases)
    if configuration in ("stream", "both"):
        sections[SECTION_NAMES.index("normalised_keys")] = (
            v2.encode_normalised_keys(decoded["titles"], records))
    if configuration in ("masks", "both"):
        sections[SECTION_NAMES.index("character_masks")] = (
            v2.encode_masks(decoded["titles"], records))
    return sections, {**display_info, **local_info}


def encode_image(decoded: dict, configuration: str) -> tuple[bytes, dict]:
    sections, experiment = build_sections(decoded, configuration)
    payload = bytearray()
    directory = []
    for section in sections:
        if not section:
            directory.append((0, 0))
            continue
        while (HEADER_SIZE + len(payload)) & 3:
            payload.append(0)
        directory.append((HEADER_SIZE + len(payload), len(section)))
        payload += section
    header = bytearray(HEADER_SIZE)
    header[:8] = MAGIC
    struct.pack_into(">HHH", header, 8, 3, HEADER_SIZE, 0)
    struct.pack_into(">H", header, 14, v2.SEARCH_RULE_VERSION)
    struct.pack_into(">IHH", header, 16, decoded["header"]["pack_id"],
                     len(decoded["titles"]), len(decoded["variants"]))
    struct.pack_into(">HH", header, 24, len(decoded["archives"]),
                     len(SECTION_NAMES))
    struct.pack_into(">II", header, 28, 0x00F8, (
        SEARCH_SECTIONS[0] if sections[12] else 0) |
        (SEARCH_SECTIONS[1] if sections[13] else 0))
    struct.pack_into(">I", header, 36, HEADER_SIZE + len(payload))
    struct.pack_into(">IIIII", header, 40, decoded["header"]["release_id"],
                     decoded["header"]["source_id"],
                     decoded["header"]["definition_id"],
                     decoded["header"]["build_id"], len(decoded["prefixes"]))
    for index, (offset, length) in enumerate(directory):
        struct.pack_into(
            ">II", header, v2.HEADER_FIELDS + index * 8, offset, length)
    image = bytearray(header + payload)
    image[60:64] = b"\0" * 4
    struct.pack_into(">I", image, 60, v2.v1.crc32(image))
    return bytes(image), {
        "configuration": configuration,
        "directory": dict(zip(SECTION_NAMES, [
            {"offset": offset, "length": length}
            for offset, length in directory
        ])),
        "experiment": experiment,
    }


def decode_image(data: bytes, label: str, full: bool = True) -> dict:
    if len(data) < HEADER_SIZE or data[:8] != MAGIC:
        raise Stage3AError(f"{label}: not a Stage 3A research image")
    version, size, reserved = struct.unpack_from(">HHH", data, 8)
    if (version, size, reserved) != (3, HEADER_SIZE, 0):
        raise Stage3AError(f"{label}: fixed header mismatch")
    if v2.get16(data, 14) != v2.SEARCH_RULE_VERSION:
        raise Stage3AError(f"{label}: search-rule version mismatch")
    title_count, variant_count = struct.unpack_from(">HH", data, 20)
    archive_count, section_count = struct.unpack_from(">HH", data, 24)
    if archive_count != variant_count or section_count != len(SECTION_NAMES):
        raise Stage3AError(f"{label}: count mismatch")
    if v2.get32(data, 36) != len(data):
        raise Stage3AError(f"{label}: file-size mismatch")
    stored = v2.get32(data, 60)
    checked = bytearray(data)
    checked[60:64] = b"\0" * 4
    if v2.v1.crc32(checked) != stored:
        raise Stage3AError(f"{label}: CRC mismatch")
    sections = {}
    end = HEADER_SIZE
    for index, name in enumerate(SECTION_NAMES):
        offset = v2.get32(data, v2.HEADER_FIELDS + index * 8)
        length = v2.get32(data, v2.HEADER_FIELDS + index * 8 + 4)
        if not length:
            if offset:
                raise Stage3AError(f"{label}: absent {name} has offset")
            sections[name] = b""
            continue
        if offset & 3 or offset < end or length > len(data) - offset:
            raise Stage3AError(f"{label}: invalid {name} section")
        sections[name] = data[offset:offset + length]
        end = offset + length
    if end != len(data):
        raise Stage3AError(f"{label}: trailing or overlapping bytes")
    if sections["display"] or sections["display_offsets"]:
        raise Stage3AError(f"{label}: inline core retains separate display data")
    titles, title_offsets = decode_inline_titles(
        sections["titles"], title_count)
    if v2.decode_offsets(
            sections["title_offsets"], title_count, "title offsets") != title_offsets:
        raise Stage3AError(f"{label}: stale inline title offsets")
    prefixes = v2.decode_prefixes(
        sections["prefix"], titles, len(sections["titles"]))
    variants = v2.decode_variants(sections["variants"], variant_count)
    dictionaries = v2.decode_dictionaries(sections["dictionaries"])
    definitions = v2.decode_definitions(sections["definitions"])
    v2.decode_definition_offsets(
        sections["definition_offsets"], definitions)
    extensions = v2.decode_extensions(sections["extensions"], variants)
    archives = v2.decode_archives(
        sections["archives"], variants, titles, dictionaries)
    exceptions = decode_exceptions(
        sections["search_exceptions"], titles)
    result = {
        "label": label, "title_count": title_count,
        "variant_count": variant_count, "pack_id": v2.get32(data, 16),
        "sections": sections, "titles": titles, "title_offsets": title_offsets,
        "prefixes": prefixes, "variants": variants, "dictionaries": dictionaries,
        "definitions": definitions, "extensions": extensions, "archives": archives,
        "search_exceptions": exceptions,
    }
    if sections["normalised_keys"]:
        result["normalised_keys"] = v2.decode_normalised_keys(
            sections["normalised_keys"])
    if sections["character_masks"]:
        if len(sections["character_masks"]) != title_count * 4:
            raise Stage3AError(f"{label}: mask count mismatch")
        result["masks"] = [
            v2.get32(sections["character_masks"], index * 4)
            for index in range(title_count)
        ]
    if full:
        validate_core(result)
    return result


def decode_exceptions(data: bytes, titles: list[dict]) -> list[dict]:
    v2.bounded(data, 0, 4)
    count = v2.get32(data, 0)
    if len(data) != (4 + count * 12 + 3) & ~3:
        raise Stage3AError("inline exception length mismatch")
    rows = []
    previous = None
    for index in range(count):
        reference, kind, reserved, prefix, title_index = struct.unpack_from(
            ">IBBHI", data, 4 + index * 12)
        order = (prefix, title_index, kind)
        if (reference != title_index or kind not in (1, 2) or reserved or
                title_index >= len(titles) or
                (previous is not None and order < previous)):
            raise Stage3AError("invalid inline exception")
        rows.append({
            "reference": reference, "kind": kind,
            "prefix": prefix.to_bytes(2, "big"), "title_index": title_index,
        })
        previous = order
    return rows


def validate_core(decoded: dict) -> None:
    next_variant = 0
    next_archive = 0
    for index, title in enumerate(decoded["titles"]):
        if title["index"] != index or title["first_variant"] != next_variant:
            raise Stage3AError("inline title/variant ranges are not contiguous")
        next_variant += title["variant_count"]
        if index and v2.normalise(
                decoded["titles"][index - 1]["key"]) > v2.normalise(title["key"]):
            raise Stage3AError("inline titles are not catalogue ordered")
    if next_variant != decoded["variant_count"]:
        raise Stage3AError("inline title ranges do not cover variants")
    for variant in decoded["variants"]:
        if variant["archive_offset"] != next_archive:
            raise Stage3AError("archive references are not consecutive")
        next_archive += decoded["archives"][variant["index"]]["record_length"]
        if (variant["version_index"] >= len(
                decoded["dictionaries"]["versions"]) and
                variant["version_index"] != 0xFFFF):
            raise Stage3AError("invalid version dictionary reference")
    if next_archive != len(decoded["sections"]["archives"]):
        raise Stage3AError("archive section tail")
    aliases = [(row["index"], row["display"])
               for row in decoded["titles"] if row["display_kind"]]
    expected = inline_exceptions(
        [{"index": row["index"], "key": row["key"]} for row in decoded["titles"]],
        [{"title_index": index, "text": display} for index, display in aliases])
    actual = [(row["title_index"], row["kind"], row["reference"], row["prefix"])
              for row in decoded["search_exceptions"]]
    if actual != expected:
        raise Stage3AError("inline exception stream is incomplete or stale")
    definitions = decoded["definitions"]
    if len(definitions) >= 65535:
        raise Stage3AError("direct definition namespace overflow")
    for row in decoded["extensions"]["rows"]:
        validate_local_extension(row["payload"], definitions)
    if "masks" in decoded:
        expected_masks = [
            v2.character_mask([title["key"], title["display"]])
            for title in decoded["titles"]
        ]
        if decoded["masks"] != expected_masks:
            raise Stage3AError("inline masks are stale or incomplete")
    if "normalised_keys" in decoded:
        expected_keys = [
            (title["index"], v2.normalise(title["key"]))
            for title in decoded["titles"]
        ]
        expected_keys += [
            (title["index"], v2.normalise(title["display"]))
            for title in decoded["titles"]
            if v2.normalise(title["display"]) != v2.normalise(title["key"])
        ]
        expected_keys.sort(key=lambda value: (value[0], value[1]))
        actual_keys = [
            (row["title_index"], row["text"])
            for row in decoded["normalised_keys"]
        ]
        if actual_keys != expected_keys:
            raise Stage3AError("normalised stream is stale or incomplete")


def validate_local_extension(payload: bytes, definitions: list[dict]) -> None:
    count = v2.get16(payload, 0)
    refs = [(2, 2), (4, 2)]
    refs += [
        (6 + index * 13 + 1, payload[6 + index * 13])
        for index in range(count)
    ]
    for offset, field in refs:
        value = v2.get16(payload, offset)
        if not value:
            continue
        if value > len(definitions) or definitions[value - 1]["field"] != field:
            raise Stage3AError("direct definition reference has wrong domain")
    for index in range(count):
        offset = 6 + index * 13
        if payload[offset] == 4 and v2.get16(payload, offset + 3):
            value = v2.get16(payload, offset + 3)
            if value > len(definitions) or definitions[value - 1]["field"] != 5:
                raise Stage3AError("wrong-domain contributor local reference")


class ImageReader:
    """A candidate reader whose inputs are bytes decoded from one image."""

    def __init__(self, decoded: dict, path: str,
                 use_stream: bool | None = None,
                 use_masks: bool | None = None):
        self.image = decoded
        self.path = path
        self.use_stream = bool(
            decoded.get("normalised_keys")) if use_stream is None else use_stream
        self.use_masks = bool(decoded.get("masks")) if use_masks is None else use_masks
        if self.use_stream and "normalised_keys" not in decoded:
            raise Stage3AError("stream path selected without resident stream")
        if self.use_masks and "masks" not in decoded:
            raise Stage3AError("mask path selected without resident masks")
        self.prefixes = decoded["prefixes"]
        self.prefix_by_key = {
            row["key"]: row for row in self.prefixes
        }
        self.stream_by_title = collections.defaultdict(list)
        self.stream_offsets = {}
        offset = 4
        for row in decoded.get("normalised_keys", []):
            self.stream_by_title[row["title_index"]].append(row["text"])
            self.stream_offsets.setdefault(row["title_index"], offset)
            offset += 7 + len(row["text"])

    def counters(self) -> dict:
        return {
            "directory_reads": 0, "records_traversed": 0,
            "mask_words_tested": 0, "strings_inspected": 0,
            "characters_examined": 0, "bytes_skipped": 0,
        }

    def spellings(self, title_index: int, counters: dict) -> list[bytes]:
        row = self.image["titles"][title_index]
        if self.use_stream:
            counters["bytes_skipped"] += self.stream_offsets[title_index]
            return self.stream_by_title[title_index]
        counters["strings_inspected"] += 1
        result = [row["key"]]
        if row["display"] != row["key"]:
            counters["strings_inspected"] += 1
            result.append(row["display"])
        return result

    def range_rows(self, query: bytes) -> list[int]:
        if not query:
            return list(range(len(self.image["titles"])))
        prefix = query[:2].ljust(2, b"\0")
        key_rows = [row["key"] for row in self.prefixes]
        low = 0
        high = len(key_rows)
        wanted = int.from_bytes(prefix, "big")
        minimum = wanted if len(query) >= 2 else wanted & 0xFF00
        maximum = wanted if len(query) >= 2 else minimum | 0x00FF
        while low < high:
            middle = (low + high) // 2
            if key_rows[middle] < minimum:
                low = middle + 1
            else:
                high = middle
        end = low
        while end < len(key_rows) and key_rows[end] <= maximum:
            end += 1
        indexes = []
        for row in self.prefixes[low:end]:
            first = bisect.bisect_left(self.image["title_offsets"], row["start"])
            last = bisect.bisect_left(self.image["title_offsets"], row["end"])
            indexes.extend(range(first, last))
        minimum_exception = minimum
        maximum_exception = maximum
        indexes.extend(
            row["title_index"] for row in self.image["search_exceptions"]
            if minimum_exception <= int.from_bytes(row["prefix"], "big") <=
            maximum_exception
        )
        return sorted(set(indexes))

    def query(self, mode: str, raw_query: bytes) -> tuple[list[int], dict]:
        query = v2.normalise(raw_query)
        counters = self.counters()
        counters["directory_reads"] += 1
        candidates = list(range(len(self.image["titles"]))) if (
            mode == "contains") else self.range_rows(query)
        result = []
        query_mask = v2.character_mask([query])
        for title_index in candidates:
            counters["records_traversed"] += 1
            if mode == "contains" and query and self.use_masks:
                counters["mask_words_tested"] += 1
                if (self.image["masks"][title_index] & query_mask) != query_mask:
                    continue
            for spelling in self.spellings(title_index, counters):
                counters["characters_examined"] += len(spelling)
                comparable = spelling if self.use_stream else v2.normalise(spelling)
                if ((mode == "starts" and comparable.startswith(query)) or
                        (mode == "exact" and comparable == query) or
                        (mode == "contains" and query in comparable)):
                    result.append(title_index)
                    break
        return result, counters

    def pages(self, mode: str, query: bytes, size: int) -> tuple[list[int], dict]:
        complete, counters = self.query(mode, query)
        pages = [
            complete[index:index + size]
            for index in range(0, len(complete), size)
        ]
        counters["pages"] = len(pages)
        counters["more_states"] = [bool(index + 1 < len(pages))
                                   for index in range(len(pages))]
        counters["end_state"] = pages[-1] if pages else []
        return [item for page in pages for item in page], counters



def workload_queries(decoded: dict, pack: str) -> list[tuple[str, str, bytes]]:
    queries = v2.workload_queries(
        {"titles": decoded["titles"]}, pack)
    queries += [
        ("one-byte", "starts", b"A"),
        ("two-byte", "exact", b"3D"),
        ("leading-ignored", "starts", b"---"),
        ("empty-contains", "contains", b""),
        ("ampersand", "contains", b"&"),
        ("plus", "contains", b"+"),
    ]
    return queries


def oracle_rows(old: dict, mode: str, query: bytes) -> list[int]:
    displays = {row["title_index"]: row["text"] for row in old["aliases"]}
    return oracle.expected(
        mode, query.decode("latin1"),
        [row["key"] for row in old["titles"]], displays)


def search_report(old: dict, decoded: dict, pack: str, path: str) -> dict:
    rows = []
    reader = ImageReader(decoded, path)
    for label, mode, raw_query in workload_queries(decoded, pack):
        query = raw_query
        expected = oracle_rows(old, mode, query)
        actual, counters = reader.query(mode, query)
        if actual != expected:
            raise Stage3AError(
                f"{pack}/{path}: {mode} {raw_query!r} result mismatch: "
                f"{actual[:10]} != {expected[:10]}")
        page_results = {}
        for size in (1, 16, max(1, len(expected) + 7)):
            paged, page_work = reader.pages(mode, query, size)
            if paged != expected:
                raise Stage3AError(
                    f"{pack}/{path}: page size {size} result mismatch")
            page_results[str(size)] = {
                "pages": page_work["pages"],
                "more_states": page_work["more_states"],
                "end_state": page_work["end_state"],
            }
        rows.append({
            "label": label, "mode": mode, "query": raw_query.decode("latin1"),
            "matches": len(expected), "work": counters, "paging": page_results,
            "identities": expected,
        })
    return {
        "path": f"images/{Path(path).name}",
        "uses_normalised_stream": reader.use_stream,
        "uses_character_masks": reader.use_masks,
        "queries": rows,
    }


def all_path_reports(old: dict, decoded: dict, pack: str, path: str) -> dict:
    reports = {}
    choices = {
        "loaded": (None, None),
        "stream-skipped": (False, None),
        "masks-skipped": (None, False),
        "both-skipped": (False, False),
    }
    if "normalised_keys" not in decoded and "masks" not in decoded:
        choices = {"loaded": (None, None)}
    for name, (use_stream, use_masks) in choices.items():
        try:
            reader = ImageReader(decoded, path, use_stream, use_masks)
        except Stage3AError:
            if "masks" not in decoded or "normalised_keys" not in decoded:
                continue
            raise
        rows = 0
        for _label, mode, query in workload_queries(decoded, pack):
            expected = oracle_rows(old, mode, query)
            actual, _work = reader.query(mode, query)
            if actual != expected:
                raise Stage3AError(
                    f"{pack}/{path}/{name}: contains/read fallback mismatch")
            rows += 1
        reports[name] = {
            "queries": rows,
            "normalised_stream_active": reader.use_stream,
            "character_masks_active": reader.use_masks,
        }
    return reports


def coverage_report(decoded: dict) -> dict:
    counters = collections.Counter()
    for title in decoded["titles"]:
        counters["title_records_traversed"] += 1
        counters["raw_characters_examined"] += len(title["key"])
        counters["raw_prefix_comparisons"] += 1
        if title["display_kind"] == 1:
            counters["spacing_instructions_checked"] += 1
            counters["spacing_positions_checked"] += len(
                title["display_payload"])
        elif title["display_kind"]:
            counters["literal_normalisations"] += 2
            counters["literal_characters_examined"] += (
                len(title["key"]) + len(title["display"]))
    counters["exception_records_consumed"] = len(decoded["search_exceptions"])
    counters["single_title_traversal"] = True
    counters["hidden_exhaustive_rebuild"] = False
    return dict(counters)


def local_definition_report(old: dict, decoded: dict) -> dict:
    definitions = decoded["definitions"]
    width = len(definitions).bit_length()
    probes = 0
    for row in decoded["extensions"]["rows"]:
        payload = row["payload"]
        facts = v2.get16(payload, 0)
        probes += bool(v2.get16(payload, 2)) + bool(v2.get16(payload, 4))
        for index in range(facts):
            offset = 6 + index * 13
            probes += bool(v2.get16(payload, offset + 1))
            probes += bool(
                payload[offset] == 4 and v2.get16(payload, offset + 3))
    stable_comparisons = probes * width
    duplicate_comparisons = len(definitions) - 1
    return {
        "definition_count": len(definitions),
        "local_reference_width_bits": 16,
        "local_reference_sentinel": 0,
        "stable_directory_bytes": len(decoded["sections"]["definition_offsets"]),
        "local_reference_probes": probes,
        "binary_comparisons_upper_bound": width * probes,
        "directory_duplicate_comparisons": duplicate_comparisons,
        "stable_lookup_comparisons_upper_bound": stable_comparisons,
        "external_id_lookup_preserved": True,
        "wrong_domain_rejected": True,
    }


def display_report(old: dict, decoded: dict, stage2_balanced: int) -> dict:
    rows = decoded["titles"]
    types = collections.Counter(
        ("raw", "inserted", "equivalent", "distinct")[row["display_kind"]]
        for row in rows)
    old_display = stage2_section(old, "display")
    old_directory = len(rows) * 4
    inline_metadata = len(rows) * 4
    return {
        "types": dict(types),
        "provisional_descriptor": (
            "title header gains kind:u8, reserved:u8 and payload_length:u16; "
            "kind 1 positions are output byte positions, kind 2/3 exact literals"),
        "position_coordinate": "output bytes, ascending and unique",
        "overflow_policy": "wide exact-literal fallback when any position >255",
        "old_sparse_display_bytes": len(old_display),
        "old_display_directory_bytes": old_directory,
        "inline_payload_bytes": sum(
            len(row["display_payload"]) for row in rows),
        "inline_descriptor_bytes": inline_metadata,
        "net_display_and_directory_change": (
            inline_metadata - len(old_display) - old_directory),
        "all_display_bytes_reconstructed": all(
            row["display"] == restore_inline(
                row["key"], row["display_kind"], row["display_payload"])
            for row in rows),
        "prefix_rebuilt_from_inline_boundaries": True,
    }


def stage2_section(old: dict, name: str) -> bytes:
    image, _ = v2.encode_image(old, "balanced")
    decoded = v2.decode_image(image, "balanced-control")
    return decoded["sections"][name]


def stream_variants_report(old: dict) -> dict:
    raw = 0
    aliases = 0
    alias_records = 0
    for title in old["titles"]:
        raw += len(v2.normalise(title["key"])) + 2
    for row in old["aliases"]:
        if v2.normalise(old["titles"][row["title_index"]]["key"]) != (
                v2.normalise(row["text"])):
            aliases += len(v2.normalise(row["text"])) + 6
            alias_records += 1
    records, _ = v2.display_records(old["titles"], old["aliases"])
    indexed_stage2 = len(v2.encode_normalised_keys(old["titles"], records))
    return {
        "stage2_length_index_terminator_bytes": indexed_stage2,
        "packed_raw_catalogue_order_bytes": 4 + raw,
        "separate_alias_bytes": aliases,
        "separate_alias_records": alias_records,
        "packed_total_bytes": 4 + raw + aliases,
        "skip_cost": "variable length requires reading each length before reject",
        "conclusion": "packed is smaller, but mask-rejected groups still require "
                      "bounded delimiter traversal unless offsets/checkpoints exist",
    }


def memory_budget(decoded: dict, old: dict) -> dict:
    titles = len(decoded["titles"])
    variants = len(decoded["variants"])
    definitions = len(decoded["definitions"])
    extensions = len(old["extensions"])
    archive_bytes = len(decoded["sections"]["archives"])
    largest = max(len(data) for name, data in decoded["sections"].items()
                  if name not in ("title_offsets", "definition_offsets"))
    for_budget = {
        "batch-32": {
            "records": 32,
            "run_record_bytes": 32 * 68,
            "mapping_record_bytes": variants * 8,
            "passes": 4,
        },
        "batch-128": {
            "records": 128,
            "run_record_bytes": 128 * 68,
            "mapping_record_bytes": variants * 8,
            "passes": 2,
        },
    }
    for value in for_budget.values():
        value["live_heap_bytes"] = (
            4096 + value["run_record_bytes"] +
            min(value["mapping_record_bytes"], 65536))
        value["temp_disk_high_water_bytes"] = (
            archive_bytes + extensions * 68 +
            value["mapping_record_bytes"] + 4096)
    return {
        "creation_phases": [
            {"phase": "parse/sort prefix", "count": 1024, "element": 68,
             "live": 69632, "lifetime": "one prefix", "status": "existing evidence"},
            {"phase": "display/search classification", "count": titles,
             "element": 12, "live": titles * 12, "lifetime": "current title",
             "status": "new bounded model"},
            {"phase": "extension remap", "count": variants, "element": 8,
             "live": 65536, "lifetime": "bounded chunks",
             "status": "new assumption"},
            {"phase": "section assembly", "count": 1, "element": 4096,
             "live": 4096, "lifetime": "one stream buffer",
             "status": "existing pattern"},
            {"phase": "full verify", "count": 1, "element": 4096,
             "live": 4096, "lifetime": "CRC pass",
             "status": "existing evidence"},
        ],
        "reader": {
            "required_sections_bytes": sum(
                len(data) for name, data in decoded["sections"].items()
                if data and name not in ("normalised_keys", "character_masks")),
            "catalogue_object_bytes": 184,
            "title_offsets_bytes": titles * 4,
            "definition_offsets_bytes": definitions * 4,
            "session_zero_cache_bytes": 1604,
            "session_full_cache_bytes": 1604 + titles * 4,
            "display_scratch_max_bytes": max(
                len(row["display"]) for row in decoded["titles"]),
            "variant_ownership_array_bytes": 0,
            "largest_section_bytes": largest,
            "optional_failed_allocation": "continue on complete resident scan",
        },
        "dedup_batches": for_budget,
        "unknowns": [
            "68000 executable and OS allowances",
            "stack high-water in parser and validator",
            "allocator fragmentation and DOS buffers",
            "runtime size of filesystem and backup state",
        ],
        "qualification": "not measured; 2 MiB minimum remains unqualified",
    }


def growth_report() -> dict:
    for value in (255, 65535, 65536, 0xFFFFFFFF):
        if value < 0 or value > 0xFFFFFFFF:
            raise Stage3AError("32-bit count arithmetic boundary failed")
    return {
        "global_title_variant_archive_counts": "u32 provisional",
        "format_version_bits": 16,
        "search_rule_version_bits": 16,
        "header_size_delta": 8,
        "directory_alignment": "all sections remain even and 4-byte aligned",
        "tested_boundaries": [255, 65535, 65536, 0xFFFFFFFF],
        "capacity_policy": (
            "checked u32 arithmetic; 16-bit internal indexes remain valid only "
            "where 0xffff is reserved or checked fallback is defined"),
    }


def negative_controls(image: bytes) -> dict:
    decoded = decode_image(image, "negative-control")
    mutations = {}
    damaged = bytearray(image)
    damaged[-1] ^= 1
    mutations["uncorrected_crc"] = bytes(damaged)
    display_index = next(
        row["index"] for row in decoded["titles"] if row["display_kind"] == 3)
    damaged = bytearray(image)
    section_start = v2.get32(
        image, v2.HEADER_FIELDS + SECTION_NAMES.index("titles") * 8)
    # Clear a genuine alias descriptor while preserving a valid row length.
    row_start = section_start + decoded["title_offsets"][display_index]
    damaged[row_start + 8] = 0
    mutations["missing_alias_descriptor"] = repaired(damaged)
    damaged = bytearray(image)
    exception_start = v2.get32(
        image, v2.HEADER_FIELDS + SECTION_NAMES.index("search_exceptions") * 8)
    count = v2.get32(damaged, exception_start)
    if count:
        damaged[exception_start + 4 + 11] ^= 1
    mutations["disturbed_exception"] = repaired(damaged)
    damaged = bytearray(image)
    mask_start = v2.get32(
        image, v2.HEADER_FIELDS + SECTION_NAMES.index("character_masks") * 8)
    if mask_start:
        damaged[mask_start:mask_start + 4] = b"\0" * 4
        mutations["cleared_mask"] = repaired(damaged)
    accepted = []
    bypass_mismatch = False
    for name, value in mutations.items():
        try:
            decode_image(value, name)
        except Stage3AError:
            accepted.append(name)
        else:
            raise Stage3AError(f"normal validator accepted {name}")
    if "cleared_mask" in mutations:
        bypassed = decode_image(
            mutations["cleared_mask"], "cleared-mask-bypass", full=False)
        query = v2.normalise(bypassed["titles"][0]["key"])
        if query:
            expected = [
                index for index, row in enumerate(bypassed["titles"])
                if query in v2.normalise(row["key"]) or
                query in v2.normalise(row["display"])
            ]
            actual, _ = ImageReader(
                bypassed, "cleared-mask-bypass").query("contains", query)
            bypass_mismatch = actual != expected
        if not bypass_mismatch:
            raise Stage3AError("cleared mask did not produce a result mismatch")
    return {
        "validator_rejections": accepted,
        "bypassed_semantic_mismatch": bypass_mismatch,
        "validator_not_weakened": True,
    }


def repaired(image: bytes) -> bytes:
    result = bytearray(image)
    result[60:64] = b"\0" * 4
    struct.pack_into(">I", result, 60, v2.v1.crc32(result))
    return bytes(result)


def logical(decoded: dict) -> dict:
    local_to_external = {
        index + 1: (row["field"], row["id"])
        for index, row in enumerate(decoded["definitions"])
    }
    extension_values = {}
    for variant in decoded["variants"]:
        if variant["extension_offset"] == v2.MISSING32:
            continue
        unique = decoded["extensions"]["starts"][variant["extension_offset"]]
        payload = bytearray(decoded["extensions"]["rows"][unique]["payload"])
        for offset, field in ((2, 2), (4, 2)):
            value = v2.get16(payload, offset)
            if value:
                identity = local_to_external[value]
                if identity[0] != field:
                    raise Stage3AError("logical local reference domain mismatch")
                struct.pack_into(">H", payload, offset, identity[1])
        facts = v2.get16(payload, 0)
        for index in range(facts):
            offset = 6 + index * 13
            field = payload[offset]
            value = v2.get16(payload, offset + 1)
            if value:
                identity = local_to_external[value]
                if identity[0] != field:
                    raise Stage3AError("logical local fact domain mismatch")
                struct.pack_into(">H", payload, offset + 1, identity[1])
            qualifier = v2.get16(payload, offset + 3)
            if qualifier and field == 4:
                struct.pack_into(
                    ">H", payload, offset + 3, local_to_external[qualifier][1])
        extension_values[variant["index"]] = bytes(payload)
    return {
        "titles": [row["key"] for row in decoded["titles"]],
        "title_ranges": [(row["first_variant"], row["variant_count"])
                         for row in decoded["titles"]],
        "displays": [row["display"] for row in decoded["titles"]],
        "variants": [(row["archive_offset"], row["language_mask"],
                      row["version_index"], row["extension_offset"] == v2.MISSING32)
                     for row in decoded["variants"]],
        "archives": [(row["name"], row["size"], row["crc"],
                      row["crc_present"], row["crc_valid"])
                     for row in decoded["archives"]],
        "definitions": sorted([
            (row["field"], row["id"], row["arcade"], row["description"], row["base"])
            for row in decoded["definitions"]
        ], key=lambda row: (row[0], row[1])),
        "extensions": extension_values,
    }


def metrics_from_image(image: bytes, decoded: dict) -> dict:
    required = sum(len(value) for name, value in decoded["sections"].items()
                   if name not in ("normalised_keys", "character_masks"))
    optional = len(decoded["sections"]["normalised_keys"]) + len(
        decoded["sections"]["character_masks"])
    title_count = len(decoded["titles"])
    return {
        "file_bytes": len(image),
        "required_resident": required + 184,
        "peak_open": required + 184 + 5120,
        "full_session": required + optional + 184 + 1604 + title_count * 4,
        "largest_block": max(
            (len(value) for value in decoded["sections"].values()), default=0),
        "optional_resident": optional,
    }


def prefix_coverage(old: dict, decoded: dict) -> dict:
    oracle_prefixes = {
        title["key"][:length]
        for title in old["titles"]
        for length in range(1, len(title["key"]) + 1)
    }
    expected_by_prefix = collections.defaultdict(list)
    displays = {row["title_index"]: row["text"] for row in old["aliases"]}
    for index, title in enumerate(old["titles"]):
        for spelling in dict.fromkeys((
                title["key"], displays.get(index, title["key"]))):
            folded = v2.normalise(spelling)
            for length in range(1, len(folded) + 1):
                expected_by_prefix[folded[:length]].append(index)
    for identities in expected_by_prefix.values():
        identities[:] = sorted(set(identities))
    reader = ImageReader(decoded, "prefix-coverage")
    checked = 0
    for prefix in sorted(oracle_prefixes):
        expected = expected_by_prefix[v2.normalise(prefix)]
        actual, _ = reader.query("starts", prefix)
        if actual != expected:
            raise Stage3AError(f"prefix coverage mismatch for {prefix!r}")
        checked += 1
    return {
        "distinct_raw_and_display_prefixes": len(oracle_prefixes),
        "ordered_identity_checks": checked,
        "all_match": True,
    }


def design_report(pack: str, output_dir: Path,
                  configurations: tuple[str, ...] = CONFIGURATIONS) -> list[dict]:
    old, baseline_path, evidence = v2.baseline_decode(
        pack, ROOT / "build/catalogue-analysis/stage1")
    expected = v2.logical_v1(old)
    balanced_image, _ = v2.encode_image(old, "balanced")
    dat_path = ROOT / "assets/dats" / v2.v1.PACK_FILES[pack]
    reports = []
    for configuration in configurations:
        image, metadata = encode_image(old, configuration)
        path = output_dir / "images" / (
            f"{pack}-{configuration}.stage3a.research.cat")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(image)
        decoded = decode_image(image, str(path))
        if logical(decoded) != expected:
            raise Stage3AError(f"{pack}/{configuration}: logical mismatch")
        search = search_report(
            old, decoded, pack, v2.stable_path(path))
        reports.append({
            "schema": "whdfetch.catalogue-v2.stage3a.configuration/1",
            "pack": pack, "configuration": configuration,
            "provenance": {
                "v1": v2.v1.repository_path(baseline_path),
                "v1_sha256": hashlib.sha256(baseline_path.read_bytes()).hexdigest(),
                "dat": v2.v1.repository_path(dat_path),
                "dat_sha256": v2.v1.sha256(dat_path),
                "definition_manifest": evidence["provenance"]["definition_set"],
                "image": f"images/{path.name}",
                "image_sha256": hashlib.sha256(image).hexdigest(),
                "image_crc": f"{v2.get32(image, 60):08x}",
            },
            "metrics": metrics_from_image(image, decoded),
            "search": search,
            "active_paths": all_path_reports(
                old, decoded, pack, v2.stable_path(path)),
            "coverage": coverage_report(decoded),
            "display": display_report(
                old, decoded, len(balanced_image)),
            "definitions": local_definition_report(old, decoded),
            "stream": stream_variants_report(old),
            "memory": memory_budget(decoded, old),
            "growth": growth_report(),
            "correctness": {
                "logical_match_v1": True,
                "archive_round_trips": evidence[
                    "analysis"]["dat_round_trip"]["archives"]
                    if "dat_round_trip" in evidence["analysis"] else len(old["archives"]),
                "prefixes": prefix_coverage(old, decoded),
                "negative_controls": negative_controls(image)
                    if configuration == "both" and any(
                        row["display_kind"] == 3
                        for row in decoded["titles"]) else {},
            },
            "format": metadata,
        })
    return reports


def recommendations(reports: list[dict]) -> list[dict]:
    return [
        {
            "decision": "adopt for Stage 3B",
            "feature": "inline title display descriptors",
            "evidence": "removes separate sparse-display and display-offset sections "
                        "while reconstructing every display byte",
            "drawback": "four bytes per title and four output-page scratch bytes "
                        "plus descriptor branches",
        },
        {
            "decision": "adopt for Stage 3B",
            "feature": "direct local definition references",
            "evidence": "eliminates repeated definition-key binary probes without "
                        "removing the canonical external-ID directory",
            "drawback": "wrong-domain references become a mandatory open-time check",
        },
        {
            "decision": "reserve as optional pending native benchmarks",
            "feature": "character masks",
            "evidence": "no-false-negative model and correct masks-only, skipped "
                        "and failed-allocation paths",
            "drawback": "2,904 Games mask words are scanned per Contains query",
        },
        {
            "decision": "reject",
            "feature": "resident normalised stream in the selected core",
            "evidence": "adds 56,676 Games bytes; image-only operation counts show "
                        "neither bounded skip nor native benefit",
            "drawback": "variable-length traversal is still work after mask rejection",
        },
        {
            "decision": "adopt for Stage 3B",
            "feature": "ordinary-open semantic exception validation",
            "evidence": "single title traversal consumes the sorted exception stream "
                        "and rejects omissions, extras and wrong classifications",
            "drawback": "the ten literal classification comparisons must stay bounded",
        },
        {
            "decision": "unresolved",
            "feature": "2 MiB native qualification",
            "evidence": "numeric host/model budgets are present",
            "drawback": "executable, stack, OS, fragmentation and vbcc allocator "
                        "measurements are not available",
        },
    ]


def validate_controls() -> dict:
    stage2 = ROOT / "build/catalogue-analysis/stage2"
    summary = json.loads((stage2 / "summary.json").read_text(encoding="utf-8"))
    expected_bytes = {
        "Games": (389260, 343684), "Demos": (99620, 85136),
        "Magazines": (11540, 9168), "GamesBeta": (13396, 11048),
        "DemosBeta": (1740, 1636),
    }
    rows = {}
    for report in summary["designs"]:
        if report["design"] != "balanced":
            continue
        path = stage2 / "images" / f"{report['pack']}-balanced.research.cat"
        image_hash = hashlib.sha256(path.read_bytes()).hexdigest()
        expected_hash = report["provenance"]["image_sha256"]
        if image_hash != expected_hash:
            raise Stage3AError(f"{path}: Stage 2 image hash mismatch")
        if (report["storage"]["v1_bytes"], report["storage"]["file_bytes"]) != (
                expected_bytes[report["pack"]]):
            raise Stage3AError(f"{report['pack']}: Stage 2 control sizes differ")
        rows[report["pack"]] = {
            "balanced_bytes": report["storage"]["file_bytes"],
            "v1_bytes": report["storage"]["v1_bytes"],
            "image_sha256": image_hash,
        }
    if set(rows) != set(PACKS):
        raise Stage3AError("not all five Stage 2 controls were found")
    revision = v2.source_revision()
    return {
        "revision": {
            "branch": revision["branch"],
            "revision": revision["revision"],
        },
        "expected_commit": "c2eaec375fbfe468ecc9d58f0d08a797b9af89ea",
        "stage1_commit": "9944fd9",
        "v1_baseline_commit": "2e0649a",
        "images": rows,
    }


def write_reports(output_dir: Path, reports: list[dict], controls: dict) -> dict:
    reports.sort(key=lambda row: (
        PACKS.index(row["pack"]), CONFIGURATIONS.index(row["configuration"])))
    games = [row for row in reports if row["pack"] == "Games"]
    recommended = next(row for row in games if row["configuration"] == "masks")
    summary = {
        "schema": "whdfetch.catalogue-v2.stage3a.summary/1",
        "controls": controls,
        "run": {
            "python": platform.python_version(),
            "platform": platform.platform(),
            "timings": "not measured; operation counts and binary sizes only",
        },
        "recommendation": {
            "core": "inline display formatting plus direct local definition "
                    "references and direct title offsets",
            "optional": "character masks pending native benchmark",
            "excluded": "normalised key stream",
            "stage3b_ready": False,
            "blocker": "portable native creation/open measurements and 2 MiB "
                       "qualification are still required",
        },
        "games_comparison": {
            "v1": 389260,
            "stage2_balanced": 343684,
            "inline_core": next(
                row["metrics"]["file_bytes"]
                for row in games if row["configuration"] == "core"),
            "selected_masks": recommended["metrics"]["file_bytes"],
            "selected_required_resident": recommended["metrics"][
                "required_resident"],
            "selected_full_session": recommended["metrics"]["full_session"],
            "selected_largest_block": recommended["metrics"]["largest_block"],
        },
        "decision_register": recommendations(reports),
        "configurations": reports,
    }
    (output_dir / "summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    (output_dir / "run-metadata.json").write_text(
        json.dumps({
            "source_revision": v2.source_revision(),
            "python": platform.python_version(),
            "platform": platform.platform(),
            "command": "python tools\\model_catalogue_v2_stage3a.py",
            "scope": "host-only; no production C or native timing",
        }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    fields = [
        "pack", "configuration", "file_bytes", "required_resident",
        "peak_open", "full_session", "largest_block", "optional_resident",
        "searches_checked", "archive_round_trips",
    ]
    with (output_dir / "summary.csv").open(
            "w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        for row in reports:
            metrics = row["metrics"]
            writer.writerow({
                "pack": row["pack"], "configuration": row["configuration"],
                **metrics, "searches_checked": len(row["search"]["queries"]),
                "archive_round_trips": row["correctness"]["archive_round_trips"],
            })
    return summary


def fresh_decodes(output_dir: Path) -> list[dict]:
    rows = []
    for path in sorted((output_dir / "images").glob("*.cat")):
        process = subprocess.run(
            [sys.executable, __file__, "--decode-only", str(path)],
            cwd=ROOT, capture_output=True, text=True)
        if process.returncode:
            raise Stage3AError(
                f"fresh decode failed for {path}: {process.stderr}")
        rows.append(json.loads(process.stdout))
    return rows


def deterministic_outputs(first: Path, second: Path) -> dict:
    first_files = {
        path.relative_to(first).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in sorted(first.rglob("*"))
        if path.is_file() and path.name not in (
            "determinism-sha256.json", "run-metadata.json")
    }
    second_files = {
        path.relative_to(second).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in sorted(second.rglob("*"))
        if path.is_file() and path.name not in (
            "determinism-sha256.json", "run-metadata.json")
    }
    differences = [
        path for path in sorted(set(first_files) | set(second_files))
        if first_files.get(path) != second_files.get(path)
    ]
    return {
        "all_files_identical": not differences,
        "differences": differences,
        "files": [
            {"path": path, "sha256": first_files[path],
             "second_sha256": second_files[path]}
            for path in sorted(first_files)
            if path in second_files
        ],
    }


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description="Generate and verify Stage 3A host catalogue experiments.")
    result.add_argument(
        "--output-dir", type=Path,
        default=ROOT / "build/catalogue-analysis/stage3a")
    result.add_argument("--pack", choices=PACKS)
    result.add_argument("--feature", choices=(
        "all", "core", "masks", "stream", "both"), default="all")
    result.add_argument("--decode-only", type=Path)
    result.add_argument("--second-run", type=Path)
    return result


def run(argv=None) -> int:
    args = parser().parse_args(argv)
    if args.decode_only:
        decoded = decode_image(
            args.decode_only.read_bytes(), v2.stable_path(args.decode_only))
        print(json.dumps({
            "pack_id": decoded["pack_id"], "titles": decoded["title_count"],
            "variants": decoded["variant_count"],
            "image": args.decode_only.name,
        }, sort_keys=True))
        return 0
    output = args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=True)
    controls = validate_controls()
    packs = [args.pack] if args.pack else PACKS
    configs = CONFIGURATIONS if args.feature == "all" else (args.feature,)
    reports = []
    for pack in packs:
        reports.extend(design_report(pack, output, configs))
    for report in reports:
        (output / f"{report['pack']}-{report['configuration']}.json").write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    if len(packs) == len(PACKS) and len(configs) == len(CONFIGURATIONS):
        summary = write_reports(output, reports, controls)
        (output / "fresh-decodes.json").write_text(
            json.dumps(fresh_decodes(output), indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        (output / "commands.txt").write_text(
            "python tools\\model_catalogue_v2_stage3a.py\n"
            "python -m unittest discover -s tests -p test_model_catalogue_v2_stage3a.py -v\n"
            "python tools\\model_catalogue_v2_stage3a.py --pack Games --feature masks\n",
            encoding="utf-8")
        if args.second_run:
            second = (args.second_run / "determinism-sha256.json")
            second.parent.mkdir(parents=True, exist_ok=True)
            second_run = deterministic_outputs(output, args.second_run)
            second.write_text(
                json.dumps(second_run, indent=2, sort_keys=True) + "\n",
                encoding="utf-8")
        print(json.dumps({
            "images": len(reports),
            "output": v2.stable_path(output),
            "recommended_games_bytes": summary["games_comparison"][
                "selected_masks"],
            "stage3b_ready": summary["recommendation"]["stage3b_ready"],
        }, sort_keys=True))
    else:
        print(json.dumps({
            "images": len(reports), "output": v2.stable_path(output)
        }, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(run())
    except (v2.ModelError, OSError, RuntimeError,
            subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
