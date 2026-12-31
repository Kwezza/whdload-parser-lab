#!/usr/bin/env python3
"""Synthetic arithmetic and paired-report tests for benchmark tooling."""

from pathlib import Path
import io
import json
import statistics
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import summarize_search_benchmark as bench  # noqa: E402
import summarize_browse_benchmark as browse_bench  # noqa: E402


def sample(pair, order, form, scale):
    phases = {}
    for index, name in enumerate(bench.PHASES):
        ticks = (pair + index + scale) * 1000
        phases[name] = {
            "ticks_hi": ticks >> 32,
            "ticks_lo": ticks & 0xffffffff,
            "operations": 2,
        }
    per_query = []
    for query_index, mode in enumerate(("starts", "contains")):
        ticks = (pair + query_index) * 1000
        if form == "v1":
            ticks += 10000
        else:
            ticks += 5000
        measurement = {
            "ticks_hi": ticks >> 32,
            "ticks_lo": ticks & 0xffffffff,
            "operations": 2,
        }
        per_query.append({
            "index": query_index, "mode": mode,
            "text": ("", "Lotus")[query_index], "hits": 4 + query_index,
            "query": {"ticks": measurement},
            "page": {"ticks": measurement},
            "display": {"ticks": measurement},
        })
    return {
        "type": "sample", "pair": pair, "trial": int(form == "v2"),
        "format": form, "order": order, "frequency": 1000,
        "phases": phases, "checksum": 123, "hits": 4,
        "browsed": 10, "displays": 5, "raw_bytes": 4096,
        "per_query": per_query,
    }


class SearchBenchmarkSummaryTests(unittest.TestCase):
    def test_browse_report_accepts_balanced_real_client_records(self):
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as temporary:
            path = Path(temporary) / "browse.jsonl"
            header = {
                "type": "header", "pairs": 6, "warmup": 1, "pack": "Games",
                "condition": "c0", "query_labels": ["Starts L"],
            }
            records = [header]
            for pass_number in range(1, 2):
                for form in ("v1", "v2"):
                    records.append({
                        "type": "warmup", "format": form, "pass": pass_number,
                    })
            for pair in range(1, 7):
                order = "AB" if pair & 1 else "BA"
                for trial, form in enumerate(("v1", "v2") if pair & 1 else ("v2", "v1")):
                    records.append({
                        "type": "sample", "pair": pair, "trial": trial,
                        "format": form, "order": order,
                        "external_session_ms": pair + trial,
                        "identity": {"sha256": "same", "errors": 0},
                        "records": [{
                            "type": "operation", "name": "query",
                            "ticks_hi": 0,
                            "ticks_lo": (100 if form == "v1" else 50) *
                            pair, "operations": 1, "frequency": 1000,
                        }, {
                            "type": "operation", "name": "ready",
                            "ticks_hi": 0, "ticks_lo": 1000,
                            "operations": 1, "frequency": 1000,
                        }],
                    })
            path.write_text(
                "\n".join(json.dumps(row) for row in records) + "\n",
                encoding="utf-8")
            result = browse_bench.summary(path)
            self.assertEqual(result["pairs"], 6)
            self.assertAlmostEqual(
                result["operations"]["query"]["v2_over_v1"], 0.5)
            self.assertEqual(
                result["query_edits"][0]["label"], "Starts L")

            for field, value in (("trial", 1), ("pair", 2),
                                 ("identity", {"sha256": "changed"}),
                                 ("records", [])):
                changed = [dict(row) for row in records]
                changed[3][field] = value
                path.write_text("\n".join(map(json.dumps, changed)), encoding="utf-8")
                with self.assertRaises(ValueError):
                    browse_bench.summary(path)

    def test_real_final3_record_keeps_historical_medians(self):
        fixture = ROOT / (
            "tests/fixtures/search_benchmark_real_final3_ticks.json")
        record = json.loads(fixture.read_text(encoding="utf-8"))
        frequency = record["frequency"]

        def median(form, field):
            return statistics.median(
                bench.ticks_value(sample[field]) * 1_000.0 / frequency /
                sample[field]["operations"]
                for sample in record["samples"] if sample["format"] == form)

        self.assertAlmostEqual(median("v1", "ready"), 1562.292512, places=5)
        self.assertAlmostEqual(median("v2", "ready"), 1264.840797, places=5)
        self.assertAlmostEqual(
            median("v1", "contains_lotus_query"), 384.401004, places=5)
        self.assertAlmostEqual(
            median("v2", "contains_lotus_query"), 295.801680, places=5)

    def test_tick_conversion_survives_low_word_rollover(self):
        self.assertEqual(
            bench.ticks_value({"ticks_hi": 1, "ticks_lo": 0xffffffff}),
            2**33 - 1)
        self.assertAlmostEqual(
            bench.seconds(2**32 - 1, 0x10000000),
            16 - 1 / 0x10000000)

    def test_phase_conversion_divides_by_iterations(self):
        row = sample(1, "AB", "v1", 0)
        self.assertEqual(bench.phase_microseconds(row, "query"), 2_500_000)

    def test_reviewed_tick_examples_keep_their_units(self):
        measurement = {
            "ticks_hi": 0, "ticks_lo": 0, "operations": 1}
        row = {"frequency": 1_000_000, "phases": {
            "query": measurement}}
        for ticks, expected in (
                (1_000_000, 1_000_000.0),
                (1_000, 1_000.0),
                (125, 125.0)):
            measurement["ticks_lo"] = ticks
            self.assertEqual(bench.phase_microseconds(row, "query"),
                             expected)

    def test_invalid_timer_denominators_are_rejected(self):
        row = sample(1, "AB", "v1", 0)
        row["phases"]["query"]["operations"] = 0
        with self.assertRaisesRegex(ValueError, "operations"):
            bench.phase_microseconds(row, "query")
        row["frequency"] = 0
        row["phases"]["query"]["operations"] = 1
        with self.assertRaisesRegex(ValueError, "timer conversion"):
            bench.phase_microseconds(row, "query")

    def test_zero_display_rows_are_not_time_per_row(self):
        row = sample(1, "AB", "v1", 0)
        row["phases"]["display"]["operations"] = 0
        row["phases"]["display"]["ticks_hi"] = 0
        row["phases"]["display"]["ticks_lo"] = 0
        self.assertIsNone(bench.phase_microseconds(row, "display"))
        values = list(bench.per_query_csv_rows({
            "per_query": [{
                "index": 0, "mode": "contains", "text": "missing",
                "previous_text": "",
                "hits": {"v1": 0, "v2": 0, "consistent": True},
                "phases": {
                    phase: {
                        "v1_median_us": None, "v2_median_us": None,
                        "v2_over_v1": None, "saving": None}
                    for phase in ("query", "page", "display")
                }}]}))
        display = values[2]
        self.assertEqual(display["unit"], "us")
        self.assertEqual(display["v1_median_us"], "N/A")

    def test_zero_non_display_denominators_are_rejected(self):
        row = sample(1, "AB", "v1", 0)
        measurement = {
            "ticks_hi": 0, "ticks_lo": 1, "operations": 0}
        with self.assertRaisesRegex(ValueError, "operations"):
            bench.per_query_microseconds(
                row, {"ticks": measurement})
        with self.assertRaisesRegex(ValueError, "nonzero ticks"):
            bench.phase_microseconds({
                "frequency": 1000,
                "phases": {"display": measurement}}, "display")

    def test_distribution_uses_deterministic_percentile(self):
        result = bench.distribution([4, 1, 3, 2])
        self.assertEqual(result["minimum"], 1)
        self.assertEqual(result["median"], 2.5)
        self.assertAlmostEqual(result["p95"], 3.85)

    def test_synthetic_report_requires_balanced_pairs(self):
        records = [{"type": "header", "pairs": 6, "frequency": 1000,
                    "warmup": 1, "query_count": 2, "iterations": 2,
                    "read_buffer": 16384,
                    "timer_overhead": {
                        "operations": 10000,
                        "ticks_hi": 0,
                        "ticks_lo": 17},
                    "queries": [
                        {"mode": "starts", "text": ""},
                        {"mode": "contains", "text": "Lotus"},
                    ]},
                   {"type": "semantic", "result": "ok"}]
        records.extend(
            dict(sample(1, "AB", form, 100), type="warmup")
            for form in ("v1", "v2"))
        for pair in range(1, 7):
            order = "AB" if pair & 1 else "BA"
            records.append(sample(pair, order, "v1", 0))
            records.append(sample(pair, order, "v2", 10))
        text = "\n".join(json.dumps(record) for record in records)
        header, samples, warmups = bench.parse_report(io.StringIO(text))
        result = bench.summarize(header, samples, warmups)
        self.assertEqual((result["ab"], result["ba"]), (3, 3))
        self.assertEqual(result["read_buffer"], 16384)
        self.assertEqual(
            result["timer_overhead"]["operations"], 10000)
        self.assertEqual(result["warmup_records"], 2)
        self.assertEqual(len(result["warmups"]), 2)
        self.assertEqual(len(result["warmups"][0]["per_query"]), 2)
        per_query = result["per_query"][0]
        self.assertEqual(per_query["mode"], "starts")
        self.assertEqual(per_query["text"], "")
        self.assertTrue(per_query["hits"]["consistent"])
        self.assertLess(
            per_query["phases"]["query"]["v2_median_us"],
            per_query["phases"]["query"]["v1_median_us"])
        self.assertGreater(
            per_query["phases"]["query"]["saving"], 0)
        self.assertLess(
            per_query["phases"]["query"]["v2_over_v1"], 1)
        self.assertAlmostEqual(
            per_query["phases"]["query"]["v2_over_v1"] +
            per_query["phases"]["query"]["saving"],
            1.0)
        self.assertGreater(result["phases"]["open"]["v2"]["mean"],
                           result["phases"]["open"]["v1"]["mean"])
        self.assertGreater(
            result["phases"]["open"]["paired_v2_over_v1"]["median"], 1)

    def test_per_query_outputs_include_csv_and_table(self):
        header = {
            "pairs": 6, "frequency": 1000, "query_count": 2,
            "queries": [
                {"mode": "starts", "text": ""},
                {"mode": "contains", "text": "Lotus"},
            ],
            "warmup": 0, "iterations": 2,
        }
        samples = []
        for pair in range(1, 7):
            order = "AB" if pair & 1 else "BA"
            samples.extend([
                sample(pair, order, "v1", 0),
                sample(pair, order, "v2", 10),
            ])
        result = bench.summarize(header, samples)
        rows = list(bench.per_query_csv_rows(result))
        self.assertEqual(len(rows), 6)
        self.assertEqual(rows[0]["phase"], "query")
        self.assertEqual(rows[0]["text"], "")
        self.assertGreater(float(rows[0]["saving"]), 0)
        self.assertEqual(bench.summarize(
            header, samples)["per_query"][1]["previous_text"], "")

    def test_query_text_is_part_of_report_validation(self):
        header = {
            "pairs": 6, "frequency": 1000, "query_count": 2,
            "queries": [
                {"mode": "starts", "text": ""},
                {"mode": "contains", "text": "Lotus"},
            ],
            "warmup": 0, "iterations": 2,
        }
        samples = []
        for pair in range(1, 7):
            order = "AB" if pair & 1 else "BA"
            samples.extend([
                sample(pair, order, "v1", 0),
                sample(pair, order, "v2", 10),
            ])
        samples[0]["per_query"][1]["text"] = "wrong"
        with self.assertRaisesRegex(ValueError, "text mismatch"):
            bench.summarize(header, samples)

    def test_legacy_query_text_requires_explicit_opt_in(self):
        header = {
            "pairs": 6, "frequency": 1000, "query_count": 2,
            "queries": [
                {"mode": "starts", "text": ""},
                {"mode": "contains", "text": "Lotus"},
            ],
            "warmup": 0, "iterations": 2,
        }
        samples = []
        for pair in range(1, 7):
            order = "AB" if pair & 1 else "BA"
            samples.extend([
                sample(pair, order, "v1", 0),
                sample(pair, order, "v2", 10),
            ])
        for item in samples:
            for query in item["per_query"]:
                del query["text"]
        with self.assertRaisesRegex(ValueError, "text mismatch"):
            bench.summarize(header, samples)
        self.assertEqual(
            len(bench.summarize(
                header, samples, allow_legacy_query_text=True)["per_query"]),
            2)

    def test_duplicate_samples_and_missing_pair_are_rejected(self):
        rows = [
            sample(pair, "AB", "v1", 0)
            for pair in range(1, 4)
        ]
        rows.append(sample(1, "AB", "v1", 0))
        with self.assertRaisesRegex(ValueError, "duplicates"):
            bench.paired_rows(rows)
        with self.assertRaisesRegex(ValueError, "incomplete"):
            bench.paired_rows(rows[:3], pairs=6)

    def test_per_query_hit_mismatch_is_rejected(self):
        header = {
            "pairs": 6, "frequency": 1000, "query_count": 2,
            "queries": [
                {"mode": "starts", "text": ""},
                {"mode": "contains", "text": "Lotus"},
            ],
            "warmup": 0, "iterations": 2,
        }
        samples = []
        for pair in range(1, 7):
            order = "AB" if pair & 1 else "BA"
            samples.extend([
                sample(pair, order, "v1", 0),
                sample(pair, order, "v2", 10),
            ])
        samples[1]["per_query"][0]["hits"] += 1
        with self.assertRaisesRegex(ValueError, "hit count differs"):
            bench.summarize(header, samples)

    def test_unbalanced_order_is_rejected(self):
        samples = [
            sample(pair, "AB", form, 0)
            for pair in range(1, 7)
            for form in ("v1", "v2")
        ]
        with self.assertRaisesRegex(ValueError, "balanced"):
            bench.summarize({
                "pairs": 6, "frequency": 1000, "query_count": 2,
                "iterations": 2, "queries": [
                    {"mode": "starts", "text": ""},
                    {"mode": "contains", "text": "Lotus"}]},
                samples)

    def test_ratio_distribution_marks_zero_denominator_unavailable(self):
        result = bench.ratio_distribution([1.0, None, 1.0])
        self.assertEqual(result["samples"], 2)
        self.assertEqual(result["unavailable"], 1)
        self.assertEqual(result["median"], 1.0)

    def test_staging_script_creates_reproducible_run_command(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import stage_search_benchmark as stage  # noqa: E402
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as temporary:
            base = Path(temporary)
            executable = base / "bench"
            v1 = base / "one.cat"
            v2 = base / "two.cat"
            corpus = base / "queries.txt"
            for path in (executable, v1, v2, corpus):
                path.write_bytes(b"x")
            output = base / "stage"
            stage.main([
                "--executable", str(executable),
                "--v1", str(v1), "--v2", str(v2),
                "--corpus", str(corpus), "--output", str(output),
                "--cache", "0",
            ])
            command = (output / "run-benchmark").read_text()
            self.assertIn("--pairs 6 --warmup 1", command)
            self.assertIn(
                "--cache 0 --read-buffer 16384 --output benchmark.jsonl",
                command)

    def test_staging_rejects_existing_output_and_name_collisions(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import stage_search_benchmark as stage  # noqa: E402
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as temporary:
            base = Path(temporary)
            executable = base / "bench"
            v1 = base / "same.cat"
            v2 = base / "other"
            corpus = base / "queries.txt"
            for path in (executable, v1, corpus):
                path.write_bytes(b"x")
            v2.mkdir()
            (v2 / "same.cat").write_bytes(b"y")
            output = base / "stage"
            output.mkdir()
            sentinel = output / "sentinel"
            sentinel.write_bytes(b"keep")
            with self.assertRaises(SystemExit):
                stage.main([
                    "--executable", str(executable),
                    "--v1", str(v1), "--v2", str(v2 / "same.cat"),
                    "--corpus", str(corpus), "--output", str(output),
                ])
            self.assertEqual(sentinel.read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main()
