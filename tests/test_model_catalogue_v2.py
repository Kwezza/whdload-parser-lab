#!/usr/bin/env python3
"""Focused tests for the host-only Stage 2 catalogue model."""

from pathlib import Path
import copy
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))

import model_catalogue_v2 as model  # noqa: E402
from test_analyse_catalogue_v1 import small_catalogue  # noqa: E402


def repaired(image):
    result = bytearray(image)
    result[60:64] = b"\0" * 4
    struct.pack_into(">I", result, 60, model.v1.crc32(result))
    return bytes(result)


def mutate_payload(image, section, relative, value):
    result = bytearray(image)
    index = model.SECTION_NAMES.index(section)
    start = model.get32(image, model.HEADER_FIELDS + index * 8)
    result[start + relative] = value
    return repaired(result)


class ModelCatalogueV2Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.v1 = model.v1.decode_catalogue_bytes(
            small_catalogue(), "small-v1")

    def test_display_position_codec_edge_cases(self):
        cases = [
            (b"Plain", b"Plain"),
            (b"A  B-C", b" A   B -C "),
            (b"AB", b"A B"),
            (b"3DGame+", b"3D Game +"),
            (b"\x80Title", b"\x80 Title"),
        ]
        for raw, display in cases:
            kind, payload = model.display_descriptor(raw, display)
            self.assertEqual(model.restore_display(raw, kind, payload), display)
        kind, payload = model.display_descriptor(b"ABC", b"literal-the")
        self.assertEqual(kind, 2)
        self.assertEqual(model.restore_display(b"ABC", kind, payload),
                         b"literal-the")

    def test_non_ascii_punctuation_and_normalisation_are_preserved(self):
        self.assertEqual(model.normalise(b"a-B's+&\x80"), b"ABS+&\x80")
        self.assertTrue(model.match("contains", b"A&B+", b"B+"))
        self.assertFalse(model.match("contains", b"A+B", b"A B C"))

    def test_all_designs_round_trip_small_image(self):
        expected = model.logical_v1(self.v1)
        for design in model.DESIGNS:
            image, _ = model.encode_image(self.v1, design)
            decoded = model.decode_image(image, design)
            self.assertEqual(model.logical(decoded), expected)
            self.assertTrue(image.startswith(model.RESEARCH_MAGIC))
            self.assertEqual(decoded["pack_id"], self.v1["header"]["pack_id"])

    def test_search_exception_and_optional_sections_are_checked(self):
        titles = [
            {"index": 0, "key": b"3DGame", "first_variant": 0,
             "variant_count": 1},
            {"index": 1, "key": b"Plain", "first_variant": 1,
             "variant_count": 1},
        ]
        records, by_title = model.display_records(titles, [
            {"index": 0, "title_index": 0, "text": b"The 3D Game"},
        ])
        display, offsets = model.encode_display(records)
        exceptions = model.encode_search_exceptions(
            titles, [{"title_index": 0, "text": b"The 3D Game"}],
            by_title, offsets)
        decoded_display = model.decode_displays(display, titles)
        decoded = model.decode_search_exceptions(
            exceptions, titles, decoded_display)
        model.validate_search_exceptions(decoded, titles, decoded_display)
        self.assertEqual(decoded[0]["prefix"], b"TH")
        damaged = bytearray(exceptions)
        damaged[10] = ord("X")
        with self.assertRaises(model.ModelError):
            model.validate_search_exceptions(
                model.decode_search_exceptions(
                    bytes(damaged), titles, decoded_display),
                titles, decoded_display)

    def test_extension_interior_reference_and_truncation_are_rejected(self):
        fixture = copy.deepcopy(self.v1)
        fixture["extensions"] = [{
            "index": 0, "offset": 0, "payload": struct.pack(">HHH", 0, 0, 0),
            "record_length": 6,
        }]
        fixture["variants"][0]["extension_index"] = 0
        image, _ = model.encode_image(fixture, "compact")
        section_index = model.SECTION_NAMES.index("variants")
        section_start = model.get32(
            image, model.HEADER_FIELDS + section_index * 8)
        extension_index = model.SECTION_NAMES.index("extensions")
        extension_start = model.get32(
            image, model.HEADER_FIELDS + extension_index * 8)
        decoded = model.decode_image(image, "fixture")
        self.assertEqual(len(decoded["extensions"]["rows"]), 1)
        damaged = bytearray(image)
        struct.pack_into(">I", damaged, section_start + 8,
                         extension_start + 1)
        damaged = repaired(damaged)
        with self.assertRaises(model.ModelError):
            model.decode_image(damaged, "interior-reference")
        with self.assertRaises(model.ModelError):
            model.decode_image(image[:-1], "truncated")

    def test_repaired_crc_does_not_bypass_structural_checks(self):
        image, _ = model.encode_image(self.v1, "balanced")
        damaged = mutate_payload(image, "title_offsets", 0, 0x7F)
        with self.assertRaises(model.ModelError):
            model.decode_image(damaged, "stale-title-offset")
        damaged = bytearray(image)
        struct.pack_into(">I", damaged, 28, 0x80000000)
        with self.assertRaises(model.ModelError):
            model.decode_image(repaired(damaged), "unknown-feature")
        damaged = bytearray(image)
        struct.pack_into(">I", damaged, 32, 0x40000000)
        with self.assertRaises(model.ModelError):
            model.decode_image(repaired(damaged), "unknown-optional-feature")

    def test_definition_duplicates_and_domains_are_rejected(self):
        rows = [
            {"index": 0, "offset": 0, "field": 2, "id": 4, "arcade": 0,
             "description": b"A", "base": b"A"},
            {"index": 1, "offset": 0, "field": 2, "id": 4, "arcade": 0,
             "description": b"B", "base": b"B"},
        ]
        data, _ = model.encode_definitions(rows)
        with self.assertRaises(model.ModelError):
            model.decode_definitions(data)

    def test_shared_extension_equality_is_byte_exact(self):
        rows = [
            {"index": 0, "payload": b"ABC"},
            {"index": 1, "payload": b"ABC"},
            {"index": 2, "payload": b"ABD"},
        ]
        data, offsets, mapping = model.encode_extensions(rows)
        self.assertEqual(len(offsets), 2)
        self.assertEqual(mapping, {0: 0, 1: 0, 2: 1})
        self.assertEqual(data[offsets[0]:offsets[0] + 3], b"ABC")
        self.assertEqual(data[offsets[1]:offsets[1] + 3], b"ABD")

    def test_mask_mapping_cannot_exclude_a_true_match(self):
        spellings = [
            b"A+B", b"ampersand&", b"\x80case", b"under_score",
            b"Repeated",
        ]
        for query in (b"A", b"+", b"&", b"\x80", b"_", b"REP"):
            query_mask = model.character_mask([query])
            for spelling in spellings:
                if normal := model.normalise(spelling):
                    if model.normalise(query) in normal:
                        self.assertEqual(
                            model.character_mask([spelling]) & query_mask,
                            query_mask)


if __name__ == "__main__":
    unittest.main()
