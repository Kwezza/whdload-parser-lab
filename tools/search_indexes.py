"""Stage or validate opt-in v2 Contains index experiments on the Games pack."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
from statistics import median

if __package__:
    from .search_edits import events, GAMES, check
else:
    from search_edits import events, GAMES, check

BUDGET = {"none": 0, "chars": 16384, "pairs": 65536, "text": 65536, "both": 81920}
TERMS = "L LO LOT LOTU LOTUS E ER THE IK+ & 4THANDINCHES KOLUMBUS MANSION ABABA ZZZZZZ NOHIT999".split()
TOTALS = [1332, 144, 10, 3, 3, 2052, 779, 170, 1, 104, 1, 1, 1, 0, 0, 0]
TYPE = ["clear", "query L", "next", "query LO", "query LOT", "query LOTU",
        "query LOTUS", "inspect 1", "query LOTU", "query LOT"]
COUNTS = [2904, 1332, 144, 10, 3, 3, 3, 10]
BROAD = ["mode contains"] + [cmd for t in TERMS for cmd in ("clear", "query " + t)] + TYPE + ["quit"]
REPEAT = ["mode contains"] + TYPE * 3 + ["quit"]
ORDER = ["none", "both", "both", "none"]


def stage(directory, guest):
    check(re.fullmatch(r"PC:[a-zA-Z0-9_./-]+", guest) and ".." not in guest,
          "expected a simple PC: path")
    directory.mkdir()

    def write(name, lines):
        (directory / name).write_bytes(("\n".join(lines) + "\n").encode())

    def run(exe, replay, kind, tag):
        flags = f" --index {kind} --index-budget {BUDGET[kind]}" if BUDGET[kind] else ""
        return (f"{exe} <{replay} >o{tag} --v2 --cache 80 --cache-policy page"
                f"{flags} --timing-file t{tag} Games.v2.cat")

    def script(name, lines):
        write("run" + name, ["FailAt 10", "Stack 65536", "CD " + guest, "Avail >mem" + name]
              + lines + ["Avail >done" + name])

    write("terms", BROAD)
    write("repeat", REPEAT)
    script("broad", [run("before", "terms", "none", "base")]
           + [run("br", "terms", k, "f" + k) for k in BUDGET])
    script("repeat", [run("br" if k == "both" else "before", "repeat", k, "r" + str(i))
                      for i, k in enumerate(ORDER)]
           + [run("pr", "terms", "both", "memory")])


def sample(directory, tag, kind, commands, reference):
    values = events(directory, tag, 80, commands, reference)
    rows = list(map(json.loads, (directory / ("t" + tag)).read_bytes().splitlines()))
    indexes = [r for r in rows if r["type"] == "index"]
    prep = [r for r in rows if r.get("name") == "index_prepare"]
    check(len(indexes) == len(prep) == int(kind != "none"), tag)
    if indexes:
        row, timer = indexes[0], prep[0]
        check(row["requested"] == row["selected"] == list(BUDGET).index(kind)
              and not row["fallback"] and 0 < row["bytes"] <= row["ceiling"] == BUDGET[kind], tag)
        setup = 1000 * ((timer["ticks_hi"] << 32) + timer["ticks_lo"]) / timer["frequency"]
        print(tag, row["bytes"], "bytes, preparation ms", round(setup, 1))
    return values


def verify(directory, repeated):
    check(sha256((directory / "Games.v2.cat").read_bytes()).hexdigest() == GAMES, "wrong Games")
    reference = (directory / ("or0" if repeated else "obase")).read_bytes()
    expected = COUNTS * 3 if repeated else [n for t in TOTALS for n in (2904, t)] + COUNTS
    check([int(l.split()[1]) for l in reference.splitlines() if l.startswith(b"MATCHES ")]
          == [2904] + expected and b"ERROR" not in reference, "control mismatch")
    if not repeated:
        for tag, kind in [("base", "none")] + [("f" + k, k) for k in BUDGET]:
            data = sample(directory, tag, kind, BROAD, reference)
            counts = [v for key, v in data.items() if key.endswith(" count")][2:33:2]
            print(tag, "ready ms", round(data["open"]), "fresh ms", round(sum(counts)),
                  dict(zip(TERMS, map(round, counts))))
        return
    sample(directory, "memory", "both", BROAD, (directory / "obase").read_bytes())
    for kind in ("none", "both"):
        runs = [sample(directory, "r" + str(i), k, REPEAT, reference)
                for i, k in enumerate(ORDER) if kind == k]
        for j, cmd in enumerate(TYPE, 2):
            if cmd == "inspect 1":
                continue
            for metric in (["indices"] if cmd == "next" else ["count", "flush"]):
                times = [r[f"{j + n * len(TYPE):02} {cmd} {metric}"] for r in runs for n in range(3)]
                print(kind, j, cmd, metric, *(round(f(times), 1) for f in (min, median, max)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--stage", metavar="GUEST")
    parser.add_argument("--repeat", action="store_true")
    args = parser.parse_args()
    if args.stage:
        stage(args.directory, args.stage)
    else:
        verify(args.directory, args.repeat)
