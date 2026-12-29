#!/usr/bin/env python3
"""Focused host tests for the Stage 3B.1 research fixtures."""

from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import model_catalogue_v2 as v2  # noqa: E402
import stage3b1_campaign as campaign  # noqa: E402


class Stage3B1CampaignTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.old, _, _ = v2.baseline_decode(
            "DemosBeta", ROOT / "build/catalogue-analysis/stage1")

    def test_research_fixture_preserves_every_display_spelling(self):
        fixture, metrics = campaign.fixture_bytes(self.old)
        self.assertTrue(fixture.startswith(b"S3B1"))
        self.assertEqual(struct.unpack_from(">I", fixture, 8)[0], 11)
        self.assertEqual(metrics["titles"], len(self.old["titles"]))
        self.assertEqual(sum(metrics["title_types"].values()), 11)

    def test_extension_fixture_reconstructs_in_first_use_order(self):
        fixture, metrics = campaign.extension_fixture_bytes(self.old)
        offset = 4
        recovered = []
        for _ in range(struct.unpack_from(">I", fixture)[0]):
            length = struct.unpack_from(">I", fixture, offset)[0]
            offset += 4
            recovered.append(fixture[offset:offset + length])
            offset += length
        expected = [
            self.old["extensions"][row["extension_index"]]["payload"]
            for row in self.old["variants"]
        ]
        self.assertEqual(recovered, expected)
        self.assertEqual(metrics["expected_unique"], 7)

    def test_dedup_oracle_maps_every_original_payload(self):
        stream, mapping = campaign.expected_unique_stream(self.old)
        unique_count = struct.unpack_from(">I", stream)[0]
        count = struct.unpack_from(">I", mapping)[0]
        values = [
            struct.unpack_from(">I", mapping, 4 + index * 4)[0]
            for index in range(count)
        ]
        self.assertEqual(count, len(self.old["variants"]))
        self.assertTrue(all(value < unique_count for value in values))
        self.assertEqual(len(set(values)), unique_count)

    def test_title_exceptions_cover_cross_prefix_alias_only_once(self):
        rows = campaign.title_exceptions(
            7, b"3DGame", b"The 3D Game")
        self.assertEqual(rows, [(7, 2, int.from_bytes(b"TH", "big"))])
        self.assertEqual(
            campaign.title_exceptions(8, b"-A", b"-A"),
            [(8, 1, int.from_bytes(b"A\0", "big"))])

    def test_generate_writes_independent_manifest_and_dedup_oracle(self):
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as temporary:
            directory = Path(temporary)
            manifest = campaign.generate(directory, ("DemosBeta",))
            row = manifest["packs"]["DemosBeta"]
            self.assertTrue(Path(ROOT / row["fixture"]).exists())
            self.assertNotEqual(row["fixture_sha256"], "")
            self.assertEqual(
                (ROOT / row["dedup_expected"]).stat().st_size > 4, True)


if __name__ == "__main__":
    unittest.main()
