# VS Code agent task: catalogue format and resident reader

## User request and authority

Implement the catalogue format and resident reader, with tests. Commit the work
locally and test on the faster Amiga through Amigent. Do not start search or
ranking. This file is the user's handover prompt for that implementation task;
the ChatGPT session that created it has not started the implementation.

Work autonomously through implementation, checks, documentation and local commit.
Do not stop at a plan. Ask only if a material ambiguity cannot be resolved from
the design and existing work. Do not push, merge, open a PR, deploy or publish.
The earlier push authorisation was for the completed parser milestone only.

## Repository and starting state

- Active worktree: `C:\Amiga\Programming\whdload-catalogue`.
- Branch: `rewrite/whdfetch`.
- Remote: `https://github.com/Kwezza/whdload-parser-lab`.
- Implementation baseline: `1592f0d`, parser/definitions and DAT audit.
- Prior foundations: `b6966da` logging/jobs/progress/cancellation; `b7d6b6a` memory.
- The branch through `1592f0d` was pushed to GitHub. The handover prompt may be
  in a newer local documentation commit. Inspect current HEAD and status first.
- Original checkout: `C:\Amiga\Programming\whdload-parser-lab`, on main.
  Preserve it and the separate `C:\Amiga\Programming\WHDFetch` project.
- This is one repository with worktrees, not a new repository. Do not recreate
  legacy clutter or change branches in the original checkout.

Read `AGENTS.md`, `docs/SPECIFICATION.md`, `docs/STATUS.md`, `docs/DECISIONS.md`,
`docs/MEMORY.md`, `docs/JOBS.md`, `docs/PARSER.md` and the relevant public headers.
The specification is the design; STATUS records completed work and limitations;
DECISIONS records choices and reasons. The current AGENTS boundary says not to
start the catalogue: that describes the previous milestone. This explicit user
request supersedes that boundary. Update it for this milestone, preserving the
prohibition on search/ranking. Do not treat historical status as new authority.

## Intended deliverable and scope

Build the first working, documented, versioned self-contained binary catalogue
per pack, a portable C writer/import path using the existing parser, and a
resident reader/validator with bounded accessors and iteration. Start with Games
end to end, then validate all five reference packs. Use the same format and C
engine on Windows and original-68000 builds. Keep the reader linkable without
XML/CSV importer, network or GUI modules; prove that separation.

Implement only the machinery needed for this milestone. Prefix-directory
construction, validation and structural inspection belong to the file format;
do not implement Starts with, Contains, aliases-as-query logic, profile selection,
compatibility ranking, winners, search caches or benchmarks pretending those
features exist. Basic resident title/variant/archive iteration and exact name
recovery are required to test the format and reader. Preserve information needed
by later features without implementing those features now.

Existing foundations must remain working. Extend the job lifecycle for real
build/load/verify work where appropriate, with progress, logging and cancellation.
Keep UI and platform concerns out of the portable engine. Use small adapters for
file operations if needed for fault injection and I/O assertions.

## Design requirements to settle and document

Read specification sections 1, 3–7, the resident lifecycle subsection of section
8, safe replacement in section 9, verification in section 10 and rejected
alternatives in section 12. Candidate layouts are prototypes, not an instruction
to freeze every proposed field blindly. Choose a simple measured design and
record tradeoffs in DECISIONS. Do not rewrite acceptance tests to fit shortcuts.

1. Explicit big-endian fields, documented magic/version/features, pack/release/
   source/definition/build identities, total size, section locations/lengths,
   counts and independent catalogue integrity coverage. Never persist pointers,
   native structs, enums by ABI, compiler padding or host-sized long values.
2. Contiguous directly addressable sections; raw title stored once; grouped
   variants and direct references. Evaluate the six-byte escaped title header
   against the simpler eight-byte header using actual data. Document one final
   choice and hard limits; reject excess rather than truncate. Prototype the
   12-byte variant core and spill rare facts to bounded extensions rather than
   lose metadata to a too-small bit budget.
3. Preserve all relevant parser facts, exact version spelling, linked credits,
   full IDs above 255, unknown/absent/explicit/conflicting states as applicable,
   resolved platform and definition semantics needed for independent offline
   interpretation. Keep audit reasons/URLs out of hot records. Embedded meanings
   must make external CSVs unnecessary for reading; comment-only CSV changes
   must not invalidate an existing self-contained image.
4. Deterministic unsigned ordering: ASCII fold only, preserve other bytes, then
   exact key bytes and stable archive identity. Case-only spellings remain
   separate groups unless explicit grouping rules say otherwise. Preserve the
   four documented case-only Games pairs. Decide/document byte encoding.
5. Build the folded two-byte prefix directory with sorted populated keys, padded
   key array, N+1 title-boundary offsets and final sentinel, or justify a measured
   simpler alternative. Validate full coverage and range membership, short keys,
   final ranges and record boundaries. This is structural work, not query work.
6. Preserve exact archive names including extension, unsigned 32-bit size and
   CRC32 presence/validity (valid zero differs from unavailable/invalid). Use
   bounded suffix encoding with embedded dictionary of at most 32 entries,
   escaped literals and full-name fallback; strip title only on byte-exact match.
   No recursive expansion. Preserve unknown suffixes and both EmeraldMines CD
   extensions. Keep versions' exact recovery separate from future ranking.
7. Four-byte section/array alignment; even title/archive/numeric-extension
   records; canonical zero padding and overflow-safe rounding. Validate before
   numeric access. No odd-address native word/longword accesses on 68000.
8. Document every assigned field/bit, offset origin, length/padding convention,
   extension/escape, absence rule, limit, integrity coverage and rejection policy
   in a format document. Include a small annotated fixture with independently
   checked bytes. Format version and design-document revision are separate.

## Build, activation and resident lifecycle

Do not accumulate all source XML or a full unbounded list of parsed archives.
Use bounded passes/workspace, based on the spec's import model, and check ordering
assumptions on every input. Support unsorted synthetic data correctly or reject
unsupported order clearly; do not silently emit an invalid catalogue. Measure
actual allocation sizes and peaks. Size goals are advisory, not licence to drop
data. Keep the 2 MB baseline in mind even though native testing uses a faster box.

Write a sibling candidate on the destination volume. Close, reopen and fully
verify it before promotion. Preserve the previous valid catalogue through failed
builds, cancellation and replacement, including the next successful load as
specified. Implement and test a recoverable backup sequence where needed; do
not claim crash-safe activation based on the old synthetic job backend tests.
Keep this focused on local build/install, not downloads, patches or publishing.

Reader open must validate the fixed header and bounds before large allocations,
allocate major required blocks largest-first using the existing memory policy,
read data in physical order, validate all structure/references and close the file
on success and every failure. Keep a small context of section bases/lengths.
Never silently fall back to a disk reader. If retry/reclamation is applicable,
follow the spec and test it; do not invent optional caches just to exercise it.
Failures need useful diagnostics and exact cleanup.

Separate full verification for new/untrusted candidates from ordinary structural
open of an explicitly already-validated local image. Do not simply trust an
arbitrary filename or mark any open image validated. Document that trust boundary;
structural validation alone cannot detect every changed byte. Ordinary validated
open should not reconstruct every name or recompute a whole-image CRC. All later
accessors/iteration/name recovery must use resident memory only. No retained file
handle, seek, reopen, CSV read or temporary-file dependency after load. The loaded
image must remain usable after the source catalogue is renamed/removed and CSVs
are unavailable. Borrowed/owned API lifetimes must be explicit.

## Existing tests and known limits

`make verify` runs all host modes and original-68000 cross-builds. GNU Make,
Python 3, GCC/binutils and vbcc/vlink are on PATH; vbcc is under `C:\VBCC`.
The Makefile uses cmd.exe and outputs ignored `build/<target>/<mode>/` trees.
`make TARGET=amiga amiga-test` builds; it does not run on hardware.

Baseline host counts: memory 733/752/12384, jobs 6358/6359/6488, parser
249/250/347 in release/profile/debug. T01–T34 passed on host and faster Amiga.
There are also eight allocator negatives and 13 foundation CLI scenarios per
host mode. Preserve those checks and DAT hashes in REFERENCE_FIXTURES.json.

Five unchanged DATs in `assets/dats/`:

| Pack | DAT | Archives | Raw groups |
|---|---|---:|---:|
| Games | Game(2026-04-17).dat | 3973 | 2904 |
| Demos | Demo(2026-03-23).dat | 904 | 797 |
| Magazines | Mags(2025-07-24).dat | 104 | 103 |
| GamesBeta | GamB(2026-04-26).dat | 128 | 107 |
| DemosBeta | DemB(2026-04-20).dat | 12 | 11 |

`tools/parser_verify.py` provides an independent Python XML oracle for names,
sizes and CRCs. All 5121 matched native and host audit reports byte-for-byte.
Parser fingerprints are independent of CSV row order. Keep a Python independent
binary/semantic oracle or equivalent; writer and reader agreeing is insufficient
if they share a bug. No production ignore suppressions exist. Unresolved and
conflicting tags remain review data, not permission to guess missing metadata.

T31 currently compares parsed fingerprints for missing versus header-only ignore
files. Complete its catalogue-byte equivalence assertion now that bytes exist,
controlling irrelevant build metadata to make the comparison meaningful. T27's
metadata/constraint assertions are present; do not build a selector to expand it.
Appendix A remains the acceptance reference. Full version ranking is not built.

The parser returns borrowed reusable results: copy needed facts before the next
parse. Definitions outlive parsers and bound audit objects. All project-owned heap
uses the unified API. Preserve the native allocation bound already in memory.c.
Native optional ignore loading uses IoErr because vbcc did not translate missing
files to ENOENT reliably. Do not regress this by replacing native error handling.

## New acceptance checks

- Round-trip all five packs against source names/sizes/CRCs, keys, grouping and
  typed metadata; independent expected counts and deterministic order. Compare
  actual host/native bytes and decoded semantic results.
- Verify all defined sections and canonical encoding, odd-length strings, padding,
  absent and zero CRC, large IDs, extended counts/lengths/version references,
  literal escapes, unknown suffixes, high bytes and case-only groups.
- Mutate/truncate fixtures across header, sections, counts, offset arithmetic,
  alignment, padding, strings, dictionary escapes, references, extensions,
  unsupported versions/features and integrity values. Recompute integrity when
  needed to exercise structural validation independently. Reject cleanly.
- Required-allocation failures at every allocation, both one-shot and persistent;
  budget exhaustion; cancelled build/load/verify at meaningful phases; clean
  normal close and repeated open/close. No leaks and old valid state survives.
- Real file I/O faults: partial reads/writes, close/flush failures and rename/
  promotion/recovery failures. Fault-inject through a narrow adapter where
  necessary. Test interrupted replacement states without destructive system tests.
- Prove zero post-load catalogue I/O using instrumentation and source removal;
  prove the reader links/works without importer or CSVs. Accessors must reject
  bad indexes/buffers rather than read out of bounds.
- Same results with logging/progress observers disabled/enabled, no hidden
  mutation, valid cancellation summaries, and stable peak memory across stress.
- Host release/profile/debug tests plus original-68000 builds. Inspect generated
  critical 68000 decoding/access code for alignment and unexpected helper calls.
  Record file/section/code sizes, essential/peak heap, bookkeeping and largest
  allocation. Do not claim the spec's 160–190 KiB planning estimate is a hard cap.

## Faster Amiga testing

Amigent has the same access as the ChatGPT session. Discover available tools and
registered machines, then call status/system-info before testing. Preferred saved
machine is `Amiga`, address `192.168.11.100`; last reported 68040 without FPU,
OS 3.2 / Kickstart 47.102 / Workbench 47.5, about 2 MB Chip + 8 MB Fast. The user
explicitly made it available for testing. A600 at `192.168.11.50` is an alternative
only after checking its actual status; do not assume availability or hardware.
The Amiga 500 may be too slow; do not use it as the main target.

Use a new isolated RAM directory and preview larger transfers. Check free RAM
before combining binaries, DATs, candidate catalogues and returned reports there;
RAM-disk usage is not project heap. Request a 32768-byte stack initially and
measure/review stack needs. Preserve existing files and installed software. No
OS/Amigent update or reboot is authorised. No mouse/keyboard automation is needed.
Use amiga_job for long runs and collect final output/return code. A successful
transfer or build does not count as executed tests.

Run release/profile/debug format/reader regressions, full round-trips and explicit
corruption/failure/cancel tests appropriate to the target. Build catalogues on
both host and Amiga, return native files/reports and compare bytes and semantics.
Record requested/bookkeeping peaks and live allocations. Last parser CPU timing
reported zero ticks at 50 Hz, so avoid unsupported timing claims. Faster-68040
success does not establish original 7 MHz 68000/2 MB acceptance; report that gap.

If a target becomes unreachable, continue independent local work, report the
blocker and ask for it to be restored. Never label unexecuted native tests passed.
An earlier foundation allocator run coincided with a reboot; root cause remains
unconfirmed. The existing defensive bound and subsequent guarded tests passed.

## Finish

Update AGENTS current scope, README, STATUS and DECISIONS, plus a detailed format/
reader document with annotated fixture, API ownership, commands, corruption
rules, activation/recovery policy and actual measured evidence. Change the design
document only where a justified design decision needs recording; do not erase
future requirements or claim search/ranking complete. Keep generated binaries,
catalogues, logs and tool dumps under ignored build directories.

Run required checks, inspect diff/whitespace and ensure no unrelated user changes
are staged. Commit implementation/tests/docs locally on the existing branch.
Do not push. Report commit hash, exact tests and target actually used, all-pack
counts/round-trip outcomes, sizes/memory, deferred checks and remaining risks.
Stop after catalogue format/resident reader. Do not start search or ranking.
