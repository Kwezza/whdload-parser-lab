# WHDFetch | Codex development handover

**Kerry Thompson · 26 December 2026 · Based on project specification draft 1.4**

## Start here

Build a WHDLoad catalogue that a classic Amiga can create, search and use offline. A user should be able to import a Retroplay DAT, cancel safely, browse readable titles, choose compatible variants and recover the exact archive names. A PC-built catalogue is a convenience. The Amiga must remain self-sufficient.

**Current state.** This is a planning handover. No rewrite branch, tag, worktree, v1.5 specification or new code was created during the review. Recheck the working tree before acting. The commands and target names below describe the proposed workflow.

| Resource | Location |
|---|---|
| Original repository | `C:\Amiga\Programming\whdload-parser-lab` |
| **Read this local file first** | `C:\Amiga\Programming\whdload-parser-lab\docs\WHDLoad_Database_Rewrite_Project_Specification_v1.4.md` |
| Remote | [Kwezza/whdload-parser-lab](https://github.com/Kwezza/whdload-parser-lab) |
| Proposed new worktree | `C:\Amiga\Programming\WHDFetch` |
| Historical defect evidence | `PROJECT_REVIEW_2026-12-23.md` in the original repository |

**Important.** The local v1.4 file was untracked at review time. The similarly named root document is older. A fresh clone or worktree may omit v1.4 entirely. Preserve the original and verify the copy before editing. If the file is missing, locate the actual draft before generating v1.5.

### What Kerry has asked for

- Use one memory interface throughout the new code, with leak tracking in debug builds and no tracking overhead in ordinary builds.
- Write C that Kerry can follow and maintain. Explain algorithms, ownership and the reasons for meaningful changes in the source itself.
- Develop primarily on the PC and use Amigent for real Amiga checks. Keep working on independent PC tasks when hardware is unavailable.
- Give coding agents room to choose sensible implementations. Retain the project's correctness, portability and memory constraints.

The branch names, directory layout, profiling mode and proposed interfaces below are recommendations. Use v1.4 for detailed product requirements, including Appendix A. Preserve its distinction between required behaviour and experimental layouts. Record significant departures with the reason and supporting tests.

## 1. Preserve the original and start a clean implementation

At review, local `main` and GitHub `main` matched [ffe6ed5](https://github.com/Kwezza/whdload-parser-lab/commit/ffe6ed5d3f5436a7725401da9d32e029182bc010). A separate `Dev-NewFormat-Abandoned` branch existed. Leave it intact.

**Why rewrite?** The old TLV catalogue was never released. Its record layout, IDs, parser assumptions and selection rules would complicate a resident reader and a bounded importer. Rebuilding from DATs avoids a second decoder and migration tools. Shared Git history keeps old implementations, measurements and explanations available for comparison.

**Why worktrees?** Codex can consult the old implementation and build the replacement side by side. Both folders share Git history while keeping their own source files and build outputs. Untracked files stay in their original folder.

### First local session

1. Inspect applicable instructions, `git status --short --branch`, `git remote -v`, `git branch -avv`, `git worktree list` and the current commit. Check for existing target names and files. Reuse compatible work already present. Preserve unrelated edits.
2. Verify the baseline against current history. If it has moved, identify the intended TLV snapshot. The following PowerShell example assumes a verified baseline and unused names. Run it only when asked to start implementation.

```powershell
Set-Location -LiteralPath 'C:\Amiga\Programming\whdload-parser-lab'
$baseline = git rev-parse --verify HEAD
git tag pre-whdfetch-rewrite $baseline
git branch legacy/tlv $baseline
git worktree add -b rewrite/whdfetch 'C:\Amiga\Programming\WHDFetch' $baseline
```

3. Leave the original checkout on `main`. The tag identifies the exact code snapshot and `legacy/tlv` provides a named reference branch. Neither includes untracked files. Copy the local v1.4 into the new worktree's `docs` directory, compare both copies with `Get-FileHash`, then commit the unchanged copy on the rewrite branch. Preserve source encoding during this step.
4. Confirm the active directory and branch before housekeeping. Review tracked files individually. The old tree tracked 94 files in `build/`, 45 in `output/` and 36 in `amiga_tlv_bundle/`. Preserve useful fixtures and historical evidence. Remove obsolete tracked outputs from the rewrite branch in a separate commit and update ignore rules. Ignore rules alone cannot untrack files.
5. Create draft 1.5, the root `AGENTS.md`, build skeleton and tests. Keep commits small enough to review independently. Verify the original checkout still has its original changes. Avoid resets, blanket cleans and overwriting existing refs.
6. Publish branches or tags only when authorised. Merge the tested rewrite into `main` through a reviewed change when ready. No force-push or repository rename is needed.

## 2. What to carry forward

| Original material | Treatment and rationale |
|---|---|
| `assets_raw/Dats/` | Preserve all five files byte for byte. They anchor repeatable parser and search comparisons. |
| `assets_raw/defs/` | Retain useful vocabulary, especially contributors and aliases. Review every mapping because legacy chipset and media classifications overlap. |
| `assets_raw/profiles/` and tests | Extract realistic inputs and regression cases. Derive expected results from the spec because legacy behaviour includes known bugs. |
| `platform_io.c`, `platform_string.c`, `crc32.c`, `prettify.c` | Adapt verified routines where they fit. Check allocation ownership, integer widths, encoding and dependencies first. Preserve attribution and licences. |
| `filename_processor.c`, `csv_cache.c`, `profile_loader.c` | Salvage individual matching and parsing techniques. Test them against the new contracts before adoption. |
| `dat_parser_minimal.c` | Replace the growing arrays of names and entries with bounded streaming. Whole-pack accumulation competes with scarce Amiga RAM. |
| TLV writer, reader, indexes, filtering and public API | Design afresh. One validated resident catalogue must support searching after the file closes. |
| Makefile and benchmark reports | Reuse compiler settings and comparison methods. Re-measure performance on the new implementation. |

The December review identified ignored language preferences, memory requirements losing to scoring, CPU tokens mistaken for SPS IDs, missing PAL preference and unstable ties. Turn these into tests. Apply hard compatibility rules before scoring preferences and explain rejected candidates.

### Suggested layout

Keep the shared C engine in `src/core/`, `src/parser/`, `src/import/`, `src/catalogue/`, `src/search/` and `src/selection/`. Isolate OS-specific code in `src/platform/` and presentation in `src/cli/`. Put public headers in `include/`, test inputs in `assets/`, automated checks in `tests/`, measurements in `benchmarks/` and host utilities in `tools/`. Create directories as modules appear. This keeps the core usable by a future Workbench application.

## 3. Update the specification and project instructions

Create `docs/WHDLoad_Database_Rewrite_Project_Specification_v1.5.md` from the verified v1.4 copy. Keep v1.4 for comparison. Check punctuation and table rendering when converting to UTF-8. Update the contents, revision history, acceptance matrix and milestones. Include the memory and commenting requirements below, with the rationale for each. Preserve T01 through T34, the offline contract and open format decisions. The document revision does not set the binary format version.

Link the current specification from the README and `AGENTS.md`. Keep `docs/STATUS.md` for completed work, reproducible commands, unresolved failures and the next step. Keep `docs/DECISIONS.md` for decisions, alternatives considered, evidence and conditions for revisiting them. This prevents stale instructions from drifting away from the code.

### Proposed root AGENTS.md

The previous `AGENTS.md.old` and `.github/instructions/dat-to-tlv-codebase.instructions.md.old` describe vanished directories, old staging rules and a historical crash. Restoring them would steer agents towards obsolete code. Start with the following concise guidance.

```markdown
# WHDFetch agent instructions

Read docs/STATUS.md and the relevant sections of the current specification
in docs/WHDLoad_Database_Rewrite_Project_Specification_v1.5.md.
Consult docs/DECISIONS.md before revisiting a recorded design choice.

Work independently within the requested task. Refactor modules, tests and
build rules as needed. Prefer simple, measured solutions. Explain material
changes and preserve user work. The legacy TLV implementation is a reference.

Keep the portable C engine compatible with vbcc and the original 68000.
Support a 2 MB offline Amiga. Respect alignment, byte order, stack limits
and fragmented memory. Keep the validated catalogue resident and close
its file before queries. Keep UI work out of the engine.

Route project-owned heap allocations through the unified memory API.
Document ownership and clean up on cancellation, failure and normal exit.
Test relevant paths with tracking enabled. Release builds must omit tracking.

Write descriptive file headers, document public and non-trivial functions
and explain algorithm stages in traditional C block comments. When changing
behaviour, preserve the reason in a nearby comment. Correct stale comments.
Review readability and ownership alongside correctness.

Run focused host tests during development and cross-compile regularly.
Add regression cases for defects. Use Amigent for hardware checks when
available. Distinguish host, emulator and hardware results. Report skipped
checks and continue independent work when hardware is unavailable.

Keep generated files out of Git. Update STATUS.md after meaningful work
and record significant choices and their reasoning in DECISIONS.md.
```

## 4. Build the memory manager first

The existing `src/whdtlv/platform/platform_mem.h` maps `whd_malloc` and `whd_free` to the C runtime on both platforms. Some TLV modules call the runtime directly. A tracker would miss those allocations. Start with a single interface before building the importer so every subsequent module can be tested for leaks.

Suggested files are `include/memory.h` and `src/core/memory.c`. Expose `whdf_malloc`, `whdf_calloc`, `whdf_realloc`, `whdf_free` and `whdf_strdup`. Keep raw allocation calls inside the memory implementation or a documented platform backend. Add a source check for accidental bypasses. Pair OS-owned resources with their required OS release functions.

| Build | Behaviour | Why |
|---|---|---|
| Release, default | Resolve ordinary operations directly to runtime equivalents where possible. Compile out tracking headers, counters, guard bytes, diagnostic strings and tracking code. | The 7 MHz 68000 should pay no cost for tracking. Keep real error handling. |
| Profiling, `MEMPROFILE=1` | Count successful allocations, releases, failures, live requested bytes, peak bytes and largest request. Use minimal size bookkeeping. | Compare import phases and reader layouts without the full debug registry. Report bookkeeping overhead separately. |
| Debug, `MEMDEBUG=1` | Capture source file, line, size, sequence number and optional owner. Maintain live records, boundary guards, checkpoints and fault injection. | A leak report should identify a specific call site and a repeatable failure path. |

Reject simultaneous profiling and debug flags. Separate object directories by platform and mode, for example `build/amiga/debug/`. Inspect the release link map or symbols and compare against a direct allocator test to prove tracking has disappeared. Measure final speed and memory on release binaries too. Requested heap bytes exclude stack, allocator overhead and OS resources.

### Behaviour and self-tests

- Preserve alignment after adding headers or guards. Check multiplication and addition for overflow before allocation. Define zero-size behaviour consistently across targets. Make freeing a null pointer harmless.
- Failed non-zero reallocation leaves the original allocation, contents and accounting intact. Update records only after success. Test growth, shrinkage, movement and failure. Provide a portable string copy if vbcc lacks `strdup`.
- In debug mode, check the live registry before reading allocation metadata. Report unknown pointers and detectable double frees without dereferencing freed memory. Check both guards on release and at explicit checks. Address reuse limits what a pointer tracker can prove.
- Keep diagnostics independent of the tracked allocator to avoid recursion during low-memory errors. Report outstanding blocks with source, owner, size and ID. Fail automated tests on unexpected leaks or corruption. Include intentional negative tests so a broken detector cannot silently pass.
- Compare live allocation identities at checkpoints where practical. Equal byte totals can hide a leaked block and an unrelated release. Establish a baseline after initialisation and account explicitly for retained caches and transferred ownership.
- Exercise 10,000 repeated searches and 1,000 profile changes as suggested host stress tests. Verify no unintended growth, cancellation returns to the appropriate baseline, closing a catalogue releases its allocations and final shutdown leaves no project allocations.
- Inject failure at each successive allocation in representative operations. Test a single failure and persistent exhaustion separately because a retry may succeed. Support a configurable requested-byte budget. Verify cleanup, useful errors and survival of the last valid catalogue.
- Follow v1.4 on essential allocation failure. Release optional caches and unused packs, retry once, then unwind and report the requested size, estimated essential bytes, available RAM and largest suitable block where available. Never silently switch to disk-backed searches.

## 5. Write comments for the next maintainer

Kerry wants to understand the implementation months later without reconstructing the conversation. Use traditional `/* ... */` C comments. File headers should explain purpose and design constraints. Preserve accurate credits and licensing. Document public and non-trivial functions with inputs, returns, errors, side effects, ownership and pointer lifetime where relevant.

Explain the stages of long algorithms. When behaviour changes, put the previous failure, its cause and the reason for the correction beside the affected logic. Preserve that explanation during later refactors. Git holds dates and authors. Avoid a running diary, invented bug history or comments that simply restate assignments.

**Example for a platform classification correction**

```c
/*
 * FIX: The old definitions treated CD32 as a chipset.
 * That could exclude an otherwise playable variant on ECS.
 * Record the source platform here and let the explicit
 * chipset requirement decide hardware compatibility.
 */
```

**Example for a borrowed result**

```c
/*
 * Return the matching title, or NULL if the search fails.
 * The catalogue owns the returned text. Copy it before
 * closing the catalogue if the caller needs it afterwards.
 */
```

Use labels such as `FIX`, `WHY`, `AMIGA`, `68000`, `MEMORY` or `OPTIMISATION` when they help. Include a regression test with a fix. Only describe performance improvements as measured when evidence exists.

## 6. Implementation sequence and evidence

| Stage | Deliverable and exit check | Reason for this order |
|---|---|---|
| 0 | Preserve baseline, verify v1.4, draft v1.5, install guidance and build a minimal host and 68000 executable. | Catch path and compiler issues before substantial C work. |
| 1A–B | Implement the memory API and run positive and negative self-tests in separate configurations. | Every later component inherits diagnostics. |
| 1C–E | Add logging, job lifecycle, progress, cancellation, thin CLI, simulated GUI and repeatable tests. | Long operations need cancellation and cleanup from the outset. |
| 2 | Implement definitions, title protection, prescan, typed corrections, reviewed ignores and audit reports. Run T01–T34 and review all five DATs. | Classification errors would otherwise be baked into catalogue fixtures. |
| 2a | Build the smallest usable Games writer and resident reader. Include a two-character prefix directory, plain C Contains, browse, basic selection and exact name recovery. Test on Amiga early with caches disabled. | A small working prototype reveals alignment, allocation and responsiveness issues before locking down the format. |
| 3–4 | Document candidate layouts, test malformed files and all-pack round trips, then add compact sections and dictionaries. | A simple reference implementation makes compression errors visible. |
| 5 | Complete bounded native import, prefix ordering checks, fallback merge, verified replacement and interruption recovery. | Demonstrate offline construction under actual memory pressure. |
| 6–7 | Complete search, profile selection, explanations, owned plans and release validation. | Confirm the whole workflow on both machine profiles before freezing format version 1. |
| 8 | Consider Workbench UI, Pi 5 publishing, installed-state reconciliation and measured optimisations. | These extensions must remain optional for an offline user. |

For progress use the section 4 observer contract. The engine reports work and checks cancellation during lengthy inner loops, sorting, merge and verification. CLI, Workbench and batch clients control display. Test without an observer too. A cancelled build must leave the previous catalogue usable.

### Reference fixtures

Preserve the original filenames and record hashes. Counts below were checked against local DAT ROM entries. Search expectations come from v1.4 and still need to be demonstrated by the new code.

| DAT | Archives |
|---|---:|
| `Game(2026-04-17).dat` | 3,973 |
| `GamB(2026-04-26).dat` | 128 |
| `Demo(2026-03-23).dat` | 904 |
| `DemB(2026-04-20).dat` | 12 |
| `Mags(2025-07-24).dat` | 104 |
| **Total** | **5,121** |

- Round-trip exact archive names, byte sizes, CRC32 values and availability flags. Include malformed offsets, truncation and overflow. Prove the file closes after validation and subsequent queries perform zero catalogue reads.
- Compare indexed Games searches with an independent full scan for all 22,098 distinct non-empty raw prefixes. Also test absent queries, aliases crossing prefix ranges, case collisions, punctuation, incremental typing and backspace.
- `Lotus` should give one exact raw group, three prefix groups and five archives before selection. Folded raw prefix/Contains counts should be Soccer 3/51, Ball 4/66, Man 17/108 and The 6/170.
- Separate chipset, media and platform. Treat CD32, CDTV, Arcadia and Cubo as source platforms. Test the exact UpScope correction and ensure repeated passes never inflate unknown-token counts. Use the full Appendix A as the authority.

## 7. PC builds and Amiga validation

The review found GNU Make, GCC at `C:\msys64\mingw64\bin\gcc.exe` and vbcc at `C:\VBCC\bin\vc.exe`. The legacy Makefile uses `cmd`, GCC C99 on the host and vbcc `+aos68k -cpu=68000`. Verify the environment and compile shared code with both compilers early. A successful host build alone cannot establish 68000 alignment safety.

**Proposed commands to implement**

```bat
make TARGET=host
make TARGET=host MEMDEBUG=1 test
make TARGET=host MEMPROFILE=1 benchmark
make regression
make TARGET=amiga
make TARGET=amiga MEMDEBUG=1 amiga-test
make TARGET=amiga MEMPROFILE=1
make bundle
make verify
```

Keep `verify` repeatable without a connected Amiga. Report hardware validation separately. Record compiler flags, fixture identity, machine, available memory, largest block, stack, elapsed time, peaks and test outcome. Label projected figures, PC measurements, emulation and real hardware separately.

| Target | What it establishes |
|---|---|
| Windows PC | Fast regression, fault injection, exhaustive comparisons and malformed-input tests. |
| WinUAE or equivalent, 68000 at about 7 MHz with 2 MB installed | Controlled baseline. Exercise realistic OS usage and fragmented memory. |
| A500+ with 68000 | Real instruction and I/O costs. Extra expansion RAM means this alone cannot prove the 2 MB case. |
| 68030 with 64 MB Fast RAM, real or accurately emulated | Expanded reference profile for layout and optional cache decisions. |
| A600 A640 and A1200 PiStorm, if available | Additional compatibility checks and rapid AmigaOS integration. |

At review the Amigent connector reported an invalid endpoint at `0.0.0.0:7846`. No machine was identified. Recheck system information first, confirm CPU, RAM and a suitable test directory, then use isolated test files. Record unavailable checks as pending. Continue host work independently.

Build on the PC, transfer to Amiga, load and generate deterministic results. Build natively from the same inputs and return the result to the PC. Compare both directions against the reference data. Compare bytes when deterministic and explain any variable fields. This catches byte-order and layout errors that a writer and reader on the same machine could share.

Before freezing the format, compare separate sections against one allocation under fragmentation, check even numeric access and compare candidate title headers. Prefer the simpler design when measurements show little visible difference. Document the decision and any deferred experiment.

## 8. Prompt for the first implementation session

> Read this handover and the local v1.4 specification first. Recheck the repository and protect the untracked draft. Begin the local rewrite using the worktree plan where compatible with current state. Prepare draft 1.5 and the project instructions, then implement the unified memory manager and its tests before the parser. Explain meaningful changes in the C source. Work independently through the available checks, record exact commands and results, and leave a clear next step in STATUS.md. Keep the original checkout intact and leave remote publication for separate authorisation.
