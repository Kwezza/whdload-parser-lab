"""Check the Games Stage 5E.1 replay and reduce guest ticks to milliseconds."""
import argparse
import json
import subprocess
from pathlib import Path
from statistics import median

from summarize_browse_benchmark import milliseconds

ROOT = Path(__file__).resolve().parents[1]


def replay():
    """Reset to Starts between repeats, keeping one resident catalogue."""
    fixture = ROOT / "tests/fixtures/catalogue_browse_replay.txt"
    lines = fixture.read_bytes().splitlines()
    lines = lines[:lines.index(b"pack Demos")]
    lines.insert(7, b"next")
    return b"\n".join((lines + [b"mode starts"]) * 3 + [b"quit", b""])


def reduce_cost(path):
    lines = path.read_text().splitlines()
    label, frequency = lines[0].split()
    if label != "frequency" or int(frequency) <= 0 or lines[-1] != "PASS":
        raise ValueError("invalid or incomplete cost log")
    fields = [line.split() for line in lines[1:-1]]
    names = ["decode", "capacity", "fold_copy"] + [
        "count", "match_views", "packed_trial", "decode"] * 3
    if [row[0] for row in fields] != names:
        raise ValueError("missing or misplaced pass")
    results = {}
    for name, ticks, value in fields:
        if name == "capacity":
            results["capacity_bytes"] = int(ticks)
            results["aliases"] = int(value)
            continue
        if name == "fold_copy":
            results["used_bytes"] = int(value)
        elif int(value) != (2904 if name == "decode" else 3):
            raise ValueError("unexpected Games title or Lotus hit count")
        if not 0 <= int(ticks) < 2**32:
            raise ValueError("invalid tick count")
        results.setdefault(name, []).append(int(ticks) * 1000 / int(frequency))
    return results


def browser(directory, name, strategy, payload, expected):
    if (directory / (name + "out")).read_bytes() != expected:
        raise ValueError(name + " transcript differs")
    rows = [json.loads(line) for line in
            (directory / (name + "time")).read_bytes().splitlines()]
    header, storage = rows[:2]
    if (header["format"] != "v2" or header["cache"] != payload or
            storage["selected"] != strategy or storage["payload"] != payload):
        raise ValueError("wrong cache")
    times = {}
    for i, row in enumerate(rows[2:], 1):
        if row["sequence"] != i or row["frequency"] != header["frequency"]:
            raise ValueError("invalid sequence or clock")
        times.setdefault(row["name"], []).append(milliseconds(row))
    if (rows[-1]["name"] != "close" or len(times["query"]) != 39 or
            len(times["page_indices"]) != 46 or len(times["edit_to_flush"]) != 39):
        raise ValueError("incomplete browser replay")
    # The initial page, clear/next and restart produce extra page records.
    return {
        "count": times["query"][8::13],
        "indices": times["page_indices"][10::15],
        "output": times["page_output"][10::15],
        "through_flush": times["edit_to_flush"][8::13],
        "typing": [sum(times["query"][i:i+5]) for i in (0, 13, 26)],
        "clear": times["edit_to_flush"][6::13],
        "starts_lotus": times["edit_to_flush"][7::13],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--write-replay", action="store_true")
    args = parser.parse_args()
    d = args.directory
    if args.write_replay:
        with (d / "repeat").open("xb") as stream:
            stream.write(replay())
        return
    if (d / "repeat").read_bytes() != replay():
        raise ValueError("unexpected script")
    expected = subprocess.check_output([
        ROOT / "build/host/release/catalogue_browse.exe", "--v2",
        d / "Games.v2.cat"], input=replay()).replace(b"\r\n", b"\n")
    if b"ERROR " in expected:
        raise ValueError("host replay failed")
    for key, results in [("diagnostic", reduce_cost(d / "phases"))] + [
            (name, browser(d, name, strategy, payload, expected))
            for name, strategy, payload in
            [("disabled", 1, 0), ("page", 2, 80), ("packed", 3, 5808)]]:
        print(key)
        for name, values in results.items():
            if isinstance(values, list):
                print(name, "ms (min/median/max)",
                      *(round(f(values), 3) for f in (min, median, max)))
            else:
                print(name, values)


if __name__ == "__main__":
    main()
