#!/usr/bin/env python3
"""Generate, run and compare the Stage 3B.1 native research campaign."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import struct
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import model_catalogue_v2 as v2  # noqa: E402
import model_catalogue_v2_stage3a as stage3a  # noqa: E402
import search_verify as oracle  # noqa: E402

MACHINE = "WinUAE6804"
ADDRESS = "127.0.0.4"
SOURCE = ROOT / "benchmarks/stage3b1/stage3b1.c"
HEADER = SOURCE.with_name("stage3b1.h")
PACKS = tuple(v2.PACK_ORDER)
DEFAULT_SAMPLES = 5


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command: list[str], *, cwd: Path = ROOT, check: bool = True) -> str:
    completed = subprocess.run(
        command, cwd=cwd, check=check, text=True,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return completed.stdout


def normal_prefix(value: bytes) -> int:
    folded = v2.normalise(value)[:2].ljust(2, b"\0")
    return int.from_bytes(folded, "big")


def title_exceptions(index: int, raw: bytes, display: bytes) -> list[tuple]:
    rows = []
    raw_folded = bytes((
        v2.v1.ascii_fold(raw[0]),
        v2.v1.ascii_fold(raw[1]) if len(raw) > 1 else 0,
    ))
    folded = v2.normalise(raw)[:2].ljust(2, b"\0")
    if raw_folded != folded:
        rows.append((index, 1, int.from_bytes(folded, "big")))
    if v2.normalise(raw) != v2.normalise(display):
        rows.append((index, 2, normal_prefix(display)))
    return rows


def fixture_bytes(old: dict) -> tuple[bytes, dict]:
    displays = {row["title_index"]: row["text"] for row in old["aliases"]}
    titles = []
    exceptions = []
    masks = []
    type_counts = {"raw": 0, "inserted": 0, "equivalent": 0, "distinct": 0}
    for title in old["titles"]:
        display = displays.get(title["index"], title["key"])
        kind, payload = stage3a.descriptor(title["key"], display)
        kind_name = ("raw", "inserted", "equivalent", "distinct")[kind]
        type_counts[kind_name] += 1
        title_row = (
            struct.pack(">HHHH", len(title["key"]), kind, len(payload), 0)
            + title["key"] + payload)
        titles.append(title_row + (b"\0" if len(title_row) & 1 else b""))
        exceptions.extend(title_exceptions(
            title["index"], title["key"], display))
        masks.append(v2.character_mask([title["key"], display]))
    body = bytearray(b"S3B1" + struct.pack(
        ">III", 1, len(titles), len(exceptions)))
    for title in titles:
        body += title
    for title_index, kind, prefix in exceptions:
        body += struct.pack(">IBBH", title_index, kind, 0, prefix)
    for mask in masks:
        body += struct.pack(">I", mask)
    return bytes(body), {
        "titles": len(titles),
        "exceptions": len(exceptions),
        "title_types": type_counts,
        "exception_order": "title index then kind",
        "masks": len(masks),
    }


def extension_fixture_bytes(old: dict) -> tuple[bytes, dict]:
    body = bytearray(struct.pack(">I", len(old["variants"])))
    maximum = 0
    for variant in old["variants"]:
        extension = old["extensions"][variant["extension_index"]]
        payload = extension["payload"]
        maximum = max(maximum, len(payload))
        body += struct.pack(">I", len(payload)) + payload
    if maximum > 1023:
        raise RuntimeError(f"payload {maximum} exceeds research slot")
    return bytes(body), {
        "input_records": len(old["variants"]),
        "maximum_payload": maximum,
        "expected_unique": len({old["extensions"][row["extension_index"]]["payload"]
                                for row in old["variants"]}),
    }


def expected_unique_stream(old: dict) -> tuple[bytes, bytes]:
    seen: set[bytes] = set()
    rows = []
    mapping = {}
    for variant in old["variants"]:
        payload = old["extensions"][variant["extension_index"]]["payload"]
        if payload not in seen:
            seen.add(payload)
            rows.append(payload)
            mapping[payload] = len(rows) - 1
    stream = struct.pack(">I", len(rows)) + b"".join(
        struct.pack(">I", len(row)) + row for row in rows)
    old_to_new = [
        mapping[old["extensions"][variant["extension_index"]]["payload"]]
        for variant in old["variants"]
    ]
    return stream, struct.pack(">I", len(old_to_new)) + b"".join(
        struct.pack(">I", value) for value in old_to_new)


def expected_search(old: dict) -> dict:
    displays = {row["title_index"]: row["text"] for row in old["aliases"]}
    keys = [row["key"] for row in old["titles"]]
    expected = {}
    for query in (
            b"Lotus", b"Worms", b"Mario", b"The", b"missing-zq",
            b"A", b"3D", b"Game", b" & ", b"The 3D Game"):
        identities = oracle.expected(
            "contains", query.decode("latin1"), keys, displays)
        checksum = 2166136261
        for identity in identities:
            checksum = ((checksum * 16777619) ^ identity) & 0xFFFFFFFF
        expected[query.decode("latin1")] = {
            "identities": identities,
            "count": len(identities),
            "checksum": f"{checksum:08x}",
        }
    return expected


def validate_search_output(output: str, expected: dict) -> None:
    rows = {}
    for query, count, checksum in re.findall(
            r"query=(.*?) matches=(\d+) checksum=([0-9a-fA-F]{8})",
            output):
        rows[query] = (int(count), checksum.lower())
    for query, wanted in expected.items():
        actual = rows.get(query)
        if actual != (wanted["count"], wanted["checksum"]):
            raise RuntimeError(
                f"search output mismatch for {query!r}: "
                f"{actual} != {(wanted['count'], wanted['checksum'])}")


def write_json(path: Path, value: object) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        json.dumps(value, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")


def generate(campaign_dir: Path, packs: tuple[str, ...]) -> dict:
    fixtures = campaign_dir / "fixtures"
    fixtures.mkdir(parents=True, exist_ok=True)
    manifest = {
        "schema": "whdfetch.catalogue-v2.stage3b1.fixtures/1",
        "machine": MACHINE,
        "address": ADDRESS,
        "head": run(["git", "rev-parse", "HEAD"]).strip(),
        "baseline": "2e0649add8090fb4027fd617a3dfdc85d312f41b",
        "stage3a": {
            "docs/DECISIONS.md": sha256(ROOT / "docs/DECISIONS.md"),
            "docs/STATUS.md": sha256(ROOT / "docs/STATUS.md"),
            "docs/CATALOGUE_V2_STAGE3A.md":
                sha256(ROOT / "docs/CATALOGUE_V2_STAGE3A.md"),
            "tools/model_catalogue_v2_stage3a.py":
                sha256(ROOT / "tools/model_catalogue_v2_stage3a.py"),
            "tests/test_model_catalogue_v2_stage3a.py":
                sha256(ROOT / "tests/test_model_catalogue_v2_stage3a.py"),
        },
        "packs": {},
    }
    for pack in packs:
        old, baseline_path, evidence = v2.baseline_decode(
            pack, ROOT / "build/catalogue-analysis/stage1")
        fixture, metrics = fixture_bytes(old)
        extension, extension_metrics = extension_fixture_bytes(old)
        fixture_path = fixtures / f"{pack}.s3b1"
        extension_path = fixtures / f"{pack}.dedup"
        expected_path = fixtures / f"{pack}.dedup.expected"
        expected_map_path = fixtures / f"{pack}.dedup.expected.map"
        fixture_path.write_bytes(fixture)
        extension_path.write_bytes(extension)
        expected_stream, expected_map = expected_unique_stream(old)
        expected_path.write_bytes(expected_stream)
        expected_map_path.write_bytes(expected_map)
        pack_data = {
            "baseline_catalogue": v2.v1.repository_path(baseline_path),
            "baseline_sha256": sha256(baseline_path),
            "archive_round_trips": evidence["analysis"]["dat_round_trip"]["archives"]
                if "dat_round_trip" in evidence["analysis"]
                else len(old["archives"]),
            "fixture": str(fixture_path.relative_to(ROOT)),
            "fixture_sha256": sha256(fixture_path),
            "fixture_metrics": metrics,
            "dedup_fixture": str(extension_path.relative_to(ROOT)),
            "dedup_fixture_sha256": sha256(extension_path),
            "dedup_expected": str(expected_path.relative_to(ROOT)),
            "dedup_expected_sha256": sha256(expected_path),
            "dedup_expected_map": str(
                expected_map_path.relative_to(ROOT)),
            "dedup_expected_map_sha256": sha256(expected_map_path),
            "dedup_metrics": extension_metrics,
            "contains_oracle": expected_search(old),
        }
        aliases = {row["title_index"]: row["text"] for row in old["aliases"]}
        for index, title in enumerate(old["titles"]):
            display = aliases.get(index, title["key"])
            kind, payload = stage3a.descriptor(title["key"], display)
            if stage3a.restore_inline(title["key"], kind, payload) != display:
                raise RuntimeError(f"{pack}: display fixture mismatch at {index}")
        manifest["packs"][pack] = pack_data
    write_json(campaign_dir / "verification-manifest.json", manifest)
    return manifest


def build_host(campaign_dir: Path) -> Path:
    executable = campaign_dir / "host/stage3b1.exe"
    executable.parent.mkdir(parents=True, exist_ok=True)
    compiler = os.environ.get("CC", "cc")
    run([
        compiler, "-O2", "-Wall", "-Wextra", "-pedantic", "-std=c99",
        "-Iinclude", "-DWHDF_PLATFORM_AMIGA=0", str(SOURCE),
        "src/core/memory.c", "-o", str(executable),
    ])
    (executable.parent / "build.json").write_text(
        json.dumps({
            "command": [
                compiler, "-O2", "-Wall", "-Wextra", "-pedantic", "-std=c99",
                "-Iinclude", "-DWHDF_PLATFORM_AMIGA=0", str(SOURCE),
                "src/core/memory.c", "-o", str(executable),
            ],
            "source_sha256": sha256(SOURCE),
            "header_sha256": sha256(HEADER),
            "executable_sha256": sha256(executable),
            "executable_bytes": executable.stat().st_size,
        }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return executable


def build_amiga(campaign_dir: Path) -> tuple[Path, dict]:
    executable = campaign_dir / "amiga/stage3b1"
    executable.parent.mkdir(parents=True, exist_ok=True)
    command = [
        "vc", "+aos68k", "-c99", "-O2", "-cpu=68000", "-DAMIGA",
        "-Iinclude", "-DWHDF_PLATFORM_AMIGA=1", str(SOURCE),
        "src/core/memory.c", "-o", str(executable), "-lamiga", "-lauto",
    ]
    output = run(command)
    (executable.parent / "compiler.txt").write_text(output, encoding="utf-8")
    metadata = {
        "command": command,
        "source_sha256": sha256(SOURCE),
        "header_sha256": sha256(HEADER),
        "executable_sha256": sha256(executable),
        "executable_bytes": executable.stat().st_size,
    }
    write_json(executable.parent / "build.json", metadata)
    return executable, metadata


def timed_host_run(
        executable: Path, arguments: list[str], cwd: Path) -> tuple[str, float]:
    start = time.perf_counter()
    output = run([str(executable), *arguments], cwd=cwd)
    return output, time.perf_counter() - start


def host_campaign(
        campaign_dir: Path, manifest: dict, samples: int,
        packs: tuple[str, ...], smoke: bool) -> dict:
    executable = build_host(campaign_dir)
    work = campaign_dir / "host/dedup-work"
    results = []
    for pack in packs:
        fixture = campaign_dir / "fixtures" / f"{pack}.s3b1"
        fixture_arg = str(fixture.relative_to(ROOT))
        if smoke:
            operations = [
                ("open", [fixture_arg, "ordered"]),
                ("display", [fixture_arg, "1"]),
                ("pages", [fixture_arg]),
            ]
        else:
            operations = [
                ("open", [fixture_arg, "baseline"]),
                ("open", [fixture_arg, "ordered"]),
                ("display", [fixture_arg, "4"]),
                ("pages", [fixture_arg]),
                ("masks", [fixture_arg, "core", "1"]),
                ("masks", [fixture_arg, "stored", "1"]),
                ("masks", [fixture_arg, "built", "1"]),
                ("masks", [fixture_arg, "deferred", "1"]),
            ]
        for mode, arguments in operations:
            for sample in range(samples if mode == "open" and not smoke else 1):
                output, wall = timed_host_run(
                    executable, [mode, *arguments], ROOT)
                if mode == "masks":
                    validate_search_output(
                        output,
                        manifest["packs"][pack]["contains_oracle"])
                results.append({
                    "platform": "host",
                    "pack": pack,
                    "mode": mode,
                    "arguments": arguments[1:],
                    "sample": sample + 1,
                    "wall_seconds": wall,
                    "output": output.splitlines(),
                })
        if pack in ("Games", "Demos") or (smoke and pack == packs[0]):
            for batch in ((32, 128) if not smoke else (32,)):
                work.mkdir(parents=True, exist_ok=True)
                output = campaign_dir / "host" / f"{pack}-{batch}.unique"
                native_output, wall = timed_host_run(
                    executable,
                    ["dedup",
                     str((campaign_dir / "fixtures" / f"{pack}.dedup")
                         .relative_to(ROOT)),
                     str(output.relative_to(ROOT)),
                     str(work.relative_to(ROOT)), str(batch)],
                    ROOT)
                expected = campaign_dir / "fixtures" / f"{pack}.dedup.expected"
                if output.read_bytes() != expected.read_bytes():
                    raise RuntimeError(
                        f"{pack}/{batch}: native unique output mismatch")
                expected_map = campaign_dir / "fixtures" / (
                    f"{pack}.dedup.expected.map")
                if output.with_suffix(output.suffix + ".map").read_bytes() != \
                        expected_map.read_bytes():
                    raise RuntimeError(
                        f"{pack}/{batch}: native remap mismatch")
                shutil.rmtree(work)
                results.append({
                    "platform": "host",
                    "pack": pack,
                    "mode": "dedup",
                    "arguments": [str(batch)],
                    "sample": 1,
                    "wall_seconds": wall,
                    "output": native_output.splitlines(),
                    "exact_match": True,
                })
    for fault in (1, 2, 3):
        work.mkdir(parents=True, exist_ok=True)
        output = campaign_dir / "host/fault-output"
        sentinel = campaign_dir / "host/unrelated-sentinel"
        sentinel.write_bytes(b"preserve")
        completed = subprocess.run([
            str(executable), "dedup",
            str((campaign_dir / "fixtures" / f"{packs[-1]}.dedup")
                .relative_to(ROOT)),
            str(output.relative_to(ROOT)), str(work.relative_to(ROOT)),
            "32", str(fault),
        ], cwd=ROOT, text=True, stdout=subprocess.PIPE,
           stderr=subprocess.STDOUT)
        if completed.returncode == 0 or not sentinel.exists() or \
                output.exists() or output.with_suffix(
                    output.suffix + ".map").exists():
            raise RuntimeError(f"dedup fault {fault} did not fail cleanly")
        results.append({
            "platform": "host",             "pack": packs[-1], "mode": "dedup-fault",
            "arguments": [str(fault)], "sample": 1,
            "output": completed.stdout.splitlines(), "sentinel_preserved": True,
        })
        shutil.rmtree(work)
    report = {
        "schema": "whdfetch.catalogue-v2.stage3b1.host-results/1",
        "manifest_sha256": sha256(campaign_dir / "verification-manifest.json"),
        "results": results,
    }
    write_json(campaign_dir / "host/results.json", report)
    return report


def amiga_campaign(
        campaign_dir: Path, manifest: dict, samples: int,
        packs: tuple[str, ...], smoke: bool) -> dict:
    from amigent import server

    executable, build = build_amiga(campaign_dir)
    campaign_id = campaign_dir.name
    pc_root = Path(f"C:/Amiga/w3b1-{campaign_id}")
    if pc_root.exists():
        raise RuntimeError(f"host staging path already exists: {pc_root}")
    pc_root.mkdir()
    shutil.copy2(executable, pc_root / "stage3b1")
    for pack in packs:
        shutil.copy2(campaign_dir / "fixtures" / f"{pack}.s3b1",
                     pc_root / f"{pack}.s3b1")
        if pack in ("Games", "Demos"):
            shutil.copy2(campaign_dir / "fixtures" / f"{pack}.dedup",
                         pc_root / f"{pack}.dedup")
    marker = hashlib.sha256(os.urandom(32)).hexdigest()
    (pc_root / "OWNER").write_text(marker, encoding="ascii")
    status = str(server.amiga_status(machine=MACHINE))
    if ADDRESS not in status or "no FPU" not in status or \
            ("68000" not in status and "68020" not in status):
        raise RuntimeError(f"wrong or unavailable target: {status}")
    native_root = f"SYS:WHDBench/stage3b1-{campaign_id}"
    results_dir = campaign_dir / "amiga/results"
    results_dir.mkdir(parents=True, exist_ok=True)
    results = []
    server.amiga_turn(
        machine=MACHINE, action="take", seconds=1800, priority=50,
        why="Stage 3B.1 campaign", wait=True, timeout=180)
    try:
        deploy_lines = [
            f"MakeDir {native_root}",
            f"Copy PC:w3b1-{campaign_id}/stage3b1 {native_root}/stage3b1 CLONE",
            f"Copy PC:w3b1-{campaign_id}/OWNER {native_root}/OWNER CLONE",
        ]
        for pack in packs:
            deploy_lines.append(
                f"Copy PC:w3b1-{campaign_id}/{pack}.s3b1 "
                f"{native_root}/{pack}.s3b1 CLONE")
            if pack in ("Games", "Demos"):
                deploy_lines.append(
                    f"Copy PC:w3b1-{campaign_id}/{pack}.dedup "
                    f"{native_root}/{pack}.dedup CLONE")
        server.amiga_job(
            machine=MACHINE, command="\n".join(deploy_lines), wait=300)
        run_commands = []
        for pack in packs:
            variants = ["ordered"] if smoke else ["baseline", "ordered"]
            for variant in variants:
                for sample in range(1 if smoke else samples):
                    run_commands.append((
                        pack, "open", [variant],
                        f"{native_root}/stage3b1 open "
                        f"{native_root}/{pack}.s3b1 {variant}"))
            if not smoke:
                run_commands += [
                    (pack, "display", ["4"], f"{native_root}/stage3b1 display "
                     f"{native_root}/{pack}.s3b1 4"),
                    (pack, "pages", [], f"{native_root}/stage3b1 pages "
                     f"{native_root}/{pack}.s3b1"),
                    (pack, "masks", ["core"],
                     f"{native_root}/stage3b1 masks "
                     f"{native_root}/{pack}.s3b1 core 1"),
                    (pack, "masks", ["stored"],
                     f"{native_root}/stage3b1 masks "
                     f"{native_root}/{pack}.s3b1 stored 1"),
                    (pack, "masks", ["built"],
                     f"{native_root}/stage3b1 masks "
                     f"{native_root}/{pack}.s3b1 built 1"),
                    (pack, "masks", ["deferred"],
                     f"{native_root}/stage3b1 masks "
                     f"{native_root}/{pack}.s3b1 deferred 1"),
                ]
        if not smoke:
            for pack in ("Games", "Demos"):
                for batch in (32, 128):
                    run_commands.append((
                        pack, "dedup", [str(batch)],
                        f"MakeDir {native_root}/work-{pack}-{batch}\n"
                        f"{native_root}/stage3b1 dedup "
                        f"{native_root}/{pack}.dedup "
                        f"{native_root}/{pack}-{batch}.unique "
                        f"{native_root}/work-{pack}-{batch} {batch}"))
        for sequence, (pack, mode, arguments, command) in enumerate(
                run_commands, 1):
            native_result = (
                f"{native_root}/{sequence:03d}-{pack}-{mode}.txt")
            script = f"Stack 32768\n{command} >{native_result}"
            job = server.amiga_job(machine=MACHINE, command=script, wait=900)
            local_result = results_dir / (
                f"{sequence:03d}-{pack}-{mode}.txt")
            try:
                server.amiga_get(
                    machine=MACHINE, amiga_path=native_result,
                    local_path=str(local_result), speed="full")
                result_text = local_result.read_text(encoding="latin1")
                if not result_text.strip() or \
                        "failure" in result_text.lower() or \
                        (mode == "open" and "pass=1" not in result_text):
                    raise RuntimeError(
                        f"native result is missing or failed: {local_result}")
                if mode == "masks":
                    validate_search_output(
                        result_text,
                        manifest["packs"][pack]["contains_oracle"])
            except Exception:
                (results_dir / "failed-job.txt").write_text(
                    str(job), encoding="utf-8")
                raise
            results.append({
                "platform": MACHINE,
                "sequence": sequence,
                "pack": pack,
                "mode": mode,
                "arguments": arguments,
                "native_path": native_result,
                "local_path": str(local_result.relative_to(ROOT)),
                "output": result_text.splitlines(),
                "sha256": sha256(local_result),
            })
        verification = {
            "schema": "whdfetch.catalogue-v2.stage3b1.amiga-results/1",
            "status": status,
            "configured_cpu_expectation": "68000/no FPU",
            "cpu_preflight_deviation":
                "actual target reports 68020/no FPU; 68000 build remains compatible",
            "native_root": native_root,
            "ownership_marker": marker,
            "build": build,
            "results": results,
        }
        write_json(campaign_dir / "amiga/results.json", verification)
    finally:
        retrieved = all(
            (ROOT / row["local_path"]).exists()
            for row in results if "local_path" in row)
        if retrieved:
            try:
                marker_check = str(server.amiga_job(
                    machine=MACHINE,
                    command=f"Type {native_root}/OWNER", wait=30))
                if marker in marker_check:
                    server.amiga_job(
                        machine=MACHINE,
                        command=f"Delete {native_root} ALL QUIET", wait=300)
            except Exception as error:
                (campaign_dir / "amiga/cleanup-error.txt").write_text(
                    repr(error), encoding="utf-8")
        server.amiga_turn(machine=MACHINE, action="give")
        shutil.rmtree(pc_root)
    return verification


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "command", choices=("generate", "host", "amiga", "all"))
    parser.add_argument(
        "--campaign",
        default=time.strftime("campaign-%Y%m%dT%H%M%S"))
    parser.add_argument("--pack", choices=PACKS)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--samples", type=int, default=DEFAULT_SAMPLES)
    parser.add_argument("--amigent-python", action="store_true",
                        help=argparse.SUPPRESS)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if len(args.campaign) > 32 or not args.campaign.replace("-", "").isalnum():
        raise SystemExit("campaign ID must be short ASCII alphanumeric/hyphen")
    packs = (args.pack,) if args.pack else PACKS
    campaign_dir = ROOT / "build/optimisation/stage3b1" / args.campaign
    campaign_dir.mkdir(parents=True, exist_ok=True)
    manifest_path = campaign_dir / "verification-manifest.json"
    if args.command == "generate" or not manifest_path.exists():
        manifest = generate(campaign_dir, packs)
    else:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if args.command in ("host", "all"):
        host_campaign(
            campaign_dir, manifest, args.samples, packs, args.smoke)
    if args.command in ("amiga", "all"):
        try:
            import amigent  # noqa: F401
        except ModuleNotFoundError:
            fallback = (
                Path.home() / "AppData/Local/pipx/pipx/venvs/amigent/"
                "Scripts/python.exe")
            if fallback.exists() and "--amigent-python" not in (argv or sys.argv):
                completed = subprocess.run(
                    [str(fallback), __file__, *(argv or sys.argv[1:]),
                     "--amigent-python"], cwd=ROOT)
                return completed.returncode
            raise SystemExit(
                "native runs require the installed pipx Amigent Python")
        amiga_campaign(
            campaign_dir, manifest, args.samples, packs, args.smoke)
    print(campaign_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
