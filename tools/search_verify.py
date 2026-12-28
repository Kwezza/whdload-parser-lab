"""Independent resident title-search oracle and CLI verification."""
from pathlib import Path
import json
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
PACKS = [
    ("Games", "Game(2026-04-17).dat"),
    ("Demos", "Demo(2026-03-23).dat"),
    ("Magazines", "Mags(2025-07-24).dat"),
    ("GamesBeta", "GamB(2026-04-26).dat"),
    ("DemosBeta", "DemB(2026-04-20).dat"),
]
IGNORED = b" -'"


def be16(data, offset):
    return struct.unpack_from(">H", data, offset)[0]


def be32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def normalise(text):
    return bytes(
        value - 32 if 97 <= value <= 122 else value
        for value in text if value not in IGNORED
    )


def match(mode, spelling, query):
    spelling = normalise(spelling)
    if mode == "starts":
        return spelling.startswith(query)
    if mode == "contains":
        return query in spelling
    return spelling == query


def decode(path):
    data = path.read_bytes()
    sections = [(be32(data, 64 + i * 8), be32(data, 68 + i * 8))
                for i in range(8)]
    titles = data[sections[1][0]:sum(sections[1])]
    rows = []
    offset = 0
    for _ in range(be32(data, 44)):
        length = be16(titles, offset + 4)
        rows.append(titles[offset + 8:offset + 8 + length])
        offset += (8 + length + 1) & ~1
    aliases = data[sections[2][0]:sum(sections[2])]
    displays = {}
    offset = 0
    while offset < len(aliases):
        title_index = be32(aliases, offset)
        length = be16(aliases, offset + 4)
        displays[title_index] = aliases[offset + 6:offset + 6 + length]
        offset += (6 + length + 3) & ~3
    return rows, displays


def preparation_counts(rows, displays):
    raw_exceptions = 0
    alias_exceptions = 0
    for raw in rows:
        raw_prefix = bytes(
            value - 32 if 97 <= value <= 122 else value
            for value in raw[:2])
        if raw_prefix != normalise(raw)[:2]:
            raw_exceptions += 1
    for title_index, alias in displays.items():
        if normalise(alias) != normalise(rows[title_index]):
            alias_exceptions += 1
    return raw_exceptions, alias_exceptions


def expected(mode, query, rows, displays):
    query = normalise(query.encode() if isinstance(query, str) else query)
    result = []
    for index, raw in enumerate(rows):
        alias = displays.get(index)
        if match(mode, raw, query) or (
                alias is not None and match(mode, alias, query)):
            result.append(index)
    return result


def run(args, expected=0):
    result = subprocess.run([str(value) for value in args], cwd=ROOT,
                            capture_output=True, text=True)
    if result.returncode != expected:
        raise RuntimeError(
            f"{args}: exit {result.returncode}, expected {expected}\n"
            f"{result.stdout}{result.stderr}")
    return result


def cli_rows(cli, catalogue, mode, query, limit=1000000):
    result = run([cli.resolve(), "--mode", mode, "--limit", str(limit),
                  catalogue.resolve(), query])
    rows = []
    footer = None
    for line in result.stdout.splitlines():
        if line.startswith("matches="):
            footer = line
        else:
            title_index, text = line.split("\t", 1)
            rows.append((int(title_index), text))
    if footer is None:
        raise RuntimeError(f"{catalogue}: missing search summary")
    values = dict(item.split("=") for item in footer.split())
    return rows, int(values["matches"]), values["more"]


def check_cli(cli, catalogue, mode, query, rows, displays, limit=1000000):
    wanted = expected(mode, query, rows, displays)
    actual, total, more = cli_rows(cli, catalogue, mode, query, limit)
    actual_indexes = [item[0] for item in actual]
    expected_indexes = wanted[:limit]
    if actual_indexes != expected_indexes or total != len(wanted):
        raise RuntimeError(
            f"{catalogue}: {mode} {query!r} actual={actual_indexes} "
            f"total={total}, expected={expected_indexes} total={len(wanted)}")
    if (more == "yes") != (limit < len(wanted)):
        raise RuntimeError(f"{catalogue}: incorrect more state for {query!r}")
    for index, text in actual:
        display = displays.get(index, rows[index]).decode()
        if text != display:
            raise RuntimeError(
                f"{catalogue}: formatted title {index} is {text!r}, "
                f"expected {display!r}")
    return wanted


def hardcoded_games(cli, catalogue, rows, displays):
    starts = check_cli(cli, catalogue, "starts", "Lotus", rows, displays)
    exact = check_cli(cli, catalogue, "exact", "Lotus", rows, displays)
    contains = check_cli(cli, catalogue, "contains", "Lotus", rows, displays)
    if (len(starts), len(exact), len(contains)) != (3, 1, 3):
        raise RuntimeError("Games Lotus counts do not match independent fixture")
    if len(check_cli(cli, catalogue, "starts", "", rows, displays)) != 2904:
        raise RuntimeError("Games blank browse did not return 2904 groups")
    cases = [
        ("contains", "Lotus 2"),
        ("starts", "Maniac Mansion"),
        ("starts", "A-Train"),
        ("exact", "IK+"),
        ("exact", "StripPoker2"),
        ("exact", "SuperSkidmarks+"),
        ("exact", "DragonsLair&EscapeFromSingesCastle"),
        ("exact", "DragonsLairEscapeFromSingesCastle"),
        ("starts", "4th and Inches"),
    ]
    for mode, query in cases:
        wanted = check_cli(cli, catalogue, mode, query, rows, displays)
        if not wanted:
            raise RuntimeError(f"required Games example has no match: {query}")
    ik = check_cli(cli, catalogue, "starts", "IK", rows, displays)
    ik_exact = check_cli(cli, catalogue, "exact", "IK", rows, displays)
    if len(ik) != 2 or ik_exact:
        raise RuntimeError("IK prefix/edition distinction was not preserved")
    for query in ("BlastaBall", "DeathBringer", "DragonFlight",
                  "SpellBound"):
        wanted = check_cli(cli, catalogue, "exact", query, rows, displays)
        if len(wanted) != 2:
            raise RuntimeError(f"case-only identities lost for {query}")
    one = check_cli(cli, catalogue, "starts", "not-a-real-title",
                    rows, displays)
    if one:
        raise RuntimeError("missing query unexpectedly matched")
    syntax = [
        ("Lotus*", "starts", "Lotus"),
        ("*Lotus*", "contains", "Lotus"),
        ("=Lotus", "exact", "Lotus"),
        ("\\*Lotus", "starts", "*Lotus"),
        ("\\=Lotus", "starts", "=Lotus"),
    ]
    for argument, mode, literal in syntax:
        auto = run([cli.resolve(), "--limit", "1000000",
                    catalogue.resolve(), argument])
        auto_indexes = [
            int(line.split("\t", 1)[0])
            for line in auto.stdout.splitlines()
            if "\t" in line
        ]
        wanted = expected(mode, literal, rows, displays)
        if auto_indexes != wanted:
            raise RuntimeError(
                f"CLI syntax {argument!r} produced {auto_indexes}, "
                f"expected {wanted}")
    final = rows[-1]
    check_cli(cli, catalogue, "starts", final[:min(len(final), 8)].decode(),
              rows, displays)
    # Pagination through the engine is page-size independent, while the CLI
    # deliberately exposes a one-row cap to exercise output/continuation.
    check_cli(cli, catalogue, "starts", "Lotus", rows, displays, 1)
    return set(
        raw[:length]
        for raw in rows
        for length in range(1, len(raw) + 1)
    )


def build_synthetic(build, output):
    definitions = output / "synthetic-definitions"
    if definitions.exists():
        shutil.rmtree(definitions)
    shutil.copytree(ROOT / "assets/defs", definitions)
    with (definitions / "name_overrides.csv").open(
            "a", encoding="utf-8", newline="") as stream:
        stream.write("3DGame,The 3D Game\nMiddle,Hit Middle\n")
    dat = output / "Synthetic-Games.dat"
    dat.write_text(
        """<?xml version="1.0" encoding="UTF-8"?>
<datafile>
  <header>
    <name>Commodore Amiga - WHDLoad - Games</name>
    <description>Commodore Amiga - WHDLoad - Games</description>
    <version>search-test</version>
    <date>2026-12-26</date>
  </header>
  <machine name="0"><description>0</description>
    <rom name="2DGame.lha" size="1" crc="00000001"/>
    <rom name="3DGame_v1.0.lha" size="2" crc="00000002"/>
    <rom name="3DGamePlus.lha" size="3" crc="00000003"/>
    <rom name="AHitA.lha" size="8" crc="00000008"/>
    <rom name="ManA.lha" size="4" crc="00000004"/>
    <rom name="Mango.lha" size="5" crc="00000005"/>
    <rom name="Manx.lha" size="6" crc="00000006"/>
    <rom name="Middle.lha" size="9" crc="00000009"/>
    <rom name="TheOther.lha" size="7" crc="00000007"/>
    <rom name="ZHitZ.lha" size="10" crc="0000000a"/>
  </machine>
</datafile>
""", encoding="utf-8")
    catalogue = output / "Synthetic.cat"
    run([build.resolve(), definitions, "Games", dat, catalogue])
    return catalogue


def synthetic_checks(cli, build, output):
    catalogue = build_synthetic(build, output)
    rows, displays = decode(catalogue)
    both = check_cli(cli, catalogue, "starts", "3D", rows, displays)
    alias = check_cli(cli, catalogue, "starts", "The", rows, displays)
    duplicate = check_cli(cli, catalogue, "contains", "3D", rows, displays)
    if len(both) != 2 or len(alias) != 2 or len(duplicate) != 2:
        raise RuntimeError(
            f"synthetic alias counts wrong: 3D={len(both)} "
            f"The={len(alias)} contains={len(duplicate)}")
    # The 3D alias participates once even though the raw spelling also matches.
    if 1 not in duplicate or len(set(duplicate)) != len(duplicate):
        raise RuntimeError("synthetic alias duplicated or lost 3DGame")
    between = check_cli(cli, catalogue, "contains", "Hit", rows, displays)
    between_rows = [rows[index] for index in between]
    if between_rows != [b"AHitA", b"Middle", b"ZHitZ"]:
        raise RuntimeError("alias was not merged between ordinary Contains hits")
    # Verify a one-row page followed by the same query's complete oracle.
    check_cli(cli, catalogue, "starts", "3D", rows, displays, 1)


def alias_boundary_checks(test, build, output):
    boundaries = (0, 1, 8, 9, 24, 70)
    evidence = {}
    for count in boundaries:
        definitions = output / f"alias-{count}-definitions"
        if definitions.exists():
            shutil.rmtree(definitions)
        shutil.copytree(ROOT / "assets/defs", definitions)
        overrides = definitions / "name_overrides.csv"
        with overrides.open("a", encoding="utf-8", newline="") as stream:
            for index in range(count):
                stream.write(f"Raw{index:03d},Alias {index:03d}\n")
        dat = output / f"alias-{count}.dat"
        records = "\n".join(
            f'    <rom name="Raw{index:03d}.lha" size="{index + 1}" '
            f'crc="{index + 1:08x}"/>' for index in range(max(count, 1))
        )
        dat.write_text(
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<datafile>\n  <header>\n'
            '    <name>Commodore Amiga - WHDLoad - Games</name>\n'
            '    <description>Commodore Amiga - WHDLoad - Games</description>\n'
            '    <version>alias-boundary</version>\n'
            '    <date>2026-12-28</date>\n  </header>\n'
            '  <machine name="AliasBoundaries"><description>AliasBoundaries</description>\n'
            f'{records}\n  </machine>\n</datafile>\n',
            encoding="utf-8",
        )
        catalogue = output / f"alias-{count}.cat"
        run([build.resolve(), definitions, "Games", dat, catalogue])
        result = run([test.resolve(), catalogue, str(count)])
        evidence[str(count)] = result.stdout.strip()
    return evidence


def main(test, cli, build, alias_test, mode):
    output = ROOT / "build/search-runtime" / mode
    output.mkdir(parents=True, exist_ok=True)
    evidence = {"mode": mode, "packs": {}}
    for pack, filename in PACKS:
        catalogue = output / f"{pack}.cat"
        run([build.resolve(), "assets/defs", pack,
             ROOT / "assets/dats" / filename, catalogue])
        rows, displays = decode(catalogue)
        check_cli(cli, catalogue, "starts", "", rows, displays)
        if rows:
            sample = displays.get(0, rows[0]).decode()[:12]
            check_cli(cli, catalogue, "starts", sample, rows, displays)
            check_cli(cli, catalogue, "exact", sample, rows, displays)
        check_cli(cli, catalogue, "contains", "unlikely-search-text",
                  rows, displays)
        raw_exceptions, alias_exceptions = preparation_counts(rows, displays)
        evidence["packs"][pack] = {
            "titles": len(rows),
            "aliases": len(displays),
            "raw_prefix_exceptions": raw_exceptions,
            "search_alias_exceptions": alias_exceptions,
        }
        if pack == "Demos":
            single_letter = check_cli(
                cli, catalogue, "exact", "S", rows, displays)
            if len(single_letter) != 1:
                raise RuntimeError("single-letter S demo was not preserved")
        if pack == "Games":
            prefixes = hardcoded_games(cli, catalogue, rows, displays)
            evidence["distinct_raw_prefixes"] = len(prefixes)
            disposable = output / "Games-search-test.cat"
            shutil.copyfile(catalogue, disposable)
            test_result = run([test.resolve(), disposable])
            evidence["search_c_test"] = test_result.stdout.strip()
    synthetic_checks(cli, build, output)
    alias_evidence = alias_boundary_checks(alias_test, build, output)
    for arguments in (["=Lotus*"], ["\\"], ["---"]):
        run([cli.resolve(), output / "Games.cat", *arguments], expected=20)
    print("PASS search " + mode + ": ordered all-pack, aliases, pages and CLI")
    evidence["binary_bytes"] = {
        "search_test": test.stat().st_size,
        "alias_preparation_test": alias_test.stat().st_size,
        "catalogue_search": cli.stat().st_size,
        "catalogue_build": build.stat().st_size,
    }
    evidence["alias_boundaries"] = alias_evidence
    return evidence


if __name__ == "__main__":
    try:
        result = main(*[Path(value) for value in sys.argv[1:5]],
                      sys.argv[5])
        print(json.dumps(result, indent=2))
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
