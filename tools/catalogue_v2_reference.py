#!/usr/bin/env python3
"""Generate the deterministic, reference-only WHDFetch catalogue v2 images."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import analyse_catalogue_v1 as v1  # noqa: E402
import model_catalogue_v2 as v2  # noqa: E402
import search_verify as search_oracle  # noqa: E402


MAGIC = b"WHDFV2\0\0"
FORMAT_VERSION = 2
SEARCH_RULE_VERSION = 1
HEADER_FIXED_SIZE = 72
DIRECTORY_ENTRY_SIZE = 12
REQUIRED_FEATURES = 0x00000001
MISSING32 = 0xFFFFFFFF
PACK_ORDER = list(v1.PACK_FILES)
SECTIONS = (
    (0x0001, "prefix", 0x0001),
    (0x0002, "titles", 0x0001),
    (0x0003, "title_offsets", 0x0001),
    (0x0004, "variants", 0x0001),
    (0x0005, "archives", 0x0001),
    (0x0006, "definitions", 0x0001),
    (0x0007, "definition_offsets", 0x0001),
    (0x0008, "dictionaries", 0x0001),
    (0x0009, "extensions", 0x0001),
    (0x000A, "search_exceptions", 0x0001),
)
HEADER_SIZE = HEADER_FIXED_SIZE + len(SECTIONS) * DIRECTORY_ENTRY_SIZE
SECTION_BY_NAME = {name: identifier for identifier, name, _flags in SECTIONS}
IGNORED = b" -'"
BUILDER_RULES_TAG = b"WHDFCAT-v2"
PACK_IDENTITY_TAG = b"WHDFPACK-v2\0"


class ReferenceError(ValueError):
    """The reference inputs cannot produce a valid catalogue v2 image."""


def checked_unsigned(value: int, bits: int, label: str) -> int:
    maximum = (1 << bits) - 1
    if not isinstance(value, int) or value < 0 or value > maximum:
        raise ReferenceError(f"{label}: {value} does not fit u{bits}")
    return value


def align4(data: bytearray) -> None:
    data.extend(b"\0" * (-len(data) % 4))


def crc32(data: bytes | bytearray) -> int:
    value = 0xFFFFFFFF
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
    return value ^ 0xFFFFFFFF


def normalise(value: bytes) -> bytes:
    return bytes(
        byte - 32 if 97 <= byte <= 122 else byte
        for byte in value if byte not in IGNORED
    )


def raw_prefix(value: bytes) -> bytes:
    return bytes(
        byte - 32 if 97 <= byte <= 122 else byte
        for byte in (value + b"\0\0")[:2]
    )


def search_prefix(value: bytes) -> bytes:
    return normalise(value)[:2].ljust(2, b"\0")


def insertion_positions(raw: bytes, display: bytes) -> list[int] | None:
    source = 0
    positions: list[int] = []
    for output, byte in enumerate(display):
        if source < len(raw) and byte == raw[source]:
            source += 1
        elif byte == 0x20:
            positions.append(output)
        else:
            return None
    return positions if source == len(raw) else None


def display_descriptor(raw: bytes, display: bytes) -> tuple[int, bytes]:
    if display == raw:
        return 0, b""
    positions = insertion_positions(raw, display)
    if positions is not None and all(position <= 0xFF for position in positions):
        return 1, bytes(positions)
    if len(display) > 0xFFFF:
        raise ReferenceError("display literal exceeds u16")
    return (2 if normalise(raw) == normalise(display) else 3), display


def restore_display(raw: bytes, kind: int, payload: bytes) -> bytes:
    if kind == 0:
        if payload:
            raise ReferenceError("raw display has payload")
        return raw
    if kind == 1:
        if len(set(payload)) != len(payload) or payload != bytes(sorted(payload)):
            raise ReferenceError("non-canonical insertion positions")
        output = bytearray()
        source = 0
        for position in range(len(raw) + len(payload)):
            if source < len(payload) and payload[source] == position:
                source += 1
                output.append(0x20)
                continue
            raw_index = position - source
            if raw_index >= len(raw):
                raise ReferenceError("insertion position after output")
            output.append(raw[raw_index])
        return bytes(output)
    if kind in (2, 3) and payload:
        return payload
    raise ReferenceError("invalid display descriptor")


def _pad_even(data: bytearray) -> None:
    if len(data) & 1:
        data.append(0)


def encode_titles(decoded: dict) -> tuple[bytes, list[int], dict[str, int]]:
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    data = bytearray()
    offsets = []
    kinds = [0, 0, 0, 0]
    insertion_count = 0
    for title in decoded["titles"]:
        raw = title["key"]
        display = aliases.get(title["index"], raw)
        kind, payload = display_descriptor(raw, display)
        if not raw or b"\0" in raw or len(raw) > 0xFFFF:
            raise ReferenceError("invalid title key")
        if title["variant_count"] > 0xFFFF:
            raise ReferenceError("title variant count exceeds u16")
        offsets.append(len(data))
        data += struct.pack(
            ">IHHBBH", title["first_variant"], len(raw),
            title["variant_count"], kind, 0, len(payload)
        )
        data += raw + payload
        _pad_even(data)
        kinds[kind] += 1
        if kind == 1:
            insertion_count += len(payload)
    align4(data)
    return bytes(data), offsets, {
        "raw": kinds[0],
        "inserted": kinds[1],
        "equivalent_literal": kinds[2],
        "distinct_literal": kinds[3],
        "insertions": insertion_count,
    }


def encode_prefixes(decoded: dict, title_data: bytes,
                    title_offsets: list[int]) -> bytes:
    grouped: dict[int, int] = {}
    for title, offset in zip(decoded["titles"], title_offsets):
        key = int.from_bytes(raw_prefix(title["key"]), "big")
        grouped.setdefault(key, offset)
    keys = sorted(grouped)
    data = bytearray()
    for key in keys:
        data += struct.pack(">H", key)
    align4(data)
    for index, key in enumerate(keys):
        del index
        data += struct.pack(">I", grouped[key])
    data += struct.pack(">I", len(title_data))
    return bytes(data)


def canonical_definitions(decoded: dict) -> tuple[list[dict], dict]:
    rows = sorted(decoded["definitions"], key=lambda row: (row["field"], row["id"]))
    if len(rows) > 0xFFFF:
        raise ReferenceError("definition count exceeds local-reference capacity")
    local = {}
    previous = None
    for index, row in enumerate(rows):
        identity = (row["field"], row["id"])
        if identity == previous or row["id"] == 0 or row["field"] >= len(v1.FIELDS):
            raise ReferenceError("invalid definition identity")
        local[identity] = index + 1
        previous = identity
    return rows, local


def encode_definitions(rows: list[dict]) -> tuple[bytes, bytes]:
    data = bytearray(struct.pack(">H", len(rows)))
    offsets = []
    for row in rows:
        offsets.append(len(data))
        data += bytes((row["field"], row["arcade"]))
        data += struct.pack(
            ">HHH", row["id"], len(row["description"]), len(row["base"])
        )
        data += row["description"] + row["base"]
        _pad_even(data)
    align4(data)
    return bytes(data), b"".join(struct.pack(">I", value) for value in offsets)


def remap_extension_payload(payload: bytes, local: dict) -> bytes:
    result = bytearray(payload)
    if len(result) < 6:
        raise ReferenceError("short extension payload")
    fact_count = struct.unpack_from(">H", result, 0)[0]
    if len(result) != 6 + fact_count * 13:
        raise ReferenceError("extension fact count mismatch")
    for offset, field in ((2, 2), (4, 2)):
        external = struct.unpack_from(">H", result, offset)[0]
        if external:
            try:
                struct.pack_into(">H", result, offset, local[(field, external)])
            except KeyError as error:
                raise ReferenceError("extension platform has no definition") from error
    for index in range(fact_count):
        offset = 6 + index * 13
        field = result[offset]
        external = struct.unpack_from(">H", result, offset + 1)[0]
        if external:
            try:
                struct.pack_into(">H", result, offset + 1, local[(field, external)])
            except KeyError as error:
                raise ReferenceError("extension fact has no definition") from error
        qualifier = struct.unpack_from(">H", result, offset + 3)[0]
        if qualifier and field == 4:
            try:
                struct.pack_into(
                    ">H", result, offset + 3, local[(5, qualifier)]
                )
            except KeyError as error:
                raise ReferenceError("extension qualifier has no definition") from error
    return bytes(result)


def encode_extensions(decoded: dict, local: dict) -> tuple[bytes, list[int], dict]:
    unique: dict[bytes, int] = {}
    old_to_unique: dict[int, int] = {}
    offsets: list[int] = []
    data = bytearray(struct.pack(">I", 0))
    for source in decoded["extensions"]:
        payload = remap_extension_payload(source["payload"], local)
        index = unique.get(payload)
        if index is None:
            index = len(offsets)
            unique[payload] = index
            offsets.append(len(data))
            data += payload
            _pad_even(data)
        old_to_unique[source["index"]] = index
    struct.pack_into(">I", data, 0, len(offsets))
    align4(data)
    return bytes(data), offsets, old_to_unique


def encode_variants(decoded: dict, extension_offsets: list[int],
                    old_to_unique: dict[int, int]) -> bytes:
    data = bytearray()
    for row in decoded["variants"]:
        if row["extension_index"] == v1.MISSING16:
            extension_offset = MISSING32
        else:
            extension_offset = extension_offsets[
                old_to_unique[row["extension_index"]]
            ]
        data += struct.pack(
            ">IHHI", row["archive_offset"], row["language_mask"],
            row["version_index"], extension_offset
        )
    return bytes(data)


def encode_archives(decoded: dict) -> bytes:
    data = bytearray()
    expected = 0
    for row in decoded["archives"]:
        if row["offset"] != expected:
            raise ReferenceError("archive source offsets are not consecutive")
        data += struct.pack(
            ">IIHHH", row["size"], row["crc"], row["flags"],
            row["encoded_length"], row["expanded_length"]
        )
        data += row["encoded"]
        _pad_even(data)
        expected += row["record_length"]
    return bytes(data)


def encode_dictionaries(decoded: dict) -> bytes:
    dictionaries = decoded["dictionaries"]
    entries = dictionaries["suffixes"] + dictionaries["versions"]
    data = bytearray(struct.pack(
        ">HH", len(dictionaries["suffixes"]), len(dictionaries["versions"])
    ))
    payload_offset = 0
    for entry in entries:
        if not entry["text"] or len(entry["text"]) > 0xFFFF:
            raise ReferenceError("invalid dictionary entry")
        data += struct.pack(">IH", payload_offset, len(entry["text"]))
        payload_offset += len(entry["text"])
    for entry in entries:
        data += entry["text"]
    align4(data)
    return bytes(data)


def encode_exceptions(decoded: dict) -> bytes:
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    records = []
    for title in decoded["titles"]:
        index = title["index"]
        raw = title["key"]
        display = aliases.get(index, raw)
        wanted = search_prefix(raw)
        if raw_prefix(raw) != wanted:
            records.append((index, 1, wanted))
        if normalise(raw) != normalise(display):
            records.append((index, 2, search_prefix(display)))
    data = bytearray(struct.pack(">I", len(records)))
    for title_index, kind, prefix in records:
        data += struct.pack(
            ">BBHI", kind, 0, int.from_bytes(prefix, "big"), title_index
        )
    align4(data)
    return bytes(data)


def build_sections(decoded: dict) -> tuple[dict[str, bytes], dict]:
    title_data, title_offsets, displays = encode_titles(decoded)
    definitions, local = canonical_definitions(decoded)
    definition_data, definition_offsets = encode_definitions(definitions)
    extension_data, extension_offsets, mapping = encode_extensions(
        decoded, local
    )
    sections = {
        "prefix": encode_prefixes(decoded, title_data, title_offsets),
        "titles": title_data,
        "title_offsets": b"".join(
            struct.pack(">I", value) for value in title_offsets
        ),
        "variants": encode_variants(decoded, extension_offsets, mapping),
        "archives": encode_archives(decoded),
        "definitions": definition_data,
        "definition_offsets": definition_offsets,
        "dictionaries": encode_dictionaries(decoded),
        "extensions": extension_data,
        "search_exceptions": encode_exceptions(decoded),
    }
    return sections, {
        "display": displays,
        "unique_extensions": len(extension_offsets),
        "definition_count": len(definitions),
    }


def encode_image(decoded: dict) -> tuple[bytes, dict]:
    sections, experiment = build_sections(decoded)
    payload = bytearray()
    directory = []
    for identifier, name, flags in SECTIONS:
        section = sections[name]
        while (HEADER_SIZE + len(payload)) & 3:
            payload.append(0)
        offset = HEADER_SIZE + len(payload)
        if len(section) == 0 and name == "extensions":
            raise ReferenceError("extensions section requires a count header")
        directory.append((
            checked_unsigned(identifier, 16, "section ID"),
            checked_unsigned(flags, 16, "section flags"),
            checked_unsigned(offset, 32, "section offset"),
            checked_unsigned(len(section), 32, "section length"),
        ))
        payload += section
    identities = catalogue_identities(decoded, sections)
    header = bytearray(HEADER_SIZE)
    header[:8] = MAGIC
    struct.pack_into(">HHHH", header, 8, FORMAT_VERSION, SEARCH_RULE_VERSION,
                     HEADER_SIZE, len(SECTIONS))
    struct.pack_into(
        ">IIIIII", header, 16,
        checked_unsigned(HEADER_SIZE + len(payload), 32, "total image size"),
        checked_unsigned(identities["pack_id"], 32, "pack ID"),
        checked_unsigned(identities["release_id"], 32, "release ID"),
        checked_unsigned(identities["source_id"], 32, "source ID"),
        checked_unsigned(identities["definition_id"], 32, "definition ID"),
        checked_unsigned(identities["build_id"], 32, "builder ID")
    )
    struct.pack_into(
        ">IIII", header, 40,
        checked_unsigned(len(decoded["titles"]), 32, "title count"),
        checked_unsigned(len(decoded["variants"]), 32, "variant count"),
        checked_unsigned(len(decoded["archives"]), 32, "archive count"),
        checked_unsigned(len(decoded["prefixes"]), 32, "prefix count")
    )
    struct.pack_into(">II", header, 56, REQUIRED_FEATURES, 0)
    struct.pack_into(">II", header, 64, 0, 0)
    for index, entry in enumerate(directory):
        struct.pack_into(
            ">HHII", header, HEADER_FIXED_SIZE + index * DIRECTORY_ENTRY_SIZE,
            *entry
        )
    image = bytearray(header + payload)
    struct.pack_into(">I", image, 64, crc32(image))
    return bytes(image), {
        "directory": {
            name: {
                "id": identifier, "flags": flags,
                "offset": offset, "length": length,
            }
            for (identifier, flags, offset, length), (_, name, _)
            in zip(directory, SECTIONS)
        },
        **experiment,
    }


def canonical_source_bytes(decoded: dict) -> bytes:
    result = bytearray()
    for row in decoded["archives"]:
        result += struct.pack(
            ">IIBB", len(row["name"]), row["size"], row["crc_present"],
            row["crc_valid"]
        )
        result += row["name"]
        result += struct.pack(">I", row["crc"])
    return bytes(result)


def catalogue_identities(decoded: dict, sections: dict[str, bytes]) -> dict:
    """Derive stable v2 provenance without consulting a v1 binary header."""
    label = str(decoded.get("pack", decoded.get("label", ""))).encode("latin1")
    revision = decoded.get("dat_revision")
    if revision is None and label in (name.encode("latin1") for name in PACK_ORDER):
        dat_path = ROOT / "assets/dats" / v1.PACK_FILES[
            label.decode("latin1")
        ]
        match = re.search(
            rb"<revision>([^<]*)</revision>", dat_path.read_bytes()
        )
        revision = match.group(1) if match else b""
    if revision is None:
        revision = b""
    if isinstance(revision, str):
        revision = revision.encode("latin1")
    definitions = sections["definitions"] + sections["definition_offsets"]
    return {
        "pack_id": crc32(PACK_IDENTITY_TAG + label),
        "release_id": crc32(revision),
        "source_id": crc32(canonical_source_bytes(decoded)),
        "definition_id": crc32(definitions),
        "build_id": crc32(BUILDER_RULES_TAG),
    }


def repair_crc(image: bytes) -> bytes:
    result = bytearray(image)
    result[64:68] = b"\0" * 4
    result[64:68] = struct.pack(">I", crc32(result))
    return bytes(result)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build_stage1_inputs(stage1_dir: Path) -> None:
    builder = ROOT / "build/host/release/catalogue_build.exe"
    reader = ROOT / "build/host/release/catalogue_read.exe"
    if not builder.is_file() or not reader.is_file():
        subprocess.run(
            ["make", "TARGET=host", "catalogue-test"], cwd=ROOT, check=True
        )
    subprocess.run([
        sys.executable, str(ROOT / "tools/analyse_catalogue_v1.py"),
        "--output-dir", str(stage1_dir),
        "--builder", str(builder), "--reader", str(reader),
    ], cwd=ROOT, check=True)


def load_inputs(v1_dir: Path, pack: str, build_inputs: bool) -> tuple[dict, Path]:
    path = v1_dir / "catalogues" / f"{pack}.cat"
    if not path.is_file() and build_inputs:
        build_stage1_inputs(v1_dir)
    if not path.is_file():
        raise ReferenceError(
            f"missing {path}; pass --build-inputs to regenerate from tracked DATs "
            "and definitions"
        )
    decoded = v1.decode_catalogue_bytes(path.read_bytes(), path.name)
    decoded["label"] = pack
    source = ROOT / "assets/dats" / v1.PACK_FILES[pack]
    match = re.search(
        rb"<revision>([^<]*)</revision>", source.read_bytes()
    )
    decoded["dat_revision"] = match.group(1).decode("latin1") if match else ""
    return decoded, path


def logical_summary(decoded: dict) -> dict:
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    return {
        "title_count": len(decoded["titles"]),
        "variant_count": len(decoded["variants"]),
        "archive_count": len(decoded["archives"]),
        "titles": [row["key"].hex() for row in decoded["titles"]],
        "displays": [
            aliases.get(row["index"], row["key"]).hex()
            for row in decoded["titles"]
        ],
        "archives": [
            [row["name"].hex(), row["size"], row["crc"], row["crc_present"],
             row["crc_valid"]]
            for row in decoded["archives"]
        ],
    }


def semantic_checks(decoded: dict, verify_decoded: dict, pack: str) -> dict:
    aliases = {row["title_index"]: row["text"] for row in decoded["aliases"]}
    expected_displays = [
        aliases.get(index, row["key"])
        for index, row in enumerate(decoded["titles"])
    ]
    if [row["key"] for row in decoded["titles"]] != [
            row["raw"] for row in verify_decoded["titles"]]:
        raise ReferenceError(f"{pack}: title round trip failed")
    if expected_displays != [row["display"] for row in verify_decoded["titles"]]:
        raise ReferenceError(f"{pack}: display round trip failed")
    expected_archives = [
        (row["name"], row["size"], row["crc"],
         row["crc_present"], row["crc_valid"])
        for row in decoded["archives"]
    ]
    actual_archives = [
        (row["name"], row["size"], row["crc"],
         row["crc_present"], row["crc_valid"])
        for row in verify_decoded["archives"]
    ]
    if actual_archives != expected_archives:
        raise ReferenceError(f"{pack}: archive round trip failed")
    expected_definitions = sorted(
        (row["field"], row["id"], row["arcade"],
         row["description"], row["base"])
        for row in decoded["definitions"]
    )
    actual_definitions = [
        (row["field"], row["id"], row["arcade"],
         row["description"], row["base"])
        for row in verify_decoded["definitions"]
    ]
    if actual_definitions != expected_definitions:
        raise ReferenceError(f"{pack}: definition metadata mismatch")
    expected_extension_by_variant = {
        row["index"]: decoded["extensions"][row["extension_index"]]["payload"]
        for row in decoded["variants"]
        if row["extension_index"] != v1.MISSING16
    }
    local_to_external = {
        index + 1: (row["field"], row["id"])
        for index, row in enumerate(verify_decoded["definitions"])
    }
    actual_extension_by_variant = {}
    for variant in verify_decoded["variants"]:
        offset = variant["extension_offset"]
        if offset == MISSING32:
            continue
        extension_index = verify_decoded["extensions"]["starts"][offset]
        payload = bytearray(
            verify_decoded["extensions"]["rows"][extension_index]["payload"]
        )
        for relative, field in ((2, 2), (4, 2)):
            local = struct.unpack_from(">H", payload, relative)[0]
            if local:
                identity = local_to_external[local]
                if identity[0] != field:
                    raise ReferenceError(f"{pack}: platform domain mismatch")
                struct.pack_into(">H", payload, relative, identity[1])
        fact_count = struct.unpack_from(">H", payload, 0)[0]
        for index in range(fact_count):
            fact_offset = 6 + index * 13
            field = payload[fact_offset]
            local = struct.unpack_from(">H", payload, fact_offset + 1)[0]
            if local:
                identity = local_to_external[local]
                if identity[0] != field:
                    raise ReferenceError(f"{pack}: fact domain mismatch")
                struct.pack_into(">H", payload, fact_offset + 1, identity[1])
            qualifier = struct.unpack_from(">H", payload, fact_offset + 3)[0]
            if qualifier and field == 4:
                identity = local_to_external[qualifier]
                if identity[0] != 5:
                    raise ReferenceError(f"{pack}: contributor domain mismatch")
                struct.pack_into(">H", payload, fact_offset + 3, identity[1])
        actual_extension_by_variant[variant["index"]] = bytes(payload)
    if actual_extension_by_variant != expected_extension_by_variant:
        raise ReferenceError(f"{pack}: extension metadata round trip failed")
    expected_variants = [
        (row["archive_offset"], row["language_mask"], row["version_index"],
         row["extension_index"] == v1.MISSING16)
        for row in decoded["variants"]
    ]
    actual_variants = [
        (row["archive_offset"], row["language_mask"], row["version_index"],
         row["extension_offset"] == MISSING32)
        for row in verify_decoded["variants"]
    ]
    if actual_variants != expected_variants:
        raise ReferenceError(f"{pack}: variant metadata mismatch")
    oracle_prefixes: dict[bytes, set[int]] = {}
    raw_prefixes = set()
    display_prefixes = set()
    oracle_prefixes[b""] = set(range(len(decoded["titles"])))
    for title, image_title in zip(decoded["titles"], verify_decoded["titles"]):
        if normalise(title["key"]) != normalise(image_title["raw"]):
            raise ReferenceError(f"{pack}: searchable raw spelling missing")
        for spelling, target in (
            (title["key"], raw_prefixes),
            (image_title["display"], display_prefixes),
        ):
            for length in range(1, len(spelling) + 1):
                target.add(spelling[:length])
            normal = normalise(spelling)
            for length in range(1, len(normal) + 1):
                oracle_prefixes.setdefault(normal[:length], set()).add(
                    title["index"]
                )
    for prefix in sorted(raw_prefixes | display_prefixes):
        actual = verify_decoded["reader"].query("starts", prefix)
        wanted = sorted(oracle_prefixes[normalise(prefix)])
        if actual != wanted:
            raise ReferenceError(
                f"{pack}: encoded prefix result mismatch for {prefix!r}"
            )
    keys = [row["raw"] for row in verify_decoded["titles"]]
    displays = {
        row["index"]: row["display"]
        for row in verify_decoded["titles"]
        if row["display"] != row["raw"]
    }
    query_checks = 0
    for label, mode, query in (
            v2.workload_queries({"titles": decoded["titles"]}, pack)
            + [("all", "starts", b"")]
    ):
        wanted = search_oracle.expected(mode, query, keys, displays)
        actual = verify_decoded["reader"].query(mode, query)
        if actual != wanted:
            raise ReferenceError(
                f"{pack}/{label}: {mode} query mismatch"
            )
        query_checks += 1
    return {
        "archive_round_trips": len(expected_archives),
        "definition_tuples": len(expected_definitions),
        "variant_tuples": len(expected_variants),
        "extension_variant_tuples": len(expected_extension_by_variant),
        "raw_prefix_checks": len(raw_prefixes),
        "display_only_prefix_checks": len(display_prefixes - raw_prefixes),
        "all_prefix_checks": len(raw_prefixes | display_prefixes),
        "query_checks": query_checks,
    }


def write_json(path: Path, value: object) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n",
                    encoding="utf-8")


def generate_one(pack: str, output_dir: Path, v1_dir: Path,
                 build_inputs: bool) -> dict:
    import catalogue_v2_verify as verify

    decoded, source = load_inputs(v1_dir, pack, build_inputs)
    image, metadata = encode_image(decoded)
    path = output_dir / "images" / f"{pack}.v2.reference.cat"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(image)
    independent = verify.decode_image(
        image, f"images/{path.name}", collect_search=True
    )
    checks = semantic_checks(decoded, independent, pack)
    fresh = subprocess.run(
        [sys.executable, str(ROOT / "tools/catalogue_v2_verify.py"), str(path)],
        cwd=ROOT, capture_output=True, text=True, check=True,
    )
    json.loads(fresh.stdout)
    dat = ROOT / "assets/dats" / v1.PACK_FILES[pack]
    return {
        "schema": "whdfetch.catalogue-v2.reference-pack/1",
        "pack": pack,
        "filename": f"images/{path.name}",
        "sha256": hashlib.sha256(image).hexdigest(),
        "crc32": f"{struct.unpack_from('>I', image, 64)[0]:08x}",
        "file_bytes": len(image),
        "identities": {
            "pack": f"{struct.unpack_from('>I', image, 20)[0]:08x}",
            "release": f"{struct.unpack_from('>I', image, 24)[0]:08x}",
            "source": f"{struct.unpack_from('>I', image, 28)[0]:08x}",
            "definition_set": f"{struct.unpack_from('>I', image, 32)[0]:08x}",
            "builder": f"{struct.unpack_from('>I', image, 36)[0]:08x}",
        },
        "source_v1": v1.repository_path(source),
        "source_v1_sha256": sha256(source),
        "dat": v1.repository_path(dat),
        "dat_sha256": sha256(dat),
        "definition_manifest": {
            "directory": "assets/defs",
            "files": [
                {"path": v1.repository_path(row), "sha256": sha256(row)}
                for row in sorted((ROOT / "assets/defs").glob("*.csv"))
            ],
        },
        "counts": {
            "titles": len(decoded["titles"]),
            "variants": len(decoded["variants"]),
            "archives": len(decoded["archives"]),
            "prefixes": len(decoded["prefixes"]),
        },
        "sections": metadata["directory"],
        "proof": independent["proof"],
        "semantics": checks,
        "display": metadata["display"],
        "unique_extensions": metadata["unique_extensions"],
        "definition_count": metadata["definition_count"],
    }


def deterministic(first: Path, second: Path) -> dict:
    rows = {}
    for path in sorted((first / "images").glob("*.cat")):
        other = second / "images" / path.name
        if not other.is_file():
            raise ReferenceError(f"determinism target missing: {other}")
        rows[path.name] = {
            "first": hashlib.sha256(path.read_bytes()).hexdigest(),
            "second": hashlib.sha256(other.read_bytes()).hexdigest(),
        }
        if rows[path.name]["first"] != rows[path.name]["second"]:
            raise ReferenceError(f"non-deterministic image: {path.name}")
    return {"identical": True, "images": rows}


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(
        description="Generate deterministic WHDFetch catalogue v2 references."
    )
    result.add_argument(
        "--output-dir", type=Path,
        default=ROOT / "build/catalogue-analysis/stage3b2/reference",
    )
    result.add_argument("--pack", choices=PACK_ORDER)
    result.add_argument(
        "--v1-dir", type=Path,
        default=ROOT / "build/catalogue-analysis/stage1",
    )
    result.add_argument("--build-inputs", action="store_true")
    result.add_argument("--second-run", type=Path)
    result.add_argument("--copy-manifest", type=Path)
    result.add_argument("--expect-manifest", type=Path)
    return result


def run(argv=None) -> int:
    args = parser().parse_args(argv)
    output = args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=True)
    packs = [args.pack] if args.pack else PACK_ORDER
    reports = [
        generate_one(pack, output, args.v1_dir.resolve(), args.build_inputs)
        for pack in packs
    ]
    if args.second_run:
        second = args.second_run.resolve()
        second.mkdir(parents=True, exist_ok=True)
        for pack in packs:
            generate_one(pack, second, args.v1_dir.resolve(), False)
        deterministic_output = deterministic(output, second)
        write_json(output / "determinism.json", deterministic_output)
    manifest = {
        "schema": "whdfetch.catalogue-v2.reference-manifest/1",
        "provenance": {
            "revision": subprocess.run(
                ["git", "rev-parse", "HEAD"], cwd=ROOT, check=True,
                capture_output=True, text=True,
            ).stdout.strip(),
            "v1_baseline_revision":
                "2e0649add8090fb4027fd617a3dfdc85d312f41b",
            "logical_input_route":
                "v1 production writer -> analyse_catalogue_v1 independent decode",
        },
        "format": {
            "magic": MAGIC.decode("latin1"),
            "version": FORMAT_VERSION,
            "search_rules": SEARCH_RULE_VERSION,
            "header_size": HEADER_SIZE,
        },
        "packs": {row["pack"]: row for row in reports},
    }
    if args.expect_manifest:
        pinned = json.loads(args.expect_manifest.read_text(encoding="utf-8"))
        for pack, row in manifest["packs"].items():
            expected = pinned["packs"].get(pack)
            if not expected or expected["sha256"] != row["sha256"]:
                raise ReferenceError(f"{pack}: generated image differs from pinned manifest")
    manifest_path = output / "manifest.candidate.json"
    write_json(manifest_path, manifest)
    if args.copy_manifest:
        args.copy_manifest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(manifest_path, args.copy_manifest)
    write_json(output / "commands.json", {
        "generate": (
            r"python tools\catalogue_v2_reference.py --second-run "
            r"build\catalogue-analysis\stage3b2\reference-second"
        ),
        "verify_pinned": (
            r"python tools\catalogue_v2_reference.py --expect-manifest "
            r"tests\fixtures\catalogue_v2_reference.json"
        ),
        "decode_one": (
            r"python tools\catalogue_v2_verify.py "
            r"build\catalogue-analysis\stage3b2\reference\images\Games.v2.reference.cat"
        ),
    })
    print(json.dumps({
        "images": len(reports),
        "output": v1.repository_path(output),
        "manifest": v1.repository_path(manifest_path),
        "packs": {
            row["pack"]: row["file_bytes"] for row in reports
        },
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(run())
    except (ReferenceError, OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
