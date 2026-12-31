#!/usr/bin/env python3
"""Run the real catalogue_browse command through paired scripted sessions."""
from pathlib import Path
import argparse
import hashlib
import json
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def operation_script(fixture: Path, page_count: int) -> bytes:
    script = fixture.read_bytes()
    lines = script.splitlines()
    replay = []
    paged = False
    for line in lines:
        replay.append(line)
        if line == b"clear" and not paged:
            replay.extend([b"next"] * max(0, page_count - 1))
            paged = True
    return b"\n".join(replay) + b"\n"


def run_one(client: Path, catalogue: Path, arguments: list[str],
            script: bytes, report: Path) -> tuple[bytes, list[dict], float]:
    started = time.perf_counter_ns()
    result = subprocess.run(
        [str(client), *arguments, "--timing-file", str(report),
         str(catalogue)],
        cwd=ROOT, input=script, capture_output=True
    )
    session_ns = time.perf_counter_ns() - started
    if result.returncode:
        raise RuntimeError(
            f"{client}: exit {result.returncode}\n"
            f"{result.stdout!r}\n{result.stderr!r}")
    records = [
        json.loads(line)
        for line in report.read_text(encoding="utf-8").splitlines()
        if line
    ]
    return result.stdout, records, session_ns / 1_000_000.0


def normalise_output(output: bytes) -> bytes:
    return output.replace(b"\r\n", b"\n").replace(
        b"READY format=v1", b"READY format=v?").replace(
            b"READY format=v2", b"READY format=v?")


def identity(output: bytes) -> dict:
    output = normalise_output(output)
    return {
        "sha256": hashlib.sha256(output).hexdigest(),
        "rows": output.count(b"\nROW "),
        "variants": output.count(b"\nVAR "),
        "matches": output.count(b"\nMATCHES "),
        "ready": output.count(b"READY format="),
        "errors": output.count(b"ERROR "),
    }


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument("--client", required=True, type=Path)
    parser.add_argument("--v1", required=True, type=Path)
    parser.add_argument("--v2", required=True, type=Path)
    parser.add_argument("--pack", required=True, choices=("Games", "Demos"))
    parser.add_argument("--titles", required=True, type=int)
    parser.add_argument("--pairs", type=int, default=6)
    parser.add_argument("--warmup", type=int, default=1)
    parser.add_argument("--page-size", type=int, default=20)
    parser.add_argument("--condition", choices=("c0", "page", "packed"),
                        required=True)
    parser.add_argument("--output", required=True, type=Path)
    return parser.parse_args()


def backend_arguments(condition: str, backend: str, page_size: int):
    base = ["--page-size", str(page_size), "--cache", "0"]
    if backend == "v1":
        return base
    if condition == "c0":
        return [*base, "--v2", "--cache-policy", "disabled"]
    if condition == "page":
        return ["--page-size", str(page_size), "--cache", "80",
                "--v2", "--cache-policy", "page"]
    return ["--page-size", str(page_size), "--cache", "5808",
            "--v2", "--cache-policy", "packed"]


def main():
    arguments = parse_args()
    if not 1 <= arguments.page_size <= 20 or arguments.titles < 1 or arguments.warmup < 0:
        raise SystemExit("invalid page size, titles or warmup")
    if arguments.pairs != 6 or arguments.pairs % 2:
        raise SystemExit("benchmark requires six balanced pairs")
    if arguments.output.exists():
        raise SystemExit(f"output already exists: {arguments.output}")
    arguments.output.parent.mkdir(parents=True, exist_ok=True)
    page_count = (arguments.titles + arguments.page_size - 1) // \
        arguments.page_size
    fixture = ROOT / (
        "tests/fixtures/catalogue_browse_replay.txt"
        if arguments.pack == "Games" else
        "tests/fixtures/catalogue_browse_replay_demos.txt")
    script = operation_script(fixture, page_count)
    query_labels = [
        "Starts L", "Starts Lo", "Starts Lot", "Starts Lotu",
        "Starts Lotus", "backspace Lotu", "clear blank",
        "Starts Lotus", "Contains Lotus", "Exact Lotus",
        "Exact miss", "clear blank",
    ] if arguments.pack == "Games" else [
        "Starts 1", "Starts 10", "Starts 1001",
        "Starts 1001 Stolen Idea", "Starts 1001 Stolen Ideas",
        "backspace 1001 Stolen Idea", "clear blank",
        "Starts 1001 Stolen Ideas", "Contains 1001 Stolen Ideas",
        "Exact 1001 Stolen Ideas", "Exact miss", "clear blank",
    ]
    header = {
        "type": "header", "schema": 1, "client": "catalogue_browse",
        "pack": arguments.pack, "condition": arguments.condition,
        "pairs": arguments.pairs, "warmup": arguments.warmup,
        "page_size": arguments.page_size, "titles": arguments.titles,
        "script_sha256": hashlib.sha256(script).hexdigest(),
        "query_labels": query_labels,
    }
    with arguments.output.open("x", encoding="utf-8") as stream:
        stream.write(json.dumps(header, sort_keys=True) + "\n")
        with tempfile.TemporaryDirectory(
                dir=arguments.output.parent) as temporary:
            temporary = Path(temporary)
            for pass_index in range(arguments.warmup):
                for backend in ("v1", "v2"):
                    stdout, records, duration = run_one(
                        arguments.client,
                        arguments.v1 if backend == "v1" else arguments.v2,
                        backend_arguments(
                            arguments.condition, backend,
                            arguments.page_size),
                        script, temporary / f"warmup-{pass_index}-{backend}")
                    stream.write(json.dumps({
                        "type": "warmup", "format": backend,
                        "pass": pass_index + 1,
                        "external_session_ms": duration,
                        "identity": identity(stdout),
                        "records": records,
                    }, sort_keys=True) + "\n")
            expected = None
            for pair in range(1, arguments.pairs + 1):
                order = ("v1", "v2") if pair & 1 else ("v2", "v1")
                pair_identity = {}
                for trial, backend in enumerate(order):
                    stdout, records, duration = run_one(
                        arguments.client,
                        arguments.v1 if backend == "v1" else arguments.v2,
                        backend_arguments(
                            arguments.condition, backend,
                            arguments.page_size),
                        script,
                        temporary / f"pair-{pair}-{backend}")
                    current = identity(stdout)
                    pair_identity[backend] = current
                    record = {
                        "type": "sample", "pair": pair, "trial": trial,
                        "format": backend,
                        "order": "AB" if order == ("v1", "v2") else "BA",
                        "external_session_ms": duration,
                        "identity": current, "records": records,
                    }
                    stream.write(json.dumps(
                        record, sort_keys=True) + "\n")
                if pair_identity["v1"] != pair_identity["v2"] or \
                        pair_identity["v1"]["errors"]:
                    raise RuntimeError(
                        f"pair {pair}: semantic identity differs "
                        f"{pair_identity}")
                if expected is None:
                    expected = pair_identity["v1"]
                elif pair_identity["v1"] != expected:
                    raise RuntimeError(f"pair {pair}: output changed")


if __name__ == "__main__":
    main()
