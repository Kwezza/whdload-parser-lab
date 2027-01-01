"""Build labelled synthetic packs with private definition copies only."""

from pathlib import Path
from tempfile import TemporaryDirectory
import shutil
import subprocess
import sys

from preference_reference import inventory, main, select

names = [
    "Priority_v1.0_Fr_ECS",
    "Priority_v1.0_De_AGA",
    "Hard_v1.0_Fr_ECS",
    "Hard_v1.0_De_AGA_FAST8M",
    "Total_v1.0_Fr_ECS",
    "Total_v1.0_De_AGA_SUM8M",
    "Fast_v1.0_Fr_ECS",
    "Fast_v1.0_De_AGA_FAST3M",
    "Chip_v1.0_Fr_ECS",
    "Chip_v1.0_De_AGA_CHIP3M",
    "Cpu_v1.0_Fr_ECS",
    "Cpu_v1.0_De_AGA_68040",
    "Video_v1.0_Fr_ECS_NTSC",
    "Video_v1.0_Fr_ECS_PAL",
    "Edition_v2.0_AltVersion",
    "Edition_v1.0",
    "Numeric_v1.9",
    "Numeric_v1.10",
    "Missing_v1.0",
    "Missing_v1.0_Pl",
    "OneOnly_v1.0_Fr_FAST8M",
    "OneOnly_v1.0_Pl",
    "Confirmed_v1.0_Fr_ECS_68000_CHIP1M_FAST1M_PAL",
    "Confirmed_v1.0_De_AGA",
    "A-Train",
    "Other",
]


def build(writer, root, selector=False):
    extra = (
        [
            "Alone_v1.0_LowMem",
            "Collision_v1.0_NTSC_PAL",
            "Zero_v1.0_ECS_68000_CHIP1M_FASTZERO_PAL",
            "Absent_v1.0_ECS_68000_CHIP1M_PAL",
            "Singleton_v1.0_FAST8M",
            "OtherRam_v1.0_OTHER1M",
            "Multilingual_v1.0_EnFrDe",
            "Multilingual_v1.0_De",
            "Tie_v1.0_0020",
            "Tie_v1.0_0010",
            "Mixed_v1.0_1MB",
            "Mixed_v1.0_2MB",
            "Mixed_v1.0",
            "EditionMemory_v1.0_LowMem_AltVersion",
            "EditionMemory_v1.0",
        ]
        if selector
        else []
    )
    root.mkdir(exist_ok=True)
    with TemporaryDirectory() as tmp:
        defs = Path(tmp) / "defs"
        shutil.copytree("assets/defs", defs)
        values = defs / "Values.csv"
        with (defs / "name_overrides.csv").open("a") as f:
            print("A-Train,A Different Journey", file=f)
        values.write_text(
            values.read_text()
            .replace("68040,0,hint", "68040,0,required")
            .replace("68000,0,hint", "68000,0,required")
        )
        with values.open("a") as f, (defs / "Rules.csv").open("a") as rules:
            for i, (field, id, token, amount, pool) in enumerate(
                [
                    ("Video", 1, "PAL", 0, 0),
                    ("Memory", 201, "SUM8M", 8192, 0),
                    ("Memory", 202, "FAST3M", 3072, 2),
                    ("Memory", 203, "CHIP3M", 3072, 1),
                    ("Memory", 204, "FAST1M", 1024, 2),
                ]
                + (
                    [
                        ("Memory", 205, "FASTZERO", 0, 2),
                        ("Memory", 206, "OTHER1M", 1024, 3),
                    ]
                    if selector
                    else []
                )
            ):
                print(
                    f"{field},{id},{token},Synthetic {token},{amount},{pool},required",
                    file=f,
                )
                print(f"{59000+i},*,20,{field},{id},0,{token}", file=rules)
        dat = Path(tmp) / "Fixture.dat"
        for direction in range(2):
            roms = [
                f'<rom name="{name}.lha" size="{50 if name.startswith('Tie_') else i+1}" crc="00000001"/>'
                for i, name in enumerate(names + extra)
            ]
            if direction:
                roms.reverse()
            roms.sort(key=lambda line: line.split('"')[1].split("_")[0].upper())
            dat.write_text("""<?xml version="1.0" encoding="UTF-8"?>
<datafile><header><name>Commodore Amiga - WHDLoad - Games</name>
<description>Commodore Amiga - WHDLoad - Games</description>
<version>synthetic</version><date>2027-01-01</date></header>
<machine name="Synthetic"><description>Synthetic</description>
""" + "\n".join(roms) + "\n</machine></datafile>\n")
            path = root / f"Synthetic{direction}.v2.cat"
            subprocess.run([writer, defs, "Games", dat, path], check=True)
            if selector:
                from selector_reference import (
                    inventory as decode,
                    select as choose,
                    profiles,
                )

                d, groups = decode(path)
                results = {
                    k: [d["archives"][j]["name"] for j in choose(groups, p).values()]
                    for k, p in profiles.items()
                }
                rows = {r["name"].split("_")[0]: r for g in groups for r in g}
                assert rows["Zero"]["minima"]["fast"] == 0
                assert "fast" not in rows["Absent"]["minima"]
                assert rows["Collision"]["conflicts"] == [9]
                assert not rows["Collision"]["assumed_pal"]
                assert b"Collision_v1.0_NTSC_PAL.lha" not in results["pal"]
                assert (
                    b"Zero_v1.0_ECS_68000_CHIP1M_FASTZERO_PAL.lha" in results["strict"]
                )
                assert b"Absent_v1.0_ECS_68000_CHIP1M_PAL.lha" not in results["strict"]
                assert b"OtherRam_v1.0_OTHER1M.lha" not in results["main"]
                assert b"OtherRam_v1.0_OTHER1M.lha" in results["other"]
                assert b"Singleton_v1.0_FAST8M.lha" not in results["ignore"]
                assert b"Alone_v1.0_LowMem.lha" in results["standard"]
                assert b"Tie_v1.0_0010.lha" in results["main"]
                assert b"Multilingual_v1.0_EnFrDe.lha" in results["exclude"]
                assert b"Priority_v1.0_Fr_ECS.lha" in results["main"]
                assert b"Priority_v1.0_De_AGA.lha" in results["priority"]
                assert b"Numeric_v1.10.lha" in results["main"]
                assert not any(n.startswith(b"OneOnly_") for n in results["main"])
                if direction:
                    assert results == previous
                previous = results
                continue
            d, groups = inventory(path)

            def results(p):
                return {
                    d["titles"][i]["raw"].decode(): d["archives"][j]["name"].decode()
                    for i, j in select(groups, p).items()
                }

            w = results(main)
            assert w["Priority"] == "Priority_v1.0_De_AGA.lha", w
            assert (
                results(main._replace(reverse=1))["Priority"]
                == "Priority_v1.0_Fr_ECS.lha"
            )
            for name in ("Hard", "Total", "Fast", "Chip", "Cpu"):
                assert w[name] == name + "_v1.0_Fr_ECS.lha", w
            assert w["Edition"] == "Edition_v1.0.lha"
            assert w["Numeric"] == "Numeric_v1.10.lha"
            assert w["Video"] == "Video_v1.0_Fr_ECS_PAL.lha"
            assert "OneOnly" not in w
            assert w["Confirmed"] == names[-4] + ".lha"
            assert results(main._replace(strict=1)) == {"Confirmed": w["Confirmed"]}
            if direction:
                assert w == previous
            previous = w


if __name__ == "__main__":
    build(sys.argv[1], Path(sys.argv[2]), "--selector" in sys.argv[3:])
