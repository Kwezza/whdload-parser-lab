"""Check the two Games pairs and tracked runs, preserving raw evidence."""
from hashlib import sha256
from statistics import median
from side_trial import root, results

assert (root / "complete").read_text().strip() == "DONE"
assert (root / "games").read_bytes() == (root / "Games.v2.cat").read_bytes()
ref = results((root / "debug/Games.v2/base").read_bytes())
files = "run games side selector restore mselector mrestore complete".split()
for name in "b0 r0 r1 b1 mb mr".split():
    data = (root / name).read_bytes()
    assert results(data) == ref, name
    lines = data.splitlines()
    if "r" in name:
        assert lines[0].startswith(b"SIDE 1 ")
    ready = next(row for row in lines if row.startswith(b"READY "))
    hz, *times = map(int, ready.split()[1:])
    assert times[4] == 79816 and times[-1] == 4
    print(name, "open evaluation index READY", [round(t / hz, 4) for t in times[:4]])
    # Match the first 21 fresh counts, excluding editing and profile changes.
    counts = [1000 * int(row.split()[3]) / hz for row in lines if row.startswith(b"Q ")]
    assert len(counts) == 48
    fresh = counts[:21]
    print("fresh median/worst ms", round(median(fresh), 2), round(max(fresh), 2))
    if "r" in name:
        assert sum(map(int, lines[0].split()[2:])) == times[2]
        print("read and validate", [round(int(t) / hz, 4) for t in lines[0].split()[2:]])
    if name.startswith("m"):
        assert lines[-2].startswith(b"CLOSE ")
        print(lines[-2])
    files.append(name)
manifest = root / "SHA256SUMS"
content = "".join(sha256((root / f).read_bytes()).hexdigest() + "  " + f + "\n"
                  for f in files)
if manifest.exists():
    assert manifest.read_text() == content
else:
    manifest.write_text(content)
