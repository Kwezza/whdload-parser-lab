"""Validate and report WinUAE Games search pairs. Input files are read-only."""
from collections import defaultdict
import hashlib
import json
from pathlib import Path
from statistics import median
import sys

GAMES = "3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301"
PAIRS = (("LOTUS", 0, 2), ("LO", 2, 5), ("LOT", 2, 4),
         ("LOTUS", 2, 3), ("L", 2, 3), ("LO", 2, 3))
TOTAL = {"LOTUS": 3, "LOT": 10, "LO": 144, "L": 1332}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def counts(lines):
    """Validate rounds and low EClock words before dropping warmups."""
    header, *rows, result = lines
    label, frequency = header.split()
    hz = int(frequency)
    check(label == "frequency" and hz > 0 and result == "PASS", "invalid run")
    check(len(rows) in (42, 84), "incomplete pairs")
    samples = defaultdict(list)
    for index, line in enumerate(rows):
        group, within = divmod(index, 14)
        term, a, b = PAIRS[group]
        expected_round, side = divmod(within, 2)
        key, run, trial, start, end, total = line.split()
        expected_trial = (a, b)[(expected_round + side) % 2]
        check((key, int(run), int(trial), int(total)) ==
              (term, expected_round, expected_trial, TOTAL[term]), line)
        first, last = int(start), int(end)
        check(0 <= first < 2**32 and 0 <= last < 2**32, line)
        if expected_round:
            ticks = (last - first) % 2**32
            samples[f"{term} {a}/{b} trial {trial}"].append(ticks * 1000 / hz)
    return samples


def browser(directory):
    """Check complete browser responses and measure each edit through flush."""
    reference = (directory / "opc0").read_bytes()
    totals = [int(line.split()[1]) for line in reference.splitlines()
              if line.startswith(b"MATCHES ")]
    check(totals == [2904, 3, 2904, 1332, 2904, 144], "unexpected replay")
    samples = defaultdict(list)
    for run in range(7):
        for exe in ("pc", "asm"):
            tag = exe + str(run)
            check((directory / ("o" + tag)).read_bytes() == reference, tag)
            header, storage, *rows = map(
                json.loads, (directory / ("t" + tag)).read_text().splitlines())
            hz = header["frequency"]
            check(header["stack_upper"] - header["stack_lower"] == 65536
                  and header["page_size"] == 20 and storage["payload"] == 80
                  and storage["fallback"] == 0 and rows[-1]["name"] == "close",
                  tag)
            events = defaultdict(list)
            for index, row in enumerate(rows, 1):
                check(row["sequence"] == index and row["frequency"] == hz
                      and row["operations"] == 1, tag)
                ticks = (row["ticks_hi"] << 32) + row["ticks_lo"]
                events[row["name"]].append(ticks * 1000 / hz)
            check(len(events["ready"]) == 1, tag)
            if run:
                samples[f"{exe} ready"].append(events["ready"][0])
            for name in ("query", "edit_to_flush", "page_indices"):
                values = events[name]
                if name == "page_indices":
                    values = values[1:]  # initial browse
                check(len(values) == 6, tag)
                if run:
                    for term, ms in zip(("LOTUS", "L", "LO"), values[1::2]):
                        samples[f"{exe} {name} {term}"].append(ms)
    return samples


def main(directory):
    check(hashlib.sha256((directory / "Games.v2.cat").read_bytes()).hexdigest()
          == GAMES, "unexpected Games image")
    samples = counts((directory / "rows").read_text().splitlines())
    if (directory / "opc0").exists():
        samples.update(browser(directory))
    print("Milliseconds, six samples each, median [minimum, maximum]")
    for key, values in samples.items():
        check(len(values) == 6, key)
        print(f"{key:25} {median(values):.2f} "
              f"[{min(values):.2f}, {max(values):.2f}]")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
