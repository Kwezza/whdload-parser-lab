#!/usr/bin/env python3
"""Validate and summarize paired catalogue_browse client reports."""
from pathlib import Path
import argparse
import json
import statistics


def ticks(record):
    high = int(record["ticks_hi"])
    low = int(record["ticks_lo"])
    if high < 0 or low < 0 or high >= 2**32 or low >= 2**32:
        raise ValueError("invalid tick word")
    return (high << 32) | low


def milliseconds(record):
    frequency = int(record["frequency"])
    operations = int(record["operations"])
    if frequency <= 0 or operations <= 0:
        raise ValueError("invalid frequency or operations")
    return ticks(record) * 1000.0 / frequency / operations


def load(path):
    header = None
    samples = []
    warmups = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line:
            continue
        record = json.loads(line)
        kind = record.get("type")
        if kind == "header":
            if header is not None:
                raise ValueError(f"line {number}: duplicate header")
            header = record
        elif kind == "sample":
            samples.append(record)
        elif kind == "warmup":
            warmups.append(record)
        else:
            raise ValueError(f"line {number}: unknown record {kind!r}")
    if header is None:
        raise ValueError("missing header")
    expected = int(header["pairs"]) * 2
    if len(samples) != expected:
        raise ValueError(f"expected {expected} samples, got {len(samples)}")
    expected_warmup = int(header["warmup"]) * 2
    if len(warmups) != expected_warmup:
        raise ValueError(
            f"expected {expected_warmup} warmups, got {len(warmups)}")
    return header, samples, warmups


def paired(samples, pairs):
    if pairs != 6:
        raise ValueError("expected six pairs")
    groups = {}
    for sample in samples:
        pair = int(sample["pair"])
        form = sample["format"]
        if form not in ("v1", "v2"):
            raise ValueError("invalid format")
        group = groups.setdefault(pair, {})
        if form in group:
            raise ValueError(f"pair {pair} duplicates {form}")
        group[form] = sample
    if set(groups) != set(range(1, pairs + 1)):
        raise ValueError("pair identifiers are incomplete")
    rows = []
    for pair, group in sorted(groups.items()):
        if set(group) != {"v1", "v2"}:
            raise ValueError(f"pair {pair} is incomplete")
        expected_order = "AB" if pair & 1 else "BA"
        if group["v1"]["order"] != expected_order or \
                group["v2"]["order"] != expected_order:
            raise ValueError(f"pair {pair} order is not alternating")
        for form in ("v1", "v2"):
            if group[form]["trial"] != expected_order.index("A" if form == "v1" else "B"):
                raise ValueError("wrong trial order")
            if group[form]["identity"] != groups[1]["v1"]["identity"]:
                raise ValueError("session output changed")
        if group["v1"]["identity"] != group["v2"]["identity"]:
            raise ValueError(f"pair {pair} semantic identity differs")
        if group["v1"]["identity"].get("errors"):
            raise ValueError(f"pair {pair} contains client errors")
        rows.append(group)
    return rows


def records(sample):
    result = [
        row for row in sample["records"] if row.get("type") == "operation"]
    frequencies = {int(row["frequency"]) for row in result}
    if len(frequencies) != 1:
        raise ValueError("operation frequency changes within sample")
    return result


def operation_values(sample, name):
    return [
        milliseconds(row) for row in records(sample) if row["name"] == name]


def summary(path):
    header, samples, warmups = load(path)
    rows = paired(samples, int(header["pairs"]))
    layout = [row["name"] for row in records(samples[0])]
    if layout.count("query") != len(header["query_labels"]):
        raise ValueError("unexpected query count")
    for sample in samples:
        if [row["name"] for row in records(sample)] != layout:
            raise ValueError("operation order differs")
    names = sorted({
        row["name"] for sample in samples for row in records(sample)
    })
    operations = {}
    for name in names:
        values = {
            form: [value for pair in rows
                   for value in operation_values(pair[form], name)]
            for form in ("v1", "v2")
        }
        if not values["v1"] or not values["v2"]:
            raise ValueError(f"operation {name!r} lacks paired values")
        if len(values["v1"]) != len(values["v2"]):
            raise ValueError(f"operation {name!r} has unbalanced values")
        ratios = [
            right / left if left else (1.0 if right == 0 else None)
            for left, right in zip(values["v1"], values["v2"])
            if left or right
        ]
        available_ratios = [ratio for ratio in ratios if ratio is not None]
        operations[name] = {
            "samples_v1": len(values["v1"]),
            "samples_v2": len(values["v2"]),
            "v1_min_ms": min(values["v1"]),
            "v1_median_ms": statistics.median(values["v1"]),
            "v1_max_ms": max(values["v1"]),
            "v2_min_ms": min(values["v2"]),
            "v2_median_ms": statistics.median(values["v2"]),
            "v2_max_ms": max(values["v2"]),
            "v2_over_v1": (
                statistics.median(available_ratios)
                if available_ratios else None),
        }
    query_edits = []
    for query_index, label in enumerate(header.get("query_labels", [])):
        values = {"v1": [], "v2": []}
        for pair in rows:
            for form in ("v1", "v2"):
                current = operation_values(pair[form], "query")
                if len(current) <= query_index:
                    raise ValueError(
                        f"{form} pair {pair[form]['pair']} lacks "
                        f"query edit {query_index}")
                values[form].append(current[query_index])
        ratios = [b / a for a, b in zip(values["v1"], values["v2"]) if a]
        query_edits.append({
            "index": query_index, "label": label,
            "v1_median_ms": statistics.median(values["v1"]),
            "v2_median_ms": statistics.median(values["v2"]),
            "v2_over_v1": statistics.median(ratios) if ratios else None,
        })
    memory = {}
    for form in ("v1", "v2"):
        by_phase = {}
        for phase in ("resident", "after_close"):
            found = [
                record for pair in rows for record in pair[form]["records"]
                if record.get("type") == "memory" and
                record.get("phase") == phase
            ]
            if found:
                by_phase[phase] = {
                    key: [int(row[key]) for row in found]
                    for key in (
                        "live_blocks", "live_bytes", "peak_bytes",
                        "largest_request", "allocations", "failures")
                }
        if by_phase:
            memory[form] = by_phase
    storage = [
        record for pair in rows for record in pair["v2"]["records"]
        if record.get("type") == "storage"
    ]
    return {
        "header": header,
        "pairs": len(rows),
        "warmups": len(warmups),
        "operations": operations,
        "query_edits": query_edits,
        "external_session_ms": {
            form: {
                "median": statistics.median(
                    [float(pair[form]["external_session_ms"])
                     for pair in rows]),
                "minimum": min(
                    float(pair[form]["external_session_ms"])
                    for pair in rows),
                "maximum": max(
                    float(pair[form]["external_session_ms"])
                    for pair in rows),
            } for form in ("v1", "v2")
        },
        "memory": memory,
        "storage": storage,
        "identity": rows[0]["v1"]["identity"],
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("report", type=Path)
    parser.add_argument("--output", type=Path)
    arguments = parser.parse_args()
    text = json.dumps(summary(arguments.report), indent=2, sort_keys=True)
    if arguments.output:
        arguments.output.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)


if __name__ == "__main__":
    main()
