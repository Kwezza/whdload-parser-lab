"""End-to-end local WIX generation, replacement, rejection and browsing."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
import zlib

import catalogue_v2_reference as reference
import install_index


def changed(raw, offset):
    """Preserve the file CRC to exercise checks beyond transport damage."""
    bad = bytearray(raw)
    bad[offset] ^= 1
    bad[24:28] = zlib.crc32(bad[:24] + bad[28:]).to_bytes(4, "big")
    return bad


def verify(build, work):
    checker = build / "index_check.exe"
    for pack, filename in reference.v1.PACK_FILES.items():
        path = work / (pack + ".v2.cat")
        subprocess.check_output([build / "catalogue_build_v2.exe", "assets/defs",
                                 pack, Path("assets/dats") / filename, path])
        original = path.read_bytes()
        target, size = install_index.install(path, checker)
        raw = target.read_bytes()
        subprocess.run([build / "index_file_test.exe", path, target], check=True)

        def browse(kind, selected, budget=81920):
            timing = work / "trace"
            timing.unlink(missing_ok=True)
            output = subprocess.check_output(
                [build / "catalogue_browse.exe", "--v2", "--index", kind,
                 "--index-budget", str(budget), "--timing-file", timing, path],
                input=b"mode contains\nquery L\nnext\nquery LO\nquery LOTUS\nquit\n")
            records = [json.loads(line) for line in timing.read_bytes().splitlines()]
            ix, = [row for row in records if row["type"] == "index"]
            assert ix["selected"] == selected and bool(ix["fallback"]) == (not selected)
            return output

        expected = browse("both", 4)
        assert browse("file", 4) == expected
        assert browse("file", 0, 0) == expected
        target.unlink()
        assert browse("file", 0) == expected
        for bad in (raw[:10], raw[:-1], raw + b"x", raw[:-1] + bytes([raw[-1] ^ 1]),
                    changed(raw, 3), changed(raw, 7), changed(raw, 8), changed(raw, 12),
                    changed(raw, 16), changed(raw, 20), changed(raw, 286)):
            target.write_bytes(bad)
            assert browse("file", 0) == expected

        # A fabricated bitmap with recomputed CRC must fail the installation
        # gate even if all addresses are legal. Keep the previous file intact.
        target.write_bytes(raw)
        alphabet = max(raw[28:284])
        forged = changed(raw, 284 + 6 * alphabet * (alphabet + 1))
        with patch.object(install_index, "encode", return_value=forged):
            try:
                install_index.install(path, checker)
            except subprocess.CalledProcessError as exc:
                assert exc.returncode == 20 and b"WIX verification failed" in exc.stderr
            else:
                raise AssertionError("incorrect postings installed")
        assert target.read_bytes() == raw
        with patch.object(install_index.os, "replace", side_effect=PermissionError):
            try:
                install_index.install(path, checker)
            except PermissionError:
                pass
            else:
                raise AssertionError("replacement failure ignored")
        assert target.read_bytes() == raw
        target.write_bytes(b"obsolete")
        install_index.install(path, checker)
        assert target.read_bytes() == raw and path.read_bytes() == original
        print(pack, size, "PASS", flush=True)


    # Reload companions per pack. A valid Games file under the Demos name
    # must be rejected, then Games must regain its accelerator on return.
    games = work / "Games.v2.cat"
    demos = work / "Demos.v2.cat.wix"
    demos.write_bytes((work / "Games.v2.cat.wix").read_bytes())
    timing = work / "switch"
    script = b"mode contains\nquery E\npack Demos\nquery E\npack Games\nquery E\nquit\n"
    command = [build / "catalogue_browse.exe", "--v2", games]
    expected = subprocess.check_output(command, input=script)
    actual = subprocess.check_output(command + ["--index", "file", "--index-budget",
                                                "81920", "--timing-file", timing],
                                     input=script)
    assert actual == expected
    rows = [json.loads(line) for line in timing.read_bytes().splitlines()]
    assert [r["selected"] for r in rows if r["type"] == "index"] == [4, 0, 4]
    print("PASS Games / mismatched Demos / Games")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Enable assertions")
    with tempfile.TemporaryDirectory() as directory:
        verify(Path(sys.argv[1]), Path(directory))
