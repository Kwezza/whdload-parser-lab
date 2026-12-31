"""Prepare or check a connected Amiga browser replay. No remote operations."""
import argparse
import hashlib
import json
import re
import shutil
import statistics
import subprocess
from pathlib import Path

from summarize_browse_benchmark import milliseconds

ROOT = Path(__file__).resolve().parents[1]
PACKS = ("Games", "Demos")
OPTIONS = ("", "--v2", "--v2 --cache-policy page --cache 80",
           "--v2 --cache-policy packed --cache 5808")


def schedule():
    """Alternate a shared v1 control before/after all three v2 trials."""
    for pack in PACKS:
        for pair in range(8):
            for strategy in (range(4) if pair % 2 else reversed(range(4))):
                yield pack, pair, strategy, f"{pack[0]}{pair}{strategy}"


def stage(directory, remote, inputs):
    if not re.fullmatch(r"Workbench:WHDBench/[A-Za-z0-9_-]{1,30}", remote):
        raise ValueError("use a fresh short Workbench:WHDBench child")
    up = directory / "up"
    up.mkdir(parents=True)
    for pack in (*PACKS, "GamesBeta", "DemosBeta", "Magazines"):
        for version in (1, 2):
            shutil.copy(inputs / f"{pack}.v{version}.cat", up)
    for mode, name in (("release", "br"), ("profile", "pr")):
        shutil.copy(ROOT / "build/amiga" / mode / "catalogue_browse", up / name)
    shutil.copy(ROOT / "build/amiga/release/search_v2_test", up / "test5")

    def write(name, lines):
        (up / name).write_bytes(("\n".join(lines) + "\n").encode("ascii"))

    start = ["FailAt 5", "Stack 65536", "CD " + remote]
    write("compact", start + [
        f"test5 >>checks --compact {path.name} {path.name.replace('v2', 'v1')}"
        for path in sorted(up.glob("*.v2.cat"))])
    for pack in PACKS:
        suffix = "_demos" if pack == "Demos" else ""
        fixture = ROOT / f"tests/fixtures/catalogue_browse_replay{suffix}.txt"
        lines = fixture.read_text().splitlines()
        lines.insert(7, "next")
        write(pack[0] + "in", lines)
        write(pack[0] + "quick", lines[:-3] + ["quit"])
    commands = start.copy()
    for pack, pair, strategy, tag in schedule():
        program = "pr" if pair == 7 else "br"
        script = pack[0] + ("in" if pair in (0, 7) else "quick")
        commands.extend([
            "Echo >>log " + tag,
            f"{program} <{script} >>out {OPTIONS[strategy]} --timing-file "
            f"{tag} {pack}.v{1 if not strategy else 2}.cat",
            "Type >>raw " + tag])
    write("run5", commands)
    # Keep the long traversal separate from the per-row timing log.
    write("turns", ["pack Demos", "pack Games"] * 3 + ["quit"])
    write("pages", ["next"] * 145 + ["pack Demos"] + ["next"] * 39 + ["quit"])
    commands = start.copy()
    for index, version in enumerate((1, 2, 2, 1)):
        options = "" if version == 1 else "--v2 --cache 80 --cache-policy page"
        commands.append(f"br <turns >>swout {options} --timing-file sw{index} Games.v{version}.cat")
        if index < 2:
            commands.append(f"br <pages >pages{version} {options} Games.v{version}.cat")
    write("extra", commands)
    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in up.iterdir()}
    (directory / "manifest.json").write_text(json.dumps(hashes, indent=2))


def metrics(rows):
    """Use direct intervals for edits and sums only for disjoint work."""
    ops = [r for r in rows if r["type"] == "operation"]
    for seq, row in enumerate(ops, 1):
        if (row["sequence"] != seq or row["frequency"] != rows[0]["frequency"]
                or row["operations"] != 1):
            raise ValueError("invalid operation record")
        milliseconds(row)

    def values(name):
        return [milliseconds(r) for r in ops if r["name"] == name]

    queries = values("query")
    edits = values("edit_to_flush")
    pages = values("page_indices")
    if len(queries) != 12 or len(edits) != 12 or len(pages) != 15:
        raise ValueError("incomplete replay")
    result = {name: values(name)[0] for name in
              ("ready", "open_to_flush", "blank_query", "close", "page_output")}
    result.update(first_decode=sum(values("display_decode")[:20]),
                  typing=sum(queries[:5]), typing_flush=sum(edits[:5]),
                  worst_edit=max(edits[:5]), backspace=edits[5], clear=edits[6],
                  next_indices=pages[8], contains=queries[8],
                  contains_indices=pages[10], contains_flush=edits[8],
                  exact=edits[9], miss=edits[10], inspect=sum(values("inspect_decode")))
    result.update({f"key{i+1}": t for i, t in enumerate(queries[:5])})
    return result


def check(directory, client):
    """Compare every byte of native script output with the tested host client."""
    tags = (directory / "log").read_text().splitlines()
    if tags != [tag for *_, tag in schedule()]:
        raise ValueError("unexpected job order")
    sessions = []
    for line in (directory / "raw").read_bytes().splitlines():
        row = json.loads(line)
        if row["type"] == "header":
            sessions.append([])
        sessions[-1].append(row)
    output = (directory / "out").read_bytes()
    result = {}
    up = directory / "up"
    for rows, (pack, pair, strategy, tag) in zip(sessions, schedule(), strict=True):
        form = "v2" if strategy else "v1"
        header = rows[0]
        if (header["format"] != form or header["cache"] != (0, 0, 80, 5808)[strategy]
                or header["stack_upper"] - header["stack_lower"] < 65536):
            raise ValueError(tag + " unexpected client header")
        script = pack[0] + ("in" if pair in (0, 7) else "quick")
        expected = subprocess.check_output(
            [client, *OPTIONS[strategy].split(), up / f"{pack}.{form}.cat"],
            input=(up / script).read_bytes()).replace(b"\r\n", b"\n")
        if b"ERROR " in expected or not output.startswith(expected):
            raise ValueError(tag + " client output mismatch")
        output = output[len(expected):]
        storage = [r for r in rows if r["type"] == "storage"]
        if strategy and (not storage or storage[0]["selected"] != strategy or
                         storage[0]["payload"] != (0, 0, 80,
                             5808 if pack == "Games" else 1594)[strategy]):
            raise ValueError(tag + " wrong cache")
        group = result.setdefault(pack + str(strategy), {})
        if pair == 7:
            memory = [r for r in rows if r["type"] in ("memory", "system")]
            if memory[-1]["phase"] != "after_close" or memory[-1]["live_blocks"]:
                raise ValueError(tag + " cleanup failed")
            group["profile"] = memory
        elif pair:
            for key, value in metrics(rows).items():
                group.setdefault(key, []).append(value)
        else:
            group["warm_switch_ms"] = [milliseconds(r) for r in rows
                                       if r.get("name") == "pack_switch"]
    if output:
        raise ValueError("trailing client output")
    for group in result.values():
        for key in set(group) - {"profile", "warm_switch_ms"}:
            series = group[key]
            group[key] = [round(f(series), 4) for f in (min, statistics.median, max)]
    return result


def check_extra(directory, client):
    """Validate complete traversal, then reduce six switches per direction."""
    up = directory / "up"
    output = (directory / "swout").read_bytes()
    switches = {"v1": [[], []], "v2": [[], []]}
    for i, version in enumerate(("v1", "v2", "v2", "v1")):
        args = [client, *(OPTIONS[2].split() if version == "v2" else []),
                up / f"Games.{version}.cat"]
        expected = subprocess.check_output(
            args, input=(up / "turns").read_bytes()).replace(b"\r\n", b"\n")
        if not output.startswith(expected) or b"ERROR " in expected:
            raise ValueError("switch replay differs")
        output = output[len(expected):]
        if i < 2:
            pages = subprocess.check_output(
                args, input=(up / "pages").read_bytes()).replace(b"\r\n", b"\n")
            if (pages != (directory / ("pages" + version[1])).read_bytes()
                    or pages.count(b"\nROW ") != 3701 or b"ERROR " in pages):
                raise ValueError("full traversal differs")
        rows = [json.loads(line) for line in (directory / f"sw{i}").read_bytes().splitlines()]
        values = [milliseconds(r) for r in rows if r.get("name") == "pack_switch"]
        if len(values) != 6 or rows[0]["format"] != version:
            raise ValueError("wrong switch count or version")
        for direction in (0, 1):
            switches[version][direction].extend(values[direction::2])
    if output:
        raise ValueError("unexpected switch output")
    return switches


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--stage", metavar="REMOTE")
    parser.add_argument("--inputs", type=Path)
    parser.add_argument("--client", type=Path,
                        default=ROOT / "build/host/release/catalogue_browse.exe")
    parser.add_argument("--extra", action="store_true")
    args = parser.parse_args()
    if args.stage:
        if not args.inputs:
            parser.error("--stage requires --inputs")
        stage(args.directory, args.stage, args.inputs)
    else:
        function = check_extra if args.extra else check
        print(json.dumps(function(args.directory, args.client), indent=2))
