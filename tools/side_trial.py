"""5E.1G.2 host writer, transcript parity and optional-index failure checks."""
from pathlib import Path
from subprocess import check_output
from zlib import crc32
import os

root = Path("build/e1g2").resolve()


def results(data):
    """Compare all rows, counts, recovered names and profile membership."""
    out = []
    assert data.splitlines()[-1] == b"DONE"
    for line in data.splitlines():
        r = line.split(b" ")
        if r[0] == b"Q":
            out.append(r[:3] + r[8:])
        elif r[0] == b"R":
            out.append(r)
        elif r[0] == b"CHANGE":
            out.append([r[1], r[4]])
        elif r[0] == b"CLOSE":
            assert r[-2:] == [b"0", b"0"]
    assert out
    return out


def trial(pack, mode):
    """Use a separate working directory so failures cannot change guest input."""
    work = root / mode / pack.stem
    work.mkdir(parents=True, exist_ok=True)
    side = work / "side"

    def run(name, **env):
        exe = "selector" if name == "base" else "restore"
        binary = root.parent / "host" / mode / (exe + ".exe")
        data = check_output([binary, pack, "3", "4", "0", "0", "8192"],
                            cwd=work, env=dict(os.environ, **env))
        (work / name).write_bytes(data)
        if exe == "restore":
            assert data.startswith(b"SIDE 1 " if name == "load" else b"SIDE 0 "), name
        if mode == "debug":
            assert b"CLOSE " in data
        return results(data)

    expected = run("base")
    assert run("write", WRITE_SIDE="1") == expected
    raw = side.read_bytes()
    assert crc32(raw[:16] + raw[20:]) == int.from_bytes(raw[16:20], "big")
    assert run("load") == expected
    if mode == "release" and pack.name == "Games.v2.cat":
        (root / "side").write_bytes(raw)
        (root / "games").write_bytes(pack.read_bytes())
    side.unlink()
    assert run("missing") == expected
    for name, bad in [("short", raw[:-1]), ("extra", raw + b"x"),
                      ("version", b"WIX2" + raw[4:]),
                      ("damage", raw[:-1] + bytes([raw[-1] ^ 1]))]:
        side.write_bytes(bad)
        assert run(name) == expected
    for name, offset in [("stale", 4), ("offset", 278)]:
        bad = bytearray(raw)
        bad[offset] ^= 1
        bad[16:20] = crc32(bad[:16] + bad[20:]).to_bytes(4, "big")
        side.write_bytes(bad)
        assert run(name) == expected
    side.write_bytes(raw)
    if mode == "debug":
        for i in range(3):
            assert run("fail%d" % i, FAIL_SIDE=str(i)) == expected
    print(mode, pack.name, len(raw), len(expected), "PASS")


if __name__ == "__main__":
    packs = sorted(root.glob("*.cat"))
    assert len(packs) == 5
    for mode in ("release", "debug"):
        for pack in packs:
            trial(pack, mode)
