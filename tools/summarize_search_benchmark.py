#!/usr/bin/env python3
"""Summarize paired search_compare_bench JSON-lines reports."""

import argparse
import csv
import json
import math
import statistics
import sys


PHASES = (
    "ready", "open", "prepare", "first_result", "query", "first_page",
    "display", "full_browse_index", "full_browse_display", "raw_read", "close",
)


def ticks_value(phase: dict) -> int:
    """Combine a 64-bit tick value without depending on the host word size."""
    high = int(phase["ticks_hi"])
    low = int(phase["ticks_lo"])
    if high < 0 or low < 0 or low >= 2**32:
        raise ValueError("invalid tick word")
    return (high << 32) | low


def seconds(ticks: int, frequency: int) -> float:
    if ticks < 0 or frequency <= 0:
        raise ValueError("invalid timer conversion")
    return ticks / frequency


def phase_microseconds(sample: dict, phase: str) -> float:
    measurement = sample["phases"][phase]
    operations = int(measurement["operations"])
    if operations <= 0:
        raise ValueError("phase operations must be positive")
    return seconds(
        ticks_value(measurement), int(sample["frequency"])) * 1_000_000 / operations


def per_query_microseconds(sample: dict, measurement: dict) -> float:
    measurement = measurement["ticks"]
    operations = int(measurement["operations"])
    if operations <= 0:
        raise ValueError("per-query operations must be positive")
    return seconds(
        ticks_value(measurement), int(sample["frequency"])) * 1_000_000 / operations


def percentile(values: list[float], numerator: int, denominator: int) -> float:
    ordered = sorted(values)
    if len(ordered) == 1:
        return ordered[0]
    position = (len(ordered) - 1) * numerator / denominator
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    fraction = position - lower
    return ordered[lower] + (ordered[upper] - ordered[lower]) * fraction


def distribution(values: list[float]) -> dict:
    if not values:
        raise ValueError("empty phase distribution")
    return {
        "samples": len(values),
        "minimum": min(values),
        "median": statistics.median(values),
        "mean": statistics.fmean(values),
        "p95": percentile(values, 95, 100),
        "maximum": max(values),
    }


def ratio_distribution(ratios: list[float | None]) -> dict:
    values = [value for value in ratios if value is not None]
    if not values:
        return {
            "samples": 0,
            "unavailable": len(ratios),
            "minimum": None,
            "median": None,
            "mean": None,
            "p95": None,
            "maximum": None,
        }
    result = distribution(values)
    result["unavailable"] = len(ratios) - len(values)
    return result


def parse_report(stream) -> tuple[dict, list[dict], list[dict]]:
    header = None
    semantic = None
    samples = []
    warmups = []
    for number, line in enumerate(stream, 1):
        if not line.strip():
            continue
        try:
            record = json.loads(line)
        except json.JSONDecodeError as error:
            raise ValueError(f"line {number}: invalid JSON: {error.msg}") from error
        kind = record.get("type")
        if kind == "header":
            if header is not None:
                raise ValueError(f"line {number}: duplicate header")
            header = record
        elif kind == "semantic":
            semantic = record
        elif kind == "sample":
            samples.append(record)
        elif kind == "warmup":
            warmups.append(record)
        else:
            raise ValueError(f"line {number}: unknown record type {kind!r}")
    if header is None or semantic is None:
        raise ValueError("report requires header and semantic records")
    expected = int(header["pairs"]) * 2
    if len(samples) != expected:
        raise ValueError(
            f"expected {expected} samples for {header['pairs']} pairs, "
            f"got {len(samples)}")
    if semantic.get("result") != "ok":
        raise ValueError("semantic comparison did not pass")
    expected_warmups = int(header["warmup"]) * 2
    if len(warmups) != expected_warmups:
        raise ValueError(
            f"expected {expected_warmups} warmup records, got {len(warmups)}")
    return header, samples, warmups


def paired_rows(samples: list[dict]) -> list[dict]:
    groups = {}
    for sample in samples:
        pair = int(sample["pair"])
        groups.setdefault(pair, {})[sample["format"]] = sample
    rows = []
    for pair in sorted(groups):
        group = groups[pair]
        if set(group) != {"v1", "v2"}:
            raise ValueError(f"pair {pair} is not balanced")
        if group["v1"]["order"] != group["v2"]["order"]:
            raise ValueError(f"pair {pair} has inconsistent order")
        for key in ("checksum", "hits", "browsed", "displays"):
            if group["v1"][key] != group["v2"][key]:
                raise ValueError(f"pair {pair} semantic field {key} differs")
        row = {
            "pair": pair,
            "order": group["v1"]["order"],
            "format_samples": group,
        }
        rows.append(row)
    return rows


def per_query_summary(header: dict, pairs: list[dict]) -> list[dict]:
    queries = header.get("queries")
    if not isinstance(queries, list) or not queries:
        raise ValueError("header queries are required for per-query summary")
    expected = int(header["query_count"])
    if len(queries) != expected:
        raise ValueError("header query_count does not match query metadata")
    result = []
    for query_index, metadata in enumerate(queries):
        values = {
            "v1": {"query": [], "page": [], "display": []},
            "v2": {"query": [], "page": [], "display": []},
        }
        hits = {"v1": [], "v2": []}
        for pair in pairs:
            pair_values = {}
            for form in ("v1", "v2"):
                records = pair["format_samples"][form].get("per_query")
                if not isinstance(records, list) or len(records) != expected:
                    raise ValueError(
                        f"pair {pair['pair']} {form} per_query count mismatch")
                record = records[query_index]
                if int(record["index"]) != query_index:
                    raise ValueError(
                        f"pair {pair['pair']} per_query index mismatch")
                if record.get("mode") != metadata.get("mode"):
                    raise ValueError(
                        f"pair {pair['pair']} per_query mode mismatch")
                hit_count = int(record["hits"])
                hits[form].append(hit_count)
                pair_values[form] = hit_count
                for phase in ("query", "page", "display"):
                    values[form][phase].append(per_query_microseconds(
                        pair["format_samples"][form], record[phase]))
            if pair_values["v1"] != pair_values["v2"]:
                raise ValueError(
                    f"pair {pair['pair']} query {query_index} hit count differs")
        if len(set(hits["v1"])) != 1 or len(set(hits["v2"])) != 1:
            raise ValueError(
                f"query {query_index} hit count is inconsistent across samples")
        row = {
            "index": query_index,
            "mode": metadata["mode"],
            "text": metadata["text"],
            "hits": {
                "v1": hits["v1"][0],
                "v2": hits["v2"][0],
                "consistent": hits["v1"][0] == hits["v2"][0],
            },
            "phases": {},
        }
        for phase in ("query", "page", "display"):
            v1 = statistics.median(values["v1"][phase])
            v2 = statistics.median(values["v2"][phase])
            ratios = []
            savings = []
            for pair_v1, pair_v2 in zip(
                    values["v1"][phase], values["v2"][phase]):
                if pair_v1:
                    ratios.append(pair_v2 / pair_v1)
                    savings.append((pair_v1 - pair_v2) / pair_v1)
                elif not pair_v2:
                    ratios.append(1.0)
                    savings.append(0.0)
            ratio = statistics.median(ratios) if ratios else None
            saving = statistics.median(savings) if savings else None
            row["phases"][phase] = {
                "v1_median_us": v1,
                "v2_median_us": v2,
                "v2_over_v1": ratio,
                "saving": saving,
            }
        result.append(row)
    return result


def summarize(header: dict, samples: list[dict],
              warmups: list[dict] | None = None) -> dict:
    warmups = warmups or []
    pairs = paired_rows(samples)
    if len(pairs) < 6:
        raise ValueError("at least six paired samples are required")
    ab = sum(row["order"] == "AB" for row in pairs)
    ba = len(pairs) - ab
    if ab != ba:
        raise ValueError("AB and BA order counts must be balanced")
    phases = {}
    for phase in PHASES:
        phases[phase] = {}
        for form in ("v1", "v2"):
            values = [
                phase_microseconds(row["format_samples"][form], phase)
                for row in pairs
            ]
            phases[phase][form] = distribution(values)
        ratios = []
        for row in pairs:
            v1 = phase_microseconds(row["format_samples"]["v1"], phase)
            v2 = phase_microseconds(row["format_samples"]["v2"], phase)
            if v1:
                ratios.append(v2 / v1)
            elif not v2:
                ratios.append(1.0)
            else:
                ratios.append(None)
        phases[phase]["paired_v2_over_v1"] = ratio_distribution(ratios)
    return {
        "schema": 1,
        "pairs": len(pairs),
        "ab": ab,
        "ba": ba,
        "frequency": int(header["frequency"]),
        "query_count": int(header["query_count"]),
        "iterations": int(header["iterations"]),
        "read_buffer": int(header.get("read_buffer", 0)),
        "timer_overhead": header.get("timer_overhead"),
        "warmup_records": len(warmups),
        "warmups": warmups,
        "phases": phases,
        "per_query": per_query_summary(header, pairs),
    }


def csv_rows(summary: dict):
    for phase in PHASES:
        result = summary["phases"][phase]
        for series in ("v1", "v2", "paired_v2_over_v1"):
            stats = result[series]
            yield {
                "phase": phase,
                "series": series,
                "samples": stats["samples"],
                "minimum": (
                    f"{stats['minimum']:.6f}" if stats["minimum"] is not None
                    else ""),
                "median": (
                    f"{stats['median']:.6f}" if stats["median"] is not None
                    else ""),
                "mean": (
                    f"{stats['mean']:.6f}" if stats["mean"] is not None
                    else ""),
                "p95": (
                    f"{stats['p95']:.6f}" if stats["p95"] is not None else ""),
                "maximum": (
                    f"{stats['maximum']:.6f}" if stats["maximum"] is not None
                    else ""),
            }


def per_query_csv_rows(summary: dict):
    for query in summary["per_query"]:
        for phase in ("query", "page", "display"):
            stats = query["phases"][phase]
            yield {
                "index": query["index"],
                "mode": query["mode"],
                "text": query["text"],
                "hits": query["hits"]["v1"],
                "phase": phase,
                "v1_median_us": f"{stats['v1_median_us']:.6f}",
                "v2_median_us": f"{stats['v2_median_us']:.6f}",
                "v2_over_v1": (
                    f"{stats['v2_over_v1']:.6f}"
                    if stats["v2_over_v1"] is not None else ""),
                "saving": (
                    f"{stats['saving']:.6f}"
                    if stats["saving"] is not None else ""),
            }


def print_per_query_table(summary: dict) -> None:
    print("idx mode     text                 hits phase   v1_us     v2_us ratio saving")
    for row in per_query_csv_rows(summary):
        text = str(row["text"]).replace("\t", "\\t").replace("\n", "\\n")
        if len(text) > 18:
            text = text[:17] + "…"
        print(
            f"{row['index']:>3} {row['mode']:<8} {text:<20} {row['hits']:>4} "
            f"{row['phase']:<7} {row['v1_median_us']:>8} "
            f"{row['v2_median_us']:>8} "
            f"{row['v2_over_v1']:>5} {row['saving']:>6}")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("report", nargs="?", default="-")
    parser.add_argument(
        "--format", choices=("json", "csv", "query-csv", "table"),
        default="json")
    args = parser.parse_args(argv)
    try:
        with (sys.stdin if args.report == "-" else open(
                args.report, "r", encoding="utf-8")) as stream:
            header, samples, warmups = parse_report(stream)
        result = summarize(header, samples, warmups)
        if args.format == "json":
            print(json.dumps(
                result, sort_keys=True, separators=(",", ":"), allow_nan=False))
        elif args.format == "csv":
            fields = (
                "phase", "series", "samples", "minimum", "median", "mean",
                "p95", "maximum",
            )
            writer = csv.DictWriter(sys.stdout, fields, lineterminator="\n")
            writer.writeheader()
            writer.writerows(csv_rows(result))
        elif args.format == "query-csv":
            fields = (
                "index", "mode", "text", "hits", "phase", "v1_median_us",
                "v2_median_us", "v2_over_v1", "saving",
            )
            writer = csv.DictWriter(sys.stdout, fields, lineterminator="\n")
            writer.writeheader()
            writer.writerows(per_query_csv_rows(result))
        else:
            print_per_query_table(result)
        return 0
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f"benchmark summary failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
