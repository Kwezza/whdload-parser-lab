# Decisions

The preparation decisions below are historical. The memory-foundation decision
and jobs-foundation decisions at the end record the newly authorised scope.

## 5E.1G.1A | 1 January 2027

Keep the plain reader for 5E.1G.2. The [offset reuse trial](CATALOGUE_V2_STAGE5E1G1A.md)
avoids redundant decoding without extra memory or writer changes, but
repeat and READY gains were inconsistent. Reconsider in 5E.1H only if
validation remains a leading cost and more pairs establish a reliable
gain. Production integration requires explicit approval.

## Selector safeguards and five-map trial | 1 January 2027

For the [private benchmark](CATALOGUE_V2_STAGE5E1F3.md), bind reviewed
descriptions within each field and image. Reject ambiguous or unrecognised
vocabulary in interpreted domains. Sparse absent entries are valid.
Memory eliminates siblings only inside equivalent families. Non-memory
fact order carries no preference, while multiplicity remains evidence.
Use a resident rescan for exceptionally large groups to bound storage.

Keep one bitmap and lazy winners as the experimental baseline. Five maps
help known changes but add initial work and cannot accelerate arbitrary
profiles. Neither strategy meets the startup target. No production
binding, cache default or catalogue change is authorised by this result.

## Experimental V2 membership and winner storage | 1 January 2027

Retain the shared index and 363-byte Games bitmap as the starting
point for [further experiments](CATALOGUE_V2_STAGE5E1F1.md).
Adding 5,808 bytes of lazy winners reduced repeat L lookup to 1.38 ms
and reached READY first in five of six pairs against eager selection.
The first L lookup still cost 62.91 ms. In one follow-up, 1,452 extra
map bytes bought sub-millisecond switches among fixed neighbours at
1.50 s additional preparation. Uncovered changes still took seconds.
Keep these options isolated. The initial cost, occasional counts over
250 ms and unqualified low-memory behaviour leave production decisions
open. No new catalogue fields or supplementary requirements source.

## V2 variant selection policy | 1 January 2027

Adopt the [ordered selection rules](SPECIFICATION.md#compatibility-and-ranking).
The 5E.1F driver remains a historical benchmark. Missing language and
video mean assumed English and PAL for selection. Unknown memory stays
unknown. Keep confirmed requirements, optional filename ceilings and
preferences distinct. LowMem can increase Chip demand even when total
demand falls. Compare memory alternatives within equivalent releases.

A separate database based on WHDLoad website information is a possible
later-version feature only. Before treating an entry as authoritative,
verify the archive identity and the exact slave and configuration it
launches. A matching game title or version alone is insufficient.

## V2 selection will resolve hardware evidence in one place | 1 January 2027

The [Games inventory](VARIANT_SELECTION.md) found memory information for
149 of 3,973 archives. LowMem distinguishes alternatives but cannot establish
a minimum. Scattering filename interpretations through ranking would make
future corrections difficult and risk different answers in preview and
selection.

Use [one internal resolver](SPECIFICATION.md#hardware-requirements-resolution-planned-for-v2-selection)
when production selection is built. Reuse the normal extraction step so the
68000 incurs no extra scan. There is no need to reserve catalogue bytes,
introduce callbacks or build a loader in V2.

Future supplementary records should be matched to the archive across
catalogue rebuilds. Check identity and evidence before relying on a match.
Missing, stale, ambiguous or unusable supplements must leave catalogue-only
selection available offline, even if the publishing site disappears.

## Catalogue v2 Stage 5B.1 / 5C resident search

Keep v2 search as a sibling opt-in API. Parameterising v1 search would mix its
title-index prefix directory, display views and preparation ownership with
v2's section-byte offsets, validated prefix exceptions and literal display
descriptors. The shared public mode/options/continuation types preserve one
contract without exposing v2 through the v1 handle.

AUTO may narrow Starts-with and Exact only through validated resident metadata:
v2 byte ranges are binary-searched into title ordinals, section-10 exceptions
are merged in directory order, and actual normalised spelling confirms every
candidate. Contains remains exhaustive. No mandatory normalised stream,
title-sized index, extension index or first-query structural validation is
added. A sparse v2 exception table is already sufficient and is not rebuilt at
session setup.

Optional candidate storage is bounded by the explicit cache budget. The
smallest useful policy retains up to 20 32-bit initial candidates in 80 bytes;
larger representable catalogues can use a one-bit/title set or a complete packed
16-bit list. A complete 2,904-title Games set consumes 5,808 bytes rather than
11,616. Partial coverage is never treated as a complete narrowing source.
Failure falls back to a complete resident scan. Query/page paths perform no
file I/O or allocation. A reader session never owns catalogue lifetime, and
close order remains session then catalogue.

Benchmark timing records the direct open-to-session boundary rather than a sum
of unrelated medians. First observed warm-up records precede semantic
pre-warming; measured pairs alternate AB/BA and keep raw reads after close.
Resident and post-close memory are distinct. Opt-in open diagnosis is compiled
out of ordinary readers and reports CRC as N/A for ordinary open.

Blank query total comes directly from `title_count` and blank pages map match
positions directly to directory ordinals. A blank candidate list is not filled
and cannot be used for incremental narrowing. This removed a 60.718 ms Games
query and the 129 ms post-blank regression at 11,616 B in the reviewed native
campaign.

Retain the Stage 5C open optimisation: prefix-directory boundaries are checked
while the title section is already traversed, eliminating a second complete
title walk. Six native phase pairs reduced Games open 1309.497 to 1279.724 ms
and Demos 351.034 to 327.806 ms while the mutation/cancellation/full-verify
contract remained green. Do not defer semantic validation, add trust by
installation identity, or retain a normalised stream/extension index.

The 80-byte first-page list is the low-memory policy. The complete 5,808-byte
packed list is the interactive policy where typing/paging matters. Zero bytes
remains the constrained launch-only policy. The 363-byte bitmap was correct but
slower for sparse Starts paging and is not selected for that workload. These
are Stage 5D choices, not a default migration.

## Catalogue v2 Stage 5B resident boundary

Expose only typed read-only views and caller-owned reconstruction buffers over
the already validated resident sections. Preserve on-disk sentinels and local
definition references explicitly: an offset is not converted into a public
ordinal, and semantic definition identity remains field plus external ID.

Use section 3 title offsets for direct title access and a caller-owned
byte-offset cursor for sequential traversal. This costs no eager title-sized
index and avoids rescanning. Reconstruct display and archive strings into
caller storage, include the NUL in required capacity, and report short output
as a memory/capacity failure without truncation. Borrowed views expire on
close. No accessor performs file I/O or heap allocation.

Do not move 5B semantic preparation into ordinary open. The A600 paired Games
result showed the larger v2 structural open can be slower than v1; correctness,
resident independence and reader-only footprint remain the primary gate, while
open-speed trade-offs are recorded separately.

## Catalogue v2 Stage 4 production route

Keep the v1 builder and default installed catalogue unchanged. The v2 writer is
a separate API and executable, reuses the established streaming parser and
current-prefix sort, and writes a closed candidate in ten canonical section
streams. A v1-magic destination is rejected; a valid v2 destination uses the
existing backup/activation policy.

Shared extension fingerprints only shortlist records. Canonical identity is
complete remapped payload equality, and v2 variants hold exact section-byte
offsets. Identity fields are derived from pack/tagged source data and emitted
v2 records, never from a required v1 image or machine/process provenance.
Production candidate verification uses bounded even-offset state, then the
independent host oracle establishes byte and source equivalence.

Stage 4C/4D keeps the frozen bytes and makes installation verification
independent in C. Hash buckets accelerate extension lookup only: each candidate
duplicate requires complete payload equality, and comparison I/O failure is
fatal. The explicit 1 MiB/768 KiB workspace counts retained range and
transformation arrays. A lower budget is a memory failure, not an unbounded
fallback or format change. Measured host heap does not justify a 2 MiB claim
because stack, executable, runtime, OS and fragmentation remain separate.

Native acceptance is explicit-target-only. If `WinUAE6804` is offline or a
required assign is absent, preserve host evidence and resume at status and
assignment preflight rather than scanning, changing emulator settings or
falling back to another machine.

Native scratch component names must not depend on the caller's output name or
zero-precision C-runtime formatting. Generate short hashed siblings so FFS
and long-name host volumes follow the same 30-character-compatible path. The
30 December physical A600 run proved this requirement: setup otherwise looked
like memory exhaustion even though the first six scratch handles and all
allocations succeeded.

Harden the v2 path further with atomic directory reservation, not hash naming
alone. The candidate directory is untrusted until exclusive creation succeeds;
all candidate and scratch names are then made inside that owned volume-local
directory. A deterministic short activation lock serialises activation for one
output. Existing active data is renamed into a newly reserved recovery
directory, so a failed or interrupted activation never requires deleting a
fixed foreign `.backup`. Legacy `.backup` names are verification inputs only
and remain untouched by v2.

## Catalogue v2 Stage 5A resident boundary

Ordinary v2 open is a separate opaque reader, not a reinterpretation of the v1
handle. It proves safe resident structure and references without external
source dependencies, but it does not claim whole-image integrity. The stored
CRC is exposed separately from `integrity_checked`, which ordinary open leaves
false. Full CRC and source provenance stay in writer/installation/full
verification.

Required sections are independent allocations, sorted largest-first for
fragmentation resistance and read in physical order. A bounded even-byte
extension-start bitmap proves exact references and backward reuse; writer maps,
title-sized candidate lists and full-image copies are prohibited. The file is
closed before publication and metadata uses only resident bytes thereafter.
The reader target deliberately excludes parser, writer, job, search, GUI and
network modules. Stage 5B iteration/search APIs are a separate later change.

## Catalogue v2 Stage 3B.2 exact reference contract

The initial v2 approval candidate is one 192-byte header/directory followed by
ten required, four-byte-aligned sections. Use 32-bit global counts, direct
title/extension offsets, inline display descriptors, title-ordered 8-byte
search exceptions and catalogue-local definition references. Shared
extension payloads are deduplicated in variant first-use order and direct
equality is complete byte identity. Character masks and normalized streams
remain undefined optional reservations rather than mandatory core data.

The exact byte contract is in `CATALOGUE_V2_SPECIFICATION.md`; activation and
reader lifecycle rules are in `CATALOGUE_V2_VALIDATION.md`. Five reference
images, independent decoding, repaired-CRC mutations and exhaustive prefix
checks are pinned under `tests/fixtures/`. This checkpoint does not approve
the format or start Stage 4. Native 68000 writer/reader, fragmentation and
2 MiB evidence remain outstanding, and any executable counterexample must
reconcile the specification and fixtures before user approval.

## Catalogue v2 Stage 3A architecture direction

Stage 3A is an evidence checkpoint, not a format freeze. Adopt inline title
display descriptors, direct title offsets and checked catalogue-local
definition references for the Stage 3B prototype. Keep the canonical external
definition directory, one-pass exception validation and exact resident fallback.
Reserve character masks as independently loadable optional data and reject the
normalised key stream from the default core.

The host evidence is 336,684 Games bytes with masks, 325,074 required resident
bytes, a 94,242-byte largest section and complete results on all five packs.
Do not convert these operation counts into native time. The next specification
must use a separate 68000-sized creation/open prototype to measure executable,
stack, fragmentation, external-sort batches and mask cost before claiming
2 MiB qualification.

## Preserve history, keep the rewrite tree minimal

The user approved removing legacy source, headers, tests, tools, build scripts,
configuration, documentation and generated snapshots from the rewrite worktree.
Keep only current guidance and the five unchanged reference DATs. Do not retain
an archive directory or empty implementation skeleton. This replaces the earlier
choice to keep legacy code and evidence alongside the rewrite: that clutter made
the new project's scope unclear. Retrieve individual references when needed.

The complete pre-cleanup tree is commit
`afe20e00fa1985a5604000c4db3e10900a1eb323`. The original legacy baseline with v1.4
is `8806a06416e6d31ee0d06c90478ac5b5398504e6`, also named by local branch
`legacy/tlv` and tag `pre-whdfetch-rewrite`. The pending v1.4 backup was pushed
to main before preparation. Cleanup does not rewrite history or alter these refs.
The original checkout remains on main. The abandoned branch is untouched.

Use `git show <commit>:<path>` to read an old file. For example:

```powershell
git show afe20e0:docs/WHDFetch_Codex_Handover.md
git show afe20e0:docs/WHDLoad_Database_Rewrite_Project_Specification_v1.4.md
git show afe20e0:assets_raw/defs/contributors.csv
```

Old paths belong to that historical tree. Review any borrowed routines for
ownership, portability, licensing and correctness against the current spec.
Legacy expected outputs include known defects and are not acceptance criteria.
Revisit what is retained only for a concrete implementation or regression need.

## Keep current contracts and fixture identity

Rename draft 1.5 to `docs/SPECIFICATION.md` without changing its document version.
Retain its offline contract, memory and commenting requirements, T01–T34 and open
format decisions. Adapt current workspace references after pruning. Move the five
DATs to `assets/dats/`, preserve their working-copy bytes and update the hash
manifest paths. Define CRLF checkout for DATs and LF for documentation so Windows
worktrees reproduce these choices. The manifest records actual DAT SHA-256 values.

## Follow the handover's agent guidance

The previous AGENTS.md matched the handover's proposed guidance verbatim before
its preparation-boundary addition. Retain every proposed paragraph, updating the
current specification path and clarifying that legacy code is in Git history.
The instructions cover 68000/vbcc portability, 2 MB offline use, resident queries,
unified allocation and release-mode tracking removal, C block comments and
ownership, focused tests, cross-compilation, Amigent, separate hardware evidence,
and maintained status and decisions. Additional scope instructions defer C work
and remote publication until authorised.

## Preserve separate projects and publication scope

The proposed `C:/Amiga/Programming/WHDFetch` location already contains another
project. The rewrite uses `C:/Amiga/Programming/whdload-catalogue` on
`rewrite/whdfetch`. Do not touch the occupied project or original checkout.
The cleanup is committed locally. No rewrite push, merge, new C implementation,
build rules or executable tests are part of this preparation session.

## Use a neutral worktree folder name

The user chose `C:/Amiga/Programming/whdload-catalogue` to avoid tying the
working folder to a product name. Git worktree move updated the registered
location from the previous folder. This remains a worktree of the existing
Kwezza/whdload-parser-lab repository on `rewrite/whdfetch`; no new repository,
branch rename or product rename was requested. Current documentation paths were
updated. C implementation remains deferred and this change is committed locally.

## Memory foundation — host and original 68000

The user authorised minimal builds and the unified memory manager/tests, stopping
before the parser. This supersedes the preparation-only boundary. Keep the same
worktree/branch and commit locally; no remote publication is authorised.

Use a portable C99 backend calling the selected runtime heap. A custom Exec heap
adapter is not yet justified; no Chip-only memory is requested. Release uses thin
runtime wrappers, retaining checked calloc multiplication, deterministic zero-size
handling and a portable string copy. It contains no tracking state or allocation
prefix. A macro-only release API would make edge-case behaviour depend on the
runtime and could evaluate arguments more than once; the small wrappers provide
one contract. Symbol/disassembly/map evidence, not a benchmark alone, verifies
tracking removal. Zero-size allocation returns NULL and zero-size resize frees.

Profile adds only aligned size bookkeeping and counters and keeps runtime realloc.
Debug uses an intrusive live registry, front/back guards and caller-owned exact
checkpoint arrays, avoiding registry/snapshot allocations that could fail while
reporting exhaustion. Live lookup precedes metadata access. IDs survive resize,
are never reused, and catch equal-byte replacement ownership changes. Borrowed
owner labels must have static lifetime. The manager is single-threaded.

Debug resize deliberately allocates/copies before freeing the old block, exposing
stale pointers and making movement repeatable. It preserves the old block and
accounting on failure. This extra transient diagnostic memory is excluded from
live requested/bookkeeping counters; profile/release measurements use native
realloc. Permanent quarantine of freed blocks was rejected because it would grow
memory and still cannot solve stale pointers after address reuse.

Failure controls are debug-only: deterministic one-shot/persistent allocation
failures and final-live-requested-byte budgets. Cache eviction, retry policy and
available-RAM reporting belong to future operations that know their owners, not
the allocator. Synthetic tests model ownership/cancellation without claiming a
parser or catalogue exists. Real query/profile stress remains deferred.

Use GNU Make with Windows cmd recipes and a Python standard-library verifier.
Separate every platform/mode's objects; reject mixed modes in Make and headers.
Source checks allow runtime heap identifiers only in memory.c and the explicit
direct-runtime benchmark. HUNK linker maps replace vobjdump, which cannot read
this toolchain's object format. vbcc links the Amiga auto library needed by its
soft-float test helpers; no hardware FPU is requested. Revisit runtime/platform
choices if real-machine measurements or OS compatibility show a concrete issue.

Host tests and original-68000 cross-compilation are recorded in STATUS.md. No
Amiga was reachable in the session, so hardware execution, low-memory baseline,
fragmentation and native timing remain pending. The release benchmark has coarse
Windows CPU-time resolution and is not proof of zero wrapper overhead or Amiga
performance. No parser files or modules were created.

## Logging, cooperative lifecycle and activation boundary

The user authorised stage 1C–E: logging, jobs, progress, cancellation and tests,
committed locally, explicitly stopping before the parser. Implement a generic
worker interface instead of fake ImportBegin routines that imply a DAT importer
exists. Begin only validates/copies options; each Step schedules at most a bounded
unit count; the backend is responsible for bounding each unit's time and I/O.
A fixed job allocation and owned diagnostic arrays keep failure reporting
allocation-free. Oversize durable strings fail explicitly instead of truncating.

Callbacks receive typed borrowed events and caller-owned context. The engine
has no progress printing, UI polling, time throttle or log file ownership. The
client coalesces repainting and the core polls cancellation separately between
units. Structured logger/event failures disable only their failed channel and
are recorded separately; they do not change output bytes or activation results.
Recursive Step/End/report calls are rejected without poisoning the outer job.

Clean resources on terminal transition before notifying observers; keep the
small job/owned summary until End clears its handle. Caller-owned observer
contexts must outlive worker cleanup. This gives GUI close/cancel a single
cleanup path and lets callers copy terminal diagnostics before disposal.

Activation is a short backend-owned action behind a final cancellation poll.
The backend must finish or restore before returning. Successful activation wins
over a cancel flag raised during the action; an action failure stays ERROR.
This is not a real file replacement implementation. Synthetic full-disk,
validation and rename failures prove lifecycle behaviour only; filesystem crash
recovery and all-DAT observer equivalence remain importer-stage work.

The CLI demo generates/validates 16 bytes and copies an in-memory result. It
supports plain/interactive/quiet/silent modes, deterministic cancellation and
success/warning/cancel/error statuses 0/5/10/20. Host SIGINT and Amiga task break
signals feed the same cancellation-query path. The CLI overrides vbcc's
__chkabort with the documented __regargs ABI to preserve cleanup during I/O.
A simulated GUI test drains cancellation/close between Steps; no Workbench UI
is claimed. A CPU-clock repaint throttle is initial policy, not measured 68000
wall-clock responsiveness. Native testing uses the reported faster 68040 target;
the user noted that the Amiga 500 may be too slow, so it was not exercised.

## Defensive native allocation boundary after interrupted testing

The target restarted during an original release allocator run; the cause remains
unconfirmed. The old release wrapper could pass near-address-space sizes into
the native pool allocator, whose internal headers/rounding are not covered by
project unsigned-size checks. Avoid repeating that unguarded path. Native builds
now bound total runtime requests to LONG_MAX/2, reserving signed arithmetic
headroom without adding allocation metadata or tracking. Prefix bytes count
against the bound in tracked modes; host behaviour remains unchanged. This
backend bound is far above supported-machine RAM and is not a binary format
ceiling. Revisit it only with a verified alternative runtime/backend requirement.

Added malloc/calloc/NULL-realloc maximum-size regressions. Guarded native memory
and job suites passed in all three modes, as did eight native negative detector
cases and the demo CLI result mappings. The interrupted run is retained as an
unresolved observation rather than being relabelled as a pass or a proved cause.

## Parser/definitions milestone — 26 December 2026

Keep this stage independent of the binary format. Compile editable CSVs to
bounded vectors plus a shared arena, using stable explicit value/rule IDs and
arena offsets. Separate canonical vocabulary from recognition aliases. Pack
field policy and protected title components are data; a sixth custom pack is
tested without C changes. Reject equal-rank overlapping rules rather than let
row order choose meaning. Keep runtime ambiguity protection for builder use.

Classify against immutable original token spans. Longest phrases precede shorter
matches, then priority and leftmost position; consumed spans never join remaining
tokens. Preserve contributor-role links, conflicts and source/resolved platform
separately. Apply corrections once against original platform and infer no
hardware requirements from platform names. Unknowns stay visible; ignore rules
run last and production ignores are empty. Full version sorting and variant
ranking remain outside this stage.

Review legacy vocabulary from `afe20e0`, not its binary IDs or implementation.
Record all 52 title rows and consolidate the identical AlienBreed3D2 duplicate.
Keep alias precedence and ambiguous memory exclusions in DEFINITION_MIGRATION.json.
Preserve CandyPuzzle/UpScope reasons and source URLs. Fallback display formatting
is tested but its full output remains a review list.

Stream the bounded Logiqx subset rather than build a DOM. Preserve exact decoded
names, numeric sizes and CRC presence/validity; ignore unrelated hash attributes.
Use a separate Python XML reader as the all-DAT oracle. Audit repeated passes by
stable archive ordinal bitmap, preflighting allocations before count updates.
Keep unresolved/conflict/blocked/ignored states separate, with explicit bounded
failure. Text reports can remain partial on cancel; they do not establish
catalogue activation or recovery semantics.

Expose the job cancellation query to worker inner loops so definition/CSV/DAT
work can unwind cooperatively without re-entering Step. Keep all owned memory
under the unified API and verify cancellation plus injected allocation failures.
On Amiga, inspect IoErr immediately after fopen failure for the optional ignore
file: native testing showed vbcc did not produce host ENOENT. Only the native
missing-object error is optional; other I/O failures still fail loading.

T01–T34 pass on host and faster Amiga in all memory modes. T31 currently compares
complete parsed fingerprints; its catalogue-byte assertion is explicitly deferred.
T27 exercises metadata and typed constraints, not a completed selector. All five
native audits match host CSVs byte-for-byte and source data exactly. These 68040
results and measured project heap peaks do not establish the 2 MB original-68000
baseline or meaningful performance at a 50 Hz timer resolution.

## Catalogue v1 — measured format and resident boundary

Use an eight-byte title header rather than the six-byte escape prototype. The
reference titles and group counts fit 16-bit lengths/counts, and the fixed width
removes escape branches while costing the documented 5,808 bytes of directory
space in Games. Preserve a 12-byte variant core because complete typed facts
require a sparse extension stream in either case; compacting the core did not
remove the extension cost. The split prefix key/range arrays remain directly
searchable and are validated before access.

Choose exact, directly addressable sections over whole-image compression. Facts
that do not fit the compact core use dense even-aligned extension records;
embedded definitions retain the stable IDs' readable meanings, and exact
version spellings are stored in a dictionary. Archive names use a bounded
32-entry suffix table, escaped high bytes and literal fallback, with no
recursive expansion.

All catalogue integers are explicit big-endian fields. Ordinary open performs
bounded structural validation only; full verification recomputes integrity
streamingly and reconstructs every name. This separates safe resident access
from the stronger trust operation without imposing a full CRC or a second image
allocation on ordinary open. The reader-only executable deliberately links no
importer, XML, CSV, job or GUI object.

All five current DATs produce deterministic bytes in host release/profile/debug
and exact independent round trips. Games v1 is 389,260 bytes because reviewed
display spellings, complete typed facts and their transitive definition
meanings are retained. The provisional 160–190 KiB model is not a licence to
discard self-contained facts. Faster-Amiga execution remains separate evidence
from original-68000 cross-compilation and from an untested 2 MB minimum-machine
run.

## Catalogue follow-up ownership, recovery and qualifier rules

Treat a `FILE *` as transferred to the C library before evaluating any
fallible close result. Job compose and verification streams therefore clear
their owner first, making failed closes safe to unwind exactly once even when
the callback has physically closed the stream.

Full candidate, active and retained-backup verification occurs before the job's
short activation callback. A valid active file is the source of the next
`.backup`; a corrupt active file is never copied over a verified backup.
Instead the corrupt active path is retained separately while the known-good
backup remains available. Candidate rename failure restores moved active data,
and a failed restore intentionally leaves the verified backup recoverable.
The `.previous` name is evidence/cleanup state, not the only valid fallback.

Qualifiers are field typed. Contributor qualifiers reference Modification IDs;
Memory qualifiers encode Chip/Fast/Slow pool tags 1/2/3 (with 0 unknown) and
never perform definition lookup. Other field qualifiers are rejected.
Canonical extension alignment remains a single zero byte after odd raw record
lengths. The independent decoder uses these rules instead of assuming every
qualifier shares its fact's value namespace.

Compose preparation now yields at extension records and bounded dictionary and
prefix chunks. Controlled open reads in 4 KiB units and polls cancellation
between semantic records. These avoid the previously monolithic prepare pass;
complete open/backup verification is still one controlled worker call, so UI
event-service timing remains separate from cancellation correctness until
measured on the minimum target.

## Catalogue short-read classification on vbcc

Do not use C `ferror`/`feof` state to classify a header read shorter than the
128-byte fixed header: vbcc may mark a confirmed short file as an I/O error.
Seek to the end and obtain the actual length first. A known file shorter than the
header is a structural format error; seek/tell failures and a short read after a
known sufficient length remain I/O errors. This lets promotion classify a
truncated active file without weakening fail-safe handling of genuine I/O
failures.

## Resident title search without a v1 format change

Keep catalogue v1 unchanged for Milestone 6A. The existing two-byte raw prefix
directory supplies Starts-with and Exact ranges, while the sparse v1
display-record section supplies alternate searchable spellings. Display
overrides are numerous because automatic spacing is embedded, but most
normalise identically to the raw key. At search setup, retain only the
normalisation-distinct aliases and any raw-key prefix exceptions; if either
optional allocation fails, use the complete resident scan.

Do not merge groups by folded text. Match order is always title-directory
order, and deduplication uses the exact title index so the four case-only Games
pairs remain distinct. Contains stays a plain resident scan and Exact is not
incrementally narrowed. The optional complete-result cache is one 32-bit title
index per group; use it only when the configured budget holds the full set, so
pagination or a partial visible page can never be mistaken for a complete
cache.

The current Games image has no raw-prefix exceptions and four
normalisation-distinct aliases. The 145-prefix difference between the
historical 22,098 prefix model and the measured 22,243 set is evidence that
these figures must be regenerated from the production image. Version 1 still
supports at most one alternate spelling per title; multiple/personal aliases
belong to a later format/data decision.

## Remove measured quadratic open and alias-scan costs

Original-speed Games timing found catalogue open at 1,381.46 seconds and
Contains at 21.10 seconds with the first 68000 build. Inspection and paired
reruns identified two concrete causes: ordinary open validated each variant's
extension reference by rescanning the complete extension stream, and the
exhaustive search did a binary alias-section lookup for every title.

Remove the redundant extension rescan because the existing variant pass
already requires consecutive extension indexes and the later linear extension
pass verifies that the record count equals the final expected index. Merge
aliases once in title order during exhaustive/Contains scans. Both routes
preserve the same all-pack correctness oracle and avoid extra memory.

Optimized A500+ runs reduced Games open to 23.72–24.30 seconds and Contains to
10.78–13.60 seconds; primed cached Contains completed below the 20 ms timer
resolution. Prefix-range queries, Exact, alias and page operations remained
mostly in the 20–200 ms range. No further optimisation is justified from these
measurements without profiling the remaining open and session-preparation
costs.

## Use WinUAE6804 for routine development and regression testing

The registered `WinUAE6804` emulated 68000 target is useful for repeated
development, regression and background-job work because PC:, 32,768-byte
stacks and all five pack workloads were reliable. Its three unchanged Games
runs nevertheless completed substantial CPU-dominated operations consistently
about 1.5–2.27 times faster than the earlier connected A500+ run. Catalogue open
also differed, but storage access through PC: is intentionally not used alone
to infer processor calibration.

Use WinUAE for fast iteration and comparisons within the same configuration.
Keep emulator results separate from hardware timings. The observed 1 MiB
Chip plus 8 MiB Fast configuration does not qualify the 2 MiB-only target.

## Collect aliases while discovering them

Alias search acceleration is optional, but the old exact-count allocation
required every display record to be decoded twice. Count and retain genuine
aliases in one pass instead. Allocate lazily for at most the first eight
indexes, double only when full, and cap capacity at the catalogue's alias
count. This adds no catalogue data and remains bounded by resident metadata.
The Games fixture retains one 32-byte allocation for its four exceptions,
16 bytes more than the exact-count baseline; larger synthetic sets exercise
one and multiple growth operations.

If growth cannot be allocated, release the partial block, disable acceleration
and continue with the existing exhaustive scan. A catalogue decode error or
cancellation is still returned as an error. Do not shrink or copy a final exact
array because the remaining Games capacity is already small and the retained
queries do not scan unused capacity. Keep prefix exception preparation separate
so this experiment isolates the alias effect.

The benchmark controller instruments disposable source snapshots, not release
objects. It builds baseline `731b232` and the candidate with identical flags and
uses native EClock phase boundaries. Native timing is not inferred from host
speed or historical physical measurements.

## Use a standalone A500+ boot for real hardware timings

The [Games baseline](BENCHMARKS.md) represents the slowest CPU class we
target when storage is not the limiting factor. Boot from Gotek, stage the
files in RAM: and measure locally without Amigent or a network stack.
This produced 21.42 s to readiness across all three passes. The earlier
connected run took 44.14 s with different storage and session settings.
Several conditions changed together, so the comparison cannot isolate the
cost of Roadshow, Amigent or the hard disk. Measure storage separately.

## Stage 5D resident browser and optional storage

Keep the synthetic job and one-shot tools intact. A separate reader-only
catalogue_browse client shares terminal and replay logic. V1 is the default.
The backend stays fixed while switching packs. Release the old search and
catalogue first so a switch never needs two complete packs. If opening fails
the user can retry from an unloaded state.

Separate the v2 storage request from its byte limit. Existing callers keep
AUTO. For a 20-row interactive client recommend the explicit 80-byte page.
On the connected A600 it cut Games Contains index retrieval from 142.117
to 0.082 ms and used less memory than packed. Early Starts edits can be
cheaper with a fresh prefix lookup, later ones with a complete list.
Retain the existing completeness rule and avoid a machine-specific crossover.
See [the Stage 5D evidence](CATALOGUE_V2_STAGE5D.md).

## Stage 5E.1A–C resident Contains

Use sequential section-2 traversal for v2 AUTO Contains. Let the reader
certify the absence of ignored raw separators during validation. A pack
flag costs four bytes on vbcc and permits direct comparison without assuming
future databases share Games spelling conventions. Avoid persistent indexes.
Bound window verification to 32 bytes, retaining linear KMP for longer
queries and all aliases. Keep the two-byte direct case because its measured
difference from Horspool was small with overlapping ranges.

Retain assembly as an explicit 68000 experiment. The integrated benefit
varied by term and the C fallback is needed in either build. Preserve the
full-view oracle, v1 default and zero optional result budget. Keep the
80-byte page recommendation. A complete cache can make an early edit
slower via random lookups. Measure that crossover separately in 5E.1D.
See [the measurements](CATALOGUE_V2_STAGE5E1ABC.md).

## Stage 5E.1D | Edits, history and forward paging

Keep totals synchronous, process every explicit browser command and preserve
generation checks even for equivalent normalised edits. Use one ordinal hint
per session, independent of public continuation tokens. A rank mismatch
replays safely. Rebuild the prefix merge above the hint so exceptions retain
their original ordinals and a dual spelling cannot repeat at a boundary.

Use spare list slots for complete ancestor sets. Do not reserve a second
result allocation, discard active rows or silently enlarge a bitmap. Avoid
filtering broad Contains sets and one-byte Starts-with groups when a fresh
scan or prefix lookup is cheaper. The one-eighth Contains cutoff is a
conservative heuristic between measured Games cases, not a calibrated
machine constant. Keep the explicit 80-byte page recommendation, zero
optional bytes by default and the existing database format. See the
[5E.1D report](CATALOGUE_V2_STAGE5E1D.md).

## 5E.1E | Keep Contains indexes optional and private to a session

Leave both optional budgets at zero by default. Building postings before
READY can cost more than all searches in a short session. Offer a separate
explicit ceiling so a failed build cannot displace the chosen page cache.
Keep the validated v2 catalogue immutable. Store title ordinals in pack
order, deduplicate per title and reset adjacency at spelling boundaries.
Verify longer queries against a single spelling. See the
[comparison and limitations](CATALOGUE_V2_STAGE5E1E.md).

## 5E.1F | Keep the experiment isolated and favour shared title indexes

For future comparisons start with the 363-byte Games eligibility bitmap.
The combined index took about 26 seconds to build. Restricting it to
eligible titles increased the combined posting and mapping cost by
2,952 bytes and incurred another 24 to 27 seconds on membership changes.
A 5,808-byte winner array saved about 48 ms on a broad L page but
required another pass on priority reversal. Preserve the uncertainty
distinction, since no Games variant supplied complete requirements.
Keep production selection deferred and default budgets unchanged.
See the [measurements and limits](CATALOGUE_V2_STAGE5E1F.md).

## 5E.1G.1 | Preserve ordinary open validation

Keep full CRC verification separate from ordinary open. Retain structural
rejection and offline residency. The [Games profile](CATALOGUE_V2_STAGE5E1G1.md)
attributes roughly 97% of observed open to resident validation. On this
configuration, changing file buffering offers little leverage. Measure
duplicate title decoding and variant traversal before changing validation.
Budget any precomputed index validation within startup and retain the
runtime fallback. No format or reader optimisation was adopted.

## 1 January 2027 | 5E.1G.2 experiment boundary

Keep the [optional combined index](CATALOGUE_V2_STAGE5E1G2.md) separate
from v2 while measuring it. The complete title section determines postings
independently of eligibility. Reject unusable files to resident scanning.
Small packs can pay more than their catalogue size in extra storage.
Defer adoption until paired WinUAE6804 results establish whole-startup cost.

## 1 January 2027 | Shortlist optional precomputation

Both [Games pairs](CATALOGUE_V2_STAGE5E1G2.md) saved over 18 seconds
including validation. Retain the experiment for combined evaluation and
5E.1H. Keep runtime construction as control and v2 unchanged. Require
explicit approval before adding a production file lifecycle and loader.

## 1 January 2027 | Qualify main-profile reuse and selective decoding

The [refined membership trial](CATALOGUE_V2_STAGE5E1G3.md) reduced both
evaluation samples and eight release returns for one extra bitmap on
departure. Keep the loaded control because READY gains varied and a tracked
switch stalled. Require qualification and explicit approval before exposing
reader internals or integrating selector caches. Keep settings out of v2.

## 1 January 2027 | Prioritise an optional local index decision

[5E.1H](CATALOGUE_V2_STAGE5E1H.md) found repeatable whole-launch savings
and correct scan fallback even with a fragmented simulated heap. Recommend
opt-in local generation from final title order pending explicit lifecycle
and loader approval. Keep v2 and defaults unchanged. Preserve the plain
reader. Defer refined selector integration pending separate approval and
switch latency checks. The experiment did not qualify native low memory.

## 1 January 2027 | Adopt verified local WIX2 as an opt-in

User approval covers the [companion lifecycle and loader](CATALOGUE_V2_STAGE5E1I.md).
Generate from final v2 titles on the host. Require comparison against
independently built C postings before atomic replacement. Verify the
catalogue binding, search revision, title fingerprint and wire layout
on load. Trust only locally verified files. A rejected file leaves
resident scanning available. Keep default scanning for lower startup
cost and small packs. Both file launches beat runtime construction at
unchanged peak. Retest validated reader reuse separately. No selector,
network, publishing or catalogue format changes.
