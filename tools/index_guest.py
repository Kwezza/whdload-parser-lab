"""Stage or check a fresh 5E.1I production browser replay on WinUAE6804."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

from install_index import install

root = Path("build/e1i")
runs = "b0 f0 f1 b1 mb mf fallback".split()
commands = (b"mode contains\nquery L\nnext\nquery LOTUS\ninspect 1\n"
            b"query ZZZZZZ\nmode starts\nquery A\nmode exact\nquery LOTUS\nquit\n")


def stage():
    """Use short guest filenames. Never overwrite an earlier timing run."""
    root.mkdir()
    for mode, name in (("release", "browse"), ("profile", "tracked")):
        shutil.copyfile(Path("build/amiga") / mode / "catalogue_browse", root / name)
    for name in ("games", "bare"):
        shutil.copyfile(sys.argv[2], root / name)
    install(root / "games")
    (root / "input").write_bytes(commands)
    lines = ["FailAt 10", "Stack 65536", "CD PC:Programming/whdload-catalogue/build/e1i"]
    for name in runs:
        exe = "tracked" if name.startswith("m") else "browse"
        kind = "both" if name in ("b0", "b1", "mb") else "file"
        cat = "bare" if name == "fallback" else "games"
        lines.append(f"{exe} <input >{name} --v2 --index {kind} "
                     f"--index-budget 81920 --timing-file t{name} {cat}")
    (root / "run").write_bytes(("\n".join(lines) + "\nEcho >complete DONE\n").encode())


def check():
    """Compare all guest output with the unindexed host and verify ownership."""
    assert (root / "complete").read_text().strip() == "DONE"
    assert (root / "input").read_bytes() == commands
    assert (root / "bare").read_bytes() == (root / "games").read_bytes()
    ref = subprocess.check_output(["build/host/release/catalogue_browse.exe",
                                   "--v2", root / "games"], input=commands)
    files = "games games.wix bare input run browse tracked complete".split()
    for name in runs:
        files.extend((name, "t" + name))
        assert (root / name).read_bytes().splitlines() == ref.splitlines(), name
        rows = [json.loads(line) for line in (root / ("t" + name)).read_bytes().splitlines()]
        assert rows[0]["stack_upper"] - rows[0]["stack_lower"] == 65536
        ix, = [r for r in rows if r["type"] == "index"]
        if name == "fallback":
            assert not ix["selected"] and ix["fallback"] == 2 and not ix["bytes"]
        else:
            assert ix["selected"] == 4 and not ix["fallback"] and ix["bytes"] == 79816
        times = {r["name"]: ((r["ticks_hi"] << 32) + r["ticks_lo"]) / r["frequency"]
                 for r in rows if r["type"] == "operation"}
        assert "close" in times
        print(name, "index ready", round(times["index_prepare"], 4),
              round(times["ready"], 4))
        if name.startswith("m"):
            memory = [r for r in rows if r["type"] == "memory"]
            assert memory[-1]["phase"] == "after_close"
            assert not memory[-1]["live_bytes"] and not memory[-1]["live_blocks"]
            print("peak largest", memory[-1]["peak_bytes"], memory[-1]["largest_request"])
    manifest = root / "SHA256SUMS"
    content = "".join(hashlib.sha256((root / f).read_bytes()).hexdigest()
                      + "  " + f + "\n" for f in files)
    if manifest.exists():
        assert manifest.read_text() == content
    else:
        manifest.write_text(content)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Enable assertions")
    {"stage": stage, "check": check}[sys.argv[1]]()
