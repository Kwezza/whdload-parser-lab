"""Check complete native or host Contains transcripts against the v2 decoder."""
from pathlib import Path
import sys

from catalogue_v2_verify import decode_image

PACKS = ("Games", "Demos", "Magazines", "GamesBeta", "DemosBeta")
TERMS = ("L LO LOT LOTU LOTUS E ER THE IK+ & 4THANDINCHES KOLUMBUS "
         "MANSION ABABA ZZZZZZ NOHIT999").split()


def check(directory):
    for pack in PACKS:
        path = directory / f"{pack}.v2.cat"
        reader = decode_image(path.read_bytes(), path.name,
                              collect_search=True)["reader"]
        lines = (directory / f"{pack}.ord").read_text().splitlines()
        if len(lines) != len(TERMS) + 1 or lines[-1] != "PASS":
            raise ValueError(f"{pack} incomplete or failed")
        hits = 0
        for term, line in zip(TERMS, lines):
            expected = reader.query("contains", term.encode("ascii"))
            key, count, *rows = line.split()
            if (key != term or int(count) != len(expected)
                    or list(map(int, rows)) != expected):
                raise ValueError(f"{pack} {term} ordered results differ")
            hits += len(expected)
        print(f"PASS {pack} {len(TERMS)} queries, {hits} ordinals")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
