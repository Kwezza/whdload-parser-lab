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
    if high < 0 or low < 0 or high >= 2**32 or low >= 2**32:
        raise ValueError("invalid tick word")
    return (high << 32) | low


def seconds(ticks: int, frequency: int) -> float:
    if ticks < 0 or frequency <= 0:
        raise ValueError("invalid timer conversion")
    return ticks / frequency


def phase_microseconds(sample: dict, phase: str) -> float | None:
    measurement = sample["phases"][phase]
    operations = int(measurement["operations"])
    if operations == 0 and phase in ("display", "full_browse_display"):
        if ticks_value(measurement):
            raise ValueError("zero-operation display has nonzero ticks")
        return None
    if operations <= 0:
        raise ValueError("phase operations must be positive")
    return seconds(
        ticks_value(measurement), int(sample["frequency"])) * 1_000_000 / operations


def per_query_microseconds(sample: dict, measurement: dict,
                           allow_zero: bool = False) -> float | None:
    measurement = measurement["ticks"]
    operations = int(measurement["operations"])
    if operations == 0:
        if allow_zero and ticks_value(measurement) == 0:
            return None
        raise ValueError("per-query operations must be positive")
    if operations < 0:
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


def distribution(values: list[float | None]) -> dict:
    available = [value for value in values if value is not None]
    if not available:
        return {
            "samples": 0,
            "unavailable": len(values),
            "minimum": None,
            "median": None,
            "mean": None,
            "p95": None,
            "maximum": None,
        }
    return {
        "samples": len(available),
        "unavailable": len(values) - len(available),
        "minimum": min(available),
        "median": statistics.median(available),
        "mean": statistics.fmean(available),
        "p95": percentile(available, 95, 100),
        "maximum": max(available),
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
            if semantic is not None:
                raise ValueError(f"line {number}: duplicate semantic")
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


def paired_rows(samples: list[dict], pairs: int | None = None,
                frequency: int | None = None) -> list[dict]:
    groups = {}
    for sample in samples:
        pair = int(sample["pair"])
        form = sample["format"]
        if form not in ("v1", "v2"):
            raise ValueError(f"pair {pair} has invalid format {form!r}")
        if frequency is not None and int(sample["frequency"]) != frequency:
            raise ValueError(f"pair {pair} frequency differs from header")
        group = groups.setdefault(pair, {})
        if form in group:
            raise ValueError(f"pair {pair} duplicates format {form}")
        group[form] = sample
    if pairs is not None and set(groups) != set(range(1, pairs + 1)):
        raise ValueError("sample pair identifiers are incomplete")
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


def per_query_summary(header: dict, pairs: list[dict],
                      allow_legacy_query_text: bool = False) -> list[dict]:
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
                recorded_text = record.get("text")
                if recorded_text != metadata.get("text") and not (
                        allow_legacy_query_text and recorded_text is None):
                    raise ValueError(
                        f"pair {pair['pair']} per_query text mismatch")
                hit_count = int(record["hits"])
                hits[form].append(hit_count)
                pair_values[form] = hit_count
                for phase in ("query", "page", "display"):
                    value = per_query_microseconds(
                        pair["format_samples"][form], record[phase],
                        phase == "display")
                    if phase == "display" and hit_count == 0:
                        if ticks_value(record[phase]["ticks"]):
                            raise ValueError(
                                f"pair {pair['pair']} query {query_index} "
                                "has zero hits but nonzero display ticks")
                        value = None
                    if phase == "display" and value is None and hit_count:
                        raise ValueError(
                            f"pair {pair['pair']} query {query_index} "
                            "has hits but no display denominator")
                    values[form][phase].append(value)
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
            "previous_text": (
                result[-1]["text"] if result else None),
            "hits": {
                "v1": hits["v1"][0],
                "v2": hits["v2"][0],
                "consistent": hits["v1"][0] == hits["v2"][0],
            },
            "phases": {},
        }
        for phase in ("query", "page", "display"):
            available_v1 = [
                value for value in values["v1"][phase]
                if value is not None]
            available_v2 = [
                value for value in values["v2"][phase]
                if value is not None]
            v1 = statistics.median(available_v1) if available_v1 else None
            v2 = statistics.median(available_v2) if available_v2 else None
            ratios = []
            savings = []
            for pair_v1, pair_v2 in zip(
                    values["v1"][phase], values["v2"][phase]):
                if pair_v1 and pair_v2 is not None:
                    ratios.append(pair_v2 / pair_v1)
                    savings.append((pair_v1 - pair_v2) / pair_v1)
                elif pair_v1 == 0 and pair_v2 == 0:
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
              warmups: list[dict] | None = None,
              allow_legacy_query_text: bool = False) -> dict:
    warmups = warmups or []
    pairs = paired_rows(
        samples, int(header["pairs"]), int(header["frequency"]))
    if len(pairs) < 6:
        raise ValueError("at least six paired samples are required")
    ab = sum(row["order"] == "AB" for row in pairs)
    ba = len(pairs) - ab
    if ab != ba:
        raise ValueError("AB and BA order counts must be balanced")
    for form in ("v1", "v2"):
        expected_algorithm = pairs[0]["format_samples"][form].get("algorithm")
        expected_cache = pairs[0]["format_samples"][form].get("cache_budget")
        for row in pairs[1:]:
            sample = row["format_samples"][form]
            if sample.get("algorithm") != expected_algorithm:
                raise ValueError(f"{form} algorithm differs across samples")
            if sample.get("cache_budget") != expected_cache:
                raise ValueError(f"{form} cache budget differs across samples")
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
            if v1 and v2 is not None:
                ratios.append(v2 / v1)
            elif v1 is not None and v1 == 0 and v2 == 0:
                ratios.append(1.0)
            else:
                ratios.append(None)
        phases[phase]["paired_v2_over_v1"] = ratio_distribution(ratios)
    return {
        "schema": 1,
        "time_unit": "us",
        "pairs": len(pairs),
        "ab": ab,
        "ba": ba,
        "frequency": int(header["frequency"]),
        "query_count": int(header["query_count"]),
        "iterations": int(header["iterations"]),
        "read_buffer": int(header.get("read_buffer", 0)),
        "v1_path": header.get("v1_path"),
        "v2_path": header.get("v2_path"),
        "corpus": header.get("corpus"),
        "v1_algorithm": pairs[0]["format_samples"]["v1"].get("algorithm"),
        "v2_algorithm": pairs[0]["format_samples"]["v2"].get("algorithm"),
        "v1_cache_budget": pairs[0]["format_samples"]["v1"].get(
            "cache_budget"),
        "v2_cache_budget": pairs[0]["format_samples"]["v2"].get(
            "cache_budget"),
        "timer_overhead": header.get("timer_overhead"),
        "warmup_records": len(warmups),
        "warmups": warmups,
        "phases": phases,
        "per_query": per_query_summary(
            header, pairs, allow_legacy_query_text),
    }


def csv_rows(summary: dict):
    for phase in PHASES:
        result = summary["phases"][phase]
        for series in ("v1", "v2", "paired_v2_over_v1"):
            stats = result[series]
            yield {
                "phase": phase,
                "unit": "us",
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
                "unit": "us",
                "previous_text": query["previous_text"] or "",
                "v1_median_us": (
                    f"{stats['v1_median_us']:.6f}"
                    if stats["v1_median_us"] is not None else "N/A"),
                "v2_median_us": (
                    f"{stats['v2_median_us']:.6f}"
                    if stats["v2_median_us"] is not None else "N/A"),
                "v2_over_v1": (
                    f"{stats['v2_over_v1']:.6f}"
                    if stats["v2_over_v1"] is not None else ""),
                "saving": (
                    f"{stats['saving']:.6f}"
                    if stats["saving"] is not None else ""),
            }


def print_per_query_table(summary: dict) -> None:
    print(
        "idx mode     text                 previous             hits "
        "phase   v1_us      v2_us  ratio saving")
    for row in per_query_csv_rows(summary):
        text = str(row["text"]).replace("\t", "\\t").replace("\n", "\\n")
        previous = str(row["previous_text"]).replace(
            "\t", "\\t").replace("\n", "\\n")
        if len(text) > 18:
            text = text[:17] + "…"
        if len(previous) > 18:
            previous = previous[:17] + "…"
        print(
            f"{row['index']:>3} {row['mode']:<8} {text:<20} {row['hits']:>4} "
            f"{previous:<20} {row['phase']:<7} {row['v1_median_us']:>9} "
            f"{row['v2_median_us']:>9} "
            f"{row['v2_over_v1']:>5} {row['saving']:>6}")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("report", nargs="?", default="-")
    parser.add_argument(
        "--format", choices=("json", "csv", "query-csv", "table"),
        default="json")
    parser.add_argument(
        "--allow-legacy-query-text", action="store_true",
        help="accept reports produced before per-query text was recorded")
    args = parser.parse_args(argv)
    try:
        with (sys.stdin if args.report == "-" else open(
                args.report, "r", encoding="utf-8")) as stream:
            header, samples, warmups = parse_report(stream)
        result = summarize(
            header, samples, warmups, args.allow_legacy_query_text)
        if args.format == "json":
            print(json.dumps(
                result, sort_keys=True, separators=(",", ":"), allow_nan=False))
        elif args.format == "csv":
            fields = (
                "phase", "unit", "series", "samples", "minimum", "median",
                "mean", "p95", "maximum",
            )
            writer = csv.DictWriter(sys.stdout, fields, lineterminator="\n")
            writer.writeheader()
            writer.writerows(csv_rows(result))
        elif args.format == "query-csv":
            fields = (
                "index", "mode", "text", "previous_text", "hits", "phase",
                "unit", "v1_median_us", "v2_median_us", "v2_over_v1",
                "saving",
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
