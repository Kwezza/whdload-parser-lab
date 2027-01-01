"""Compare the loaded one-map control with the main-profile return trial."""
from hashlib import sha256
from pathlib import Path
from statistics import median
from subprocess import check_output
import os
import sys

from side_trial import results

build = Path("build").resolve()
root = build / "e1g3" / "refined"


def host():
    """Generate each local index once and check ordinary and audit traces."""
    packs = sorted(root.glob("*.cat"))
    assert len(packs) == 5
    for mode in ("release", "debug"):
        for pack in packs:
            work = root / mode / pack.stem
            work.mkdir(parents=True, exist_ok=True)

            def run(binary, audit, ceiling, name, **env):
                exe = build / "host" / mode / (binary + ".exe")
                data = check_output([exe, pack, "3", "4", "0", audit, ceiling],
                                    cwd=work, env=dict(os.environ, **env))
                (work / name).write_bytes(data)
                if not env:
                    assert data.startswith(b"SIDE 1 ")
                if mode == "debug":
                    assert b"CLOSE " in data
                return results(data)

            run("restore", "0", "8192", "writer", WRITE_SIDE="1")
            for audit, cap in [("0", "8192"), ("20", "8192"), ("0", "0")]:
                tag = audit + "-" + cap
                expected = run("restore", audit, cap, "control-" + tag)
                assert run("recent", audit, cap, "recent-" + tag) == expected
            if mode == "debug":
                # The control peak above READY is one staging block.
                # At exactly that ceiling the spare map must be omitted.
                def usage(name):
                    lines = (work / name).read_bytes().splitlines()
                    live = int(next(r for r in lines if r.startswith(b"MEM ")).split()[1])
                    peak = int(lines[-2].split()[1])
                    return live, peak

                live, peak = usage("control-0-8192")
                cap = str(peak - live)
                assert run("recent", "0", cap, "tight") == results(
                    (work / "control-0-8192").read_bytes())
                assert usage("tight") == (live, peak)
                assert usage("recent-0-8192")[0] == live
            print(mode, pack.name, "PASS")


def guest():
    """Check both pairs, tracked launches and exact phase accounting."""
    assert (root / "complete").read_text().strip() == "DONE"
    assert (root / "games").read_bytes() == (root / "Games.v2.cat").read_bytes()
    ref = results((root / "debug/Games.v2/control-0-8192").read_bytes())
    files = "run games side recent restore mrecent mrestore complete".split()
    for name in "b0 r0 r1 b1 mb mr".split():
        data = (root / name).read_bytes()
        assert results(data) == ref, name
        rows = [r.split() for r in data.splitlines()]
        assert rows[0][:2] == [b"SIDE", b"1"]
        hz, opened, initial, index, ready, size, _, _, kind = map(int, rows[1][1:])
        assert size == 79816 and kind == 4 and opened + initial + index == ready
        assert sum(map(int, rows[0][2:])) == index
        changes = [int(r[2]) * 1000 / hz for r in rows if r[0] == b"CHANGE"]
        counts = [int(r[3]) * 1000 / hz for r in rows if r[0] == b"Q"]
        assert len(changes) == 16 and len(counts) == 48
        print(name, "open initial index ready s",
              *(round(t / hz, 3) for t in (opened, initial, index, ready)))
        print("changes ms", *(round(t, 2) for t in changes))
        print("fresh counts ms", round(median(counts[:21]), 2), round(max(counts[:21]), 2))
        if name.startswith("m"):
            assert rows[-2][0] == b"CLOSE"
            print(rows[2], rows[-2])
        files.append(name)
    manifest = root / "SHA256SUMS"
    content = "".join(sha256((root / f).read_bytes()).hexdigest() + "  " + f + "\n"
                      for f in files)
    if manifest.exists():
        assert manifest.read_text() == content
    else:
        manifest.write_text(content)


if __name__ == "__main__":
    if sys.argv[1] == "pilot":
        root = root.parent
        guest()
    else:
        {"host": host, "guest": guest}[sys.argv[1]]()
