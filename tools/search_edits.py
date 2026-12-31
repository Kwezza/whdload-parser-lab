"""Stage or verify Stage 5E.1D browser replays. No guest operations."""
import argparse
from collections import defaultdict
from hashlib import sha256
import json
import re
from pathlib import Path
from statistics import median

if __package__:
    from .search_pairs import GAMES, check
else:
    from search_pairs import GAMES, check

POLICIES = {"page": 80, "disabled": 0, "bitmap": 363, "packed": 5808}
EDIT = (
    "query L", "next", "next", "restart", "query LO", "query LOT",
    "query LOTU", "query LOTUS", "query LOTU", "mode exact", "query Lotus",
    "clear", "mode contains", "query L", "next", "next", "next", "restart",
    "query l-", "query LO", "query LOT", "query LOTU", "query LOTUS",
    "inspect 1", "query Lo-tus", "query LOTU", "query LOT", "query LO",
    "query NOHIT999", "query NOHIT9999", "clear", "quit",
)
TYPE = (
    "query L", "query LO", "clear", "mode contains", "query L", "next",
    "next", "query l-", "query LO", "query LOT", "query LOTU", "query LOTUS",
    "query LOTU", "query LOT", "quit",
)
TYPE_TOTALS = [113, 24, 2904, 2904, 1332, 1332, 144, 10, 3, 3, 3, 10]
EDIT_TOTALS = [113, 24, 5, 3, 3, 3, 0, 1, 2904, 2904, 1332, 1332, 144, 10,
               3, 3, 3, 3, 10, 144, 0, 0, 2904]


def schedule():
    for i in range(7):
        for exe in (("client", "before") if i % 2 else ("before", "client")):
            yield exe, exe + str(i), "page", "type"


def stage(directory, guest):
    """Write LF scripts only into a new directory."""
    check(re.fullmatch(r"PC:[a-zA-Z0-9_./-]+", guest) and ".." not in guest,
          "expected a simple PC: path without spaces")
    directory.mkdir()

    def write(name, lines):
        (directory / name).write_bytes(("\n".join(lines) + "\n").encode())

    def script(tag, runs):
        lines = ["FailAt 10", "Stack 65536", "CD " + guest, "Avail >mem" + tag]
        for exe, suffix, policy, replay in runs:
            lines.append(f"{exe} <{replay} >o{suffix} --v2 --cache "
                         f"{POLICIES[policy]} --cache-policy {policy} "
                         f"--timing-file t{suffix} Games.v2.cat")
        write("run" + tag, lines + ["Avail >done" + tag])

    write("edit", list(EDIT))
    write("type", list(TYPE))
    script("before", [("before", "before" + p, p, "edit") for p in POLICIES])
    script("policy", [("client", "client" + p, p, "edit") for p in POLICIES]
           + [("tracked", "memory", "page", "edit")])
    script("paired", schedule())


def events(directory, tag, payload, commands, reference):
    """Check complete visible output, then associate timing rows with commands."""
    out = (directory / ("o" + tag)).read_bytes()
    check(out == reference, tag + " browser output mismatch")
    header, *data = map(
        json.loads, (directory / ("t" + tag)).read_text().splitlines())
    storage, = (r for r in data if r["type"] == "storage")
    check(header["stack_upper"] - header["stack_lower"] == 65536
          and header["frequency"] > 0
          and header["page_size"] == 20 and header["format"] == "v2"
          and storage["payload"] == storage["ceiling"] == payload
          and storage["requested"] == storage["selected"]
          == {0: 1, 80: 2, 5808: 3, 363: 4}[payload]
          and storage["fallback"] == (1 if payload == 0 else 0), tag)
    rows = [r for r in data if r["type"] == "operation"]
    check(rows[-1]["name"] == "close", tag + " incomplete")
    times = defaultdict(list)
    for index, row in enumerate(rows, 1):
        check(row["frequency"] == header["frequency"] and row["sequence"] == index
              and row["operations"] == 1, tag + " invalid timing")
        ticks = (row["ticks_hi"] << 32) + row["ticks_lo"]
        times[row["name"]].append(1000 * ticks / row["frequency"])
    if tag == "memory":
        resident, closed = (r for r in data if r["type"] == "memory")
        check(closed["phase"] == "after_close" and not closed["live_blocks"]
              and not closed["live_bytes"] and not closed["failures"]
              and closed["allocations"] == resident["allocations"], tag)
        print(resident, closed)
    edits = sum(c.startswith(("query ", "mode ", "clear")) for c in commands)
    pages = edits + commands.count("next") + commands.count("restart") + 1
    check(len(times["query"]) == len(times["edit_to_flush"]) == edits and
          len(times["page_indices"]) == pages and len(times["ready"]) == 1,
          tag + " incomplete events")
    results = {"open": times["ready"].pop(0)}
    times["page_indices"].pop(0)
    for number, command in enumerate(commands, 1):
        if command in ("quit", "inspect 1"):
            continue
        key = f"{number:02} {command}"
        results[key + " indices"] = times["page_indices"].pop(0)
        if command not in ("next", "restart"):
            results[key + " count"] = times["query"].pop(0)
            results[key + " flush"] = times["edit_to_flush"].pop(0)
    return results


def verify(directory, paired):
    check(sha256((directory / "Games.v2.cat").read_bytes()).hexdigest()
          == GAMES, "unexpected Games catalogue")
    base = "obefore0" if paired else "obeforepage"
    reference = (directory / base).read_bytes()
    totals = [int(line.split()[1]) for line in reference.splitlines()
              if line.startswith(b"MATCHES ")]
    check(totals == (TYPE_TOTALS if paired else EDIT_TOTALS)
          and b"ERROR" not in reference, "bad baseline")
    if not paired:
        check([l for l in reference.splitlines() if l.startswith(b"VAR ")] ==
              [b"VAR 2122 Lotus_v1.1_0774.lha", b"VAR 2123 Lotus_v1.1_CD32.lha"],
              "inspection mismatch")
        events(directory, "memory", 80, EDIT, reference)
        for policy, size in POLICIES.items():
            print(policy, "before / after (ms)")
            old, new = (events(directory, exe + policy, size, EDIT, reference)
                        for exe in ("before", "client"))
            for key in old:
                print(f"{key:30} {old[key]:.2f} / {new[key]:.2f}")
        return
    samples = defaultdict(lambda: defaultdict(list))
    for exe, tag, _, _ in schedule():
        values = events(directory, tag, 80, TYPE, reference)
        if not tag.endswith("0"):
            values["sum of edit flush intervals"] = sum(
                value for key, value in values.items() if key.endswith(" flush"))
            for key, value in values.items():
                samples[key][exe].append(value)
    print("before / after in ms, median [minimum, maximum]")
    for key, builds in samples.items():
        line = []
        for exe in ("before", "client"):
            values = builds[exe]
            check(len(values) == 6, key)
            line.append(f"{median(values):.2f} [{min(values):.2f}, {max(values):.2f}]")
        print(f"{key:30} " + " / ".join(line))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--stage", metavar="GUEST_PATH")
    group.add_argument("--paired", action="store_true")
    args = parser.parse_args()
    if args.stage:
        stage(args.directory, args.stage)
    else:
        verify(args.directory, args.paired)
