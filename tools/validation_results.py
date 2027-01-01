"""Check 5E.1G.1A Games output against the qualified method 3 transcript."""
from hashlib import sha256
from pathlib import Path
from statistics import median

root = Path("build/e1g1a")
files = ["run", "games", "complete"]


def rows(name):
    """Require a successful reader or selector exit before accepting timings."""
    lines = (root / name).read_text(encoding="latin1").splitlines()
    assert lines[-1] == "DONE", name
    files.append(name)
    return [line.split(" ") for line in lines[:-1]]


def results(lines):
    """Retain all untimed fields, including exact archive names and ordinals."""
    keep = []
    for r in lines:
        if r[0] == "READY":
            keep.append(r[:2] + r[6:])
        elif r[0] == "CHANGE":
            keep.append(r[:2] + r[4:])
        elif r[0] == "Q":
            keep.append(r[:3] + r[8:])
        elif r[0] == "R":
            keep.append(r)
        else:
            assert r[0] in ("MEM", "CLOSE"), r
    return keep


def report(label, samples):
    """Show raw seconds, median and full range."""
    print(label, [round(x, 4) for x in samples],
          "median %.4f range %.4f..%.4f" % (median(samples), min(samples), max(samples)))


assert (root / "complete").read_text().strip() == "DONE"
assert (root / "games").read_bytes() == (root / "Games.v2.cat").read_bytes()
reference = results(rows("../e1f3/pairs/p30"))
assert sum(r[0] == "Q" for r in reference) == 48
for line in (root / "run").read_text().splitlines():
    if " games" in line:
        files.append(line.split()[0])
for group, size in (("p", 4), ("x", 2), ("f", 4), ("mp", 1), ("mf", 1)):
    launches = []
    for i in range(size):
        data = rows(group + (str(i) if size > 1 else ""))
        if size == 1:
            assert data[1::2] == [["MEM", "330883", "94242", "0", "0"]] * 2
            data = data[::2]
        assert len(data) == 2
        for j, r in enumerate(data):
            assert r[:3] == ["OPEN", str(j), "709379"] and r[4:] == ["2904"]
        launches.append([int(r[3]) / int(r[2]) for r in data])
    for label, samples in zip(("first", "repeat"), zip(*launches)):
        report(group + " " + label, samples)
for group in ("s", "q", "ms", "mq"):
    launches = []
    for suffix in (("",) if group.startswith("m") else ("0", "1")):
        data = rows(group + suffix)
        assert results(data) == reference
        if not suffix:
            assert data[-1] == ["CLOSE", "418904", "94242", "0", "0"]
        launches.append([int(t) / int(data[0][1]) for t in data[0][2:6]])
    for label, samples in zip(("open", "evaluate", "index", "ready"), zip(*launches)):
        report(group + " " + label, samples)
manifest = root / "SHA256SUMS"
hashes = "".join(sha256((root / name).read_bytes()).hexdigest() + "  " + name + "\n"
                 for name in sorted(set(files)))
if manifest.exists():
    assert manifest.read_text() == hashes
else:
    manifest.write_text(hashes)
