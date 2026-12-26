# Status

Minimal host/68000 builds and the unified memory manager are implemented.
**The parser has not started.** Scope is limited to specification stages 0
(build foundation) and 1A–B (memory foundation).

## Implemented

- `include/memory.h`, `src/core/memory.c`: malloc/calloc/realloc/free/portable
  strdup, consistent zero-size handling, checked size arithmetic and ownership.
- Release: runtime storage with no tracking prefix, state or diagnostic API.
- Profile: aligned size prefix, allocations/releases/resizes/failures, live and
  peak requested bytes, largest request and separate bookkeeping overhead.
- Debug: live registry, source/owner/ID reports, front/back guards, exact identity
  snapshots, one-shot/persistent failures and requested-byte budgets. Failed
  resize preserves its original block. Debug resizes deliberately move.
- `src/cli/main.c`: minimal shared-core executable, not a parser or reader.
- `tests/memory_test.c`: shared host/Amiga contract, accounting, failure/cleanup,
  checkpoint, budget and synthetic ownership stress tests, plus eight negatives.
- `Makefile`, `tools/verify.py`, `benchmarks/memory_bench.c`: isolated builds,
  raw-allocation source checks, all-mode verification and direct-runtime comparison.
- See [MEMORY.md](MEMORY.md) for contracts, diagnostic limitations and native runs.

## Commands

Run from `C:/Amiga/Programming/whdload-catalogue` in PowerShell or cmd:

```bat
make TARGET=host
make TARGET=host test
make TARGET=host MEMPROFILE=1 test
make TARGET=host MEMDEBUG=1 test
make TARGET=host benchmark
make TARGET=host MEMPROFILE=1 benchmark
make TARGET=amiga
make TARGET=amiga MEMPROFILE=1 amiga-test
make TARGET=amiga MEMDEBUG=1 amiga-test
make verify
```

`regression` aliases `verify`. All outputs are ignored under
`build/<host|amiga>/<release|profile|debug>/`. `amiga-test` cross-compiles only.
`verify` works without hardware, writes build logs and results to
`build/verification/`, and checks fixtures and release tracking removal.
No bundle target is implemented yet. No generated reports/binaries are tracked.

## Validation evidence

Toolchains: GCC 15.1.0 (MSYS2 Rev5), GNU Make 4.4.1 (Windows32), Python 3.13,
and installed vbcc at `C:/VBCC`. Host compilation uses C99, `-O2 -Wall -Wextra
-Werror -pedantic`; Amiga uses `+aos68k -c99 -cpu=68000 -O2`, with `-lamiga
-lauto` at link. The auto library supplies the test suite's soft-float helper
library base; neither build requests an FPU. Minimal executables both build;
the host executable prints its memory-foundation message and exits successfully.

| Check | Result |
|---|---|
| Host release suite | 730 checks, zero failures |
| Host profiling suite | 749 checks, zero failures |
| Host debug suite | 12,381 checks, zero failures |
| Isolated debug negatives | Eight expected detector exits (20), each checked against its diagnostic |
| Fault injection | Every allocation/resize in a five-attempt synthetic job, one-shot and persistent, unwinds to retained-owner checkpoint |
| Budget/ownership | Every byte budget through job completion; equal-byte identity replacement; retry/cleanup; 10,000 allocation cycles and 1,000 synthetic job cancellations |
| 68000 cross-compilation | Application, tests and both benchmark variants built in release/profile/debug; HUNK executable headers verified |
| Release elision | Host nm/disassembly and 68000 linker map/objects contain no project tracking API/state or diagnostic strings |
| Build/source boundaries | Mixed modes rejected by Make/header; raw allocator source check passes; five DAT hashes unchanged |

`build/verification/results.json` contains the full machine-readable host results,
benchmark samples and cross-compilation labels. Release symbols/disassembly are
under `build/host/release/`; the Amiga release map is
`build/amiga/release/catalogue.map`. The host memory object was 1,419 bytes and
Amiga memory object 792 bytes in the recorded release build. Those are object
file sizes, not resident heap use. Host profiling/debug per-block bookkeeping
was 16/72 bytes; requested payload peaks and overhead are reported separately.

A seven-run Windows CPU-time comparison of 200,000 allocation/free iterations
reported median release API/direct times of 7/7 ms, profile/direct 8/7 ms and
debug/direct 10/7 ms, with matching checksums. Resolution is 1 ms; results are
coarse host observations, not an Amiga speed claim or proof of zero wrapper cost.
Re-running produces new samples; source/object inspection is the tracking-elision
proof. Debug transient resize copies, runtime allocator overhead, stack and OS
resources are excluded from requested-byte accounting.

## Hardware and remaining limitations

Amigent at `127.0.0.1:7846` refused connection. The registered A600, Amiga and
Amiga500+ were all reported offline. No hardware/emulator test, transfer, native
memory-pressure run or Amiga timing was performed. Cross-compilation cannot
establish actual 68000 alignment behaviour, OS/runtime compatibility or available
memory. Run isolated tests on the 2 MB 68000 baseline and expanded 68030 when
available, recording OS/CPU/RAM/largest block/stack and timings. Native test
binaries and negative-case instructions are in [MEMORY.md](MEMORY.md).

Search/profile modules do not exist, so the spec's real 10,000-search and
1,000-profile-change stress checks remain pending. Synthetic allocator loops do
not satisfy those later integration checks. Operation-level cache eviction,
exactly-one retry and low-memory explanation remain future engine work; the
allocator exposes failure size and controls without owning caches or jobs.

## Repository and next step

Worktree: `C:/Amiga/Programming/whdload-catalogue`, branch `rewrite/whdfetch`.
Same GitHub repository: Kwezza/whdload-parser-lab. Changes remain local; no rewrite
push/merge. Original checkout stays clean on main at `8806a06`; the occupied
WHDFetch project is untouched. Legacy references remain in commit `afe20e0`.

Stop before parser work. Hardware validation can be completed when reachable.
When the user authorises the next implementation stage, add logging, operation
lifecycle, observer/progress/cancellation interfaces and their cleanup tests
(stage 1C–E) before long importer operations. Recheck the specification and
record decisions; do not treat the binary format or performance models as frozen.
