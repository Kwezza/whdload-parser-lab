#!/usr/bin/env python3
"""Focused tests for the Stage 3A catalogue experiments."""

from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))

import model_catalogue_v2_stage3a as model  # noqa: E402
from test_analyse_catalogue_v1 import small_catalogue  # noqa: E402


class Stage3AModelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.v1 = model.v2.v1.decode_catalogue_bytes(
            small_catalogue(), "small-v1")

    def test_inline_descriptor_is_lossless_and_classifies_literals(self):
        cases = [
            (b"Plain", b"Plain", 0),
            (b"AB", b" A B ", 1),
            (b"AB-C", b"AB C", 2),
            (b"A&B", b"A and B", 3),
        ]
        for raw, display, wanted_kind in cases:
            kind, payload = model.descriptor(raw, display)
            self.assertEqual(kind, wanted_kind)
            self.assertEqual(model.restore_inline(raw, kind, payload), display)

    def test_inline_position_escape_uses_literal_fallback(self):
        raw = b"A" * 300
        display = raw[:256] + b" " + raw[256:]
        kind, payload = model.descriptor(raw, display)
        self.assertIn(kind, (2, 3))
        self.assertEqual(model.restore_inline(raw, kind, payload), display)

    def test_all_stage3a_configurations_round_trip_small_image(self):
        expected = model.v2.logical_v1(self.v1)
        for configuration in model.CONFIGURATIONS:
            image, _ = model.encode_image(self.v1, configuration)
            decoded = model.decode_image(image, configuration)
            self.assertEqual(model.logical(decoded), expected)
            self.assertEqual(decoded["sections"]["display"], b"")
            self.assertEqual(decoded["sections"]["display_offsets"], b"")
            self.assertTrue(image.startswith(model.MAGIC))

    def test_candidate_uses_only_decoded_image_and_matches_oracle(self):
        image, _ = model.encode_image(self.v1, "both")
        decoded = model.decode_image(image, "both")
        for stream in (False, True):
            for masks in (False, True):
                reader = model.ImageReader(
                    decoded, "small", use_stream=stream, use_masks=masks)
                for mode in ("starts", "exact", "contains"):
                    for query in (b"", b"A", b"plain", b"missing"):
                        actual, _ = reader.query(mode, query)
                        expected = model.oracle_rows(self.v1, mode, query)
                        self.assertEqual(actual, expected)

    def test_pages_equal_complete_oracle_for_first_middle_last_sizes(self):
        image, _ = model.encode_image(self.v1, "masks")
        decoded = model.decode_image(image, "masks")
        reader = model.ImageReader(decoded, "small")
        expected = model.oracle_rows(self.v1, "starts", b"")
        for size in (1, max(1, len(expected) // 2), len(expected) + 5):
            actual, counters = reader.pages("starts", b"", size)
            self.assertEqual(actual, expected)
            self.assertIn("end_state", counters)

    def test_wrong_domain_local_reference_is_rejected(self):
        definitions = [
            {"field": 2, "id": 10},
            {"field": 3, "id": 11},
        ]
        candidate = bytearray(model.struct.pack(">HHH", 1, 0, 0))
        candidate += bytes((3,)) + model.struct.pack(">HH", 1, 0)
        candidate += b"\0" * 8
        with self.assertRaises(model.Stage3AError):
            model.validate_local_extension(bytes(candidate), definitions)

    def test_stale_mask_is_rejected_but_optional_skip_remains_correct(self):
        image, _ = model.encode_image(self.v1, "masks")
        decoded = model.decode_image(image, "masks")
        mask_start = model.v2.get32(
            image, model.v2.HEADER_FIELDS +
            model.SECTION_NAMES.index("character_masks") * 8)
        damaged = bytearray(image)
        damaged[mask_start:mask_start + 4] = b"\0" * 4
        damaged = model.repaired(damaged)
        with self.assertRaises(model.Stage3AError):
            model.decode_image(damaged, "stale-mask")
        bypassed = model.decode_image(
            damaged, "stale-mask-bypass", full=False)
        expected = model.oracle_rows(self.v1, "contains", b"missing")
        actual, _ = model.ImageReader(
            bypassed, "skip", use_masks=False).query("contains", b"missing")
        self.assertEqual(actual, expected)

    def test_exceptions_are_consumed_in_sorted_parallel_order(self):
        titles = [
            {"index": 0, "key": b"3DGame"},
            {"index": 1, "key": b"Plain"},
        ]
        aliases = [{"title_index": 0, "text": b"The 3D Game"}]
        encoded = model.encode_exceptions(titles, aliases)
        decoded = model.decode_exceptions(encoded, titles)
        self.assertEqual(
            [(row["prefix"], row["title_index"], row["kind"]) for row in decoded],
            [(b"TH", 0, 2)])


if __name__ == "__main__":
    unittest.main()
