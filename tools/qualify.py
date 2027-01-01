"""5E.1H full host parity and matched Games timing checks. Run without -O."""
from hashlib import sha256
import os
from pathlib import Path
from statistics import median
from subprocess import run
import sys
from zlib import crc32

from side_trial import results

build = Path("build").resolve()
root = build / "e1h"
arms = dict(s="selector", b="restore", r="recent")


def audit(data):
    """Preserve mode, term, total and every ordered (title, variant) pair."""
    trace = []
    remaining = 0
    changes = 0
    for line in data.splitlines():
        row = line.split()
        if row[0] == b"R":
            assert remaining > 0 and len(row) == 3
            remaining -= 1
        else:
            assert remaining == 0
            if row[0] == b"Q":
                assert len(row) == 4
                remaining = int(row[3])
            elif row[0] == b"CHANGE":
                changes += 1
                assert int(row[1]) == changes
                line = b" ".join((row[0], row[1], row[4]))
            elif row[0] == b"READY":
                line = b"members " + row[8]
            elif row[0] not in (b"WHY", b"RETRY"):
                continue
        trace.append(line)
    assert not remaining and changes == 23
    return trace


def compare(pack, mode):
    """Regenerate the index away from timed input, then force scan fallback."""
    work = root / mode / pack.stem
    work.mkdir(parents=True, exist_ok=True)
    side = work / "side"

    def launch(binary, name, page=20, loaded=None, cap=8192, **settings):
        exe = build / "host" / mode / (binary + ".exe")
        proc = run([exe, pack, "3", "4", "0", str(page), str(cap)],
                   cwd=work, env=dict(os.environ, **settings), capture_output=True)
        data = proc.stdout
        (work / name).write_bytes(data)
        if proc.stderr:
            (work / (name + ".log")).write_bytes(proc.stderr)
        proc.check_returncode()
        lines = data.splitlines()
        assert lines[-1] == b"DONE"
        if loaded is not None:
            assert lines[0].split()[:2] == [b"SIDE", str(loaded).encode()]
        if mode == "debug":
            assert lines[-2].startswith(b"CLOSE ") and lines[-2].endswith(b" 0 0")
        return audit(data) if page else results(data)

    ref = launch("selector", "runtime")
    independent(pack, mode, ref)
    assert launch("restore", "writer", WRITE_SIDE="1") == ref
    raw = side.read_bytes()
    if pack.name == "Games.v2.cat":
        assert raw == (root / "side").read_bytes()
    normal = launch("selector", "ordinary", 0)
    demand = launch("selector", "demand", 0, cap=0)
    stale = bytearray(raw)
    stale[4] ^= 1
    stale[16:20] = crc32(stale[:16] + stale[20:]).to_bytes(4, "big")
    for arm in ("restore", "recent"):
        side.write_bytes(raw)
        assert launch(arm, arm, loaded=1) == ref
        assert launch(arm, arm + "-ordinary", 0, 1) == normal
        assert launch(arm, arm + "-demand", 0, 1, 0) == demand
        if mode == "debug":
            for i in range(3):
                assert launch(arm, arm + "-fail%d" % i, loaded=0, FAIL_SIDE=str(i)) == ref
        side.unlink()
        assert launch(arm, arm + "-missing", loaded=0) == ref
        for name, bad in (("stale", stale), ("short", raw[:-1]),
                          ("damage", raw[:-1] + bytes([raw[-1] ^ 1])),
                          ("version", b"WIX2" + raw[4:])):
            side.write_bytes(bad)
            assert launch(arm, arm + "-" + name, loaded=0) == ref
    side.write_bytes(raw)
    if mode == "debug" and pack.name == "Games.v2.cat":
        for name, env in (("whole", {}), ("split", {"SPLIT_HEAP": "1"}),
                          ("low", {"LOW_HEAP": "1"})):
            assert launch("pressure", name, loaded=int(not env), **env) == ref
            denied = [s for s in (work / (name + ".log")).read_text().splitlines()
                      if s.startswith("denied")]
            assert denied == (["denied 70252"] if env else [])
    print(mode, pack.name, sum(s.startswith(b"Q ") for s in ref),
          sum(s.startswith(b"R ") for s in ref), "PASS", flush=True)


def host():
    packs = sorted(root.glob("*.cat"))
    assert len(packs) == 5
    for mode in ("release", "debug"):
        for pack in packs:
            compare(pack, mode)


def independent(pack, mode, trace):
    """Check the runtime reference itself against the existing Python selector."""
    import preference_verify as verify
    import selector_reference as policy

    verify.selector = True
    verify.inventory, verify.select = policy.inventory, policy.select
    verify.profiles = policy.profiles
    oracle = verify.Oracle(pack)
    why = verify.reasons(oracle)
    lane = 0
    lines = iter(trace)
    for line in lines:
        fields = line.split()
        if fields[0] in (b"CHANGE", b"RETRY"):
            lane = int(fields[1])
        if fields[0] in (b"members", b"CHANGE"):
            assert int(fields[-1]) == len(oracle.wins[lane])
        elif fields[0] == b"WHY":
            assert line.decode() == next(why)
        elif fields[0] == b"Q":
            rows = oracle.rows(lane, fields[2].decode(), int(fields[1]))
            assert int(fields[3]) == len(rows)
            for title, variant in rows:
                assert next(lines) == f"R {title} {variant}".encode()
    if mode == "debug":
        assert next(why, None) is None


def timings(name, ref):
    """Require complete workload parity and non-overlapping phase totals."""
    data = (root / name).read_bytes()
    assert results(data) == ref, name
    rows = [line.split() for line in data.splitlines()]
    first = int(name.lstrip("m")[0] != "s")
    assert rows[first][0] == b"READY"
    hz, opened, initial, index, ready, size, _, members, kind = map(int, rows[first][1:])
    assert hz > 0 and size == 79816 and kind == 4 and members == 2794
    assert opened + initial + index == ready
    if first:
        assert rows[0][:2] == [b"SIDE", b"1"]
        assert sum(map(int, rows[0][2:])) == index
    counts = [int(r[3]) * 1000 / hz for r in rows if r[0] == b"Q"]
    changes = [int(r[2]) * 1000 / hz for r in rows if r[0] == b"CHANGE"]
    assert len(changes) == 16 and len(counts) == 48
    print(name, "open initial index ready s",
          *(round(t / hz, 3) for t in (opened, initial, index, ready)))
    print("switches ms", *(round(t, 2) for t in changes))
    if name.startswith("m"):
        assert rows[first + 1][0] == b"MEM" and rows[-2][0] == b"CLOSE"
        print("live peak largest", int(rows[first + 1][1]), *map(int, rows[-2][1:3]))
    return dict(fresh=counts[:21], returns=[changes[i] for i in (2, 6, 8, 12)],
                rank=[changes[i] for i in (3, 4, 9, 10)],
                rebuild=[changes[i] for i in (1, 5, 7, 11, 13, 14, 15)])


def guest():
    assert (root / "complete").read_text().strip() == "DONE"
    assert (root / "games").read_bytes() == (root / "Games.v2.cat").read_bytes()
    ref = results((root / "debug/Games.v2/ordinary").read_bytes())
    files = "run games side complete".split()
    for arm, binary in arms.items():
        pair = [arm + "0", arm + "1"]
        files.extend([binary, "m" + binary, *pair, "m" + arm])
        release = [timings(name, ref) for name in pair]
        tracked = timings("m" + arm, ref)
        for label in tracked:
            for mode, samples in (("release", release[0][label] + release[1][label]),
                                  ("profile", tracked[label])):
                print(arm, mode, label, len(samples), "min median max ms",
                      *(round(f(samples), 2) for f in (min, median, max)))
    manifest = root / "SHA256SUMS"
    content = "".join(sha256((root / f).read_bytes()).hexdigest() + "  " + f + "\n"
                      for f in files)
    if manifest.exists():
        assert manifest.read_text() == content
    else:
        manifest.write_text(content)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Qualification requires assertions")
    {"host": host, "guest": guest}[sys.argv[1]]()
