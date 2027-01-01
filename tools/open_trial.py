"""Stage or validate the 5E.1G.1 paired ordinary-open campaign."""

import argparse
import hashlib
from pathlib import Path
import shutil
from statistics import median

ORDER = ("po", "op", "po", "op")
PHASES = (
    "public file header directory allocation read prefixes titles aliases "
    "variants archives dictionary definitions extensions facts exceptions "
    "validation close release"
).split()


def stage(root, probe=False):
    """Use a fresh PC: directory. Never replace an earlier campaign."""
    root.mkdir()
    shutil.copyfile(root.parent / "Games.v2.cat", root / "games")
    lines = ["FailAt 10", "Stack 65536",
             "CD PC:Programming/whdload-catalogue/" + root.as_posix()]
    if probe:
        shutil.copyfile("build/amiga/release/calls", root / "calls")
        lines.extend(["calls >result games verify", "Echo >complete DONE"])
        (root / "run").write_bytes(("\n".join(lines) + "\n").encode())
        return
    for mode, prefix in (("release", "r"), ("profile", "m")):
        for name in ("plain", "observed"):
            shutil.copyfile(Path("build/amiga") / mode / name,
                            root / (prefix + name[0]))
    lines.append("Avail >before")
    for i, order in enumerate(ORDER):
        for key in order:
            lines.append(f"r{key} >{key}{i} games")
    lines.extend(["mp >pm games", "mo >om games", "Avail >after",
                  "Echo >complete DONE"])
    (root / "run").write_bytes(("\n".join(lines) + "\n").encode())


def require(ok, path):
    if not ok:
        raise ValueError(f"Incomplete or inconsistent open trial in {path}")


def samples(path):
    """Validate both opens and partition inclusive ticks without double counting."""
    rows = iter(path.read_text().splitlines())
    result = []
    for index in range(2):
        tag, number, hz, ticks, titles = next(rows).split()
        require((tag, number, titles) == ("OPEN", str(index), "2904"), path)
        values = {"total": int(ticks)}
        if path.name.startswith("o"):
            require(next(rows).split() == ["IO", "88", "325072", "13"], path)
            tag, *data = next(rows).split()
            require(tag == "PHASE" and len(data) == len(PHASES), path)
            values.update(zip(PHASES, map(int, data)))
            for parent, children in (
                ("total", "public"),
                ("public", "file header directory allocation read validation close"),
                ("validation", "prefixes titles variants dictionary definitions extensions"),
                ("titles", "exceptions"), ("variants", "archives"),
                ("extensions", "facts"),
            ):
                gap = values[parent] - sum(values[k] for k in children.split())
                require(gap >= 0, path)
                values[parent + "_gap"] = gap
        if path.name.endswith("m"):
            tag, peak, largest, live, errors = next(rows).split()
            require((tag, largest, live, errors) == ("MEM", "94242", "0", "0"), path)
            print(path.name, index, "peak", peak)
        result.append({k: v * 1000 / int(hz) for k, v in values.items()})
    require(list(rows) == ["DONE"], path)
    return result


def probe_report(root):
    """Report call totals separately from instrumented phase pairs."""
    path = root / "result"
    rows = iter(path.read_text().splitlines())
    clock, cost = next(rows).split()
    require(clock == "CLOCK1001", path)
    for index in range(2):
        tag, number, hz, total, titles = next(rows).split()
        require((tag, number, titles) == ("OPEN", str(index), "2904"), path)
        scale = 1000 / int(hz)
        require(next(rows).split() == ["IO", "88", "325072", "13"], path)
        require(next(rows).startswith("PHASE "), path)
        tag, reads, read, seeks, seek, allocations, alloc = next(rows).split()
        require((tag, reads, seeks, allocations) == ("CALLS", "88", "13", "15"), path)
        print("pass", index, "total/read/seek/allocate ms",
              *(round(int(n) * scale, 3) for n in (total, read, seek, alloc)))
    tag, ticks = next(rows).split()
    require(tag == "VERIFY" and list(rows) == ["DONE"], path)
    print("full verify ms", int(ticks) * scale, "clock us", int(cost) * scale * 1000 / 1001)


def report(root, probe=False):
    require((root / "complete").read_text().strip() == "DONE", root)
    require((root / "games").read_bytes() ==
            (root.parent / "Games.v2.cat").read_bytes(), root)
    if probe:
        probe_report(root)
    else:
        paired_report(root)
    manifest = root / "SHA256SUMS"
    hashes = "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n"
                     for p in sorted(root.iterdir()) if p != manifest)
    if manifest.exists():
        require(manifest.read_text() == hashes, manifest)
    else:
        manifest.write_bytes(hashes.encode())


def paired_report(root):
    pairs = [{k: samples(root / f"{k}{i}") for k in order}
             for i, order in enumerate(ORDER)]
    for key in "po":
        samples(root / (key + "m"))
    print("pass metric n min median max (ms)")
    for index in range(2):
        rows = []
        for pair in pairs:
            row = pair["o"][index].copy()
            row["plain"] = pair["p"][index]["total"]
            row["delta"] = row["total"] - row["plain"]
            rows.append(row)
        for key in rows[0]:
            values = [r[key] for r in rows]
            print(index, key, len(values), f"{min(values):.3f}",
                  f"{median(values):.3f}", f"{max(values):.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--stage", action="store_true")
    parser.add_argument("--probe", action="store_true")
    args = parser.parse_args()
    (stage if args.stage else report)(args.root, args.probe)
