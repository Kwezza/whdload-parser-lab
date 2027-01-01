"""Cross-check full host pages and guest records against independent decoding."""

import argparse

if not __debug__:
    raise RuntimeError("Run verification without -O")
from hashlib import sha256
from pathlib import Path
from statistics import median
import subprocess

from catalogue_v2_verify import normalise
from preference_reference import inventory, profiles, select
from preference_guest import runs
from search_indexes import TERMS

selector = combined = retry = False
extra = ["ISHAR3", "AMBERMOON", "SOCCERKID", "ACEBALL", "1869"]
edits = ["-", "L", "next", "LO", "LOT", "LOTU", "LOTUS", "LOTU", "LOT"]


class Oracle:
    def __init__(self, path):
        d, groups = inventory(path)
        self.groups = groups
        self.names = [a["name"].decode("latin1") for a in d["archives"]]
        self.first = [t["first_variant"] for t in d["titles"]]
        self.spellings = [
            (normalise(t["raw"]), normalise(t["display"])) for t in d["titles"]
        ]
        self.wins = [select(groups, p) for p in profiles.values()]
        self.wins.append(dict.fromkeys(range(len(groups)), 65535))
        self.memo = {}

    def rows(self, p, term, mode=1):
        key = p, term, mode
        if key not in self.memo:
            q = b"" if term == "-" else normalise(term.encode())

            def match(s):
                return (s.startswith(q), q in s, s == q)[mode]

            self.memo[key] = [
                (i, j)
                for i, j in self.wins[p].items()
                if any(map(match, self.spellings[i]))
            ]
        return self.memo[key]


def reasons(oracle):
    if selector:
        from selector_reference import flags

        for profile in profiles.values():
            log = []
            select(oracle.groups, profile, log)
            for item in log:
                mask = 0
                for error in item["rejected"]:
                    mask |= flags[error]
                r = item["ranks"]
                rank = (
                    item["uncertain"] * 256
                    + r["L"] * 32
                    + r["V"] * 8
                    + r["C"] * 2
                    + r["E"]
                )
                yield (
                    f"WHY {item['id']} {mask} {0 if mask else rank} "
                    f"{int(item['assumed_english'])} {int(item['assumed_pal'])} "
                    f"{int(item['review'])}"
                )
        return
    flags = dict(
        chipset=1, cpu=2, chip=4, fast=4, total=4, NTSC=8, language=16, uncertain=16
    )
    for profile in profiles.values():
        log = []
        select(oracle.groups, profile, log)
        for item in log:
            mask = 0
            for reason in item["rejected"]:
                mask |= flags[reason]
            unknown, first, second, video, edition = item["rank"][:5]
            rank = (
                0
                if mask
                else unknown * 256 + first * 32 + second * 4 + video * 2 + edition
            )
            yield f"WHY {item['id']} {mask} {rank} {int(item['assumed_english'])}"


def host(path, exe):
    digest = sha256(path.read_bytes()).digest()
    oracle = Oracle(path)
    configs = [
        (0, 0, 0),
        (0, 4, 0),
        (1, 0, 0),
        (1, 1, 0),
        (1, 4, 0),
        (2, 4, 0),
        (3, 4, 0),
        (1, 4, 1),
        (2, 1, 1),
    ]
    if selector:
        configs += [(4, 4, 0), (3, 0, 0)]
    if combined:
        configs += [(5, 4, 0), (5, 0, 0)]
    for method, index, dense in configs:
        zero = selector and method in (3, 5) and index == 0
        for size in (1, 10, 20):
            args = [exe, path, str(method), str(index), str(dense), str(size)]
            if zero:
                args.append("0")
            proc = subprocess.run(args, stdout=subprocess.PIPE)
            if proc.returncode:
                raise ValueError((args, proc.stdout[-300:]))
            lines = iter(proc.stdout.decode("latin1").splitlines())
            explanations = reasons(oracle)
            p = 0
            changes = 0
            count = 0
            retries = []
            for line in lines:
                if line.startswith("CHANGE "):
                    p = int(line.split()[1])
                    changes += 1
                elif line.startswith("RETRY "):
                    p = int(line.split()[1])
                    retries.append(p)
                elif line.startswith("WHY "):
                    expected = next(explanations)
                    assert line == expected, (args, p, line, expected)
                elif line.startswith("Q "):
                    _, mode, term, total = line.split()
                    expected = oracle.rows(p, term, int(mode))
                    assert int(total) == len(expected), (
                        args,
                        p,
                        term,
                        total,
                        len(expected),
                    )
                    for i, j in expected:
                        actual = next(lines)
                        assert actual == f"R {i} {j}", (args, p, term, i, j, actual)
                    count += 1
                elif not line.startswith(("MEM ", "READY ", "CLOSE ", "DONE")):
                    raise ValueError(line)
            if method and not zero and len(oracle.first) > 1:
                assert retries == ([1, 0] if "debug" in str(exe) else [0])
            if (
                (index == 4 if selector else method == 3)
                and size == 20
                and "debug" in str(exe)
            ):
                assert next(explanations, None) is None
            assert changes == len(profiles) - 1 and count >= 65 and line == "DONE"
    assert sha256(path.read_bytes()).digest() == digest
    print(path.name, 3 * len(configs), "passes", flush=True)


def guest_sample(path, oracle, method, index, dense):
    lines = path.read_text(encoding="latin1").splitlines()
    assert lines[-1] == "DONE", path
    tag, *fields = lines[0].split()
    hz, opened, built, prepare, ready, payload, mapping, members, selected = map(
        int, fields
    )
    assert (
        tag == "READY"
        and hz > 0
        and selected == index
        and ready == opened + built + prepare
    )
    assert members == (len(oracle.wins[0]) if method > 0 else 0)
    assert mapping == 2 * members * dense
    assert payload <= {0: 0, 1: 16384, 4: 81920}[index]
    result = dict(hz=hz, bytes=payload, map=mapping)

    def record(prefix, values, labels):
        for value, label in zip(values, labels.split(), strict=True):
            result[prefix + label] = 1000 * int(value) / hz

    record("", [opened, built, prepare, ready], "open filter prepare ready")
    p = -1 if method < 0 else 0
    rows = []
    labels = TERMS + extra + edits
    switches = [] if p < 0 else [0, 1, 0, 2, 0, 3]
    if selector:
        labels += ["L", "L"]
        if combined or method in (1, 4):
            switches += [0, 4, 0, 5, 0, 6, 0, 7, 8, 9]
    if retry:
        switches = [7, 7, 0]
    seq = labels + ["ISHAR3"] * len(switches)
    seen, changes = 0, 0
    for line in lines[1:-1]:
        tag, *fields = line.split()
        if tag == "R":
            rows.append(tuple(map(int, fields[:2])))
        elif retry and tag == "RECOVER":
            p, ticks, n = map(int, fields)
            assert p == switches[changes] and seen == len(labels) + changes
            assert n == (len(oracle.wins[p]) if changes else 0)
            record(f"switch{changes}.", [ticks], "profile")
            changes += 1
        elif tag == "CHANGE":
            p, cold, reindex, n, size = map(int, fields)
            assert p == switches[changes] and seen == len(labels) + changes
            assert n == (len(oracle.wins[p]) if method else 0)
            record(f"switch{changes}.", [cold, reindex], "profile index")
            result[f"switch{changes}.bytes"] = size
            changes += 1
        elif tag == "Q":
            term, total, *times = fields[:7]
            assert term == seq[seen], (path, term, seen)
            expected = oracle.rows(p, "L" if term == "next" else term)
            offset = 20 if term == "next" else 0
            assert (
                len(expected) == int(total) and rows == expected[offset : offset + 20]
            ), (path, term, p, total, len(expected), rows[:3], expected[:3])
            name = "-"
            if rows:
                i, j = rows[0]
                name = oracle.names[oracle.first[i] if p < 0 else j]
            assert name == " ".join(fields[7:]), (path, term, name, fields[7:])
            # Pin the first two Games pages independently of the oracle.
            # vbcc -O2 previously returned an interior Facts pointer here.
            if combined and seen < 2:
                title, archive, filename = (
                    (1, 1, "1000Miglia_v1.2.lha"),
                    (22, 28, "7Colors_v1.1_0956.lha"),
                )[seen]
                assert rows[0] == (title, archive) and name == filename, path
            assert sum(map(int, times[:3])) <= int(times[3])
            record(f"q{seen}.", times, "count page winners flush inspect")
            rows = []
            seen += 1
        elif tag == "MEM":
            result.update(
                zip(("live", "peak", "largest", "alloc"), map(int, fields), strict=True)
            )
        elif tag == "CLOSE":
            peak, largest, live, errors = map(int, fields)
            assert not live and not errors
            result.update(finalpeak=peak, largest=largest)
        else:
            raise ValueError((path, line))
    assert not rows and seen == len(seq) and changes == len(switches)
    assert ("finalpeak" in result) == path.name.startswith("mem")
    result["fresh"] = sum(result[f"q{i}.count"] for i in range(len(TERMS)))
    return result


def guest(root, partial):
    from search_edits import GAMES
    import json

    assert sha256((root / "games").read_bytes()).hexdigest() == GAMES
    oracle = Oracle(root / "games")
    results = {}
    for name, args in runs.items():
        if partial and (
            not (root / name).exists()
            or not (root / name).read_bytes().rstrip().endswith(b"DONE")
        ):
            continue
        r = guest_sample(root / name, oracle, *args)
        results[name] = r
        print(
            name,
            *[
                round(r[k], 2)
                for k in ("open", "filter", "prepare", "ready", "fresh", "bytes", "map")
            ],
        )
    if partial:
        return
    assert (root / "done").stat().st_size
    assert len({v["hz"] for v in results.values()}) == 1
    (root / "results.json").write_text(json.dumps(results, indent=2))
    with (root / "summary.tsv").open("w") as f:
        print("cache", "metric", "n", "median", "min", "max", sep="\t", file=f)
        caches = () if "maps" in results else (3, 2) if selector else (1, 2)
        if retry:
            caches = ()
        for cache in ((3, 5) if combined else caches):
            data = [results[f"p{cache}{i}"] for i in range(6)]
            for metric in data[0]:
                values = [r[metric] for r in data]
                print(
                    cache,
                    metric,
                    len(values),
                    median(values),
                    min(values),
                    max(values),
                    sep="\t",
                    file=f,
                )
    with (root / "SHA256SUMS").open("w") as f:
        for path in sorted(root.iterdir()):
            if path.is_file() and path.name != "SHA256SUMS":
                print(
                    sha256(path.read_bytes()).hexdigest(), path.name, sep="  ", file=f
                )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("--host", type=Path)
    parser.add_argument("--partial", action="store_true")
    parser.add_argument("--selector", action="store_true")
    parser.add_argument("--probe", action="store_true")
    parser.add_argument("--combined", action="store_true")
    parser.add_argument("--retry", action="store_true")
    args = parser.parse_args()
    retry = args.retry
    combined = args.combined
    if args.selector or args.probe or combined or retry:
        selector = True
        from selector_reference import inventory, profiles, select
        from selector_guest import runs

        if retry:
            from selector_guest import retry_runs as runs
        elif combined:
            from selector_guest import combined_runs as runs
        elif args.probe:
            from selector_guest import probe_runs as runs
    if args.host:
        paths = sorted(args.root.glob("*.v2.cat"))
        if not paths:
            parser.error("No v2 packs in directory")
        for path in paths:
            host(path, args.host)
    else:
        guest(args.root, args.partial)
