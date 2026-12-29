#!/usr/bin/env python3
"""Acceptance tests for the Stage 3B.2 catalogue v2 reference contract."""

from pathlib import Path
import hashlib
import json
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests"))

import catalogue_v2_reference as reference  # noqa: E402
import catalogue_v2_verify as verify  # noqa: E402
from test_analyse_catalogue_v1 import small_catalogue  # noqa: E402


class CatalogueV2ReferenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.small_v1 = reference.v1.decode_catalogue_bytes(
            small_catalogue(), "small-v1"
        )
        cls.small_image, _ = reference.encode_image(cls.small_v1)
        cls.games_v1, _, _ = reference.v2.baseline_decode(
            "Games", ROOT / "build/catalogue-analysis/stage1"
        )
        cls.games_image, _ = reference.encode_image(cls.games_v1)

    def assert_rejected(self, image: bytes, label: str) -> None:
        with self.assertRaises(verify.VerifyError, msg=label):
            verify.decode_image(image, label)

    def changed(self, image: bytes, offset: int, replacement: bytes,
                *, crc: bool = True) -> bytes:
        result = bytearray(image)
        result[offset:offset + len(replacement)] = replacement
        return reference.repair_crc(bytes(result)) if crc else bytes(result)

    def entry(self, name: str, image: bytes | None = None) -> dict:
        decoded = verify.decode_image(
            image or self.games_image, name
        )
        return decoded["sections"][name]

    def test_tiny_descriptor_and_exception_hex_are_stable(self):
        decoded = {
            "titles": [{
                "index": 0, "first_variant": 1, "variant_count": 1,
                "key": b"3DGame",
            }],
            "aliases": [{"title_index": 0, "text": b"The 3D Game"}],
        }
        title_data, offsets, counts = reference.encode_titles(decoded)
        self.assertEqual(offsets, [0])
        self.assertEqual(counts["distinct_literal"], 1)
        self.assertEqual(
            title_data.hex(),
            "00000001000600010300000b334447616d655468652033442047616d6500"
            "0000"
        )
        self.assertEqual(
            title_data[:12].hex(), "00000001000600010300000b"
        )
        self.assertEqual(
            reference.encode_exceptions(decoded).hex(),
            "000000010200544800000000"
        )

    def test_all_display_kinds_restore_and_validate_canonical_priority(self):
        cases = [
            (b"Plain", b"Plain", 0, b""),
            (b"AB", b" A B ", 1, b"\x00\x02\x04"),
            (b"AB-C", b"AB C", 2, b"AB C"),
            (b"A&B", b"A and B", 3, b"A and B"),
        ]
        for raw, display, wanted_kind, wanted_payload in cases:
            kind, payload = reference.display_descriptor(raw, display)
            self.assertEqual((kind, payload), (wanted_kind, wanted_payload))
            self.assertEqual(reference.restore_display(raw, kind, payload),
                             display)

    def test_small_image_independently_round_trips(self):
        decoded = verify.decode_image(
            self.small_image, "small", collect_search=True
        )
        expected = reference.logical_summary(self.small_v1)
        self.assertEqual(
            [row["raw"].hex() for row in decoded["titles"]],
            expected["titles"],
        )
        self.assertEqual(
            [row["display"].hex() for row in decoded["titles"]],
            expected["displays"],
        )
        self.assertEqual(decoded["proof"]["title_visits"],
                         expected["title_count"])
        self.assertEqual(
            decoded["reader"].query("starts", b""),
            list(range(expected["title_count"])),
        )

    def test_games_golden_and_bounded_proof_counters(self):
        decoded = verify.decode_image(self.games_image, "Games")
        self.assertEqual(decoded["proof"], {
            "allocations": 0,
            "exception_visits": 4,
            "full_equivalence_comparisons": 10,
            "insertion_positions_checked": 4049,
            "insertion_records_checked": 2151,
            "normalisation_calls": 20,
            "prefix_bytes_read": 5817,
            "title_visits": 2904,
            "workspace_bytes": 0,
        })
        self.assertEqual(len(decoded["archives"]), 3973)
        self.assertEqual(len(decoded["titles"]), 2904)

    def test_title_order_uses_raw_comparator_not_relaxed_order(self):
        titles = sorted(
            self.games_v1["titles"],
            key=lambda row: verify.catalogue_key(row["key"]),
        )
        self.assertEqual(
            [row["key"] for row in titles],
            [row["key"] for row in self.games_v1["titles"]],
        )

    def test_synthetic_exception_counts_and_parallel_order(self):
        aliases = [
            {"title_index": index, "text": b"The " + raw}
            for index, raw in enumerate(
                [b"3D", b"ABC", b"Zed", b"More"]
            )
        ]
        for count in (0, 4, 32, 256):
            titles = [
                {"index": index, "key":
                 (b"---" if index % 2 else b"") + b"Game"
                 + bytes((65 + index % 20,))}
                for index in range(max(1, count // 2))
            ][:count]
            synthetic_aliases = [
                {"title_index": row["index"],
                 "text": b"The " + row["key"]}
                for row in titles
            ]
            encoded = reference.encode_exceptions(
                {"titles": titles, "aliases": synthetic_aliases[:count]}
            )
            records = verify.decode_exceptions(encoded, len(titles), verify.counters())
            self.assertTrue(all(
                (left["title_index"], left["kind"]) <
                (right["title_index"], right["kind"])
                for left, right in zip(records, records[1:])
            ))
            wanted = []
            for row in titles:
                prefix = verify.significant_prefix(row["key"])
                if verify.raw_prefix(row["key"]) != prefix:
                    wanted.append((row["index"], 1, prefix))
                wanted.append((
                    row["index"], 2,
                    verify.significant_prefix(
                        synthetic_aliases[row["index"]]["text"]
                    ),
                ))
            self.assertEqual(
                [(row["title_index"], row["kind"], row["prefix"])
                 for row in records],
                wanted,
            )
            self.assertEqual(len(records), sum(
                (verify.raw_prefix(row["key"]) !=
                 verify.significant_prefix(row["key"])) +
                1 for row in titles
            ))
        del aliases

    def test_exception_missing_extra_and_reverse_are_rejected_after_crc_repair(self):
        exceptions = self.entry("search_exceptions")
        start = exceptions["offset"]
        count = reference.v2.get32(self.games_image, start)
        self.assertGreaterEqual(count, 2)
        damaged = bytearray(self.games_image)
        damaged[start:start + 4] = struct.pack(">I", count - 1)
        damaged = bytearray(reference.repair_crc(bytes(damaged)))
        self.assert_rejected(bytes(damaged), "missing-exception")
        damaged = bytearray(self.games_image)
        first = bytearray(damaged[start + 4:start + 12])
        second = bytearray(damaged[start + 12:start + 20])
        damaged[start + 4:start + 12] = second
        damaged[start + 12:start + 20] = first
        self.assert_rejected(reference.repair_crc(bytes(damaged)), "reverse-exception")
        damaged = bytearray(self.games_image)
        damaged[start + 4] = 9
        self.assert_rejected(reference.repair_crc(bytes(damaged)), "bad-kind")

    def test_header_directory_and_integrity_mutations_are_rejected(self):
        mutations = {
            "bad-magic": self.changed(self.small_image, 0, b"BADMAGIC", crc=False),
            "new-format": self.changed(self.small_image, 8, b"\0\x03"),
            "bad-rules": self.changed(self.small_image, 10, b"\0\x02"),
            "bad-header-size": self.changed(self.small_image, 12, b"\0\xbf"),
            "unknown-required-feature": self.changed(
                self.small_image, 56, struct.pack(">I", 0x80000001)),
            "unknown-section-flag": self.changed(
                self.small_image, reference.HEADER_FIXED_SIZE + 2, b"\0\x03"),
            "duplicate-section": self.changed(
                self.small_image,
                reference.HEADER_FIXED_SIZE + reference.DIRECTORY_ENTRY_SIZE,
                b"\0\x01"),
            "misaligned-section": self.changed(
                self.small_image, reference.HEADER_FIXED_SIZE + 4,
                struct.pack(">I", self.entry("prefix", self.small_image)["offset"] + 1)),
            "overlap": self.changed(
                self.small_image,
                reference.HEADER_FIXED_SIZE + reference.DIRECTORY_ENTRY_SIZE + 4,
                struct.pack(">I", 192)),
            "reserved-header": self.changed(
                self.small_image, 68, struct.pack(">I", 1)),
            "bad-crc": self.small_image[:-1] + bytes((self.small_image[-1] ^ 1,)),
            "truncated": self.small_image[:-1],
        }
        for label, image in mutations.items():
            self.assert_rejected(image, label)

    def test_record_and_reference_mutations_are_rejected(self):
        title = self.entry("titles")
        offsets = self.entry("title_offsets")
        prefix = self.entry("prefix")
        variants = self.entry("variants")
        definitions = self.entry("definitions")
        extensions = self.entry("extensions")
        archives = self.entry("archives")
        mutations = []
        mutations.append(("stale-title-offset", self.changed(
            self.games_image, offsets["offset"],
            struct.pack(">I", 4))))
        mutations.append(("bad-title-kind", self.changed(
            self.games_image, title["offset"] + 8, b"\x04")))
        decoded_titles = verify.decode_image(
            self.games_image, "classification-source"
        )["titles"]
        equivalent = next(
            row for row in decoded_titles if row["display_kind"] == 2
        )
        mutations.append(("wrong-equivalent-classification", self.changed(
            self.games_image, title["offset"] + equivalent["offset"] + 8,
            b"\x03")))
        first_variant = verify.u32(self.games_image, title["offset"])
        mutations.append(("title-range-gap", self.changed(
            self.games_image, title["offset"],
            struct.pack(">I", first_variant + 1))))
        mutations.append(("stale-prefix-boundary", self.changed(
            self.games_image, prefix["offset"] + prefix["length"] - 4,
            struct.pack(">I", 0))))
        mutations.append(("interior-extension-reference", self.changed(
            self.games_image, variants["offset"] + 8,
            struct.pack(">I", 5))))
        mutations.append(("bad-variant-version", self.changed(
            self.games_image, variants["offset"] + 6, b"\xff\xfe")))
        mutations.append(("definition-duplicate", self.changed(
            self.games_image, definitions["offset"] + 2 + 8,
            self.games_image[definitions["offset"] + 4:
                            definitions["offset"] + 6])))
        mutations.append(("extension-count-too-large", self.changed(
            self.games_image, extensions["offset"], struct.pack(">I", 0xFFFFFFFF))))
        mutations.append(("archive-token", self.changed(
            self.games_image, archives["offset"] + 10,
            struct.pack(">H", 0xFFFF))))
        for label, image in mutations:
            self.assert_rejected(image, label)

    def test_unknown_optional_section_is_bounded_and_skipped(self):
        image = bytearray(self.small_image)
        old_header = reference.HEADER_SIZE
        old_size = len(image)
        new_header = old_header + reference.DIRECTORY_ENTRY_SIZE
        for index in range(len(reference.SECTIONS)):
            offset = reference.HEADER_FIXED_SIZE + index * reference.DIRECTORY_ENTRY_SIZE
            section_offset = struct.unpack_from(">I", image, offset + 4)[0]
            struct.pack_into(">I", image, offset + 4,
                             section_offset + reference.DIRECTORY_ENTRY_SIZE)
        optional = struct.pack(
            ">HHII", 0x8001, 0,
            old_size + reference.DIRECTORY_ENTRY_SIZE, 4
        )
        image[old_header:old_header] = optional
        struct.pack_into(">H", image, 12, new_header)
        struct.pack_into(">H", image, 14, len(reference.SECTIONS) + 1)
        struct.pack_into(">I", image, 16, old_size + 16)
        image += b"SKIP"
        decoded = verify.decode_image(reference.repair_crc(bytes(image)), "optional")
        self.assertEqual(len(decoded["sections"]), len(reference.SECTIONS))

    def test_backwards_exact_extension_start_and_payload_first_use_are_legal(self):
        decoded = {
            "extensions": [
                {"index": 0, "payload": b"\0\0\0\0\0\0"},
                {"index": 1, "payload": b"\0\0\0\1\0\0"},
                {"index": 2, "payload": b"\0\0\0\0\0\0"},
            ],
        }
        data, offsets, mapping = reference.encode_extensions(
            decoded, {(2, 1): 1}
        )
        variants = [
            {"extension_offset": offsets[mapping[0]]},
            {"extension_offset": offsets[mapping[1]]},
            {"extension_offset": offsets[mapping[0]]},
        ]
        result = verify.decode_extensions(data, variants)
        self.assertEqual([row["extension_offset"] for row in variants],
                         [4, 10, 4])
        self.assertEqual(result["start_bitmap_bytes"], 1)

    def test_extension_boundary_rejects_interior_skipped_and_orphan(self):
        data, offsets, _ = reference.encode_extensions({
            "extensions": [
                {"index": 0, "payload": b"\0\0\0\0\0\0"},
                {"index": 1, "payload": b"\0\0\0\1\0\0"},
            ],
        }, {(2, 1): 1})
        with self.assertRaises(verify.VerifyError):
            verify.decode_extensions(data, [{"extension_offset": offsets[0] + 2},
                                             {"extension_offset": offsets[0]}])
        with self.assertRaises(verify.VerifyError):
            verify.decode_extensions(data, [{"extension_offset": offsets[1]},
                                             {"extension_offset": offsets[1]}])
        with self.assertRaises(verify.VerifyError):
            verify.decode_extensions(data, [{"extension_offset": offsets[0]}])

    def test_every_inter_section_padding_byte_is_checked_after_crc_repair(self):
        decoded = verify.decode_image(self.games_image, "padding-source")
        available = 0
        for name, row in decoded["sections"].items():
            del name
            end = row["offset"] + row["length"]
            following = min(
                (other["offset"] for other in decoded["sections"].values()
                 if other["offset"] >= end), default=len(self.games_image)
            )
            for position in range(end, following):
                available += 1
                damaged = self.changed(
                    self.games_image, position, b"\x01", crc=True
                )
                self.assert_rejected(damaged, f"padding-{position}")
        self.assertGreater(available, 0)

    def test_v2_identities_are_independent_of_v1_header(self):
        left = dict(self.small_v1)
        right = dict(self.small_v1)
        left["header"] = dict(left["header"])
        right["header"] = dict(right["header"])
        for key in ("pack_id", "release_id", "source_id",
                    "definition_id", "build_id"):
            left["header"][key] = 0
            right["header"][key] = 0xffffffff
        left_image, _ = reference.encode_image(left)
        right_image, _ = reference.encode_image(right)
        self.assertEqual(left_image, right_image)

    def test_unsigned_boundaries_fail_before_native_conversion(self):
        for bits in (8, 16, 32):
            for value in (0, 255, 256, 65534, 65535, 65536, 0xFFFFFFFF):
                if value <= (1 << bits) - 1:
                    self.assertEqual(
                        reference.checked_unsigned(value, bits, "boundary"),
                        value,
                    )
                else:
                    with self.assertRaises(reference.ReferenceError):
                        reference.checked_unsigned(value, bits, "boundary")
            with self.assertRaises(reference.ReferenceError):
                reference.checked_unsigned(1 << bits, bits, "overflow")

    def test_manifest_pins_all_five_images_and_inputs(self):
        manifest = json.loads(
            (ROOT / "tests/fixtures/catalogue_v2_reference.json").read_text(
                encoding="utf-8"
            )
        )
        self.assertEqual(set(manifest["packs"]), set(reference.PACK_ORDER))
        for pack, row in manifest["packs"].items():
            image, _ = reference.encode_image(
                reference.v2.baseline_decode(
                    pack, ROOT / "build/catalogue-analysis/stage1"
                )[0]
            )
            self.assertEqual(len(image), row["file_bytes"])
            self.assertEqual(hashlib.sha256(image).hexdigest(), row["sha256"])
            self.assertEqual(
                verify.decode_image(image, pack)["proof"], row["proof"]
            )

    def test_absent_range_and_case_only_pairs_preserve_ordered_identity(self):
        decoded = verify.decode_image(
            self.games_image, "Games", collect_search=True
        )
        self.assertEqual(decoded["reader"].query("starts", b"___NO_MATCH___"), [])
        aliases = [row for row in decoded["search_exceptions"] if row["kind"] == 2]
        self.assertTrue(all(decoded["reader"].query(
            "starts", row["prefix"]) is not None for row in aliases))

    def test_independent_oracle_detects_erroneous_candidate_result(self):
        decoded = verify.decode_image(
            self.games_image, "Games", collect_search=True
        )
        alias = next(
            row["title_index"] for row in decoded["search_exceptions"]
            if row["kind"] == 2
        )
        query = decoded["titles"][alias]["display"]
        expected = reference.search_oracle.expected(
            "exact", query,
            [row["raw"] for row in decoded["titles"]],
            {
                row["index"]: row["display"]
                for row in decoded["titles"] if row["display_kind"] == 3
            },
        )
        decoded["titles"][alias]["display"] = b"__candidate_corruption__"
        actual = decoded["reader"].query("exact", query)
        self.assertNotEqual(actual, expected)


if __name__ == "__main__":
    unittest.main()
