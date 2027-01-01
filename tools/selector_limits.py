"""Build 5E.1F.3 packs and exercise the experimental selector vocabulary."""

from pathlib import Path
from tempfile import TemporaryDirectory
import shutil
import subprocess
import sys

from catalogue_v2_verify import crc32
from selector_reference import inventory, profiles, select


def build(writer, root, executables):
    """Use original parser inputs, including duplicates and reversed order."""
    root.mkdir()
    names = [
        f"Limit{n}_v1.0{'_LowMem' if i == n else ''}_{i:04}"
        for n in (63, 64, 65, 97)
        for i in range(1, n + 1)
    ]
    names += [
        "Reorder_v1.0_Fr_ECS_NTSC",
        "Reorder_v1.0_NTSC_ECS_Fr_LowMem",
        "Different_v1.0_Fr_ECS_NTSC",
        "Different_v1.0_Fr_ECS_NTSC_LowMem_NoIntro",
        "Duplicate_v1.0_Fr_ECS_NTSC",
        "Duplicate_v1.0_Fr_ECS_NTSC_NoIntro_LowMem",
        "Repeated_v1.0_Fr_ECS_NTSC",
        "Repeated_v1.0_Fr_ECS_NTSC_NTSC_LowMem",
        "Sparse_v1.0",
        "German_v1.0_De",
    ]
    with TemporaryDirectory() as tmp:
        defs = Path(tmp) / "defs"
        shutil.copytree("assets/defs", defs)
        lang = defs / "Language.csv"
        original = lang.read_text()
        dat = Path(tmp) / "test.dat"

        def write(path, rows):
            roms = [
                f'<rom name="{name}.lha" size="{i}" crc="00000001"/>'
                for i, name in rows
            ]
            dat.write_text("""<?xml version="1.0" encoding="UTF-8"?>
<datafile><header><name>Commodore Amiga - WHDLoad - Games</name>
<description>Commodore Amiga - WHDLoad - Games</description>
<version>limits</version><date>2027-01-01</date></header>
<machine name="Synthetic"><description>Synthetic</description>
""" + "\n".join(roms) + "\n</machine></datafile>\n")
            subprocess.run([writer, defs, "Games", dat, path], check=True)

        for reverse in (False, True):
            if reverse:
                # Permute language IDs as well as archive arrival order.
                lang.write_text(original.replace("6,Fr,", "7,Fr,").replace("7,De,", "6,De,"))
            path = root / f"Limits{int(reverse)}.v2.cat"
            rows = list(enumerate(names, 1))
            if reverse:
                rows.reverse()
            write(path, sorted(rows, key=lambda r: r[1].split("_")[0].upper()))
            # The parser coalesces repeated tokens. Duplicate a stored
            # fact in this synthetic image to exercise the reader directly.
            d, groups = inventory(path)
            duplicate = next(r for g in groups for r in g
                             if r["name"].startswith("Duplicate") and r["low"])
            offset = d["variants"][duplicate["id"]]["extension_offset"]
            payload = next(e["payload"] for e in d["extensions"]["rows"]
                           if e["offset"] == offset)
            assert payload[-39] == 9 and payload[-26] == 6
            data = path.read_bytes()
            assert data.count(payload) == 1
            repeated = payload[:-26] + payload[-39:-26] + payload[-13:]
            data = bytearray(data.replace(payload, repeated))
            data[64:68] = bytes(4)
            data[64:68] = crc32(data).to_bytes(4, "big")
            path.write_bytes(data)
            d, groups = inventory(path)
            by_name = {g[0]["name"].split("_")[0]: g for g in groups}
            for n in (63, 64, 65, 97):
                g = by_name[f"Limit{n}"]
                assert len(g) == n
                for mode, suffix in (("main", "0001"), ("low", f"LowMem_{n:04}")):
                    index = select([g], profiles[mode])[0]
                    assert d["archives"][index]["name"].endswith((suffix + ".lha").encode())
            for title in ("Reorder", "Different", "Duplicate", "Repeated"):
                a, b = by_name[title]
                assert (a["family"] == b["family"]) == (title == "Reorder"), title
                if title == "Reorder":
                    assert a["evidence"] != b["evidence"]
            assert not any(x["description"] == b"English" for x in d["definitions"])
        for kind, replacement in (("renamed", "Francais"), ("ambiguous", "German"), ("missing", "French")):
            lang.write_text(original.replace("French", replacement))
            path = root / (kind + ".cat")
            write(path, [(1, "Test_v1.0_Fr"), (2, "Test_v1.0_De")])
            if kind == "missing":
                # Preserve record length by moving the bytes to the base string.
                data = bytearray(path.read_bytes())
                pos = data.index(b"French")
                assert data[pos-4:pos] == bytes([0, 6, 0, 0])
                data[pos-4:pos] = bytes([0, 0, 0, 6])
                data[64:68] = bytes(4)
                data[64:68] = crc32(data).to_bytes(4, "big")
                path.write_bytes(data)
                assert inventory(path)[0]["definitions"][0]["description"] == b""
            for exe in executables:
                proc = subprocess.run([exe, path, "5", "4", "0", "0"], capture_output=True)
                assert proc.returncode == 10 and b"Unsupported or ambiguous" in proc.stdout
            print(kind, "rejected")


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) < 4:
        raise SystemExit("Run without -O: selector_limits.py WRITER NEW_DIR SELECTOR ...")
    build(sys.argv[1], Path(sys.argv[2]), sys.argv[3:])
