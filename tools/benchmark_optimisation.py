#!/usr/bin/env python3
"""Build, run and compare isolated native alias-optimisation experiments."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tarfile
import time
from typing import Any
import uuid


ROOT = Path(__file__).resolve().parents[1]
EVIDENCE_ROOT = ROOT / "build" / "optimisation" / "alias-single-pass"
MACHINE = "WinUAE6804"
ADDRESS = "127.0.0.4"
EXPERIMENTS = ("baseline", "candidate")
TIMINGS = (
    "raw_read",
    "open_validate",
    "prefix_prepare",
    "alias_prepare",
    "cache_prepare",
    "search_prepare",
    "ready",
    "blank",
    "starts",
    "contains",
    "exact",
    "first_page",
    "second_page",
)


@dataclass(frozen=True)
class Toolchain:
    command: str
    flags: tuple[str, ...]
    extension: str


def run(command: list[str], cwd: Path = ROOT, log: Path | None = None) -> str:
    result = subprocess.run(
        command,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    output = result.stdout
    if log is not None:
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(output, encoding="utf-8")
    if result.returncode:
        raise RuntimeError(
            f"command failed ({result.returncode}): {' '.join(command)}\n{output}"
        )
    return output


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(65536), b""):
            digest.update(block)
    return digest.hexdigest()


def write_json(path: Path, value: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n",
                    encoding="utf-8")


def campaign_path(value: str) -> Path:
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}", value):
        raise RuntimeError(f"invalid campaign identifier: {value!r}")
    return EVIDENCE_ROOT / value


def source_from_ref(ref: str, destination: Path) -> None:
    archive = subprocess.run(
        ["git", "archive", "--format=tar", ref],
        cwd=ROOT,
        stdout=subprocess.PIPE,
        check=True,
    ).stdout
    destination.mkdir(parents=True, exist_ok=True)
    import io
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:") as stream:
        stream.extractall(destination)


def source_from_worktree(destination: Path) -> None:
    files = run(["git", "ls-files", "-z"]).encode("utf-8").split(b"\0")
    for raw in files:
        if not raw:
            continue
        relative = Path(os.fsdecode(raw))
        source = ROOT / relative
        target = destination / relative
        if source.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)


def source_revision(experiment: str, ref: str) -> str:
    if experiment == "candidate":
        return run(["git", "rev-parse", "HEAD"]).strip() + "+worktree"
    return run(["git", "rev-parse", ref]).strip()


def instrument(source: Path, destination: Path) -> None:
    run(
        [
            sys.executable,
            str(ROOT / "tools" / "instrument_search_benchmark.py"),
            str(source),
            str(destination),
        ]
    )


def build_variant(
    campaign: Path,
    experiment: str,
    ref: str,
    platform: str,
    profile: bool,
) -> dict[str, Any]:
    source = campaign / "sources" / experiment
    objects = campaign / "objects" / platform / experiment
    logs = campaign / "logs" / platform / experiment
    executable_dir = campaign / "executables"
    if experiment == "baseline":
        source_from_ref(ref, source)
    else:
        source_from_worktree(source)
    instrument(
        source / "src" / "catalogue" / "search.c",
        source / "src" / "catalogue" / "search_benchmark.c",
    )
    shutil.copy2(ROOT / "benchmarks" / "alias_bench.c",
                 source / "benchmarks" / "alias_bench.c")
    (objects).mkdir(parents=True, exist_ok=True)
    mode = "-DWHDF_MEMPROFILE=1" if profile else "-DWHDF_MEMPROFILE=0"
    if platform == "amiga":
        tool = Toolchain(
            "vc",
            (
                "+aos68k",
                "-c99",
                "-cpu=68000",
                "-O2",
                "-Iinclude",
                "-DWHDF_MEMDEBUG=0",
                mode,
                "-DWHDF_PLATFORM_AMIGA=1",
            ),
            "",
        )
    else:
        tool = Toolchain(
            "gcc",
            (
                "-std=c99",
                "-O2",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-pedantic",
                "-Iinclude",
                "-DWHDF_MEMDEBUG=0",
                mode,
                "-DWHDF_PLATFORM_AMIGA=0",
            ),
            ".exe",
        )
    sources = (
        "src/core/memory.c",
        "src/catalogue/io.c",
        "src/catalogue/format.c",
        "src/catalogue/reader.c",
        "src/catalogue/search_benchmark.c",
        "benchmarks/alias_bench.c",
    )
    linked: list[str] = []
    for number, relative in enumerate(sources):
        output = objects / f"{number:02d}-{Path(relative).stem}.o"
        run(
            [tool.command, *tool.flags, "-c", relative, "-o", str(output)],
            cwd=source,
            log=logs / f"{number:02d}-{Path(relative).stem}.log",
        )
        linked.append(str(output))
    executable = executable_dir / f"{experiment}-{platform}{tool.extension}"
    executable.parent.mkdir(parents=True, exist_ok=True)
    link_flags = (
        ["vc", "+aos68k", "-cpu=68000", *linked, "-lamiga", "-lauto"]
        if platform == "amiga"
        else ["gcc", *linked]
    )
    run(link_flags + ["-o", str(executable)], cwd=source,
        log=logs / "link.log")
    return {
        "experiment": experiment,
        "revision": source_revision(experiment, ref),
        "platform": platform,
        "profile": profile,
        "compiler": (
            tool.command if platform == "amiga"
            else run([tool.command, "--version"]).splitlines()[0]
        ),
        "flags": list(tool.flags),
        "executable": str(executable),
        "bytes": executable.stat().st_size,
        "sha256": sha256(executable),
    }


def build_catalogue(campaign: Path) -> dict[str, Any]:
    builder = ROOT / "build" / "host" / "release" / (
        "catalogue_build.exe" if os.name == "nt" else "catalogue_build"
    )
    run(["make", "TARGET=host", str(builder.relative_to(ROOT))])
    catalogue = campaign / "data" / "Games.cat"
    catalogue.parent.mkdir(parents=True, exist_ok=True)
    run(
        [
            str(builder),
            "assets/defs",
            "Games",
            "assets/dats/Game(2026-04-17).dat",
            str(catalogue),
        ],
        log=campaign / "logs" / "catalogue-build.log",
    )
    return {
        "path": str(catalogue),
        "bytes": catalogue.stat().st_size,
        "sha256": sha256(catalogue),
        "expected_crc32": "f321a941",
    }


def command_build(args: argparse.Namespace) -> int:
    campaign = campaign_path(args.campaign)
    if campaign.exists() and not args.force:
        raise RuntimeError(f"campaign exists: {campaign}")
    if campaign.exists():
        shutil.rmtree(campaign)
    campaign.mkdir(parents=True)
    manifest = {
        "campaign": args.campaign,
        "created_ns": time.time_ns(),
        "baseline_ref": args.baseline_ref,
        "platforms": args.platform,
        "profile": args.profile,
        "git_head": run(["git", "rev-parse", "HEAD"]).strip(),
        "git_status": run(["git", "status", "--short"]),
        "catalogue": build_catalogue(campaign),
        "builds": [],
    }
    for platform in args.platform:
        for experiment in EXPERIMENTS:
            manifest["builds"].append(
                build_variant(
                    campaign, experiment, args.baseline_ref, platform,
                    args.profile
                )
            )
    write_json(campaign / "manifests" / "build.json", manifest)
    print(campaign)
    return 0


def amiga_job(
    server: Any, machine: str, command: str, wait: float = 0
) -> str:
    result = str(server.amiga_job(
        machine=machine, command=command, wait=wait
    ))
    failure = re.search(r"job \d+ ended with rc (\d+)", result)
    if failure and int(failure.group(1)) != 0:
        raise RuntimeError(f"native job failed: {result}")
    return result


def retrieve_report(
    server: Any, native_path: str, local_path: Path
) -> str:
    server.amiga_get(
        machine=MACHINE,
        amiga_path=native_path,
        local_path=str(local_path),
        speed="full",
    )
    text = local_path.read_text(encoding="latin-1", errors="replace")
    if "benchmark_result=ok passes=1 valid=1 failed=0" not in text:
        raise RuntimeError(f"incomplete native benchmark: {native_path}")
    return text


def retrieve_marker(
    server: Any, native_path: str, local_path: Path, expected: str
) -> None:
    server.amiga_get(
        machine=MACHINE,
        amiga_path=native_path,
        local_path=str(local_path),
        speed="full",
    )
    actual = local_path.read_text(encoding="ascii").strip()
    if actual != expected:
        raise RuntimeError(
            f"campaign ownership marker mismatch: {native_path}: "
            f"expected {expected!r}, found {actual!r}"
        )


def command_run(args: argparse.Namespace) -> int:
    if args.measured < 1:
        raise RuntimeError("measured repetitions must be positive")
    campaign = campaign_path(args.campaign)
    if not (campaign / "manifests" / "build.json").exists():
        raise RuntimeError("build the campaign first")
    try:
        from amigent import server
    except ImportError as error:
        raise RuntimeError(
            "Amigent Python package is unavailable; run with the installed "
            "pipx amigent interpreter"
        ) from error
    preflight = str(server.amiga_status(machine=MACHINE))
    if "68000, no FPU" not in preflight or ADDRESS not in preflight:
        raise RuntimeError(f"wrong or unavailable target: {preflight}")
    output_dir = campaign / "native"
    if output_dir.exists() and any(output_dir.iterdir()):
        raise RuntimeError(
            f"native output already exists: {output_dir}; use a new campaign"
        )
    output_dir.mkdir(parents=True, exist_ok=True)
    relative = campaign.relative_to(ROOT).as_posix()
    amiga_root = f"SYS:WHDBench/{args.campaign}"
    native_marker = f"{amiga_root}/OWNER"
    local_marker = campaign / "manifests" / "owner.txt"
    marker = f"WHDFBENCH {args.campaign} {uuid.uuid4().hex}"
    pc_root = f"PC:{Path('Programming').as_posix()}/whdload-catalogue/{relative}"
    server.amiga_turn(
        machine=MACHINE,
        action="take",
        seconds=max(900, args.measured * 120),
        priority=50,
        why="WHDFetch alias single-pass benchmark",
        wait=True,
        timeout=180,
    )
    records: list[dict[str, Any]] = []
    run_error = None
    try:
        server.amiga_wait_file(
            machine=MACHINE, path=amiga_root, gone=True, timeout=30
        )
        setup = (
            f"MakeDir SYS:WHDBench\n"
            f"MakeDir {amiga_root}\n"
            f"MakeDir {amiga_root}/Results\n"
            f"Copy {pc_root}/data/Games.cat {amiga_root}/Games.cat CLONE\n"
            f"Copy {pc_root}/executables/baseline-amiga "
            f"{amiga_root}/Base CLONE\n"
            f"Copy {pc_root}/executables/candidate-amiga "
            f"{amiga_root}/Cand CLONE\n"
            f"Protect {amiga_root}/Base +e\n"
            f"Protect {amiga_root}/Cand +e\n"
            f'Echo "{marker}" >{native_marker}'
        )
        records.append({"type": "setup", "result": amiga_job(
            server, MACHINE, setup, wait=120)})
        retrieve_marker(server, native_marker, local_marker, marker)
        records.append({
            "type": "ownership",
            "path": native_marker,
            "marker": marker,
            "verified": True,
        })
        for label in ("baseline", "candidate"):
            warm = output_dir / f"warmup-{label}.txt"
            program = "Base" if label == "baseline" else "Cand"
            native_report = f"{amiga_root}/Results/{warm.stem}.txt"
            command = (
                f"Stack 32768\n"
                f"{amiga_root}/{program} {amiga_root}/Games.cat "
                f"warmup-{label} 1 {native_report}"
            )
            amiga_job(server, MACHINE, command, wait=300)
            retrieve_report(server, native_report, warm)
        order = []
        for index in range(args.measured):
            pair = EXPERIMENTS if index % 2 == 0 else tuple(reversed(EXPERIMENTS))
            order.extend(pair)
        counts = {name: 0 for name in EXPERIMENTS}
        for label in order:
            if counts[label] >= args.measured:
                continue
            counts[label] += 1
            run_id = f"{counts[label]:02d}-{label}"
            path = output_dir / f"{run_id}.txt"
            program = "Base" if label == "baseline" else "Cand"
            native_report = f"{amiga_root}/Results/{run_id}.txt"
            started_ns = time.time_ns()
            command = (
                f"Stack 32768\n"
                f"{amiga_root}/{program} {amiga_root}/Games.cat "
                f"{label} 1 {native_report}"
            )
            job = amiga_job(server, MACHINE, command, wait=300)
            text = retrieve_report(server, native_report, path)
            records.append({
                "type": "measured",
                "experiment": label,
                "run": run_id,
                "job": job,
                "started_ns": started_ns,
                "completed_ns": time.time_ns(),
                "path": str(path),
                "complete": "benchmark_result=ok" in text,
            })
            if counts == {name: args.measured for name in EXPERIMENTS}:
                break
        retrieve_marker(server, native_marker, local_marker, marker)
        cleanup = amiga_job(
            server,
            MACHINE,
            f"C:Delete {amiga_root} ALL FORCE QUIET",
            wait=120,
        )
        server.amiga_wait_file(
            machine=MACHINE, path=amiga_root, gone=True, timeout=30
        )
        records.append({
            "type": "cleanup",
            "path": amiga_root,
            "result": cleanup,
            "purged": True,
        })
    except Exception as error:
        run_error = repr(error)
        raise
    finally:
        write_json(campaign / "manifests" / "native.json", {
            "machine": MACHINE,
            "address": ADDRESS,
            "preflight": preflight,
            "error": run_error,
            "records": records,
        })
        try:
            server.amiga_turn(machine=MACHINE, action="give")
        except Exception:
            pass
    return 0


def parse_report(path: Path) -> dict[str, Any]:
    timings: dict[str, dict[str, Any]] = {}
    metadata: dict[str, Any] = {}
    memory: dict[str, Any] = {"snapshots": []}
    raw_ticks = None
    for line in path.read_text(encoding="latin-1").splitlines():
        if line.startswith("benchmark="):
            metadata = dict(item.split("=", 1) for item in line.split()[1:])
        elif line.startswith("timing "):
            values = dict(item.split("=", 1) for item in line.split()[1:])
            name = values["name"].replace("/", "_")
            name = {
                "open_validate": "open_validate",
                "raw_read": "raw_read",
            }.get(name, name)
            timings[name] = {
                "ticks": int(values["ticks"]),
                "ms": int(values["ms"]),
                "operations": int(values["operations"]),
            }
        elif line.startswith("raw_ticks="):
            raw_ticks = int(line.split("=", 1)[1])
        elif line.startswith("raw_ms=") and raw_ticks is not None:
            timings["raw_read"] = {
                "ticks": raw_ticks,
                "ms": int(line.split("=", 1)[1]),
                "operations": 1,
            }
        elif line.startswith("memory_tracking "):
            memory["tracking"] = dict(
                (key, int(value))
                for key, value in (
                    item.split("=", 1) for item in line.split()[1:]
                )
            )
        elif line.startswith("memory pass="):
            memory["snapshots"].append(
                dict(item.split("=", 1) for item in line.split()[1:])
            )
        elif line.startswith("benchmark_result="):
            values = dict(item.split("=", 1) for item in line.split())
            if "checksum" in values:
                metadata["checksum"] = values["checksum"]
    if (
        not timings
        or "checksum" not in metadata
        or not all(name in timings for name in TIMINGS)
    ):
        raise RuntimeError(f"incomplete benchmark report: {path}")
    return {
        "metadata": metadata,
        "timings": timings,
        "memory": memory,
        "path": str(path),
    }


def summary(values: list[int]) -> dict[str, float]:
    return {
        "minimum": min(values),
        "maximum": max(values),
        "median": statistics.median(values),
        "individual": values,
    }


def command_compare(args: argparse.Namespace) -> int:
    campaign = campaign_path(args.campaign)
    reports = {}
    for experiment in EXPERIMENTS:
        reports[experiment] = [
            parse_report(path)
            for path in sorted(
                (campaign / "native").glob(
                    f"[0-9][0-9]-{experiment}.txt"
                )
            )
        ]
        if len(reports[experiment]) < args.minimum:
            raise RuntimeError(
                f"{experiment}: expected {args.minimum} reports, "
                f"found {len(reports[experiment])}"
            )
    checksums = {
        experiment: {
            item["metadata"]["checksum"] for item in reports[experiment]
        }
        for experiment in EXPERIMENTS
    }
    if any(len(values) != 1 for values in checksums.values()):
        raise RuntimeError(f"inconsistent report checksums: {checksums}")
    if checksums["baseline"] != checksums["candidate"]:
        raise RuntimeError(
            "baseline/candidate functional checksums differ: "
            f"{checksums}"
        )
    comparison = {"timings": {}, "reports": reports}
    comparison["checksums"] = {
        experiment: next(iter(checksums[experiment]))
        for experiment in EXPERIMENTS
    }
    for name in TIMINGS:
        sides = {}
        for experiment in EXPERIMENTS:
            values = [int(item["timings"][name]["ms"])
                      for item in reports[experiment]]
            sides[experiment] = summary(values)
        baseline = sides["baseline"]["median"]
        candidate = sides["candidate"]["median"]
        comparison["timings"][name] = {
            **sides,
            "difference_ms": candidate - baseline,
            "improvement_percent": (
                (baseline - candidate) * 100.0 / baseline if baseline else 0.0
            ),
            "paired_differences": [
                candidate_item["timings"][name]["ms"] -
                baseline_item["timings"][name]["ms"]
                for baseline_item, candidate_item in zip(
                    reports["baseline"], reports["candidate"]
                )
            ],
        }
    memory_fields = (
        "peak", "largest", "bookkeeping", "allocations", "reallocations",
        "failures", "live",
    )
    comparison["memory"] = {}
    for field in memory_fields:
        sides = {}
        for experiment in EXPERIMENTS:
            values = [
                item["memory"].get("tracking", {}).get(field)
                for item in reports[experiment]
                if field in item["memory"].get("tracking", {})
            ]
            if values:
                sides[experiment] = summary(values)
        if sides:
            comparison["memory"][field] = sides
    build = json.loads(
        (campaign / "manifests" / "build.json").read_text(encoding="utf-8")
    )
    comparison["executables"] = {
        "baseline": [
            item for item in build["builds"]
            if item["experiment"] == "baseline" and item["platform"] == "amiga"
        ],
        "candidate": [
            item for item in build["builds"]
            if item["experiment"] == "candidate" and item["platform"] == "amiga"
        ],
    }
    write_json(campaign / "comparisons" / "comparison.json", comparison)
    markdown = [
        "# Alias single-pass benchmark",
        "",
        f"Campaign: `{args.campaign}`",
        "",
        "| Operation | Baseline median ms | Candidate median ms | Difference | Improvement |",
        "|---|---:|---:|---:|---:|",
    ]
    for name, values in comparison["timings"].items():
        markdown.append(
            f"| {name} | {values['baseline']['median']} | "
            f"{values['candidate']['median']} | "
            f"{values['difference_ms']} | "
            f"{values['improvement_percent']:.1f}% |"
        )
    if comparison["memory"]:
        markdown.extend(["", "## Memory", "",
                         "| Measurement | Baseline median | Candidate median |",
                         "|---|---:|---:|"])
        for name, values in comparison["memory"].items():
            if "baseline" in values and "candidate" in values:
                markdown.append(
                    f"| {name} | {values['baseline']['median']} | "
                    f"{values['candidate']['median']} |"
                )
    (campaign / "comparisons").mkdir(parents=True, exist_ok=True)
    (campaign / "comparisons" / "comparison.md").write_text(
        "\n".join(markdown) + "\n", encoding="utf-8"
    )
    print(campaign / "comparisons" / "comparison.md")
    return 0


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser()
    sub = result.add_subparsers(dest="command", required=True)
    build = sub.add_parser("build")
    build.add_argument("campaign")
    build.add_argument("--baseline-ref", default="731b232")
    build.add_argument(
        "--platform", action="append", choices=("host", "amiga"),
        default=None,
    )
    build.add_argument("--profile", action="store_true")
    build.add_argument("--force", action="store_true")
    run_native = sub.add_parser("run")
    run_native.add_argument("campaign")
    run_native.add_argument("--measured", type=int, default=5)
    compare = sub.add_parser("compare")
    compare.add_argument("campaign")
    compare.add_argument("--minimum", type=int, default=5)
    for item in (build,):
        item.set_defaults(command_handler=command_build)
    run_native.set_defaults(command_handler=command_run)
    compare.set_defaults(command_handler=command_compare)
    return result


def main() -> int:
    arguments = parser().parse_args()
    if arguments.command == "build" and arguments.platform is None:
        arguments.platform = ["host", "amiga"]
    return arguments.command_handler(arguments)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
