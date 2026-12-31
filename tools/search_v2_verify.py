#!/usr/bin/env python3
"""Independent all-pack verification for resident catalogue-v2 search."""
from pathlib import Path
import hashlib
import json
import shutil
import tempfile
from concurrent.futures import ThreadPoolExecutor
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import catalogue_v2_reference as reference  # noqa: E402
from catalogue_v2_verify import decode_image  # noqa: E402


def run(arguments, expected=0):
    result = subprocess.run(
        [str(value) for value in arguments], cwd=ROOT,
        capture_output=True, text=True
    )
    if result.returncode != expected:
        raise RuntimeError(
            f"{arguments}: exit {result.returncode}, expected {expected}\n"
            f"{result.stdout}{result.stderr}"
        )
    return result


def cli_rows(cli, catalogue, mode, query, limit=1000000):
    result = run([
        cli, "--mode", mode, "--limit", str(limit), catalogue, query
    ])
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


def check_cli(cli, catalogue, decoded, mode, query, limit=1000000):
    wanted = decoded["reader"].query(mode, query.encode("utf-8"))
    actual, total, more = cli_rows(cli, catalogue, mode, query, limit)
    indexes = [index for index, _ in actual]
    if indexes != wanted[:limit] or total != len(wanted):
        raise RuntimeError(
            f"{catalogue}: {mode} {query!r}: {indexes}/{total}, "
            f"expected {wanted[:limit]}/{len(wanted)}"
        )
    if (more == "yes") != (limit < len(wanted)):
        raise RuntimeError(f"{catalogue}: incorrect more for {query!r}")
    for index, text in actual:
        expected = decoded["titles"][index]["display"].decode("utf-8")
        if text != expected:
            raise RuntimeError(
                f"{catalogue}: title {index} displayed {text!r}, "
                f"expected {expected!r}"
            )


def syntax_checks(cli, catalogue, decoded):
    cases = [
        ("Lotus*", "starts", "Lotus"),
        ("*Lotus*", "contains", "Lotus"),
        ("=Lotus", "exact", "Lotus"),
        ("\\*Lotus", "starts", "*Lotus"),
        ("\\=Lotus", "starts", "=Lotus"),
    ]
    for argument, mode, literal in cases:
        result = run([cli, "--limit", "1000000", catalogue, argument])
        indexes = [
            int(line.split("\t", 1)[0])
            for line in result.stdout.splitlines() if "\t" in line
        ]
        expected = decoded["reader"].query(mode, literal.encode("utf-8"))
        if indexes != expected:
            raise RuntimeError(
                f"{catalogue}: syntax {argument!r}: {indexes}, "
                f"expected {expected}"
            )
    for argument in ("=Lotus*", "\\", "---"):
        run([cli, catalogue, argument], expected=20)


def synthetic_checks(test, cli, writer, output, mode):
    definitions = output / "synthetic-definitions"
    shutil.copytree(ROOT / "assets/defs", definitions)
    with (definitions / "name_overrides.csv").open(
            "a", encoding="utf-8", newline="") as stream:
        stream.write("A-Train,A Different Journey\n")
    dat = output / "Synthetic-Games.dat"
    dat.write_text(
        """<?xml version="1.0" encoding="UTF-8"?>
<datafile>
  <header>
    <name>Commodore Amiga - WHDLoad - Games</name>
    <description>Commodore Amiga - WHDLoad - Games</description>
    <version>search-v2</version>
    <date>2026-12-31</date>
  </header>
  <machine name="SearchV2"><description>SearchV2</description>
    <rom name="A-Train.lha" size="1" crc="00000001"/>
    <rom name="Other.lha" size="2" crc="00000002"/>
  </machine>
</datafile>
""", encoding="utf-8"
    )
    catalogue = output / "Synthetic.v2.cat"
    run([writer, definitions, "Games", dat, catalogue])
    decoded = decode_image(
        catalogue.read_bytes(), catalogue.name, collect_search=True
    )
    exceptions = decoded["search_exceptions"]
    if [row["kind"] for row in exceptions] != [1, 2]:
        raise RuntimeError(
            f"synthetic raw/display exceptions not produced: {exceptions}"
        )
    c_catalogue = output / "Synthetic.search-test.v2.cat"
    shutil.copyfile(catalogue, c_catalogue)
    digest_before = hashlib.sha256(c_catalogue.read_bytes()).digest()
    source_mode = c_catalogue.stat().st_mode
    files_before = {path.name for path in output.iterdir()}
    c_catalogue.chmod(0o444)
    try:
        result = run([test, c_catalogue])
    finally:
        c_catalogue.chmod(source_mode)
    if hashlib.sha256(c_catalogue.read_bytes()).digest() != digest_before:
        raise RuntimeError("search_v2_test changed its source catalogue")
    if {path.name for path in output.iterdir()} != files_before:
        raise RuntimeError("search_v2_test left an owned copy behind")
    for mode, query in (
            ("starts", "A"), ("starts", "AT"),
            ("exact", "A-Train"), ("starts", "A Different"),
            ("contains", "Different")):
        check_cli(cli, catalogue, decoded, mode, query)
    actual, _, _ = cli_rows(
        cli, catalogue, "starts", "A", limit=1000000
    )
    if len(actual) != 1 or actual[0][0] != 0:
        raise RuntimeError("raw/display exception sources were not deduplicated")
    return result.stdout.strip()


def main(test, cli, writer, v1_writer, mode):
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        verify(test, cli, writer, v1_writer, mode, Path(directory))


def verify(test, cli, writer, v1_writer, mode, output):
    evidence = {"mode": mode, "packs": {}}
    for pack, filename in reference.v1.PACK_FILES.items():
        catalogue = output / f"{pack}.v2.cat"
        catalogue_v1 = output / f"{pack}.v1.cat"
        run([
            writer, ROOT / "assets/defs", pack,
            ROOT / "assets/dats" / filename, catalogue
        ])
        run([
            v1_writer, ROOT / "assets/defs", pack,
            ROOT / "assets/dats" / filename, catalogue_v1
        ])
        decoded = decode_image(
            catalogue.read_bytes(), catalogue.name, collect_search=True
        )
        c_catalogue = output / f"{pack}.search-test.v2.cat"
        shutil.copyfile(catalogue, c_catalogue)
        c_catalogue_v1 = output / f"{pack}.search-test.v1.cat"
        shutil.copyfile(catalogue_v1, c_catalogue_v1)
        v2_digest = hashlib.sha256(c_catalogue.read_bytes()).digest()
        v1_digest = hashlib.sha256(catalogue_v1.read_bytes()).digest()
        files_before = {path.name for path in output.iterdir()}
        c_catalogue.chmod(0o444)
        c_catalogue_v1.chmod(0o444)
        try:
            test_result = run([test, c_catalogue, c_catalogue_v1])
            if pack == "Games":
                with ThreadPoolExecutor(max_workers=2) as pool:
                    jobs = [pool.submit(run, [test, "--compact", c_catalogue,
                                              c_catalogue_v1]) for _ in range(2)]
                    for job in jobs:
                        job.result()
        finally:
            c_catalogue.chmod(0o666)
            c_catalogue_v1.chmod(0o666)
        if hashlib.sha256(c_catalogue.read_bytes()).digest() != v2_digest:
            raise RuntimeError(f"{pack}: source v2 catalogue changed")
        if hashlib.sha256(c_catalogue_v1.read_bytes()).digest() != v1_digest:
            raise RuntimeError(f"{pack}: source v1 catalogue changed")
        if {path.name for path in output.iterdir()} != files_before:
            raise RuntimeError(f"{pack}: owned test copy was left behind")
        titles = decoded["titles"]
        check_cli(cli, catalogue, decoded, "starts", "")
        check_cli(cli, catalogue, decoded, "contains", "unlikely-search-text")
        if titles:
            sample = titles[0]["display"].decode("utf-8")[:12]
            check_cli(cli, catalogue, decoded, "starts", sample)
            check_cli(cli, catalogue, decoded, "exact", sample)
        distinct = [
            row for row in titles if row["display_kind"] == 3
        ]
        if distinct:
            spelling = distinct[0]["display"].decode("utf-8")
            check_cli(cli, catalogue, decoded, "starts", spelling)
            check_cli(cli, catalogue, decoded, "exact", spelling)
            check_cli(cli, catalogue, decoded, "contains", spelling)
        check_cli(cli, catalogue, decoded, "starts", "Lotus", 1)
        evidence["packs"][pack] = {
            "titles": len(titles),
            "exceptions": len(decoded["search_exceptions"]),
            "distinct_displays": len(distinct),
            "c_test": test_result.stdout.strip(),
        }
        if pack == "Games":
            expected_counts = (
                len(decoded["reader"].query(
                    "starts", b"Lotus")),
                len(decoded["reader"].query(
                    "exact", b"Lotus")),
                len(decoded["reader"].query(
                    "contains", b"Lotus")),
            )
            if expected_counts != (3, 1, 3):
                raise RuntimeError(
                    f"Games Lotus oracle changed: {expected_counts}"
                )
            syntax_checks(cli, catalogue, decoded)
            for query_mode, query in (
                    ("starts", "4th&Inches"),
                    ("exact", "IK+"),
                    ("exact", "IK"),
                    ("starts", "StripPoker2"),
                    ("starts", "Maniac Mansion"),
                    ("contains", "4th and Inches")):
                check_cli(cli, catalogue, decoded, query_mode, query)
    evidence["synthetic_c_test"] = synthetic_checks(
        test, cli, writer, output, mode
    )
    print("PASS search v2 " + mode + ": differential and CLI all-pack")
    print(json.dumps(evidence, indent=2, sort_keys=True))


if __name__ == "__main__":
    try:
        main(*[Path(value) for value in sys.argv[1:5]], sys.argv[5])
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
