#!/usr/bin/env python3
"""Focused boundary tests for the host-side v1 catalogue analyser."""

from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import analyse_catalogue_v1 as analysis


def repaired_crc(data):
    value = bytearray(data)
    value[60:64] = b"\0" * 4
    value[60:64] = struct.pack(">I", analysis.crc32(value))
    return bytes(value)


def small_catalogue():
    title = struct.pack(">IHH", 0, 1, 1) + b"A\0" + b"\0\0"
    aliases = b""
    variants = struct.pack(">IHHHH", 0, 0, 0, 0xFFFF, 0xFFFF)
    archive = struct.pack(">IIHHH", 1, 1, 7, 4, 5) + b".lha"
    definitions = struct.pack(">H", 0) + b"\0\0"
    dictionaries = struct.pack(">HH", 0, 0)
    extensions = b""
    prefix = struct.pack(">H", 0x4100) + b"\0\0"
    prefix += struct.pack(">II", 0, len(title))
    sections = [prefix, title, aliases, variants, archive, definitions,
                dictionaries, extensions]
    offsets = []
    payload = bytearray()
    for current in sections:
        while (128 + len(payload)) & 3:
            payload.append(0)
        offset = 128 + len(payload)
        offsets.append((offset, len(current)))
        payload.extend(current)
    header = bytearray(128)
    header[:8] = b"WHDFCAT\0"
    struct.pack_into(">HHI", header, 8, 1, 128, 0)
    struct.pack_into(">IIII", header, 16, 1, 0, 1, 0)
    struct.pack_into(">HH", header, 28, 8, 0)
    struct.pack_into(">IIIIIII", header, 32, 1, 1, 1, 1, 1, 1, 1)
    for index, (offset, length) in enumerate(offsets):
        struct.pack_into(">II", header, 64 + index * 8, offset, length)
    image = bytes(header) + bytes(payload)
    struct.pack_into(">I", bytearray(image), 20, len(image))
    mutable = bytearray(image)
    struct.pack_into(">I", mutable, 20, len(image))
    return repaired_crc(bytes(mutable))


class AnalysisTests(unittest.TestCase):
    def test_minimal_catalogue_and_sentinels(self):
        decoded = analysis.decode_catalogue_bytes(small_catalogue(), "fixture")
        self.assertEqual(decoded["header"]["prefix_count"], 1)
        self.assertEqual(decoded["titles"][0]["key"], b"A")
        self.assertEqual(decoded["archives"][0]["name"], b"A.lha")
        self.assertEqual(decoded["variants"][0]["extension_index"],
                         analysis.MISSING16)
        report = analysis.analyse_decoded(decoded)
        self.assertEqual(report["archives"]["crc_states"]["crc_valid_nonzero"], 1)
        self.assertEqual(report["archives"]["exact_title_stripping"]["count"], 1)

    def test_truncated_fixed_header_and_section_are_rejected(self):
        image = small_catalogue()
        with self.assertRaises(analysis.FormatError):
            analysis.decode_catalogue_bytes(image[:127], "short")
        truncated = image[:-1]
        with self.assertRaises(analysis.FormatError):
            analysis.decode_catalogue_bytes(truncated, "truncated")

    def test_section_bounds_and_padding_are_rejected(self):
        image = bytearray(small_catalogue())
        struct.pack_into(">I", image, 64, len(image) - 1)
        with self.assertRaises(analysis.FormatError):
            analysis.decode_catalogue_bytes(repaired_crc(image), "section")

        image = bytearray(small_catalogue())
        title_offset = analysis.be32(image, 72)
        image[title_offset + 9] = 0x7F
        with self.assertRaises(analysis.FormatError):
            analysis.decode_catalogue_bytes(repaired_crc(image), "padding")

    def test_spacing_reconstruction_preserves_existing_bytes(self):
        possible, positions = analysis.insert_spaces_candidate(
            b"A  B-C!", b"A   B -C!")
        self.assertTrue(possible)
        self.assertEqual(positions, [3, 5])
        self.assertEqual(
            analysis.insert_spaces_candidate(b"3DGame", b"The 3D Game"),
            (False, []))
        self.assertEqual(analysis.normalise(b"a-B's+&"), b"ABS+&")

    def test_cross_prefix_alias_and_collisions_are_kept_exact(self):
        titles = [
            {"index": 0, "key": b"3DGame"},
            {"index": 1, "key": b"DeathBringer"},
            {"index": 2, "key": b"Deathbringer"},
        ]
        aliases = [
            {"index": 0, "title_index": 0, "text": b"The 3D Game"},
        ]
        prefixes = [{"key": 0x3344}]
        result = analysis.search_analysis(titles, aliases, prefixes)
        self.assertEqual(result["searchable_alias_count"], 1)
        self.assertEqual(result["alias_prefixes_absent_from_directory"], ["5448"])
        self.assertEqual(result["raw_prefix_exception_count"], 0)
        self.assertEqual(result["case_only_group_count"], 1)
        self.assertEqual(result["folded_key_collision_count"], 1)

    def test_display_classification_is_mutually_exclusive(self):
        titles = [
            {"index": 0, "key": b"FooBar"},
            {"index": 1, "key": b"AB"},
            {"index": 2, "key": b"4th&Inches"},
            {"index": 3, "key": b"Plain"},
        ]
        aliases = [
            {"index": 0, "title_index": 0, "text": b"Foo Bar"},
            {"index": 1, "title_index": 1, "text": b"A-B"},
            {"index": 2, "title_index": 2, "text": b"4th and Inches"},
        ]
        result = analysis.classify_display(titles, aliases)
        self.assertEqual(result["category_counts"], {
            "identical": 0,
            "space_insertion_only": 1,
            "normalisation_equivalent_other": 1,
            "genuinely_distinct_alias": 1,
        })
        self.assertEqual(result["titles_without_stored_display_record"], 1)

    def test_unsigned_width_boundaries(self):
        self.assertEqual(analysis.unsigned_width(0), (1, 8))
        self.assertEqual(analysis.unsigned_width(255), (8, 8))
        self.assertEqual(analysis.unsigned_width(256), (9, 16))
        self.assertEqual(analysis.unsigned_width(65535), (16, 16))
        self.assertEqual(analysis.unsigned_width(65536), (17, 32))
        with self.assertRaises(ValueError):
            analysis.unsigned_width(-1)


if __name__ == "__main__":
    unittest.main()
