"""Repeatable host validation; no network, hardware or third-party packages.

Compiler outputs and machine-readable evidence are generated under build/ only.
Amiga binaries are cross-compiled, never presented as hardware-tested here.
"""
from pathlib import Path
import hashlib
import json
import os
import re
import shutil
import statistics
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
sys.dont_write_bytecode = True
NEGATIVES = {
    "leak": "WHDF live id=",
    "front": "front guard damaged",
    "back": "back guard damaged",
    "free-guard": "back guard damaged",
    "realloc-guard": "back guard damaged",
    "unknown": "invalid free",
    "unknown-realloc": "invalid realloc",
    "double": "double free",
}


def run(args, expected=0):
    result = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    if result.returncode != expected:
        raise RuntimeError(f"{args}: exit {result.returncode}, expected {expected}\n"
                           f"{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


def source_check():
    # Strip comments and literals first so examples and diagnostics do not trip
    # the check. Names with an API prefix cannot match a bare runtime name.
    allowed = {Path("src/core/memory.c"), Path("benchmarks/memory_bench.c")}
    for folder in ("src", "tests", "benchmarks", "include"):
        for path in Path(folder).rglob("*"):
            if path.suffix not in (".c", ".h") or path in allowed:
                continue
            text = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
                          " ", path.read_text(encoding="utf-8"), flags=re.S)
            # Includes taking the function address, not just ordinary calls.
            hit = re.search(r"\b(malloc|calloc|realloc|free|strdup)\b", text)
            if hit:
                raise RuntimeError(f"raw allocator bypass in {path}: {hit.group()}")
    print("PASS allocation source check (only memory.c and direct benchmark exempt)")


def run_tests(binary, mode):
    output = run([Path(binary).resolve()])
    if "0 failures" not in output:
        raise RuntimeError(output)
    print(f"{mode}: {output.strip()}")
    if mode == "debug":
        for marker in ("WHDF live id=", "bytes=32", "memory_test.c:",
                       "owner=retained-reference"):
            if marker not in output:
                raise RuntimeError(f"missing report field {marker}: {output}")
        for name, marker in NEGATIVES.items():
            text = run([Path(binary).resolve(), "--negative", name], expected=20)
            if marker not in text or f"EXPECTED DETECTOR: {name}" not in text:
                raise RuntimeError(f"broken negative detector {name}: {text}")
        print(f"PASS {len(NEGATIVES)} isolated negative detector tests")
    return output.strip()


def benchmark(api, direct):
    samples = {}
    checksum = None
    for label, binary in (("api", api), ("direct", direct)):
        rows = []
        for _ in range(7):
            output = run([Path(binary).resolve()])
            values = {key: int(value) for key, value in
                      re.findall(r"(\w+)=(\d+)", output)}
            if checksum is None:
                checksum = values["checksum"]
            if values["checksum"] != checksum:
                raise RuntimeError("benchmark checksum mismatch")
            rows.append(values)
        samples[label] = {"samples": rows,
                          "median_cpu_ticks": statistics.median(r["cpu_ticks"] for r in rows),
                          "binary_bytes": Path(binary).stat().st_size}
    print("benchmark CPU ticks (7 runs): " + ", ".join(
        f"{k} median={v['median_cpu_ticks']}" for k, v in samples.items()))
    return samples


def run_jobs(binary, app):
    output = run([Path(binary).resolve()])
    if "0 failures" not in output:
        raise RuntimeError(output)
    print(output.strip())
    exe = Path(app).resolve()
    cases = [([], 0), (["--interactive"], 0), (["--quiet"], 0),
             (["--silent"], 0), (["--warning"], 5),
             (["--quiet", "--fail"], 20), (["--cancel-after", "0"], 10),
             (["--quiet", "--cancel-after", "3"], 10),
             (["--interactive", "--cancel-after", "16"], 10)]
    for args, code in cases:
        result = subprocess.run([str(exe), "--demo", *args], capture_output=True)
        if result.returncode != code:
            raise RuntimeError(f"CLI {args}: {result.returncode}, expected {code}: {result.stderr!r}")
        if "--quiet" in args or "--silent" in args:
            if result.stdout:
                raise RuntimeError(f"quiet/silent CLI printed routine output: {result.stdout!r}")
        if "--silent" in args and result.stderr:
            raise RuntimeError("silent successful job emitted diagnostics")
        if "--interactive" not in args and b"\r" in result.stdout.replace(b"\r\n", b"\n"):
            raise RuntimeError("redirected/plain output contains a redraw")
        if "--interactive" in args and b"\r" not in result.stdout:
            raise RuntimeError("interactive renderer did not redraw")
        if "--fail" in args and b"validation failure" not in result.stderr:
            raise RuntimeError("quiet mode lost its error")
    for bad in (["--cancel-after", "-1"], ["--cancel-after", "1x"],
                ["--cancel-after", "9999999999999999999999999"], ["--unknown"]):
        run([exe, "--demo", *bad], expected=20)
    print(f"PASS CLI modes/return codes/cancellation and {len(cases)+4} process scenarios")
    return output.strip()


def release_evidence():
    obj = Path("build/host/release/src/core/memory.o")
    symbols = run(["nm", "-a", obj])
    Path("build/host/release/memory-symbols.txt").write_text(symbols, encoding="utf-8")
    assembly = run(["objdump", "-dr", obj])
    Path("build/host/release/memory-disassembly.txt").write_text(assembly, encoding="utf-8")
    if re.search(r"whdf_mem_|whdf_\w+_at|\b(stats|live|next_id|fail_enabled|budget)\b", symbols):
        raise RuntimeError("release object contains tracking state or functions")
    for target in ("host", "amiga"):
        data = Path(f"build/{target}/release/src/core/memory.o").read_bytes()
        for marker in (b"WHDF memory:", b"WHDF live", b"intentional-negative",
                       b"whdf_mem_stats", b"whdf_malloc_at"):
            if marker in data:
                raise RuntimeError(f"tracking marker in {target} release object: {marker}")
    # vobjdump reads VOBJ, but this vc configuration emits HUNK objects. Link
    # the same release objects/startup/libraries with vlink's map enabled.
    vbcc = Path(os.environ.get("VBCC", "C:/VBCC"))
    lib = vbcc / "targets/m68k-amigaos/lib"
    amiga_symbols = run(["vlink", "-bamigahunk", "-x", "-Bstatic", "-Cvbcc",
                         "-nostdlib", "-mrel", lib / "startup.o",
                         "build/amiga/release/src/core/memory.o",
                         "build/amiga/release/src/core/log.o",
                         "build/amiga/release/src/core/job.o",
                         "build/amiga/release/src/platform/cli_break.o",
                         "build/amiga/release/src/cli/main.o", f"-L{lib}",
                         "-lamiga", "-lauto", "-lvc", "-s", "-Rshort", "-M",
                         "-o", "build/amiga/release/catalogue-map"])
    Path("build/amiga/release/catalogue.map").write_text(amiga_symbols, encoding="utf-8")
    if "whdf_malloc" not in amiga_symbols:
        raise RuntimeError("linker map omitted project symbols")
    if re.search(r"whdf_mem_|whdf_\w+_at", amiga_symbols):
        raise RuntimeError("Amiga release object contains diagnostic API")
    print("PASS release symbol/diagnostic-string checks on host and 68000 objects")
    return {"host_object_bytes": obj.stat().st_size,
            "amiga_object_bytes": Path("build/amiga/release/src/core/memory.o").stat().st_size}


def verify():
    make = shutil.which("make")
    if make is None:
        raise RuntimeError("GNU Make is required")
    from parser_verify import prepare, run_tests as run_parser
    from catalogue_verify import main as run_catalogues
    prepare()
    evidence = {"browser": {}, "parser_tests": {}, "catalogue_tests": {}, "search_tests": {}, "host_tests": {}, "job_tests": {}, "host_smoke": {}, "cross_compile": {}, "benchmarks": {}}
    logs = Path("build/verification")
    logs.mkdir(parents=True, exist_ok=True)
    # Override both flags, including flags inherited through parent MAKEFLAGS.
    for mode, flags in (("release", ["MEMDEBUG=0", "MEMPROFILE=0"]),
                        ("profile", ["MEMDEBUG=0", "MEMPROFILE=1"]),
                        ("debug", ["MEMDEBUG=1", "MEMPROFILE=0"])):
        text = run([make, "TARGET=host", *flags, "all",
                    f"build/host/{mode}/memory_test.exe",
                    f"build/host/{mode}/job_test.exe",
                    f"build/host/{mode}/parser_test.exe",
                    f"build/host/{mode}/parser_audit.exe",
                    f"build/host/{mode}/catalogue_test.exe",
                    f"build/host/{mode}/catalogue_build.exe",
                    f"build/host/{mode}/catalogue_read.exe",
                    f"build/host/{mode}/catalogue_build_v2.exe",
                    f"build/host/{mode}/catalogue_v2_test.exe",
                    f"build/host/{mode}/catalogue_search.exe",
                    f"build/host/{mode}/alias_preparation_test.exe",
                    f"build/host/{mode}/search_test.exe",
                    f"build/host/{mode}/search_bench.exe",
                    f"build/host/{mode}/memory_bench.exe",
                    f"build/host/{mode}/memory_direct.exe", "source-check"])
        (logs / f"host-{mode}.log").write_text(text, encoding="utf-8")
        # Print the meaningful results without repeating compile commands.
        for line in text.splitlines():
            if "checks," in line or line.startswith("PASS ") or line.startswith("benchmark CPU"):
                print(line)
        evidence["host_tests"][mode] = run_tests(f"build/host/{mode}/memory_test.exe", mode)
        evidence["job_tests"][mode] = run_jobs(f"build/host/{mode}/job_test.exe",
                                             f"build/host/{mode}/catalogue.exe")
        evidence["parser_tests"][mode] = run_parser(f"build/host/{mode}/parser_test.exe",
                                                     f"build/host/{mode}/parser_audit.exe",mode)
        evidence["catalogue_tests"][mode] = run_catalogues(mode)
        evidence["catalogue_tests"][mode]["v2"] = run(
            [Path(f"build/host/{mode}/catalogue_v2_test.exe").resolve()])
        evidence["browser"][mode] = run([
            make, "TARGET=host", *flags, "browse-test", "search-v2-test", "index-test",
            "search-benchmark-tools-test"])
        from search_verify import main as run_search
        evidence["search_tests"][mode] = run_search(
            Path(f"build/host/{mode}/search_test.exe"),
            Path(f"build/host/{mode}/catalogue_search.exe"),
            Path(f"build/host/{mode}/catalogue_build.exe"),
            Path(f"build/host/{mode}/alias_preparation_test.exe"), mode)
        benchmark_output = run([
            Path(f"build/host/{mode}/search_bench.exe").resolve(),
            Path(f"build/search-runtime/{mode}/Games.cat").resolve(), "1"])
        if "search benchmark: ok checksum=" not in benchmark_output:
            raise RuntimeError(f"search benchmark failed: {benchmark_output}")
        evidence["search_tests"][mode]["benchmark_smoke"] = benchmark_output
        smoke = run([Path(f"build/host/{mode}/catalogue.exe").resolve()])
        if "job foundation ready" not in smoke:
            raise RuntimeError(f"bootstrap smoke test failed: {smoke}")
        evidence["host_smoke"][mode] = smoke.strip()
        evidence["benchmarks"][mode] = benchmark(
            f"build/host/{mode}/memory_bench.exe", f"build/host/{mode}/memory_direct.exe")
        text = run([make, "TARGET=amiga", *flags, "amiga-test"])
        (logs / f"amiga-{mode}.log").write_text(text, encoding="utf-8")
        for name in ("catalogue", "memory_test", "job_test", "parser_test", "parser_audit",
                     "catalogue_test", "catalogue_build", "catalogue_read",
                     "catalogue_build_v2", "catalogue_v2_test",
                     "catalogue_browse", "catalogue_search_v2", "search_v2_test",
                     "catalogue_search", "search_test", "search_bench",
                     "memory_bench", "memory_direct"):
            path = Path(f"build/amiga/{mode}/{name}")
            # HUNK_HEADER, big-endian; verifies output is not a host executable.
            if path.read_bytes()[:4] != b"\x00\x00\x03\xf3":
                raise RuntimeError(f"not an Amiga executable: {path}")
        evidence["cross_compile"][mode] = "68000 hunk binaries built; not executed"
        print(f"PASS 68000 {mode} application, tests and benchmarks cross-compile")
    # Both the build entry point and a direct include must reject mixed modes.
    invalid = subprocess.run([make, "MEMDEBUG=1", "MEMPROFILE=1"], capture_output=True, text=True)
    if invalid.returncode == 0 or "mutually exclusive" not in invalid.stderr:
        raise RuntimeError("Make accepted mixed memory modes")
    probe = logs / "invalid_mode.c"
    probe.write_text('#include "memory.h"\nint main(void) { return 0; }\n', encoding="utf-8")
    invalid = subprocess.run(["gcc", "-Iinclude", "-DWHDF_MEMDEBUG=1", "-DWHDF_MEMPROFILE=1",
                              "-c", str(probe), "-o", str(logs / "invalid_mode.o")],
                             capture_output=True, text=True)
    if invalid.returncode == 0 or "mutually exclusive" not in invalid.stderr:
        raise RuntimeError("header accepted mixed memory modes")
    source_check()
    evidence["catalogue_v2_acceptance"] = run([
        sys.executable, "tools/catalogue_v2_acceptance.py",
    ])
    for item in json.loads(Path("docs/REFERENCE_FIXTURES.json").read_text())["fixtures"]:
        if hashlib.sha256(Path(item["path"]).read_bytes()).hexdigest() != item["sha256"]:
            raise RuntimeError(f"reference DAT changed: {item['path']}")
    evidence["release"] = release_evidence()
    evidence["toolchain"] = {"gcc": run(["gcc", "--version"]).splitlines()[0],
                             "make": run([make, "--version"]).splitlines()[0]}
    evidence["hardware"] = "not exercised by verify; see docs/STATUS.md for separate native runs"
    (logs / "results.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print("PASS verification; evidence in build/verification/results.json")


if __name__ == "__main__":
    try:
        command = sys.argv[1]
        if command == "source-check":
            source_check()
        elif command == "run-tests":
            run_tests(*sys.argv[2:])
        elif command == "run-jobs":
            run_jobs(*sys.argv[2:])
        elif command == "benchmark":
            benchmark(*sys.argv[2:])
        elif command == "verify":
            verify()
        else:
            raise RuntimeError(f"unknown verification command: {command}")
    except (RuntimeError, OSError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
