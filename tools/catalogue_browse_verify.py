#!/usr/bin/env python3
"""Verify the resident browser through its public script command loop."""
from pathlib import Path
import json
import tempfile
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import catalogue_v2_reference as reference  # noqa: E402
from catalogue_v2_verify import decode_image  # noqa: E402

PACKS = tuple(reference.v1.PACK_FILES)


def run(arguments, script=b"", expected=0):
    result = subprocess.run(
        [str(value) for value in arguments], cwd=ROOT,
        input=script, capture_output=True
    )
    if result.returncode != expected:
        raise RuntimeError(
            f"{arguments}: exit {result.returncode}, expected {expected}\n"
            f"{result.stdout!r}\n{result.stderr!r}"
        )
    return (result.stdout.replace(b"\r\n", b"\n"),
            result.stderr.replace(b"\r\n", b"\n"))


def parse_rows(output):
    rows = []
    for line in output.splitlines():
        if line.startswith(b"ROW "):
            parts = line.split(b" ", 3)
            if len(parts) != 4:
                raise RuntimeError(f"malformed row: {line!r}")
            rows.append((int(parts[1]), int(parts[2]), parts[3]))
    return rows


def build_inputs(writer_v2, writer_v1, output):
    decoded = {}
    for pack, filename in reference.v1.PACK_FILES.items():
        v1 = output / f"{pack}.v1.cat"
        v2 = output / f"{pack}.v2.cat"
        run([writer_v1, ROOT / "assets/defs", pack,
             ROOT / "assets/dats" / filename, v1])
        run([writer_v2, ROOT / "assets/defs", pack,
             ROOT / "assets/dats" / filename, v2])
        decoded[pack] = decode_image(
            v2.read_bytes(), v2.name, collect_search=True)
    return decoded


def check_blank(client, output, decoded, v2, page_size):
    options = ["--page-size", str(page_size)]
    if v2:
        options += ["--v2", "--cache-policy", "auto", "--cache", "0"]
    stdout, _ = run([client, *options, output / ("Games.v2.cat" if v2
                                                   else "Games.v1.cat")],
                    b"quit\n")
    expected = decoded["Games"]["titles"][:page_size]
    actual = parse_rows(stdout)
    if len(actual) != len(expected):
        raise RuntimeError(
            f"{'v2' if v2 else 'v1'} blank row count: "
            f"{len(actual)}, expected {len(expected)}")
    for position, (row_position, title_index, display) in enumerate(actual):
        title = expected[position]
        if row_position != position + 1 or title_index != title["index"] or \
                display != title["display"]:
            raise RuntimeError(f"blank row mismatch: {actual[position]!r}")
    ready = b"READY format=" + (b"v2" if v2 else b"v1")
    if stdout.find(ready) > stdout.find(b"PAGE "):
        raise RuntimeError("READY must precede the decoded blank page")


def check_session(client, output, decoded, v2):
    suffix = "v2" if v2 else "v1"
    script = (
        b"query Lotus\n"
        b"mode contains\n"
        b"mode exact\n"
        b"inspect 1\n"
        b"query nonexistent-title\n"
        b"clear\n"
        b"next\n"
        b"pack Demos\n"
        b"pack Games\n"
        b"pack Missing.cat\n"
        b"pack Demos\n"
        b"query \n"
        b"query " + b"x" * 1100 + b"\n"
        b"quit\n"
    )
    arguments = [client, "--page-size", "10", "--cache", "80"]
    if v2:
        arguments += ["--v2", "--cache-policy", "page"]
    arguments.append(output / f"Games.{suffix}.cat")
    stdout, _ = run(arguments, script)
    required = (
        b"MATCHES 1 MODE exact\n",
        b"MATCHES 0 MODE exact\n",
        b"VARIANTS ",
        b"ERROR open=",
        b"ERROR unloaded retry-or-quit\n",
        b"ERROR line-too-long\n",
        b"READY format=" + suffix.encode(),
    )
    for marker in required:
        if marker not in stdout:
            raise RuntimeError(f"{suffix}: missing output marker {marker!r}")
    if b"ERROR line-too-long\nERROR query" in stdout:
        raise RuntimeError("overlong line tail was executed")
    lotus = decoded["Games"]["reader"].query("exact", b"Lotus")
    if len(lotus) != 1:
        raise RuntimeError("expected independent Lotus exact hit")
    title = decoded["Games"]["titles"][lotus[0]]
    names = [decoded["Games"]["archives"][variant]["name"]
             for variant in range(title["first_variant"],
                                  title["first_variant"] +
                                  title["variant_count"])]
    expected = [b"VAR %d " % (title["first_variant"] + i) + name
                for i, name in enumerate(names)]
    if [line for line in stdout.splitlines() if line.startswith(b"VAR ")] != expected:
        raise RuntimeError(f"{suffix}: wrong variant order or archive name")


def compare_formats(client, output):
    script = (
        b"query Lotus\nmode contains\nnext\nrestart\n"
        b"inspect 1\nclear\nnext\nquit\n"
    )
    v1, _ = run(
        [client, "--page-size", "20", output / "Games.v1.cat"], script)
    v2, _ = run(
        [client, "--v2", "--page-size", "20", "--cache-policy", "page",
         "--cache", "80", output / "Games.v2.cat"], script)
    normalised_v1 = v1.replace(b"READY format=v1", b"READY format=v?")
    normalised_v2 = v2.replace(b"READY format=v2", b"READY format=v?")
    if normalised_v1 != normalised_v2:
        raise RuntimeError("v1/v2 browser rows, archives or script state differ")


def failure_checks(client, output, mode):
    run([client, output / "Games.v2.cat"], b"", expected=20)
    run([client, "--v2", output / "Games.v1.cat"], b"", expected=20)
    run([client, "--unknown"], b"", expected=20)
    games = output / "Games.v2.cat"
    for flags in (["--v2", "--index", "chars"], ["--v2", "--index-budget", 1],
                  ["--index", "both", "--index-budget", 81920],
                  ["--v2", "--index", "invalid", "--index-budget", 1]):
        run([client, *flags, games], expected=20)
    script = b"mode contains\nquery LO\nnext\nquit\n"
    args = [client, "--v2", "--cache-policy", "page", "--cache", 80]
    baseline, _ = run([*args, games], script)
    for budget, selected in ((1, 0), (81920, 4)):
        report = output / f"index-{budget}.jsonl"
        actual, _ = run([*args, "--index", "both", "--index-budget", budget,
                         "--timing-file", report, games], script)
        data = list(map(json.loads, report.read_bytes().splitlines()))
        index, = (row for row in data if row["type"] == "index")
        storage, = (row for row in data if row["type"] == "storage")
        if (actual != baseline or index["selected"] != selected
                or index["bytes"] > budget or bool(index["bytes"]) != bool(selected)
                or bool(index["fallback"]) == bool(selected) or storage["payload"] != 80):
            raise RuntimeError("incorrect index selection, fallback or cache budget")
    # Reports must never truncate an existing input, even via a path alias.
    original = output / "Games.v1.cat"
    before = original.read_bytes()
    run([client, "--timing-file", original, original], expected=20)
    if original.read_bytes() != before:
        raise RuntimeError("timing path replaced its input")
    stdout, _ = run(
        [client, output / "Games.v1.cat"],
        b"inspect 21\nunknown thing\nquit\n")
    if b"ERROR inspect-row" not in stdout or b"ERROR unknown-command" not in stdout:
        raise RuntimeError("invalid commands were not rejected")
    long_query = b"q" * 2000
    stdout, _ = run(
        [client, output / "Games.v1.cat"],
        b"query " + long_query + b"\nquit\n")
    if stdout.count(b"ERROR line-too-long") != 1:
        raise RuntimeError("overlong redirected command was not handled once")
    if mode == "debug":
        report = output / "failure.jsonl"
        run([client, "--v2", "--cache-policy", "page", "--cache", "80",
             "--fail-search-allocation", "0",
             "--timing-file", report, output / "Games.v2.cat"],
            b"", expected=20)
        records = [
            json.loads(line)
            for line in report.read_text(encoding="utf-8").splitlines()
        ]
        memory = next(
            row for row in records
            if row["type"] == "memory" and row["phase"] == "after_close")
        if memory["live_blocks"] != 0:
            raise RuntimeError("mandatory failure leaked client blocks")
        report.unlink()
        run([client, "--v2", "--cache-policy", "page", "--cache", "80",
             "--fail-search-allocation", "1",
             "--timing-file", report, output / "Games.v2.cat"],
            b"query Lotus\nquit\n")
        records = [
            json.loads(line)
            for line in report.read_text(encoding="utf-8").splitlines()
        ]
        storage = next(row for row in records if row["type"] == "storage")
        memory = next(
            row for row in records
            if row["type"] == "memory" and row["phase"] == "after_close")
        if storage["selected"] != 1 or storage["payload"] != 0 or \
                storage["fallback"] != 4 or memory["live_blocks"] != 0:
            raise RuntimeError("optional allocation fallback or cleanup failed")
        report.unlink()


def all_pack_search(client, output, decoded):
    for pack in PACKS:
        titles = decoded[pack]["titles"]
        for version in ("v1", "v2"):
            args = [client] + (["--v2"] if version == "v2" else [])
            path = output / f"{pack}.{version}.cat"
            script = b"next\n" * ((len(titles) - 1) // 20)
            stdout, _ = run([*args, path], script + b"query unlikely-search-text")
            expected = [(i % 20 + 1, t["index"], t["display"])
                        for i, t in enumerate(titles)]
            if parse_rows(stdout) != expected or b"MATCHES 0 MODE starts" not in stdout:
                raise RuntimeError(f"{pack} {version}: page or EOF mismatch")
            bad = output / "corrupt.cat"
            bad.write_bytes(b"bad")
            script = (b"pack " + str(bad).encode() + b"\nrestart\nclear\n"
                      b"pack Missing.cat\npack " + str(path).encode() +
                      b"\nquery Lotus\nquery ---\ninspect 1\n"
                      b"query a\x00quit\nquery \xff\nquit\n")
            stdout, _ = run([*args, path], script)
            if (stdout.count(b"READY ") != 2 or b"ERROR inspect-row" not in stdout
                    or b"ERROR line-too-long" not in stdout
                    or stdout.count(b"ERROR unloaded") != 4):
                raise RuntimeError(f"{pack} {version}: stale page or failed retry")


def check_edit_pages(client, output, pack, decoded):
    """Verify all rows, page boundaries and restarts after edits and forks."""
    titles = decoded["titles"]
    commands = (
        b"query L", b"query Lo", b"query Lot", b"query Lotu", b"query Lotus",
        b"query Lot", b"query Lotto", b"query Lo", b"mode exact",
        b"query Lotus", b"mode contains", b"query L", b"query l-",
        b"query LO", b"query LOT", b"query LOTU", b"query LOTUS",
        b"query LOTU", b"query LOT", b"query LOTX", b"query LOTUS",
        b"query LO", b"query 4th", b"query 4th and", b"query 4th and Inches",
        b"query 4th", b"query mansion", b"mode starts", b"query IK+",
    )
    mode = b"starts"
    edits = []
    query = b""
    for command in commands:
        action, value = command.split(b" ", 1)
        if action == b"mode":
            mode = value
        else:
            query = value
        edits.append((command, mode, decoded["reader"].query(mode.decode(), query)))
    for size in (1, 10, 20):
        script, lines = [], []

        def page(indices, start):
            end = min(start + size, len(indices))
            lines.append(b"PAGE %d %d" % (start, end))
            for position, index in enumerate(indices[start:end], 1):
                lines.append(b"ROW %d %d %s" % (
                    position, index, titles[index]["display"]))
            lines.append(b"MORE yes" if end < len(indices) else b"MORE no")

        page(range(len(titles)), 0)
        for command, mode, indices in edits:
            script.append(command)
            lines.append(b"MATCHES %d MODE %s" % (len(indices), mode))
            page(indices, 0)
            for start in range(size, len(indices), size):
                script.append(b"next")
                page(indices, start)
            if len(indices) > size:
                script.append(b"restart")
                page(indices, 0)
        script.append(b"quit")
        for policy, budget in (("disabled", 0), ("page", 80),
                               ("bitmap", 363), ("packed", 5808)):
            for kind in (None, "chars", "pairs", "text", "both"):
                flags = ["--index", kind, "--index-budget", 131072] if kind else []
                actual, _ = run([client, "--v2", "--cache-policy", policy,
                                 "--cache", budget, "--page-size", size, *flags,
                                 output / f"{pack}.v2.cat"], b"\n".join(script) + b"\n")
                if actual.splitlines()[1:] != lines:
                    raise RuntimeError(
                        f"edit replay mismatch: {pack} {policy} {size} {kind}")


def main(client, writer_v2, writer_v1, mode):
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as scratch:
        verify(client, writer_v2, writer_v1, mode, Path(scratch))


def verify(client, writer_v2, writer_v1, mode, output):
    decoded = build_inputs(writer_v2, writer_v1, output)
    for page_size in (1, 10, 20):
        check_blank(client, output, decoded, False, page_size)
        check_blank(client, output, decoded, True, page_size)
    check_session(client, output, decoded, False)
    check_session(client, output, decoded, True)
    compare_formats(client, output)
    failure_checks(client, output, mode)
    all_pack_search(client, output, decoded)
    for pack in PACKS:
        check_edit_pages(client, output, pack, decoded[pack])
    print(json.dumps({
        "mode": mode,
        "packs": len(PACKS),
        "page_capacities": [1, 10, 20],
        "backends": ["v1", "v2"],
        "scripted_switches": 4,
        "result": "pass",
    }, sort_keys=True))


if __name__ == "__main__":
    if len(sys.argv) != 5:
        raise SystemExit(
            "usage: catalogue_browse_verify.py browser writer-v2 writer-v1 mode"
        )
    main(*(Path(item) for item in sys.argv[1:4]), sys.argv[4])
