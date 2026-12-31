#!/usr/bin/env python3
"""Synthetic arithmetic and paired-report tests for benchmark tooling."""

from pathlib import Path
import io
import json
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import summarize_search_benchmark as bench  # noqa: E402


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
            "index": query_index, "mode": mode, "hits": 4 + query_index,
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
            bench.summarize({"frequency": 1000, "query_count": 2,
                             "iterations": 2}, samples)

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


if __name__ == "__main__":
    unittest.main()
