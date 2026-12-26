# Agent handover for resident title search and browsing

When the user asks you to carry out this handover, implement and test the first
part of milestone 6 in portable C. Deliver a working offline title search API
and a thin CLI. Commit locally on the existing branch. Stop before profiles,
compatibility filtering, ranking, selection, download plans, networking or UI.
Do not push or merge unless the user requests it.

## Start here

Open the existing worktree at `C:\Amiga\Programming\whdload-catalogue` on
`rewrite/whdfetch` in Kwezza/whdload-parser-lab. The last published baseline
when this prompt was written was `bad2b7f`. Check Git status and recent history
before editing. Preserve newer changes, the original checkout on main and the
separate WHDFetch project. Do not reset to the baseline.

Read [AGENTS.md](../AGENTS.md), [STATUS.md](STATUS.md), [DECISIONS.md](DECISIONS.md)
and [SPECIFICATION.md](SPECIFICATION.md), especially sections 7, 8, 10 and 11.
Read [CATALOGUE.md](CATALOGUE.md), [MEMORY.md](MEMORY.md) and [JOBS.md](JOBS.md).
AGENTS and STATUS stop at the previous milestone. Once the user assigns this
task, update that boundary to allow title search and browsing only. Keep the
rest of the project guidance. The earlier catalogue prompt is historical.

The parser, five DATs, editable definitions, catalogue writer, verified
replacement and resident reader are in place. Commit `6e8078f` fixed native
short-file handling. Preserve its truncation, damaged-magic and three-rename
rollback tests. Host verification and the faster 68040 DemosBeta reruns passed.
The minimum 7 MHz 68000 with 2 MB remains unproven. Track unfinished importer
fallback and target measurements separately. Keep format v1 provisional.

## Implement

1. Inspect `include/catalogue.h`, `src/catalogue/reader.c`, the writer's prefix
   and display records, and existing Makefile links. Start from the public
   prefix, title and display accessors. Check units carefully. Stored prefix
   boundaries are byte offsets, while the public API returns title indexes
   and counts. Preserve the reader-only link without DAT, CSV or parser objects.
2. Define the API, query grammar and ownership in `docs/SEARCH.md`. Accept an
   explicit mode and literal text in C. Provide CLI examples for default Starts
   with, Contains and Exact, including the proposed `Lotus*`, `*Lotus*` and
   `=Lotus` forms, quoting and escaping literal stars and equals signs. Document
   blank browse, punctuation-only input, invalid syntax and length limits.
   Preserve the existing build, read, verify and demo commands.
3. Use one versioned normalisation policy. Fold ASCII case, ignore spaces,
   hyphens and apostrophes, and preserve digits, plus signs, ampersands and
   other bytes unless an explicit alias applies. Preserve raw group identity,
   display spelling, parser semantics and archive names. Cover reviewed display
   spellings such as `4th and Inches` for `4th&Inches`.
4. Implement a straightforward full resident reference scan. Use the existing
   sorted two-byte directory for Starts with and Exact, handling zero, one
   and two or more normalised bytes, missing ranges and the final sentinel.
   Start Contains with a plain C scan. Keep a short ordered list of normalised
   prefix exceptions and distinct aliases. Inspect what v1 already stores.
   Prefer preparing exceptions once at load or search setup if practical.
   If coverage is incomplete, fall back to a complete resident scan. Document
   any departure from the proposed build-time list. Avoid unnecessary format
   changes and never silently reinterpret existing images.
5. Include aliases even when the raw range is empty. Merge in catalogue order
   and return each group once, preserving separate groups with equal folded
   spellings. Support ordered browsing and bounded pages with continuation.
   Format only requested rows. Avoid scanning display records from the beginning
   for each title. Title-only paths must not decode variants or archive names.
6. Support incremental prefix narrowing for `L → Lo → Lot → Lotu → Lotus`.
   Reuse only complete candidate sets when the edit can only remove hits.
   Keep alias candidates. Recompute for backspace, arbitrary edits, mode or
   catalogue changes and Exact extensions where needed. Never narrow from a
   visible page. Invalidate borrowed state before catalogue release.
7. Keep all catalogue access resident after open. No file reads, seeks, reopens,
   scratch files, CSV access or heap allocation in query loops. Use bounded
   preallocated scratch, explicit errors and the unified memory API. Support
   zero optional cache budget. Optional allocation failure must preserve results.
   Defer speculative accelerators. Follow the existing C block comment style.

## Prove correctness

- Add C regression tests and an independent expected-result check. Integrate
  them into `make verify` and provide a focused target that runs host tests.
  Compare ordered group identities, counts and pagination with a full scan
  across Games, Demos, Magazines, GamesBeta and DemosBeta. Baseline archive
  counts are 3973, 904, 104, 128 and 12 respectively. Preserve all 5121 exact
  archive round trips and T01–T34. Do not change DATs or suppress unknowns.
- Enumerate all distinct nonempty Games raw prefixes. The design's 22,098 is
  a historical model. Report actual coverage and explain differences under
  normalisation and aliases. Use independent expected examples so an error
  shared by both scans cannot pass unnoticed.
- Verify blank Games browse yields 2904 groups. Exact Lotus yields one group.
  Starts with Lotus yields Lotus, Lotus2 and Lotus3 in order. Include all four
  case-only pairs from section 10, the single-letter S demo, missing and final
  prefixes, digits and punctuation. Exercise Maniac Mansion, A-Train, Lotus 2,
  IK versus IK+, StripPoker2, SuperSkidmarks+ and the DragonsLair ampersand case.
- Add synthetic 3DGame with alias The 3D Game. Both prefixes must find it.
  Contains matching both spellings returns one result. Test aliases between
  ordinary hits, outside the raw range and across page boundaries. Compare
  incremental edits with fresh queries, including after an incomplete page.
- Instrument the file adapter and allocator. Disable catalogue I/O after open,
  remove an isolated source copy and exercise every mode without definitions.
  Run 10,000 host searches, repeat open/close, inject allocation failures and
  check stable live allocations, cleanup and no growth. Include small buffers,
  oversized input, empty results and cancellation of any long-running work.
- Run `make verify` on Windows with GCC, GNU Make, Python and vbcc on PATH.
  Verify release, profile and debug plus original-68000 cross-builds. Keep
  generated data and evidence under ignored `build/`. Record exact commands,
  code size, required and optional memory, largest allocation and timing.

## Native validation and finish

Use Amigent status first. Prefer registered `Amiga` at `192.168.11.100`, previously
a 68040 without FPU running OS 3.2. Confirm current RAM and availability.
Coordinate a test turn, use a fresh isolated RAM directory, preview transfers,
run background jobs and collect actual exit codes. Release the turn on every
exit. Avoid changing installed software or rebooting. The Amiga 500 may be too
slow for exhaustive tests. Report unreachable targets and continue host work.

Run the native search suite on all five packs, compare ordered results with
host evidence, and exercise tracked builds. Measure ordinary open separately
from search setup, query time and output. Batch short operations to exceed
timer resolution. Report the actual machine and stack. Distinguish expanded
68040 results from minimum-machine acceptance. Record any skipped checks.

Update README, STATUS, DECISIONS, AGENTS and the search documentation. Record
what remains provisional. Inspect the diff, run whitespace checks and commit
only task changes locally. Report commit ID, test results, native evidence,
resource costs and outstanding risks. Stop before ranking or selection.
