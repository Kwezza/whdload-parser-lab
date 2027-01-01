# WHDFetch | WHDLoad database rewrite
## Project specification

**Draft 1.5 · 26 December 2026 · Amiga WHDLoad database creation**

> **Baseline** · Motorola 68000 at approximately 7 MHz, 2 MB installed RAM in any supported mix of Chip, Fast or other system RAM. Fast RAM, an accelerator, a PC and a network connection are all optional.
>
> **Runtime contract** · Load the selected catalogue completely into the best available RAM, validate it and close the file. Search, browse, rank and generate plans from memory with zero catalogue disk reads. Only the importer needs to stream the source DAT.

### Design priorities in draft 1.5

**Build a compact catalogue that is easy to search and manipulate in RAM.** Spend a few KiB on direct references, predictable records, alignment or faster searching whenever doing so makes the reader simpler or noticeably more responsive. Prefer the simpler implementation when users would struggle to tell the difference. Saving the last few KiB and beating a stopwatch are secondary goals.

The 68000 with 2 MB remains the minimum. Also design for everyday use on an expanded Amiga, represented here by a 68030 with 64 MB of Fast RAM. Keep one interoperable format. A fast machine can retain more prepared data without imposing the same memory cost on the baseline.

**Decision rule.** Correctness, the resident-only contract and native offline operation are requirements. Layouts and optimisations below are candidates until tested on real or accurately emulated Amigas. Timings and size budgets are advisory. If a target is missed, identify the visible impact before adding complexity. A documented decision to keep a slightly slower, simpler implementation is a valid outcome. See the [revision history](#revision-history) and [test plan](#10-performance-and-verification).

### What to implement first

Start with **one pack, one resident reader, the two-character prefix directory and a plain C scan for Contains**. Test ordinary searches, browsing and variant selection with optional caches disabled. Keep a short list of exceptional spellings. Make a working Amiga build the next deliverable. Prototype a more elaborate alternative only when a measured problem or a simpler implementation justifies it.

**Retained from 1.4** · [CSV definitions and rules](#csv-definitions-and-rules) · [Regression cases T23–T34](#platform-and-audit-tests) · [Changes and reasons](#revision-history) · [Rejected alternatives](#12-decisions-and-rejected-alternatives). The document revision is independent of the eventual binary format version.

**Compatibility with earlier releases.** The previous catalogue was never released. The replacement may discard its TLV layout, IDs, internal APIs and configuration syntax. Rebuild from source DATs. Do not spend development time on a legacy decoder, hash fallback or migration tool. This decision applies to the database project. It does not authorise unrelated changes to released software or deletion of user data.

**Success means** an Amiga user can point the importer at a local Retroplay DAT, watch a cancellable build, open the result offline, search readable titles, select appropriate variants for their machine and recover the exact archive names for download. The same user can choose a prebuilt catalogue for convenience. If the Pi 5 and website permanently disappear, the local path still works.

Sections 1 to 9 define the system, section 10 defines the tests and section 11 sets the delivery order. Appendix A retains the filename contract and its 34 regression cases. Proposed layouts, API names, scores and performance targets remain subject to testing. A target is an engineering goal, never a measured result or a hard limit on future packs.

**New in 1.5** · [Unified memory management](#unified-memory-management) · [Source documentation](#source-documentation-and-maintainability) · expanded acceptance evidence and memory-first milestones. This draft incorporates the development handover. Repository preparation, host/68000 builds, unified memory management, logging/jobs/progress/cancellation, parser/definitions and the v1 catalogue/resident-reader milestone are implemented. Search/ranking remain deferred. See `docs/STATUS.md`, `docs/PARSER.md` and `docs/CATALOGUE.md` for implemented contracts and validation evidence.

Reference DATs are kept locally in `assets/dats/`; their hashes are recorded in `docs/REFERENCE_FIXTURES.json`. Legacy source, definitions and earlier documents are available in Git history rather than the rewrite working tree. See `docs/STATUS.md` for retrieval commands.

### Contents

1. [Scope and architecture](#1-scope-and-architecture)
   - [Unified memory management](#unified-memory-management)
2. [Settings, packs and sources](#2-settings-packs-and-sources)
3. [Native and hosted import](#3-native-and-hosted-import)
4. [Progress, responsiveness and cancellation](#4-progress-responsiveness-and-cancellation)
5. [Names, parsing and title presentation](#5-names-parsing-and-title-presentation)
6. [Definitions and typed metadata](#6-definitions-and-typed-metadata)
7. [Catalogue layout and compression](#7-catalogue-layout-and-compression)
8. [Search, profiles and selection](#8-search-profiles-and-selection)
9. [Publishing, updates and installed games](#9-publishing-updates-and-installed-games)
   - [Source documentation and maintainability](#source-documentation-and-maintainability)
10. [Performance and verification](#10-performance-and-verification)
11. [Delivery plan and open decisions](#11-delivery-plan-and-open-decisions)
12. [Decisions and rejected alternatives](#12-decisions-and-rejected-alternatives)

[Revision history](#revision-history) · [Evidence and scope](#evidence-and-scope) · [Appendix A](#appendix-a) · [Filename regression tests](#regression-tests)

## 1. Scope and architecture

Build one portable C engine with separate import and runtime modules. A normal catalogue reader must be usable without linking the XML importer, CSV compiler, network client or GUI. Share the format, typed decoders, comparison rules, verification routines and operation reporting across all clients. Keep platform file, clock, network and event handling behind small adapters.

| Component | Responsibility | Boundary |
|---|---|---|
| Settings and source resolver | Resolve packs, providers, local paths and overrides | Returns an input description independent of UI |
| Import library | Read DAT, compile definitions, classify names, group, encode, validate | Accepts local input without a network connection |
| Catalogue reader | Load, verify and close the file, then browse titles and decode selected variants directly in RAM | No CSVs, archive access or file handles needed during queries |
| Selector | Bind profiles, check compatibility, rank candidates and explain choices | Same rules for CLI, Workbench and reports |
| Transfer and installation | Resolve exact archive, verify, extract if requested, update local state | Never infer a URL from a prettified title |
| WHDFetchImport (proposed) | Small standalone Amiga CLI for local builds and audit runs | Owns arguments, console rendering and return codes |
| Workbench client | Drive the same operation from an event loop | Owns gadgets, messages and user interaction |
| Pi 5 or desktop client | Repeatable builds, audits and optional publication | Uses the same engine and on-disk contract |

**Packaging.** Ship the native importer and all required editable definitions alongside the runtime as independently usable components. Installing only the reader is a valid space-saving choice. Installing the importer must never require a remote build service. A future GUI can link the importer module or communicate with a worker using structured events. Never scrape CLI text to recover progress.

**First release boundary.** Build, verify, browse, select and produce an exact archive plan locally. Provide the progress and cancellation interfaces from the first importer milestone. A finished GUI, automated publishing, delta patches and full installation management can follow independently. Design their interfaces now.

### Memory and processor policy

Treat 2 MB as installed system capacity. Workbench, screen buffers, other programs and fragmentation reduce the space available. Test on a 2 MB machine without Fast RAM as well as expanded systems. Check actual allocation success. A machine with 2 MB installed may still lack room for a particular pack. The requirements of individual games remain separate from those of WHDFetch.

Use one 68000-compatible reader for every machine. On AmigaOS request ordinary application data with `AllocMem(size, MEMF_ANY)` or equivalent through the platform adapter. Let Exec select the best available pool. Reserve explicit Chip allocations for resources that genuinely require them. Enable optional caches by memory availability and configured limits, independently of CPU model. A 68000 with 8 MB Fast RAM benefits from the same caches as a 68030.

Start with one active pack. Switching packs explicitly closes the old catalogue and loads the next if both cannot fit. A cross-pack operation may process whole packs in turn, copying out owned results before each unload. On expanded systems keep several packs resident if useful. Loading another pack is an explicit operation outside the active-pack query path.

**Fragmentation is a first-class test case.** Prefer a small number of allocations for complete major sections in the first prototype. Resolve references as a section base plus a checked, section-relative byte offset. The reader must never assume that two sections are adjacent in RAM. This allows one set of traversal routines to serve both memory layouts. A section still needs its own contiguous block.

Compare this with a single allocation during development. Choose one production strategy if it meets the tests. Do not maintain two loading paths solely to cover a theoretical advantage. Both layouts read the same file and close it before querying.

### Unified memory management

The legacy `src/whdtlv/platform/platform_mem.h` (available in Git history) maps `whd_malloc` and `whd_free` to the C runtime on both platforms. Some TLV modules call the runtime directly. A tracker would miss those allocations. Start with a single interface before building the importer so every subsequent module can be tested for leaks.

Suggested files are `include/memory.h` and `src/core/memory.c`. Expose `whdf_malloc`, `whdf_calloc`, `whdf_realloc`, `whdf_free` and `whdf_strdup`. Keep raw allocation calls inside the memory implementation or a documented platform backend. Add a source check for accidental bypasses. Pair OS-owned resources with their required OS release functions.

| Build | Behaviour | Why |
|---|---|---|
| Release, default | Resolve ordinary operations directly to runtime equivalents where possible. Compile out tracking headers, counters, guard bytes, diagnostic strings and tracking code. | The 7 MHz 68000 should pay no cost for tracking. Keep real error handling. |
| Profiling, `MEMPROFILE=1` | Count successful allocations, releases, failures, live requested bytes, peak bytes and largest request. Use minimal size bookkeeping. | Compare import phases and reader layouts without the full debug registry. Report bookkeeping overhead separately. |
| Debug, `MEMDEBUG=1` | Capture source file, line, size, sequence number and optional owner. Maintain live records, boundary guards, checkpoints and fault injection. | A leak report should identify a specific call site and a repeatable failure path. |

Reject simultaneous profiling and debug flags. Separate object directories by platform and mode, for example `build/amiga/debug/`. Inspect the release link map or symbols and compare against a direct allocator test to prove tracking has disappeared. Measure final speed and memory on release binaries too. Requested heap bytes exclude stack, allocator overhead and OS resources.

#### Behaviour and self-tests

- Preserve alignment after adding headers or guards. Check multiplication and addition for overflow before allocation. Define zero-size behaviour consistently across targets. Make freeing a null pointer harmless.
- Failed non-zero reallocation leaves the original allocation, contents and accounting intact. Update records only after success. Test growth, shrinkage, movement and failure. Provide a portable string copy if vbcc lacks `strdup`.
- In debug mode, check the live registry before reading allocation metadata. Report unknown pointers and detectable double frees without dereferencing freed memory. Check both guards on release and at explicit checks. Address reuse limits what a pointer tracker can prove.
- Keep diagnostics independent of the tracked allocator to avoid recursion during low-memory errors. Report outstanding blocks with source, owner, size and ID. Fail automated tests on unexpected leaks or corruption. Include intentional negative tests so a broken detector cannot silently pass.
- Compare live allocation identities at checkpoints where practical. Equal byte totals can hide a leaked block and an unrelated release. Establish a baseline after initialisation and account explicitly for retained caches and transferred ownership.
- Exercise 10,000 repeated searches and 1,000 profile changes as suggested host stress tests. Verify no unintended growth, cancellation returns to the appropriate baseline, closing a catalogue releases its allocations and final shutdown leaves no project allocations.
- Inject failure at each successive allocation in representative operations. Test a single failure and persistent exhaustion separately because a retry may succeed. Support a configurable requested-byte budget. Verify cleanup, useful errors and survival of the last valid catalogue.
- On essential allocation failure, follow this specification: Release optional caches and unused packs, retry once, then unwind and report the requested size, estimated essential bytes, available RAM and largest suitable block where available. Never silently switch to disk-backed searches.

## 2. Settings, packs and sources

Replace the mixed responsibilities of the existing prefs.ini and pack_types.ini with four logical areas. The proposed filenames are editable text, with one shared loader and validator for all clients.

| Proposed file | Settings |
|---|---|
| WHDFetch.ini | Default pack, profile and search mode, optional cache budget, memory headroom, work directories, archive and extraction destinations, log level, retry count, timeout, transfer limit and CRC32 verification and extraction policies |
| Sources.ini | Named catalogue, DAT and archive providers, discovery method, base URL or local root, manifest or index location, ordered mirrors, path templates and provider-specific limits |
| PackTypes.ini | Stable pack ID, label, DAT identifier and decoded prefix, provider references, catalogue filename, parser ruleset, enabled fields and install subdirectory |
| Parser.ini | Field types, CSV sources, aliases, defaults, pack scopes, recognition priorities, multiplicity, phrase rules and overrides |

Keep human-readable selection profiles separate from network settings and embedded catalogue facts. Proposed precedence is explicit invocation or GUI choice, then pack-specific setting, then global default. Show the effective settings in diagnostic mode. Reject unknown references, duplicate identifiers, invalid values and conflicting destinations with file, section and key. A missing optional provider must not prevent a local build.

Proposed optional settings are `MaximumCacheKiB`, `ReserveChipKiB` and `ReserveFastKiB`. A zero cache budget disables optional acceleration. Reserves guide optional allocations in pools that exist. They must never impose a Fast RAM requirement. Use the same resident reader for every setting.

### Initial pack registry

| Existing ID | Collection | DAT identifier |
|---:|---|---|
| 1 | Games | Game |
| 2 | Demos | Demo |
| 3 | Magazines | Mags |
| 4 | Games Beta & Unofficial | GamB |
| 5 | Demos Beta & Unofficial | DemB |

Keep the useful identifiers as initial data. Do not hard-code the number of packs or assume their field lists agree. New collections using supported rules should be configurable without recompilation.

### Where data comes from

Select providers separately for prebuilt catalogues, raw DATs and game archives. Allow a local DAT, a hosted catalogue and an unrelated archive mirror in the same configuration. Support manual file selection, local directory discovery, direct URLs, manifests and HTML directory listings. Resolve the configured pack and date deterministically. Report ambiguous matches instead of taking the first link. Separate HTML entity decoding, URL escaping and XML attribute decoding at their respective boundaries.

Proposed offline example, with illustrative Amiga assigns and filenames. Each block belongs in the indicated file.

```ini
; Sources.ini
[LocalDAT]
Method=Filesystem
Root=Work:WHDLoad/DATs/

; PackTypes.ini
[Games]
ID=1
DATIdentifier=Game
DATPrefix=Commodore Amiga - WHDLoad - Games (
DATSource=LocalDAT
Catalogue=Games.cat
Parser=Games
InstallPath=Games:WHDLoad/
```

For downloads, report the selected source and attempt, honour configured limits and try only configured mirrors. Verify pack identity and integrity before use. A failed refresh must leave the previous valid catalogue usable. A local manual import bypasses discovery.

## 3. Native and hosted import

The native builder consumes a local DAT with bounded sequential reads. Keep only the current XML record, reusable parsing buffers, compiled definitions and the current sorting workspace as needed. The importer may use temporary files. The installed reader never depends on those files.

| Phase | Work and output |
|---|---|
| Prepare | Resolve settings, pack and definitions. Check input readability, scratch and destination capacity. Create private work files. Spool a non-seekable source once. |
| Pass 1 | Verify pack identity and count archives. Decode names, protect title spans, determine folded two-byte prefixes and collect version requirements. Measure range ordering, maximum range size in records and bytes, and source identity. |
| Plan | Finalise tables, version references and the predefined suffix dictionary. Pick the verified range sort or bounded external merge. Budget descriptors, buffers, variable data and sort workspace together. |
| Pass 2 | Re-read sequentially, verify unchanged input, parse names, classify metadata and write sorted complete groups into separate section streams. Emit diagnostics as work proceeds. |
| Finalise | Concatenate section streams, finish offsets, counts and catalogue integrity value, close the candidate and release sorting, XML and compiler allocations. |
| Verify and activate | Open the candidate with the production resident reader, check the full structure, references, counts and exact recovery against source evidence. Commit only after successful validation. |

### Sort one prefix range at a time

1. Use exactly the protected raw key, folding rule, short-key padding and comparator in section 7. In pass 1 prove that the two-byte keys never decrease. Measure the largest range. A DAT may satisfy this condition even when full titles are out of order.
2. If the proof holds and the range fits, buffer only the current range in pass 2. Keep compact descriptors referencing a reusable byte arena. On a prefix change, sort the descriptors by the full comparator, group exact identities, emit the range and reuse the arena. Flush the last range at end of input.
3. Write a prefix entry at the first title of each range. Use section-relative references so the builder can append title, variant and archive data sequentially to separate temporary streams. A logical group spans those sections. No random XML seek per archive is required.
4. If ordering fails or a range is too large, use bounded sorted runs and an external merge. Feed the same group writer and rebuild the directory. Permit an in-memory sort on a host. Every route must produce identical bytes for fixed inputs and settings.
5. Keep the source open and rewind where possible. Compare file size and AmigaDOS datestamp before, between and after passes. Recheck pack identity, counts, prefix order and expected range sizes as the data passes through the parser. These checks detect many changes but cannot prove byte identity. Discard the candidate on a discrepancy. For mutable sources needing a stable snapshot, spool a private copy or compare a fingerprint computed during the existing passes. Avoid an extra full DAT read solely for hashing.
6. Never activate a partial result. Report insufficient scratch space or memory separately. The previous good catalogue may remain on disk during validation so two resident copies are unnecessary.

### Importer memory by phase

Record current and peak live bytes per phase, including allocations surviving from previous phases. Also record the largest single request, total process peak, stack allowance and scratch-disk peak. The 256 KiB aim applies to working memory. Measure the overlapping allocations during transitions, especially verification. A useful, bounded implementation above the aim is preferable to elaborate code solely to recover a few KiB.

| Phase | Retain or reuse | Release or bound |
|---|---|---|
| Prepare and inspect | Settings, compiled definitions, reusable XML and token buffers, range statistics | Stream diagnostics. Cap token and record lengths with explicit errors. |
| Sort and encode | Reuse parsing buffers. Allocate the current range arena, descriptors and output buffers within the plan. | Flush one range at a time. Use the bounded merge for excessive ranges. |
| Finalise | Section lengths, counts, integrity state and a copy buffer | Release the sort arena, compiler tables and XML buffers as soon as their last users finish. |
| Verify and activate | Candidate in the production reader, comparison state and a small summary | Keep the old file on disk. Avoid retaining the builder workspace or a second complete catalogue. |
| Finish or cancel | Return a caller-owned summary | Release job-owned memory and handles on all exits. |

An initial sizing exercise allows 16 KiB XML, 48 KiB compiled rules, 8 KiB filename workspace, 32 KiB sorting arena, 8 KiB descriptors, 24 KiB output, 16 KiB dictionaries and 8 KiB diagnostics, totalling **160 KiB**. These are estimates for instrumentation, not eight mandatory allocations. Measure real peaks on all five DATs before changing the design.

### Reduce repeated parser work

Compile a small list of eligible phrases by first folded token once per definition set. A token such as `German` can start several credit phrases. A token absent from this list can skip phrase matching entirely. Cache candidate starts, then resolve matches in the global order in Appendix A. Check against the exhaustive implementation on all fixtures. Compare simple short lists with a hash before adopting a more complicated lookup. Avoid repeated 32-bit multiplication in hot loops when direct comparisons or shifts and additions suffice.

Keep every long phase cancellable, including a large single range, merge and verification. Use the observer contract in section 4.

Each pack has its own build context. Reset dependencies and dictionaries between builds. Games alone, Games after Demos and the reverse order must produce equivalent deterministic pack content. A previous shared session carried a 9,347-byte demo group table into Games.

## 4. Progress, responsiveness and cancellation

**The engine reports work. The client decides how to display it.** A single import must work with no observer, an Amiga CLI, a Workbench progress bar or a batch logger. No core routine may print progress, open a window, poll Intuition or wait for a user response.

### Proposed operation interface

```c
WHD_Result WHD_ImportBegin(const WHD_ImportOptions *options,
                           const WHD_Observer *observer,
                           WHD_ImportJob **job);
WHD_Result WHD_ImportStep(WHD_ImportJob *job, unsigned long budget);
void       WHD_ImportCancel(WHD_ImportJob *job);
void       WHD_ImportEnd(WHD_ImportJob *job);
```

Begin validates options and creates a job without doing a full scan. Step processes a bounded number of work units and returns MORE, DONE, CANCELLED or ERROR. A unit must be bounded even during sorting, dictionary construction, compression and verification. Split large operations into chunks. A blocking network operation needs timeouts or a worker. A record budget alone cannot guarantee a time limit. End releases every successfully created job on all terminal paths. Copy the summary and errors before End. A blocking convenience wrapper may loop over Step for the CLI and Pi.

Provide optional progress, status, warning, error and cancellation-query hooks with caller-owned context. Define string lifetime through callback return, forbid recursive stepping and isolate observer failures from catalogue content. A cancel request sets a flag. The engine checks it between units independently of display throttling.

| Event field | Meaning |
|---|---|
| Operation, pack, phase and event kind | Identify the job and distinguish phase start, update, warning, error and terminal result |
| Completed, total, total-known and unit | Use bytes, archives, groups or files consistently within a phase. Unknown totals are explicit. |
| Current item and message | Optional archive, group or path plus a short human-readable status |
| Counts | Processed, accepted, skipped, warnings, errors, groups and variants where available |
| Overall progress | Optional monotonic estimate only when the work plan supports it |
| Diagnostic | Stable reason code, severity, operation, affected file or record and platform error where applicable |

### Display policy

- Show distinct phases for source acquisition, definitions, DAT scan, dictionary construction, archive parsing, group writing, validation and activation. If parsing and writing are interleaved, show one phase with both counters. Never invent a second pass just for a bar.
- During an unknown-length scan show a busy indicator and count. With a known total, calculate a bounded fraction without overflowing a 32-bit multiplication. Handle zero items explicitly. Label a phase percentage as such. Do not average unrelated counts. Reserve overall 100% for successful activation.
- Workbench drives Step from its event loop, drains messages between steps and updates a read-only progress gadget, phase, current item and Cancel button. A proportional gadget may render the fill. A scrollable log can show warnings independently. Keep event processing frequent even when the display is unchanged.
- The interactive CLI may redraw one line. Redirected output uses plain lines on phase changes and periodic milestones. Quiet mode suppresses routine updates but retains errors and exit status. Ctrl-C and the GUI Cancel button use the same request. Pi jobs log structured phase summaries.
- Throttle repainting, initially to about five updates per second, and force phase changes, errors and final state immediately. Make the interval a client policy. If measured responsiveness is poor, move the same job into a worker and marshal events back to the GUI task.

Illustrative CLI transcript. The percentage applies only to archive processing.

```text
Games  Scanning DAT         1,240 archives found
Games  Building dictionary  107 versions
Games  Processing archives  1,987 / 3,973  50%  Elvira
Games  Validating           2,904 groups
Games  Complete             Catalogue activated
```

**Cancellation and failure.** Stop scheduling work, close handles, clean up only job-owned scratch data and preserve the active catalogue. Check cancellation just before committing. Once the short replacement operation begins, finish or restore it before reporting the real outcome. Never report cancellation after a successful switch. Distinguish success, success with warnings, cancellation and failure in the result and CLI return-code mapping.

**Acceptance.** Run the same import silently, interactively, redirected and under a simulated GUI observer. Compare output bytes with identical inputs and build metadata. Cancel during every long phase, test a full disk, a failed rename and a failed validation. Verify no stale handles, false completion, lost catalogue or blocked close events. Measure maximum time between event-loop returns on a 68000.

## 5. Names, parsing and title presentation

Maintain three distinct values throughout the system.

| Value | Example | Used for |
|---|---|---|
| Exact XML-decoded archive name | ATrain_v1.0.lha | Download, verification and installation |
| Raw group key | ATrain | Grouping, sorting, overrides and indexing |
| Display title | A-Train | Lists, search presentation and reports |

Decode XML entities once. Preserve case, punctuation and extension, including LHA versus LZX. Retain the exact archive size in bytes and the DAT CRC32. Track a missing or invalid CRC explicitly. Keep source identity independent of local paths. A filename, ordinal or display title alone cannot distinguish corrections.

**Parser order.** Resolve the title span once under the pack rules, protect it, match contiguous multi-token phrases across definitions, then classify remaining tokens without assuming field order. Recognise language Es whether before or after AGA. A German fix credit does not imply a German-language game. Apply narrowly scoped corrections to parsed facts. Mark reviewed residual tokens as deliberately ignored and send the rest to the review queue. See Appendix A for the algorithm and 34 tests.

The old grouping heuristic used the prefix before an underscore followed by v or V and a digit. Compare differences with the new protected-title rule across all packs. Flag keys with embedded underscores, missing versions, ambiguous boundaries or apparent collisions. Resolve with explicit grouping rules before merging unrelated titles. Editorial spelling changes never determine group membership.

### Display formatter

1. Feed the raw group key to one formatter used by lists, reports, search and the GUI. Format visible rows on demand into caller-provided buffers. Signal insufficient capacity.
2. Replace the old three-column ID/key/title source with a two-column raw-key/replacement CSV. The earlier loader misread the ID as a key. Support quoted commas, doubled quotes, surrounding whitespace and case-insensitive lookup. Reject conflicting duplicates. Embed applicable exceptions once in a small table linked to the group.
3. Without an exception use a bounded pass. Preserve units, ordinals, dimensions, model codes and appropriate Mc prefixes. Split lower-to-upper word boundaries, acronym-to-word transitions, sequel numbers and model-to-word transitions. Space ampersands consistently. Preserve original language and use overrides for punctuation or genuine exceptions.
4. Audit every one of the 52 historical rows before pruning. Review duplicate AlienBreed3D2 entries, unmatched spellings and redundant overrides. Test 1000ccTurbo → 1000cc Turbo, 5thGear → 5th Gear, ManiacMansion → Maniac Mansion, ATrain → A-Train and D-Day punctuation. Raw and suffixed inputs must reach the same formatter key. Do not globally rewrite matching substrings.
5. Generate a title review CSV with pack, key, sample archive, automatic title, override, final title and status. Include unmatched entries, duplicates, suspicious capitals or digits and unresolved XML escapes. Review all 2,904 reference Games groups before accepting broad formatting changes.

## 6. Definitions and typed metadata

Editable CSVs are build inputs. Compile the schema, canonical tokens, defaults, required aliases, hardware facts and needed descriptions into each pack. Omit unused tables, comments and parser-only spellings. A user with a prebuilt catalogue can bind a profile and read results with no CSV directory. A native rebuild ships with its own definitions.

### Which definitions apply

The active catalogue is authoritative for its stored facts. Interpret every ID within its catalogue, schema and table. Bind readable preferences afresh when the pack or definition revision changes. Never use a local CSV row number to interpret a hosted ID.

| Source | Governs |
|---|---|
| Active catalogue, hosted or local | Archive identity, parsed facts, ID meanings, comparison rules, embedded spelling exceptions and dictionaries |
| Local build definitions and parser overrides | The next explicit local rebuild only |
| Local profile and machine settings | Eligibility, preferred variants, filtering and presentation |
| Optional personal search aliases | Extra ways of finding an existing group. They cannot change group identity, archive names or compatibility. |
| Local transfer and installation settings | Source mirrors, destinations, pins and installed state |

If personal aliases are supported, load them explicitly before searching. Bind them by pack and exact group key, re-resolve after replacement and flag missing or ambiguous keys. Do not use a previous catalogue's row offsets. Reject an unavailable required preference with context instead of silently changing its meaning. Verify equivalent local and hosted builds with the same inputs, settings and profile.

The reviewed source set comprised 22 files, 648 rows and 19,614 bytes. An exploratory compact subset of 17 Games tables used 1,422 bytes for token data alone. This excludes headers and hardware facts. Avoid the old per-table allocation overhead and repeated profile-time CSV opens.

| Field family | Required treatment |
|---|---|
| Language | Stable 16-bit big-endian mask, bit ID minus one. Validate range. Use one typed decoder for ranking, exclusion, display and reports. Distinguish absent language from explicit English. |
| CPU and SPS | Recognise known 68020, 68040 and 68060 forms before numeric SPS identifiers. Support combined SPS IDs. Distinguish optimisation from verified minimum CPU. |
| Chipset and platform | Keep chipset, source platform, base hardware, media and verified runtime requirements distinct. RTG does not grant AGA compatibility. See the CSV contract below. |
| RAM | Store pool, numeric KiB and whether the value is a requirement, hint or unknown. Check Chip, Fast and total constraints separately. |
| Video and display | Keep PAL and NTSC separate from screen resolution and display mode. |
| Versions | Store original spelling and a numeric comparison policy. Handle suffixes and unknown versions explicitly. |
| Editions and extras | Classify LowMem, NoIntro, modifications, contributors, crack and demo groups, publisher, software house, disk count, audio, media, layout and archive form where enabled. Preserve complete IDs above 255. |

Use one canonical spelling per ID within a table and explicit aliases. Reject conflicting case-folded keys. Audit duplicate demo and magazine group labels including Fairlight, NorthStar and Anarchy. Do not compare unrelated ID namespaces. Distinguish format compatibility from definition semantics. A comment-only edit must not prevent use of a self-contained catalogue.

Provide importer audit output for unknown token, frequency, pack, positions, example names, unresolved credits and suspicious classifications. Record unmatched and overlapping rules. Keep the review queue outside the compact runtime data. Report missing or invalid definitions before activation.

### CSV definitions and rules

These are proposed editable inputs under `assets/defs/`, to be created during implementation. The examples specify the new schemas and starter rows. They are independent of the legacy loader. Register the inputs in `Parser.ini` and enable `platform` for Games and Games Beta & Unofficial. Other packs opt in explicitly. Validate once per build. Use the same definitions and comparison rules on Amiga and host.

| File | Change | Responsibility |
|---|---|---|
| `Chipset.csv` | Amend | Recognise OCS, ECS and AGA only |
| `Platform.csv` | Add | Describe the source system, base hardware and arcade status |
| `Media.csv` | Amend | Describe the original medium independently of platform |
| `metadata_overrides.csv` | Add | Correct a parsed platform for a specific release when evidence warrants it |
| `ignore_tokens.csv` | Add, optional and initially empty | Account for reviewed residual metadata without suppressing useful facts |
| `name_overrides.csv` | Retain the two-column rewrite in section 5 | Correct display spelling only |

Use a header row, comma separators, standard quoted fields and doubled internal quotes. Trim surrounding unquoted whitespace. Reject malformed rows with file and line. IDs are positive, stable within a table and independent of CSV order. The same number in two tables has no implied relationship. Zero means unspecified in the platform, chipset and media fields. Keep runtime defaults separate from evidence in a filename.

#### Chipset.csv and Media.csv

```csv
ID,Token,Description
1,OCS,Original Chip Set
2,ECS,Enhanced Chip Set
3,AGA,Advanced Graphics Architecture
```

```csv
ID,Token,Description
1,Disk,Floppy disk
2,CD,CD-ROM
3,HD,Hard disk install
```

Move `CD32` and `CDTV` out of the chipset table and remove the duplicate `CDTV` media entry. Retire the old mappings cleanly when compiling new definitions. Do not silently translate old numeric references into another namespace. Retain `CD` as a media token. An untagged title supplies no confirmed OCS requirement. Preserve a filename's chipset tag as evidence and apply the existing confidence rules when determining whether it is mandatory.

#### Platform.csv

```csv
ID,Token,Description,BaseHardware,Arcade
1,Amiga,Standard Amiga,Amiga,0
2,CDTV,Commodore CDTV,CDTV,0
3,CD32,Commodore CD32,CD32,0
4,Arcadia,Arcadia Systems,A500,1
5,CuboCD32,C.D. Express Cubo CD32,CD32,1
6,UpScope,Grand Products Up Scope,A1000/A500,1
```

`Token` is the canonical key. Recognise complete metadata tokens after title protection. Allow a platform to be assigned by an override even if the canonical token has never appeared in a DAT. Here `A1000/A500` is a descriptive label for hardware revisions. It uses no profile-lane syntax. Validate `Arcade` as 0 or 1. An absent platform is unknown. The UI may show a standard Amiga fallback, but preserve the distinction from explicit evidence.

Store one resolved platform reference per applicable variant and put shared labels, base hardware and arcade status in the embedded table. Avoid a new flag per arcade system. If a reference cannot fit the core, use the bounded extension mechanism. New platforms using this schema require data changes only. Treat the Retroplay `Arcadia` token as a provisional attribution that can be corrected for a specific release.

A user can filter by original platform, by arcade status, or by base hardware. A Cubo game belongs to the CD32 hardware family and the arcade category. An exact CD32 platform filter only selects regular CD32 releases. Apply the hardware profile separately. Neither an arcade cabinet nor a JAMMA adapter is an implied WHDLoad requirement. Do not derive mandatory chipset, CPU, memory, media or Kickstart facts from the platform name.

#### metadata_overrides.csv

Start with one typed correction operation, platform replacement. Keep the broader filename for future fields. Do not add a scripting language or a separate rules engine.

```csv
Pack,GroupKey,MatchPlatform,SetPlatform,ArchiveName,Reason,Source
Games,CandyPuzzle,CD32,CuboCD32,CandyPuzzle_v1.0_CD32.lha,"WHDLoad documentation identifies the Cubo source",https://www.whdload.de/games/CandyPuzzle.html
Games,UpScope,Arcadia,UpScope,UpScope_v1.01_Arcadia.lha,"Grand Products used its own arcade hardware",https://amiga.resource.cx/exp/upscope
```

1. Match the configured pack, exact protected raw group key and parsed source platform. Resolve both platform names against `Platform.csv`. If supplied, match the exact XML-decoded archive basename including extension. Never match a pretty title, substring or wildcard.
2. An empty `ArchiveName` intentionally covers all variants satisfying the other three conditions. Prefer a named release when the evidence covers only one. The two starter rules are deliberately narrow. Flag a later filename for review instead of silently extending the correction.
3. Evaluate once against original parsed facts. Require a reason and an evidence reference. Reject unknown IDs, duplicate or overlapping corrections, contradictory inputs and attempts to rewrite identity. No cascading substitutions or CSV-order priority. A stale rule, missing expected platform or already-correct release produces an audit entry and leaves the parsed fact unchanged.
4. Record original value, resolved value, archive, rule and evidence in the build audit. Preserve source token spans. Store the resolved fact in the catalogue. Keep URLs and rule text out of the hot records. Never fetch a URL while building. Corrections must work offline.

The [Candy Puzzle installer](https://www.whdload.de/games/CandyPuzzle.html) identifies Cubo media and separately specifies 68020 and AGA requirements. Use the latter as a verified compatibility fixture, not a blanket rule for Cubo. [Cubo hardware](https://amiga.resource.cx/exp/cubo), [Arcadia hardware](https://amiga.resource.cx/manufexp/arcadia) and [Grand Products Up Scope](https://amiga.resource.cx/exp/upscope) explain the distinction. The reference DAT contains both `UpScope_v0.1.lha` and `UpScope_v1.01_Arcadia.lha`. The correction applies only to the latter.

#### ignore_tokens.csv

Ship a header-only file. Its absence has the same effect. No reviewed token currently warrants a production ignore rule.

```csv
Pack,Token,Reason
```

Use an explicit pack and a whole token or underscore-separated contiguous phrase. Fold ASCII case for recognition and preserve original spelling for audit. Require a non-empty reason. Reject duplicate folded keys, wildcards, regex patterns and empty components. A test-only example is `Games,ExampleMarker,Redundant packaging marker in synthetic fixture`.

Run this step last against still-unclassified metadata. Never touch protected titles, recognised tags, consumed spans, blocked ambiguities, malformed data, empty-token barriers or conflicting facts. For phrases use the longest eligible original span first and then the leftmost start. Never bridge a gap or re-tokenise the remainder. A newly recognised tag wins over an older ignore rule. Report redundant, shadowed and unused rules. Suppression only changes the diagnostic category. The exact archive must still round-trip. No runtime ignore table is required.

#### Review report and counts

Write `<Pack>_Unmatched.csv` as an importer output outside the catalogue. A proposed header follows.

```csv
Pack,DATRevision,Token,Occurrences,ArchiveCount,FirstPosition,ExampleArchive,Status,Reason
```

Aggregate by pack, revision, ASCII-folded token or phrase and status. Keep one original spelling and representative archive. Count every occurrence and each affected archive once per key. Use the zero-based original token position. Report unresolved and deliberately ignored rows separately, with the reason for ignored items. A phrase counts as one occurrence but covers all its original tokens. Keep conflicts and malformed input visible in diagnostics. Never use the report as a dictionary.

Show total archives, title groups, affected archives, unresolved occurrences, distinct unresolved keys, deliberately ignored occurrences, overrides applied and rejected archives in the CLI summary. Count once during final classification, avoiding repeated counts from planning and validation. Use bounded counters and a representative sample, with sorted temporary runs if needed. The host may compare reports across DAT revisions to identify new keys. Neither automated classification nor a remote service is required.

The exploratory scan of 3,973 Games archives estimated 48 residual occurrences across 24 exact spellings under the earlier configuration. These are not production scanner counts. The DAT contains 17 explicit `_Arcadia` tags, plus `Classic&BabyArcadia` where the word belongs to the title. Refresh the report after implementing the new rules. Review edition and bundle definitions before proposing further ignore entries.

## 7. Catalogue layout and compression

**Use one self-contained binary file per pack.** Each section is contiguous and directly addressable. Store each raw title once. Keep variants for a title together in their own section, in the same group order as the title directory. A title-only search should touch only the prefix index, titles and applicable aliases.

| Section | Contents and purpose |
|---|---|
| Header | Magic, format version, features, pack and release identity, DAT date, definitions and build revisions, total bytes, section offsets and lengths, counts and catalogue integrity value |
| Prefix index | Sorted distinct folded two-byte prefixes, title directory offsets and an end boundary |
| Title directory | Aligned variable-length records containing the raw key and a direct reference to the group's variants |
| Display exceptions and search aliases | Sparse entries keyed back to a title record. Include extra searchable spellings only where needed. |
| Variants | Fixed-stride core records grouped by title, with rare or variable details reached separately. Prototype below. |
| Archives | Encoded exact name, exact byte size, CRC32 and availability flag. Access during plan creation or earlier if required for ranking or tie-breaking. |
| Embedded definitions | Typed schema, widths, defaults, meanings, profile aliases and compatibility facts |
| Dictionaries | Version spellings and bounded suffix expansions with literal escapes |

### Title header candidates

| Byte offset | Field | Width |
|---:|---|---:|
| 0 | Offset relative to the variants section | 4 bytes |
| 4 | Length of raw title in bytes | 1 byte |
| 5 | Number of variants | 1 byte |
| 6 | Original title bytes in the ordinary form | Variable |
| End | Zero pad to the next even address | 0 or 1 byte |

Proposed escape `0xFF` in either single-byte field means an extended 32-bit value follows the fixed header before the text. Put extended length first, then extended count if both are present. Reject empty keys, zero counts, non-canonical extensions, overflow and out-of-range references. A normal `Lotus` row takes 6 + 5 + 1 = 12 bytes. Advance by the validated padded length. Keep uncommon display overrides out of the ordinary row.

**Simpler alternative to test.** Use a four-byte variant offset followed by a two-byte title length and a two-byte variant count. The text begins at byte 8. This removes the escape branches and limits both fields to 65,535. Check all packs and document the limit before choosing it. Reject out-of-range data explicitly. The six-byte format remains the comparison layout until this is settled.

For the reference Games data, the longest title is 49 bytes and the largest group has 12 variants. Neither needs an escape. The eight-byte header takes an extra 5,808 bytes (5.67 KiB) for 2,904 titles, making the modelled directory 60,872 bytes. Both layouts still have variable-length text. Keep one layout in the final format. Compare implementation clarity, validation, scan cost and largest allocation. Do not optimise for a rare escape by assumption.

### Candidate variant record

Start with a 12-byte core. If a smaller alternative is needed, compare both with the same real metadata. A title points to its first variant and supplies the count. The selector advances by a constant stride. The suggested arrangement keeps the fields needed to reject an incompatible variant together.

| Offset | Bytes | Proposed field |
|---:|---:|---|
| 0 | 4 | Byte offset into the archive section |
| 4 | 2 | Language mask |
| 6 | 2 | Common hardware flags for chipset, CPU and video. Use a platform reference here only if the bit budget permits, otherwise use an extension. |
| 8 | 2 | Common edition, memory class and feature flags |
| 10 | 1 | Version reference with an escape for extended IDs |
| 11 | 1 | Presence and extension flags |

Prototype the exceptional data as a length-bounded block immediately after the associated archive’s encoded suffix and any required alignment byte. Give the archive a directly readable suffix length, so the reader can skip it without decoding the filename. A flag in the core signals the block. Test a separate sparse table only if measurements favour it. Store extended version IDs, unusual memory constraints, SPS identifiers, linked credits, publishers and other rare facts here. Decode any relevant extension **before** the affected compatibility or ranking decision. A fast rejection may rely only on definitive facts.

Check the bit budget against all five packs. Preserve unknown, absent, inferred and confirmed states, exact version spellings, full IDs and links between credits. Spill facts that do not fit instead of truncating them. Document every assigned bit and escape in the eventual binary contract. At 3,973 variants, a 12-byte core costs 46.56 KiB, about 7.76 KiB more than 10 bytes. Accept that increase if it simplifies decoding or improves selection on the target machines.

### Prefix directory and ordering

Fold ASCII letters consistently, preserve other bytes and use unsigned byte ordering. Decide and document the non-ASCII encoding before release. Reject embedded NUL. For short keys pad the missing second byte with zero. Combine the folded first and second bytes as a big-endian unsigned 16-bit key. Sorting, grouping, searching and update merging must agree. Sort by folded raw key, then exact raw bytes, then exact archive name and stable identity. Use explicit group rules to resolve ambiguous titles. Folding alone never merges groups.

Prototype two parallel arrays for the populated prefixes. Store `N` sorted unsigned 16-bit keys, pad to a four-byte boundary, then store `N + 1` unsigned 32-bit title-directory byte offsets. The final offset equals the directory length. Binary-search only the keys, then read adjacent offsets to bound the range. Use the draft 1.1 six-byte entries as a comparison if layout or lookup costs warrant it. For 269 keys the split layout takes 538 + 2 + 1,080 = 1,620 bytes.

A one-character request spans all keys with that leading byte. A missing prefix returns an empty raw range. Support short titles, digits, punctuation and the final range without arithmetic wraparound. Validate strictly increasing keys, record boundaries, full coverage and range membership. Search any relevant aliases as well.

### 68000 implementation rules

- Write explicit big-endian integers. Use 32-bit offsets, 16-bit comparisons and masks, and smaller counts where the domain permits. Retain full IDs above 255. Never write C pointers, native structure layout or compiler padding.
- Start sections and longword arrays on four-byte boundaries. Keep 12-byte variant cores four-byte aligned. Start every title, archive record and numeric extension on an even boundary. Align 16-bit dictionary offsets to two bytes and 32-bit offset arrays to four. Check the alignment of each field within its record too. A section's alignment alone does not protect later records.
- Strings, suffix tokens and byte-only fields may have odd lengths or addresses. Before the next direct word or longword access, insert zero padding to the specified boundary. Include padding in physical offsets, section lengths and integrity coverage. Exclude it from logical string and suffix lengths. Document whether any enclosing length includes padding. Check overflow before rounding up. Reject damaged mandatory padding and alignment before numeric loads.
- For example, an archive with 8 bytes of size and CRC32, a one-byte suffix length and 4 bytes of encoded suffix occupies 13 bytes before padding. Write one zero byte before an extension or the next record. An even address suffices for 68000 word and longword access. Four-byte layout choices are for convenient array access and potential benefits on later processors.
- Use compiler-safe aligned accessors on 68k. Never issue a native word or longword load at an odd address. Use explicit byte decoding for permitted packed byte sequences and foreign byte orders. Do not silently accept a malformed aligned field. Inspect generated 68000 code for unexpected library calls in shifts, compares, address calculations and escape decoding. Keep 32-bit offsets unless measurements justify a specific alternative. See the [MC68000 data organisation rules](https://www.bitsavers.org/components/motorola/68000/68000/MC68000_16-Bit_Microprocessor_Apr83.pdf#page=17).
- Use small, bounded loops with pointer increments. Fold the query once. Avoid repeated formatting, division, unnecessary multiplication and allocations inside searches. Inspect compiler output for hot routines on a 68000 before considering assembly. Keep the same file format and results on faster CPUs.
- Before freezing the format, document all widths, byte offsets, encodings, absence flags, escape and extension rules, limits, integrity coverage and version rejection. Provide annotated fixtures. Validate bounds with overflow-safe arithmetic. Reject truncated data, overlapping sections, illegal references, unsupported required features and inconsistent counts.

### Archive verification

Use **CRC32 only** per archive. Read the eight hexadecimal DAT digits and store the numeric value big-endian. Store the exact unsigned byte count in another four bytes. The two values occupy eight bytes per archive, excluding flags and references. Validate the size range before conversion. A valid zero CRC differs from an absent or malformed CRC. Record availability in metadata, report problems and never claim successful verification without an expected value.

The importer copies the supplied CRC32. It does not need the game archives. When verifying a downloaded file, compare its exact length and compute CRC32, preferably during the download or file read. Define the catalogue's own integrity coverage independently. CRC32 detects accidental corruption and does not authenticate the publisher.

### Compression and exact recovery

- Leave titles and prefix entries directly searchable. Retain compact flags, language masks, small typed IDs and unambiguous defaults. Keep absence distinct from an explicit value when it affects selection.
- Store repeated versions once. Keep numeric ranking independent of the exact spelling required to recover an archive. Preserve suffixes and unknown versions.
- Remove the raw title prefix only on a byte-for-byte match. Encode the remaining filename including extension with a predefined dictionary of up to 32 entries per pack. Embed the actual entries used. Provide escaped literals and a full-name literal fallback. Forbid recursive expansion.
- Bound encoded and expanded lengths. Reconstruct only names needed for display, tie-breaking, verification or a plan. Round-trip every decoded DAT name in tests, including both EmeraldMines_v1.0_CD extensions. Never reuse encoded data against changed dictionary meanings.
- Compare any proposed extension with the simple writer on identical data. Require measured savings worth the cost in importer RAM, code size and 68000 time. See [section 12](#12-decisions-and-rejected-alternatives).

## 8. Search, profiles and selection

### Resident reader lifecycle

1. Open the chosen pack and read its fixed header. Check magic, version, pack, file length, required features, section layout and consistent upper bounds before allocating.
2. After validating the header and all section sizes, allocate the required major sections and working buffers. Try the largest required blocks first with `MEMF_ANY`. Keep a small context of base addresses and lengths. Read the file in physical order regardless of allocation order. Release partial allocations on failure. Allocate optional caches only after the required data fits.
3. Read the remainder once. Validate section and record bounds, alignment, counts, escapes, indexes and references before use. Perform full catalogue integrity checks on build, download and installation. An ordinary open of an already validated local catalogue should avoid a full CRC32 or filename reconstruction pass. Offer explicit full verification, for example `WHDFetch VERIFY Games`. Treat an unverified replacement as a new installation. Structural checks alone cannot detect every altered byte. Benchmark any proposed lightweight checksum separately before adding it.
4. Close the file on success and on every failure. Bind the profile and service all active-pack queries from RAM. The same code serves CLI and Workbench. No catalogue file reads, seeks, reopens, scratch files or CSV access during searches, ranking, preview or plan generation.
5. If essential allocation fails, free optional caches and unused packs, retry once and clean up if it still fails. Report the failed allocation, estimated essential bytes, available memory and largest suitable block. Treat reported free space as a diagnostic snapshot. Never silently switch to a disk reader.
6. Release the image and caches on unload or exit. Before a WHDLoad launch, preserve the owned plan, free unneeded database and UI resources and make memory available to the game.

### Search semantics

| Mode | Example | Behaviour |
|---|---|---|
| Starts with (default) | `Lotus` or `Lotus*` | Return Lotus, Lotus 2 and Lotus 3 in the reference pack |
| Contains | `*Lotus*` | Match anywhere in a searchable spelling, including interior matches |
| Exact | `=Lotus` | Require equality of a complete searchable spelling. Return the Lotus group alone. |

Default both CLI and Workbench to Starts with. Offer a visible three-way mode control. The examples propose CLI syntax. Document quoting, literal wildcard and equals escaping before implementation. A blank browse query shows the full ordered directory. Keep compatibility filtering independent of title matching.

For ordinary matching, fold ASCII case and ignore spaces, hyphens and apostrophes. Preserve digits, `+`, `&` and other punctuation unless explicitly covered by a rule. Include `and` as an alias where appropriate, for example `4th and Inches` for `4th&Inches`. Keep the original filename, group identity, display text and parser tokens intact. Never apply the relaxed search rules to metadata recognition.

Match `Maniac Mansion` to `ManiacMansion`, `Lotus 2` to `Lotus2` and `A-Train` to `ATrain`. Preserve the distinction between `IK+` and `IK`. Exact `=StripPoker2` and `=SuperSkidmarks+` must distinguish the respective editions. Prefix queries can legitimately return both. Also test `DragonsLair&EscapeFromSingesCastle` against the version without the ampersand.

Use one versioned normalisation for indexed and reference searches. During the build collect exceptions whose normalised prefix differs from the raw prefix, plus distinct display aliases. Start with a short, ordered list of exceptions. Search the indexed raw range and this list independently, even if the raw range is empty. Merge by title-directory offset in catalogue order, returning each group once. Different groups with the same folded spelling remain distinct. A full resident scan is the correctness fallback if alias coverage is incomplete.

Use a synthetic `3DGame` with the alias `The 3D Game`. Both `3D` and `The` must find it. A Contains query matching both spellings returns it once. Test an alias between two ordinary hits and one outside the selected raw range. Extending a query must keep matching alias candidates as well as the narrowed raw slice. Preserve these rules for optional personal aliases.

Format visible rows on demand. Do not reconstruct every display title or archive name at each keystroke. Preallocate query scratch and iterate matches or copy into bounded caller buffers. Use a continuation position for additional rows. A title-only query should not decode variant records. When a user requests only compatible titles, evaluate matching groups through the selector, including singletons.

### Incremental searching and optional caches

- V2 may use a verified local [WIX2 companion](CATALOGUE_V2_STAGE5E1I.md) for Contains. Keep generation and loading opt-in, bind the final title section and search rules, and preserve offline scanning if it is absent or rejected. Keep catalogue bytes and default search unchanged.

- For `L → Lo → Lot → Lotu → Lotus`, retain the current ordered range and narrow it as the user types. Reuse a previous result set only when it is complete and the new query can only remove results. Exact-match extensions, backspace, edits, mode changes and altered normalisation may require a fresh lookup. Never narrow from the visible page alone.
- For Contains, optionally keep a bounded list of matching title offsets or a bitset. If space runs out, scan the resident directory again. Handle very large variant groups by bounded iteration and repeated in-memory passes.
- Optional extras include normalised search keys, preformatted display rows, per-profile compatibility and winning variant caches, and additional resident packs. Invalidate on relevant catalogue, profile, hardware, display or query changes. A failed optional allocation must only affect speed. Compare cached and uncached results and explanations.
- An expanded 68000, 68030, A640 or PiStorm can use the same enhancements. Keep loops small enough to benefit from processor caches. Consider a separately tuned 68020+ executable only after paired benchmarks justify maintaining it. Always retain the 68000 build and one interoperable file format.

### Optional direct access and profile results

Sequential traversal within the small prefix range is the baseline. If random scrolling, selection lists or favourites warrant direct indexing, try a RAM array of 32-bit title-directory byte offsets. At 2,904 titles it costs 11,616 bytes (11.34 KiB). Reuse this array across features. Direct access to a known row does not require turning titles into fixed-length strings.

For repeated compatibility filtering, try one 32-bit winning variant reference per title for the active single-lane profile, also 11.34 KiB. Reserve an unambiguous no-winner value. Use the full selector for explanations, multiple lanes and unsupported cases. Populate only when worthwhile and when the combined optional allocations fit `MaximumCacheKiB`. The machine's RAM capacity alone is no reason to build a cache.

### Cache dependencies

Implement only the rows needed by enabled features. Keep caches owned by their catalogue. Never reuse an offset after its image is released. Discard dependent results before exposing changed settings.

| Change | Discard or rebuild |
|---|---|
| Catalogue replacement or unload | All references, bindings, prepared text, winners and results for that image |
| Active pack switch | Active query and selection state. Rebind to the new image. Inactive resident caches remain scoped to their own image. |
| Hardware or profile, including language and lane choices | Affected compatibility decisions, rankings, winners, filtered lists and plans |
| Display formatting or personal aliases | Affected display rows, search keys, alias-aware masks and query results. Rebuild alias references if necessary. |
| Query or search mode | Prior candidates and pagination unless the narrowing rules above prove reuse is safe |
| Mirror or destination | Relevant transfer resolution or destination only. Keep catalogue search data. |

### Optional Contains accelerator

Benchmark a plain sequential C search first. Only if Contains proves slow in ordinary use, try generating one unsigned 32-bit character-presence mask per title. Form a query mask once. Skip the candidate only if `(title_mask & query_mask) != query_mask`. Confirm every survivor with a real substring comparison. Order, repetitions and punctuation cannot be inferred from these bits.

Use identical mapping for keys and queries. The model assigns 26 bits to letters and shares six more among digits using digit value modulo six. A tiny lookup table avoids runtime division. Ignore unmapped characters in the mask only, keeping them in the final comparison. Include every searchable alias in the group mask or test aliases separately. A zero query mask must admit all titles. Prove that the accelerated version never loses a match.

| Candidate for 2,904 titles | Extra RAM | Trade-off |
|---|---:|---|
| Masks only | 11.34 KiB | Still traverse variable-length headers |
| Masks and 32-bit byte offsets | 22.69 KiB | Skip rejected titles without touching their text or header |
| Masks and 16-bit word offsets | 17.02 KiB | Only for even record starts up to 131,070 bytes relative to the section. Widen before overflow. |

Treat masks as an experiment behind `MaximumCacheKiB`. Scanning 2,904 masks still reads about 11.34 KiB per full pass. Compare end-to-end response including setup and redraw, especially for short queries. Try direct 32-bit offsets first and count a shared offset table only once. Defer narrow offsets unless the saving solves a demonstrated memory problem. On allocation failure or a zero cache budget use the plain resident scan.

### Hardware requirements resolution (planned for V2 selection)

When implementing variant selection, use one internal function to resolve
the hardware requirements of a single archive. V2 shall read only the
resident catalogue and its embedded definitions. Reuse the existing
extraction logic and caller-owned temporary storage where possible.

Preserve unknown versus explicit zero values, evidence strength, conflicts
and the distinction between Chip, Fast, general expansion and total memory.
An unspecified memory type remains unspecified. Keep the target machine,
eligibility checks, user preferences and ranking outside the resolver.

A future resolver may supplement the same result with verified archive
metadata. Preserve access to the exact archive name, byte length, pack
and CRC availability and value. Catalogue ordinals are local to one image.

Keep the V2 binary format and search loop unchanged. Require no extra
catalogue pass, per-variant resident allocation, external file or network
access. Defer supplementary data generation, storage, loading and merging.
See [variant selection research](VARIANT_SELECTION.md).

### Compatibility and ranking

**Profile binding.** Resolve human-readable choices once against embedded definitions. Precompute integer preference tables. Reject unknown tokens with context. Apply exclusions and positive preferences using the same typed values. Provide a trace showing reasons, preference ranks, fallback use and winning archive per group.

Bind platform, base-hardware and arcade filters independently of runtime compatibility. A user can request all arcade releases compatible with an A600, for example. Show uncertain compatibility explicitly. A change to platform filters invalidates affected result lists and any cached selection made under those filters. Preserve original platform labels and exact archive names in explanations.

1. Apply verified requirements to each archive, including singletons. Reject confirmed incompatibility. Explain unknowns and conflicts, keeping uncertain candidates eligible by default. Reserve strict confidence for diagnostics.
2. Apply collection restrictions, then rank survivors using the ordered rules below. Prefer confirmed candidates within the eligible set. Explain groups with no eligible archive.
3. Use requested or standard edition and newest applicable numeric version in the configured order. Compare v1.10 after v1.9. Break remaining ties by smaller download, exact archive name and stable identity. Input order must never decide.
4. Default to one winner per group. Preserve optional multiple selections for shared collections. Commas express ranked alternatives within a lane. A slash requests separate lanes. Combining `AGA/ECS,OCS` with `En/De` produces four combinations. Suppress duplicate archive output and report overlapping choices.
5. Return an owned plan with pack, group, exact archive name, exact byte count, CRC32 and availability, reason and destination. It must survive catalogue release. Preview and selection perform no download, extraction or removal.

For the A640 A600, permit suitable OCS/ECS and 68040 builds. Exclude verified AGA or 68060 requirements even when RTG is available. Test a PAL preference, explicit multilingual masks, insufficient Chip RAM despite plentiful Fast RAM and uncertain CPU tags.

#### Ordered preferences and resident filtering (planned)

These rules are settled for V2 selection. The profile below illustrates
one lane. The browser does not yet accept these settings.

    MaximumRAM=4 MiB
    Video=PAL,Any
    Chipset=AGA,ECS,Any
    Language=Fr,De,En
    Memory=Automatic
    ExcludeMemoryLabelsAboveRAM=Yes
    Priority=Language,Video,Chipset,Memory,Edition,Version

**Interpretation.** Preserve the original facts. For selection assume
English only when language is absent and PAL only when video is absent.
Show each assumption in the explanation. Explicit tags take precedence.
Keep conflicting evidence visible for review. Do not apply missing-tag
defaults to conflicts. No equivalent default exists for RAM or chipset.

**Eligibility.** Apply all checks to one archive at a time. Check confirmed
CPU, chipset, Chip, Fast, general expansion and total requirements against
the target machine. Track other RAM separately. Fast cannot make up a
Chip shortfall. Expansion need not be Fast. A CPU hint or ambiguous pool
label is insufficient to establish a requirement. Do not infer hardware
from platform or archive size.

Apply language, video, edition and platform restrictions before ranking.
Allow explicit exclusions such as CD32 or CDTV. For multilingual releases
use the first allowed matching language once. A trailing Any admits other
allowed languages. PAL-only accepts assumed PAL and excludes NTSC.
PAL,Any prefers explicit or assumed PAL over NTSC when earlier ranks tie.

**Memory ceiling.** By default exclude unambiguous numeric memory labels
strictly above the configured total RAM limit. Report this separately as a
label exclusion. Confirmed requirements take precedence over contrary
guesses. Allow disabling this heuristic independently. A bare number
does not identify a pool. Equality, an absent label and LowMem provide
no guarantee of fit. Preserve suspect labels such as Intact 15MB for review.

**Ranking.** Within a confidence tier use the category order above by
default. Users may reorder categories. Compare preferences in order and
stop at the first difference. Prefer standard editions unless requested
otherwise. For equal video and confidence, French ECS beats German AGA
under the example profile. Chipset-first reverses the choice on suitable
hardware. A verified 8 MiB requirement excludes either build on 4 MiB.

**Memory preference.** Compare memory alternatives only within equivalent
sets sharing version, language options, platform, media, edition, chipset,
video and other non-memory features. Resolve the memory choice within
each set before comparing representatives. This avoids order-dependent
pairwise comparisons and prevents a memory label from changing language
or promoting an older version. Retain all alternatives for inspection.

| Mode | Choice among comparable eligible variants |
|---|---|
| Automatic (default) | On 1 or 2 MiB without Fast favour reduced builds. On expanded machines favour regular or known suitable full-featured builds. |
| Prefer Low Memory | Favour LowMem or the smaller of comparable numeric alternatives. |
| Prefer Standard | Favour the ordinary installation when identifiable. |
| Prefer Expanded | Favour a known suitable enhanced build. Greater demand alone conveys no advantage. |
| Ignore | Skip memory ranking and optional numeric label exclusions. Always enforce confirmed requirements. |

When the evidence cannot distinguish builds, leave memory tied. Do not
assume a numeric label always means a larger or smaller installation than
an untagged sibling. Where only verified installer information could
resolve the choice, V2 must leave it uncertain. Explain the selected
archive, rejected variants and assumptions on request. Allow a manual
choice among eligible alternatives and explain omissions in preview.

**Resident search.** At pack load or profile change, optionally cache a
winning variant per title per lane. Set a title's eligibility bit only if
at least one lane has an eligible variant. Intersect this bitmap with
search candidates before counting and paging, retaining catalogue order.
For an empty query browse all eligible titles. Retain the original
spelling checks for approximate index hits. Keep ranking out of the
keystroke path when the cache is available.

For Games, 2,904 titles take 363 bytes for eligibility and 5,808 bytes
for one lane of 16-bit winner ordinals with a reserved no-winner value.
Six optional variant bitmaps (five predicates and their intersection)
over 3,973 archives add 2,982 bytes. The resulting 9,153 bytes is a
payload estimate excluding bookkeeping. Use wider ordinals or uncached
selection if the sentinel would overlap a valid ordinal. Keep all
profile data session-local and the catalogue format unchanged.

On profile changes invalidate affected winners, filtered counts, pages,
continuations, edit history and plans. Reuse profile-independent title
indexes. Publish only complete cache generations. With zero budget or
allocation failure, evaluate the same rules from resident records.

**Acceptance checks.** Compare cached and uncached winners, explanations,
counts and ordered pages. Test both priority orders, multilingual and
untagged releases, a title with no single qualifying variant, and a
profile change during paging. Check Flashback LowMem language pairs,
Worms platform separation, Tennis Cup language pairs, Soccer Kid Chip
limits and Worms Directors Cut 8MB/12MB label exclusions on 4 MiB.
Verify Ignore retains hard limits and shuffled input preserves winners.
Measure setup, profile changes and edits
separately on the 68000 before quoting filtered search timings.

## 9. Publishing, updates and installed games

### Optional Pi 5 and website

The proposed unattended process checks configured DAT sources daily, compares releases, downloads changed inputs, builds via the shared engine, runs verification and publishes validated files before updating a small manifest. Record failures without replacing the last good release. This is a deployment design, not an active schedule.

Include pack ID, release, DAT revision, format and definitions revisions, file size, integrity value and download location in the manifest. Skip unchanged downloads. Allow manual offline copies and locally rebuilt catalogues. Keep service addresses configurable so changing provider requires no recompile.

Publish the same binary that the Amiga can build locally. An optional LHA wrapper may reduce transfer size. Unpack it once into a candidate before validation. No runtime decompressor for whole catalogues is required. Keep the manifest's file integrity value separate from individual game CRC32 values. Establish publisher authenticity separately if required. Keep mirrors, install paths, pins, user profiles and machine-specific rankings local.

### Safe replacement and future deltas

1. Prefer a clean rebuild or full catalogue download initially. Compare exact names, sizes and content identifiers to detect additions, deletions, renames and same-name corrections.
2. Write a sibling candidate on the destination volume. Close, reopen and verify it. Preserve the previous valid file during the switch and through the next successful load. If rename replacement is unavailable, use a recoverable backup sequence. At startup validate candidates and restore a known-good file after interruption.
3. Add patches only if measured savings justify complexity. Require an exact base release and compatible schema, token IDs, dictionaries, parser and applicable overrides. Otherwise request a full file or rebuild locally.
4. Express additions, replacements and deletions as complete logical groups. Regenerate each sorted section, all references, indexes and the catalogue integrity value in a new file. Compare with a clean rebuild. Never append out-of-order variants or patch variable-length records in place.

**Local state.** Maintain installed archive identity, chosen variant, pin, profile, path and available update status outside the catalogue. Preserve save data and local choices through refreshes. Flag a removed or renamed item for review. No catalogue deletion authorises removal of an installation.

### Source documentation and maintainability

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

## 10. Performance and verification

### Requirements and provisional targets

| Measure | Requirement or target |
|---|---|
| Minimum platform | **Required** · 68000, 2 MB installed RAM, no Fast RAM requirement |
| Active-pack catalogue I/O after load | **Required** · zero disk reads, seeks or file reopens during normal queries |
| Search loop | **Required** · zero dynamic allocations |
| Complete Games catalogue | Plan around 160–190 KiB. Review the breakdown around 200 KiB. No hard file-size ceiling. |
| Essential reader working data beyond the image | Aim below 24 KiB. Report optional accelerators separately. |
| Total essential reader data for Games | Aim below 220 KiB including the image. Report the actual peak. |
| Native importer | Aim below 256 KiB peak working memory. Record scratch disk and validation peaks separately. |

### Timing goals for comparison

| Operation | 7 MHz 68000, 2 MB | 68030 with 64 MB Fast RAM |
|---|---:|---:|
| Ordinary Games open and validation on IDE/CF | 2 s | 500 ms |
| Resident prefix search, excluding redraw | 10 ms | 3 ms |
| Full resident Contains search, preferred | 200 ms | 50 ms |
| Contains threshold for investigating delays | 500 ms | 100 ms |
| Cached page navigation including redraw | 100 ms | 30 ms |
| Complete native Games import, preferred | 60 s | 15 s |
| Import threshold for investigating delays | 120 s | 30 s |
| Normal cancellation response | 250 ms | 100 ms |

These are starting points for investigation. A missed timing or size goal alone does not block release. For example, keep a 14 ms C lookup if redraw dominates and a faster implementation adds substantial maintenance work. Conversely, a few extra KiB for a simpler index can be an excellent trade. Measure ordinary open separately from first installation, optional cache preparation and full verification. Record storage stalls and the longest UI pause alongside averages.

Memory targets exclude executable and GUI costs. Report code, stack, heap, application data, allocation overhead, optional caches, display and total peak Chip and Fast usage separately. Record the largest available block and memory left for other programs. Check real launch behaviour. Never drop information or truncate results to meet a target.

### Reference data and search model

The [five reference DATs](https://github.com/Kwezza/whdload-parser-lab/tree/e415c9ebea59a7aa49f7c3f0f4ee2cf3da505c6a/assets_raw/Dats) were examined during the design review. The Games file dated 17 April 2026 contains 3,973 archives, 2,904 distinct raw titles, 2,235 singletons and up to 12 variants per group. The longest key was 49 bytes. These are fixture observations, never format limits.

| Raw prefix | Titles in range | Modelled directory bytes |
|---|---:|---:|
| All | 2,904 | 55,064 |
| L | 113 | 2,282 |
| Lo | 24 | 452 |
| Lot | 5 | 120 |
| Lotu | 3 | 36 |
| Lotus | 3 | 36 |

The model used 36,232 raw key bytes, 2,904 six-byte headers and 1,408 padding bytes. The draft 1.1 index used 269 × 6 + 4 = 1,618 bytes. The proposed split arrays add two alignment bytes for this fixture. Display aliases, other sections and allocator overhead are additional. The two-character lookup for `Lotus` starts with the 24 entries in `Lo`. Only the three matching rows total 36 bytes. The largest two-byte Games range, `BA`, contained 62 titles in 1,190 modelled bytes.

The prototype compared all 22,098 distinct non-empty raw prefixes with a complete scan without finding a mismatch. Reproduce this with production code and separately verify missing queries, aliases, normalisation and Contains. The [Lotus fixture](https://github.com/Kwezza/whdload-parser-lab/blob/e415c9ebea59a7aa49f7c3f0f4ee2cf3da505c6a/assets_raw/Dats/Game%282026-04-17%29.dat#L2178-L2182) should produce one exact raw group and three prefix groups (`Lotus`, `Lotus2`, `Lotus3`) with five archives before selection. For folded raw keys, `Soccer` gives 3 prefix and 51 interior-or-prefix matches, `Ball` gives 4 and 66, `Man` gives 17 and 108, and `The` gives 6 and 170.

Test the four case-only pairs `BlastaBall` / `Blastaball`, `Deathbringer` / `DeathBringer`, `Dragonflight` / `DragonFlight` and `Spellbound` / `SpellBound`. Folding reduces 2,904 spellings to 2,900 comparison keys. Return both identities until explicit grouping rules say otherwise.

### Contains model from the peer review

| Query | Candidates remaining after mask | Actual substring matches |
|---|---:|---:|
| L | 1,332 | 1,332 |
| Lo | 856 | 144 |
| Lotus | 146 | 3 |
| Soccer | 286 | 51 |
| Ball | 333 | 66 |
| Man | 469 | 108 |
| The | 475 | 170 |
| Kick Off | 39 | 11 |
| Maniac Mansion | 100 | 1 |
| aa | 1,934 | 8 |

These are host-side counts from 2,904 raw Games titles under the exploratory alphanumeric normalisation. Repeat with the revised punctuation and alias rules. The mask rejects about 95% of titles for Contains `Lotus` but still inspects 2,904 masks. The prefix index already limits Starts with `Lotus` to 24 raw candidates. Do not add a mask pass to that path without evidence. Counts alone establish no speedup.

### Import model

| Pack | Archives | Populated prefixes | Largest range in archives | Prefix decreases |
|---|---:|---:|---:|---:|
| Games | 3,973 | 269 | 86 | 0 |
| Demos | 904 | 174 | 82 | 0 |
| Magazines | 104 | 18 | 21 | 0 |
| Games Beta & Unofficial | 128 | 77 | 5 | 0 |
| Demos Beta & Unofficial | 12 | 11 | 2 | 0 |

With the review's first-token rule, sorting each range independently reproduced full archive ordering for all five samples. Games still contained 170 adjacent raw-title ordering discrepancies. Recheck the ordering proof on every import using the final rules, including the one-character `S` demo and versionless beta names.

The original largest-range estimate of 6,181 bytes included all three source checksums. With one length byte per filename, exact size and CRC32 only, the equivalent payload is 6,181 − (86 × 36) = **3,085 bytes**. This excludes descriptors, sorting workspace, XML buffers and parsed metadata. Size actual allocations from pass 1.

### Size evidence and benchmarking

The old Games TLV occupied 261,591 bytes. Earlier experiments reported 188.6 KiB versus 185.7 KiB for 32 versus 128 suffixes, about 19.8 KiB potential savings from 107 version strings, and a grouped prototype of 129.2 KiB. Those experiments used different layouts. Never add their savings or assume the new complete format will match them. Measure section sizes and peak allocations using the finished writer.

### Revised Games size model

The exploratory filename encoder retained 3,973 exact names in its round-trip check. It removed the exact group prefix and separated version spelling, then tried a small 32-entry suffix dictionary with literal fallback. The raw suffixes totalled 55,736 bytes. Reproduce this result with the actual writer before using it as a budget.

| Component | Modelled bytes |
|---|---:|
| Title directory | 55,064 |
| Split prefix arrays including internal padding | 1,620 |
| 3,973 variant cores at 12 bytes | 47,676 |
| Exact size and CRC32 at 8 bytes per archive | 31,784 |
| Encoded suffix data | 16,970 |
| One length byte per suffix in this model | 3,973 |
| Dictionary payloads and lengths | 880 |
| **Illustrative subtotal** | **157,967 bytes (154.26 KiB)** |

This excludes file headers, remaining alignment, supplementary metadata, extended lengths, dictionary access tables, embedded definitions, display exceptions and aliases. It excludes optional runtime caches. Compare the finished file and peak resident cost separately. The 10-byte core would save 7,946 bytes. Do not assume the smaller core wins once extension costs are counted.

### Effect of alignment and title headers

In the exploratory Games model, 1,381 of the 3,973 archive records had odd byte lengths. Adding one pad byte to each costs **1,381 bytes (1.35 KiB)**. This counts the simple archive records before supplementary blocks. Recalculate padding from the final writer. The number of misaligned starts without padding depends on record order.

| Candidate using the same model | Subtotal before remaining metadata |
|---|---:|
| Six-byte title header, archive padding included | 159,348 bytes (155.61 KiB) |
| Eight-byte title header, archive padding included | 165,156 bytes (161.29 KiB) |

The estimated major blocks for the second layout include 60,872 bytes of titles, 47,676 bytes of variant cores and 54,108 bytes of padded archive data. These sizes explain why separate allocations may help a fragmented system. Test actual complete sections, including metadata, before drawing conclusions. Optional runtime tables are additional.

### Amiga benchmark before the format freeze

Build a small standalone `WHDSearchBench` first, using the same C routines as the future reader wherever practical. Use the actual 2,904 Games titles and preserve repeatable fixture identifiers. Host runs establish correctness and counts. **Decide practical layouts and optimisations on real or accurately emulated Amiga systems.** Test a stock-speed 68000 with 2 MB and an expanded 68030 with 64 MB Fast RAM. When either profile is missing, record the gap and leave affected choices provisional.

1. Establish the simple resident C baseline and an independent full-scan reference. Check results, order, exclusions and exact recovered names before comparing speed.
2. First measure opening, plain Contains, prefix navigation, scrolling and selection without caches. Compare complete section allocations with one block under memory pressure. Check the six- and eight-byte title headers for clarity and cost. Choose the simplest satisfactory layout. If timings or usability reveal a problem, vary one factor at a time, such as prepared search keys, direct offsets, character masks, prefix array layout or variant core width. Do not build every combination.
3. Time file reads, ordinary validation, optional cache construction, first query, repeated queries, full result enumeration, selection and redraw separately. Include one-character, common, rare, absent, repeated-character and punctuation queries plus typing and backspacing. Batch quick operations beyond the timer resolution. Consume results in a checked running total so the compiler cannot remove work.
4. Profile native import phases and peak memory. Compare exhaustive and first-token phrase recognition, range sort and forced merge. Check that cancellation remains responsive. Time CRC32 over the same buffer using the [existing table-driven C implementation](https://github.com/Kwezza/whdload-parser-lab/blob/08cfc62daca0d70df29c1da82140c6d3a19f8052/src/whdtlv/utils/crc32.c) first. Only prototype assembly search or CRC32 if profiling shows a material user-visible delay. Verify CRC results including chunked input.
5. Record CPU and clock, OS, Chip and Fast RAM, screen mode, storage, compiler and flags, fixture revision, cache policy and result counts. For emulators record version, CPU timing, JIT, memory and disk settings. Use cycle-exact 68000 operation where available. Flag uncalibrated accelerator or disk timings as provisional. Include repeated trials, median, worst pause and memory use.
6. Record each decision in the revision history with the simpler comparison, bytes spent or saved, effect on observed use, maintenance cost and supporting run. If the difference is negligible, prefer the simpler path. A layout that helps the common expanded configuration must remain functional on the minimum machine.

Log bytes examined, title and variant counts, allocations, file opens, reads and seeks. Test with optional caches both off and on.

### Acceptance matrix

| Area | Required evidence |
|---|---|
| Unified memory API | Check every project-owned allocation uses the memory API. Test alignment, zero sizes, overflow, calloc, portable strdup and realloc growth, shrinkage, movement and failure. Reject simultaneous MEMDEBUG and MEMPROFILE flags and isolate build directories by platform and mode. |
| Memory diagnostics | Run positive and intentional negative debug tests for leaks, both guards, unknown pointers and detectable double frees without dereferencing freed memory. Compare live allocation identities at checkpoints. Sweep single and persistent allocation failures and requested-byte budgets through representative operations; verify cleanup, rollback and useful diagnostics. |
| Release and profiling | Inspect release symbols or link maps and compare a direct allocator test to prove tracking code, metadata and diagnostic strings are absent. Measure release performance separately. Report profile requested bytes and bookkeeping overhead separately from stack, runtime and OS resources. |
| Ownership and stress | Once search and profile modules exist, exercise 10,000 repeated searches and 1,000 profile changes on the host. Verify no unintended growth, cancellation returns to its documented baseline, catalogue closure releases owned resources and shutdown leaves no project allocations. |
| Maintainability | Review traditional C block comments for file purpose, algorithm stages, inputs, errors, ownership and pointer lifetime. Keep the reason for behaviour corrections beside the code and include regression cases. Preserve accurate attribution and licences. |
| Independence | Disconnect networking. Build each pack on Amiga from local DATs and definitions. Open prebuilt files without CSVs. Repeat with a changed source path. |
| Reproducibility | Compare native and host builds with fixed inputs, revisions and dictionary settings. Compare decoded results across different compression modes. Build packs separately and in shuffled batches. |
| Names | Round-trip every archive across all five packs, preserving XML-decoded ampersands, case, extension and identity. Run Appendix A and title audits. |
| Reader | Test aligned archives after odd suffixes, nested extension offsets, dictionary tables, invalid padding and bounds. Exercise ordinary and extended values at 254/255 for the escape prototype and 65,535/65,536 for the word prototype. Test zero versus missing CRC32, unsupported versions and a closed file before the first query. |
| Memory and I/O | On a 2 MB machine without Fast RAM, record free space and largest available block under Workbench pressure. Force a case where one image fails but individual sections fit. Confirm identical search and selection after section loading. Also force a required section to fail, verify clean rollback, retry and diagnostics. Repeat load/unload and disable file access after opening. Assert zero catalogue I/O and zero search-loop allocations. |
| Import peak | Log allocations and releases by phase for all five DATs. Check normal and forced merge, cancellation and the transition to production verification. Record overlap with still-live workspace. |
| Hosted and local equivalence | Open a prebuilt catalogue with missing and deliberately conflicting local CSVs. Verify identical facts and winners. Change profile, aliases, mirrors and pack separately. Compare with fresh uncached results and check for stale references. |
| Import | Compare range sort, forced external merge and host sort byte for byte. Test an out-of-order prefix, oversized range, changed source, empty input, last group, one-character keys and literal fallback. |
| Search | Compare all modes with a simple full-scan oracle. Test incremental typing, backspace, empty and absent queries, aliases crossing prefix boundaries, final range, stale caches, large result sets and pagination. If masks are tested, prove zero false negatives on searchable aliases, punctuation, repeated letters and cache allocation failure. If narrow offsets are tested, check the first unrepresentable start. |
| Selection | Compare cached and uncached winners, traces and exclusions. Test singleton failure, all rejected, ties, languages, lanes, unknowns and shuffled source order. Keep Breathless, OutRun Amiga Edition, Agony, Turrican and Emerald Mines as fixtures. |
| UI and recovery | Exercise quiet, redirected, interactive and GUI-like observers. Inject cancellation, disk full, failed source, wrong pack, wrong base, interrupted replacement and restart. Verify installed games remain intact. |
| Real or emulated Amigas | Include the 2 MB 68000 and 68030 with 64 MB Fast RAM. Where possible also test an A500+ with 8 MB Fast RAM, ECS A600 including A640 and AGA PiStorm A1200. Compare with host results and launch representative games after freeing reader resources. |

## 11. Delivery plan and open decisions

| Milestone | Deliverable and exit condition |
|---|---|
| 0. Repository and build foundation | Preserve baseline and v1.4, prepare v1.5, guidance, status and decisions. Then implement a minimal host and original-68000 build. Repository and documentation preparation alone does not establish a working build. |
| 1A–B. Memory foundation | Implement the unified memory API before the importer. Run positive and negative self-tests in separate release, profiling and debug configurations, allocation-failure tests and proof that release tracking is absent. |
| 1C–E. Contracts and fixtures | Capture five reference DATs, expected names and selection cases. Add logging, job lifecycle, observer, progress and cancellation tests. Exercise a thin CLI and simulated GUI before implementing long operations. |
| 2. Settings and parser | Load pack definitions, separate chipset, media and platform, implement title protection, prescan, matching, typed corrections, reviewed ignores and audit reports. Run T01–T34 and inspect changed classifications. |
| 2a. Amiga prototype | Test the simplest working reader on both target profiles. Resolve header and allocation choices using section 10. Record any deferred feature without requiring an implementation of every optional experiment. |
| 3. Binary prototype | Document candidate byte layouts and golden fixtures. Build the uncompressed section writer and RAM-only reader. Prove files close after load and that every pack round-trips. Reject malformed input. |
| 4. Compact self-contained build | Add the two-character directory, exact sizes, CRC32, typed hardware data, definitions, aliases, version and 32-entry suffix dictionaries. Measure each section. |
| 5. Native importer | Implement bounded passes, verified prefix sorting, fallback merge, observer, safe activation and recovery. Demonstrate an offline 2 MB build and record memory use. |
| 6. Runtime and selector | Complete all search modes, optional caches, profile binding, ranking, explanations and owned download plans. Compare with the reference scan and test memory pressure. |
| 7. Release validation | Repeat tests on real or accurately emulated Amigas using the complete importer and reader. Record trade-offs, verify cancellation and cleanup, package definitions and document recovery. |
| 8. Extensions | Workbench front end, optional Pi publishing, installed-state reconciliation and measured evaluation of group patches. |

**Before freezing binary format version 1**, require the Amiga test results and rationale for the chosen allocation, alignment, title, search and variant layouts. Verify that the complete writer and reader preserve all facts. Settle final widths, extended counts, encoding and alias rules, grouping exceptions, dictionary contents, catalogue integrity coverage, resource ceilings, profile defaults, CLI return codes and GUI latency. Decide whether Workbench links the importer or starts a worker. The baseline, resident-only reader and archive CRC32 policy are settled in this revision. Document missed advisory goals without making them automatic blockers.

## 12. Decisions and rejected alternatives

**Guidance for maintainers and AI agents.** Read the [revision history](#revision-history) before proposing a redesign. Maintain the baseline, offline build and resident runtime. Do not treat review suggestions or modelled timings as final decisions. Revisit a rejected option only when requirements change or reproducible Amiga evidence warrants reconsideration. Record what changed and why, which tests were run and what remains provisional.

### Rejected for this design

| ID | Alternative considered | Reason and chosen approach |
|---|---|---|
| D01 | Stream the active database from disk, including as an automatic fallback | File positions, block boundaries, disk caches, latency and two reader paths complicate testing. Load the whole selected pack once. If it cannot fit, report the memory shortfall. Source DAT streaming and import scratch files remain valid. |
| D02 | Optimise for an unexpanded 512 KiB A500 or assume 2 MB free | The target is a 68000 Amiga with 2 MB installed. Workbench and other software consume RAM. Test actual allocation and handle failure. |
| D03 | Several mandatory runtime memory modes, fixed Fast RAM allocation or CPU-based feature gates | One resident implementation is simpler. Use the best available memory and optional caches. A 68000 may have ample Fast RAM. |
| D04 | Expand every record into native structures or sort the entire catalogue on opening | Duplicates data, adds allocation overhead and risks alignment and portability faults. Traverse the compact sorted sections directly. |
| D05 | Interleave each title with all its variant and archive bytes | Title-only scans would cross large unrelated records. Put titles together and keep each group's variants contiguous elsewhere. |
| D06 | Single-letter index as the only accelerator, or apply the raw index to Contains | The small two-byte directory narrows `L` from 113 to 24 `Lo` candidates. Interior and exceptional display matches need a full in-memory scan or alias coverage. |
| D07 | Always store CRC32, MD5 and SHA-1 or publish separate digest editions | The current workflow uses CRC32. MD5 and SHA-1 add 143,028 bytes across 3,973 archives and extra verification work. Use the same CRC32-only schema everywhere. |
| D08 | Keep rounded KiB archive sizes | Exact bytes occupy the same four bytes and allow precise verification. Convert to KiB only for display. |
| D09 | Whole-image runtime compression, general-purpose LZ, Huffman coding, recursive dictionaries, front-compressed titles or pervasive bit-packed integers | They add decoding work or hinder independent access. Keep directly searchable titles, explicit widths, masks, version references, bounded suffixes and literals. Transfer-only LHA is permitted. |
| D10 | Train dictionaries per build or enlarge the default to 128 entries | A previous comparison saved only about 2.9 KiB. The predefined 32-entry approach keeps the builder small and reproducible. Reconsider only with measured end-to-end benefit. |
| D11 | Require a full in-memory XML tree, unconditional full disk sort or an XML seek per archive | Native builds must remain bounded. Prove prefix ordering, sort small ranges and use an external merge only when necessary. |
| D12 | Merge case-folded keys automatically, or rebuild every display string on every keystroke | Case collisions can hide separate games. Preserve identities, compile sparse aliases and format visible rows. |
| D13 | CPU-specific files, a mandatory PC or hosted service, or migration of the unreleased TLV | All supported Amigas need the same offline build and reader contract. Hosting is optional. Regenerate from DATs. |
| D14 | Minimise bytes regardless of access cost | The catalogue is used in RAM. Spend modest space on alignment, direct access and simple traversal. Measure whole-program cost. |
| D15 | Strip every punctuation mark or default to exact title equality | Removing plus and ampersand creates real collisions. Preserve significant punctuation and default to prefix navigation so Lotus finds the sequels. |
| D16 | Require full CRC32 at every ordinary open or a second mandatory additive checksum | Full verification belongs at build, installation or explicit request. Structural safety remains mandatory at open. A second weak checksum adds code without establishing authenticity. |
| D17 | Add assembly, special formats or complex fallback paths to meet a numerical goal | Targets prompt investigation. Require measured benefit on an Amiga and compare maintenance cost with a simpler option. |
| D18 | Treat size and datestamp as conclusive proof of unchanged input | Recheck structure and ordering as the second pass runs. Use a stable snapshot if stronger assurance is needed. |
| D19 | Require the whole catalogue to fit one contiguous allocation | A 2 MB system can have enough total free space but no suitable large block. Test independent major sections while keeping one resident query engine. |
| D20 | Maintain two permanent loader implementations by default | Two strategies increase failure and recovery cases. Compare them during development and retain the simplest design that passes fragmentation tests. |
| D21 | Pad every string or record to four bytes | Byte text can start anywhere. Enforce even numeric access and specify four-byte boundaries where useful. Extra blanket padding has no demonstrated benefit. |
| D22 | Use local CSVs to reinterpret an existing hosted pack | Changed IDs and meanings would silently change results. Bind to embedded definitions and apply local parser changes on explicit rebuild. |
| D23 | Precompute every possible cache on expanded machines | This adds startup work, stale-state risks and test combinations. Add a cache only for a demonstrated use and give it a clear owner. |
| D24 | Replace variable-length titles with fixed-width strings solely for direct indexing | The reference Lo range contains just 24 titles. A small optional offset array can supply direct access without padding all titles to a maximum length. |
| D25 | Add Arcadia, Cubo, CD32 or CDTV to the chipset list | These describe source systems. Mixing them with chipsets can reject playable versions or hide arcade releases. |
| D26 | Ignore Arcadia or classify every arcade package as Arcadia Systems | The tag carries useful provenance. Preserve the default mapping and use evidence-backed corrections for exceptions. |
| D27 | Delete ignored text from titles or filenames, or run suppression before real recognition | This can break exact recovery, hide new definitions and manufacture phrases. Account for residual metadata only. |
| D28 | Hard-code per-game corrections or build a generic rule language | A small pack-scoped table with exact matching covers the known examples. Add another typed operation only after a real need is demonstrated. |

### Deferred options

| Option | When to reconsider |
|---|---|
| Trigram or inverted substring index | If measured resident Contains searches miss the target after basic loop and cache improvements, compare speed with index size and import cost. |
| Hand-written assembly or a second 68020+ executable | Profile the 68000 C build first. Require a material improvement, identical results and continued baseline support. |
| Multiple resident packs and extensive result caches | Add incrementally once single-pack memory, ownership and invalidation tests pass. |
| Delta distribution and in-place changes | Evaluate complete-group deltas only after full downloads prove costly. Continue to rebuild into a verified sibling file. In-place changes remain excluded. |
| Second prefix index for aliases | Only if scanning the small exception list becomes measurable. First prove cross-prefix coverage and stable ordering. |
| 16-bit word offsets | Only if saving 5.67 KiB versus 32-bit title offsets solves an observed problem. Verify representable starts and avoid silent truncation. |
| Contains masks and per-profile winner tables | Only after comparing actual query or filtering delays with setup, memory, invalidation and redraw costs. Candidate counts alone do not establish latency. |
| Specialised 32-bit arithmetic or escape routines | Inspect compiler output first. The reference titles need no extended lengths or counts. Optimise only measured hotspots. |

## Revision history

### Draft 1.5 · 26 December 2026

| Change | Reason |
|---|---|
| Unified memory API before parser/importer development | Direct runtime calls would bypass diagnostics. One interface enables ownership, failure and leak tests from the first module. |
| Separate release, profiling and debug modes | A stock 7 MHz 68000 should pay no tracking cost; profiling and debug builds need different levels of evidence. |
| Allocation identity checkpoints, guards, failure injection and stress evidence | Equal byte totals can hide leaks. Negative tests prove the detectors work and failure sweeps exercise cleanup. |
| Traditional C documentation and ownership review | Future maintainers need the algorithm and reasons for corrections in the source, independent of chat history. |
| Memory-first delivery milestones and expanded acceptance matrix | Establish diagnostics before building components whose lifetime and cancellation paths need verification. |
| Preserve v1.4, Appendix A T01–T34, offline contract and provisional format choices | This revision adds engineering requirements without claiming implementation results or freezing the file format. |


### Draft 1.4 · 26 December 2026

| Change | Reason |
|---|---|
| Amend `Chipset.csv` and `Media.csv`, introduce `Platform.csv` | CD32 and CDTV were mixed with chipset or medium. Arcadia, Cubo and Up Scope need searchable provenance independent of WHDLoad compatibility. |
| Add `metadata_overrides.csv` | The Retroplay tag can be incomplete or misleading. Exact release guards correct Candy Puzzle and the tagged Up Scope release without touching other variants. |
| Add optional `ignore_tokens.csv` with no starter entries | Deliberate exclusions need a reason and must never silence legitimate metadata. No current example warrants automatic suppression. |
| Add frequency reporting and four-way token accounting | Distinguish recurring unknowns from one-off spellings and previously reviewed noise. Keep reports and parser rules outside the runtime image. |
| Extend Appendix A and decisions D25–D28 | Protect original titles, ensure offline reproducibility and test the exceptions. |

This is a specification revision. CSV examples are proposed build inputs. The original 22 parser tests remain intact. Twelve new cases describe expected behaviour for the implementation. The 68000, 2 MB and RAM-resident baseline is unchanged.

### Draft 1.3 · 25 December 2026

**Reason for this revision.** The second peer review highlighted alignment after variable data, fragmented memory and the risk of local definitions changing hosted results. The owner prioritised keeping a catalogue of 2,904 titles simple to implement and maintain. The next step is a small working Amiga prototype. No new Amiga timings are claimed here.

| Area | What changed since draft 1.2 | Why and decision |
|---|---|---|
| First implementation | One resident pack, prefix search, simple alias list and plain C Contains scan. | Establish useful behaviour before adding caches. Optional experiments are no longer a checklist. |
| Memory layout | Prototype separate major allocations first. Include a forced fragmentation test and a failed-section cleanup test. | A single free block may be smaller than the file. Choose one shipping strategy after testing. |
| Alignment | Specify boundaries inside archive records, extensions and dictionaries. Count archive padding. | An aligned section alone cannot ensure the next record is safe. About 1.35 KiB of modelled padding addresses this. |
| Title header | Compare the six-byte escaped layout with two ordinary 16-bit fields in an eight-byte header. | A simpler decoder may justify 5.67 KiB. Neither header has won yet. |
| Direct access | Prefer ordinary 32-bit byte offsets if a row table helps. | Avoid a narrow-offset limit and two code paths unless the memory saving matters. |
| Importer | Record live memory and overlap at each phase, including verification. | The 256 KiB aim is unproven. Release earlier workspace before attempting exotic compression or tighter limits. |
| Search | Merge the raw range with a small exception list, including aliases whose first two letters differ. | Preserve all matches and their order without a separate index. |
| Contains | Retain the scan as baseline and make mask testing conditional. | Even a high rejection rate leaves the entire mask scan. The model rejected about 84% for `The` but only 33% for `aa`. |
| Hosted packs | Clarify ownership of IDs, definitions and personal aliases. | Opening a downloaded catalogue must give consistent results even with conflicting local CSVs. |
| Expanded systems | Define cache dependencies and an optional single-lane winner table. | Allow useful acceleration without requiring every cache on a 64 MB machine. |

See [section 12](#12-decisions-and-rejected-alternatives) for decisions D19–D24 and the conditions for reopening deferred ideas. The 68000 and 2 MB baseline, offline importer, resident-only runtime, CRC32 archive policy and advisory performance goals remain in force.

### Draft 1.2 · 25 December 2026

This revision incorporates the peer review and the owner's priorities. The entries distinguish design decisions from experiments. **No new Amiga timings have been recorded for this revision.**

| Area | Change from draft 1.1 | Reason and status |
|---|---|---|
| Design goal | Favour a compact, easily traversed resident image. Add a 68030 with 64 MB Fast RAM to the principal test profiles. | Owner priority. Keep the 2 MB baseline while representing an expanded everyday system. |
| Search input | Default to Starts with, define exact syntax and preserve significant punctuation. | Adopted. Find sequels from a plain query without merging distinct editions. |
| Lookup layout | Try split prefix arrays, four-byte section alignment and safe native loads. | Prototype. Spend minimal padding to simplify access. Confirm on both CPU profiles. |
| Variants | Replace the unspecified core with a 12-byte candidate and separate exceptional data. | Prototype. Test whether predictable selection warrants 7.76 KiB over a 10-byte core. |
| Contains | Compare the simple scan with normalised strings and optional character masks. | Experiment. Strong candidate reduction for some terms, weak for others. No mandatory extra index. |
| Opening and CRC | Clarify full verification points and add an explicit verification command proposal. | Avoid routine startup overhead. Retain bounds checks. Test C before assembly. |
| Native build | Filter candidate phrases by first token and check source consistency during existing passes. | Reduce repeated work while preserving parser priority and changed-input handling. |
| Budgets | Replace 140–180 KiB with a 160–190 KiB planning range. Tighten the 50 ms prefix aspiration to 10 ms and add open, import and cancellation goals. | The fuller size model already reaches about 154 KiB before all metadata. Timing figures guide comparison only. |
| Delivery | Add milestone 2a, representative Amiga tests before layout decisions and a final complete-engine rerun. | Host counts and hand estimates cannot establish responsiveness. Simplicity can outweigh small timing gains. |

### Draft 1.1 · 25 December 2026

Established the 68000 and 2 MB baseline, a single resident reader, separate title directory, two-character prefix lookup, CRC32 with exact byte sizes and verified range sorting. Removed runtime disk streaming to avoid duplicate reader paths. Retained bounded source import and optional hosted catalogues.

### Draft 1.0 · 24 December 2026

Established the native offline rewrite, selection rules, parser contract, progress reporting, cancellation and safe replacement. The unreleased legacy format has no compatibility requirement.

## Evidence and scope

Consolidated from the 23 to 24 December rewrite discussion, the catalogue and title review, filename prescan design and the [repository selector review](https://github.com/Kwezza/whdload-parser-lab/blob/main/PROJECT_REVIEW_2026-12-23.md). The [reviewed repository revision](https://github.com/Kwezza/whdload-parser-lab/tree/e415c9ebea59a7aa49f7c3f0f4ee2cf3da505c6a) is a reference for existing behaviour. Existing filenames and function names are illustrative where the replacement API remains open. No implementation, publication or hardware benchmark is claimed by this specification.

Draft 1.1 incorporates the 25 December hardware and memory decisions. The [DAT parser](https://github.com/Kwezza/whdload-parser-lab/blob/08cfc62daca0d70df29c1da82140c6d3a19f8052/src/whdtlv/core/dat_parser_minimal.c#L391-L416) reads the original CRC32. The [existing archive writer](https://github.com/Kwezza/whdload-parser-lab/blob/08cfc62daca0d70df29c1da82140c6d3a19f8052/tools_src/dat_to_tlv_main.c#L532-L549) encodes rounded KiB and CRC32. Draft 1.1 changes the unit to bytes. Refer to the Exec [AllocMem](https://developer.amigaos3.net/autodocs/exec.library/AllocMem.html) and [AvailMem](https://developer.amigaos3.net/autodocs/exec.library/AvailMem.html) documentation for pool selection and diagnostic limitations. The search and sort models in section 10 are design evidence. Production performance remains to be measured.

## Appendix A

### Filename prescan and tag recognition

This appendix is the implementation detail for section 5. The old row numbers below identify source examples only. The rewrite does not require a legacy mapping or decoder.

### Parsing contract

1. **Preserve input.** Keep the exact DAT filename and pack type. Work on the basename. Remove only a recognised final archive extension. Preserve version dots, hyphens and original spelling.
2. **Tokenise once.** Split the stem on underscores. Record original index, byte offset and length. Compare using the same normalisation as the definitions. The proposed default folds ASCII case only. Flag empty components and treat them as barriers.
3. **Protect the title.** Reserve token zero before any lookup. A title alone is valid. Reject an empty title without promoting a later token. The current convention assumes one title component. If a pack requires underscores in titles, introduce an explicit pack rule to protect the entire title span before prescan. Preserve unexplained text for review.
4. **Prescan complete phrases.** Consider enabled multi-token rules for the current pack anywhere after the title, including before a version. A version is optional. Match only whole, originally contiguous, available tokens.
5. **Resolve overlaps.** Try descending token count across all fields, then ascending configured priority, then leftmost start. Skip any window touching unavailable tokens. If incompatible rules share a span and rank, block that span for review so shorter matches cannot reinterpret it. CSV row order must never choose a winner.
6. **Commit a match.** Validate all outputs together, record the rule and source span, then mark the span consumed. Continue for disjoint matches. Reject a record if storing the complete result fails. Never partially consume a credit.
7. **Run the standard scanner.** Apply enabled patterns and single-token dictionaries to available tokens only. Standalone contributors belong here. Use whole-token equality for names. AcidRain must never match Acid. Resolve competing classifications by explicit precedence and report unresolved ties.
8. **Validate and correct facts.** Keep distinct repeatable values and deduplicate identical facts while retaining all source occurrences. Withhold conflicting single-valued fields and report both candidates. Apply the scoped platform override once against unambiguous original facts as specified in section 6.
9. **Account for reviewed exclusions.** Apply ignore rules to eligible unconsumed metadata only. Preserve the reason, spelling and original indices. Report every remaining unknown or blocked span.
10. **Emit once.** Check the complete token accounting and emit validated facts in stable source order. Keep diagnostics separate from catalogue records.

A dictionary match in a metadata position is evidence under this convention. Audit ambiguous names against real archives and restrict dictionaries by pack.

### Example

`Elvira_v1.3_De_German_fix_by_Torti-the-Smurf_AGA.lha`

| Index | Original text | After prescan | Final interpretation |
|---|---|---|---|
| 0 | Elvira | Protected | Title Elvira |
| 1 | v1.3 | Available | Version v1.3 |
| 2 | De | Available | German language |
| 3 to 6 | German_fix_by_Torti-the-Smurf | Consumed together | Torti the Smurf, German fix, source rule 8 |
| 7 | AGA | Available | AGA chipset |

The remaining text would read `Elvira_v1.3_De_AGA` for debugging. Never reparse this reconstructed text. The language comes from De. A German fix alone cannot establish the game's language.

**Why adjacency matters**

In `Example_v1.0_German_Ross_fix_by_Earok.lha`, removing Ross could manufacture `German_fix_by_Earok`. The replacement must never recognise that invented phrase. Ross and Earok can still match independently where enabled. Preserve any unexplained words.

### Definitions

The reviewed [contributors.csv](https://github.com/Kwezza/whdload-parser-lab/blob/main/assets_raw/defs/contributors.csv) contains 13 rules. These proposed person keys illustrate how to combine aliases. Allocate final keys when compiling the new definitions.

| Source row | Filename key | Stage | Proposed person key and name | Modification or variant |
|---:|---|---|---|---|
| 1 | Ross | Single | 1 Ross | |
| 2 | German_fix_by_Viddi | Phrase | 2 Viddi | German fix |
| 3 | Lemon | Single | 3 Lemon | |
| 4 | Nomad | Single | 4 Nomad | |
| 5 | Acid | Single | 5 Acid | |
| 6 | MadElks | Single | 6 Mad Elks | |
| 7 | K-teto | Single | 7 K-teto | |
| 8 | German_fix_by_Torti-the-Smurf | Phrase | 8 Torti the Smurf | German fix |
| 9 | Hack_by_Earok | Phrase | 12 Earok | Hack |
| 10 | MarkusKaelin | Single | 10 Markus Kaelin | |
| 11 | German_fix_by_Earok | Phrase | 12 Earok | German fix |
| 12 | Earok | Single | 12 Earok | |
| 13 | Kernal_Version | Phrase | None | Variant only |

Preserve the spelling Kernal_Version. Retire its duplicate contributor definition once variant recognition is verified.

#### Logical data model

| Entity | Data to retain |
|---|---|
| Contributor | Stable person ID and display name |
| Modification | Stable type ID and description |
| Recognition rule | Rule ID, phrase, pack scope, priority, output references and optional source reference |
| Archive credit | Archive ID, person ID, optional modification ID, source rule and span |
| Diagnostic | Filename, pack, indices, raw text, reason and competing rules |

For `Game_Hack_by_Earok_German_fix_by_Viddi.lha`, keep two linked credits. Separate lists of people and modifications lose who did what. A bare name has an unspecified role. A variant produces no credit. Physical CSV layouts and TLV field numbers remain open.

#### Configuration checks

Retain field enablement, pack scope, source dictionary, priority and multiplicity. Route rules by token count. Replace physical removal with logical consumption. Ensure legacy extractors cannot emit the same credit twice.

Validate definitions in the shared native and hosted builder before use and before distribution. Reject empty keys, duplicate rule IDs, missing references, invalid outputs and incompatible equal-priority rules in overlapping scopes. Report duplicate normalised keys within and across dictionaries, contained phrases and partial overlaps. Require explicit precedence for intentional conflicts. Disjoint pack scopes may use different meanings.

### Implementation

```text
prepare validated rule caches and first-token candidate lists once per definition set
for each archive:
    split stem once and protect title
    mark candidate starts by first token without consuming any token
    for length in supported phrase lengths, longest first:
        for priority in ascending order for this length:
            for candidate start in original order at this length and priority:
                skip out-of-bounds windows and unavailable tokens
                look up exact span across eligible fields at this rank
                block unresolved ties and record candidate details
                commit a unique match and consume its original span
    classify remaining available tokens individually
    validate field cardinality and credit links, retaining conflict spans
    apply exact platform correction once against original facts
    classify reviewed ignores on eligible unconsumed spans only
    aggregate unresolved and ignored diagnostics and verify token accounting
    emit validated record and diagnostics
```

#### Amiga performance

- Use a bounded array of offset, length and state descriptors. Array position supplies the original index. Keep the source buffer alive throughout processing.
- Retain cached CSV dictionaries, precomputed lengths and minimum and maximum window limits. Skip unsupported lengths and windows longer than the remaining input.
- Prefer direct comparisons for short lists. If hashing helps, hash original spans with delimiter boundaries and verify exact equality after a hit. Compare inexpensive shift/add/XOR schemes with compiler output. Avoid repeated 32-bit multiplies, allocations, string reconstruction and compaction in the hot loop.
- Report filename, token or output overflow explicitly. Never truncate silently. Compare cached and fallback results on identical inputs.

### Regression tests

Use a fixture pack with the listed dictionaries enabled. Check expected output and absence of unintended matches. These tests have not been executed.

| ID | Archive or fixture | Required outcome |
|---|---|---|
| T01 | `Acid_v1.0_AGA.lha` | Title Acid, version and chipset, no credit |
| T02 | `Lemon_v1.0.lha` | Title Lemon, no credit. Repeat for Ross, Nomad, MadElks and Earok |
| T03 | `Game_v1.0_Acid.lha` | One Acid credit |
| T04 | `Acid_v1.0_Acid.lha` | Title Acid and one separate Acid credit |
| T05 | `Game_v1.0_Hack_by_Earok.lha` | Earok hack, no extra standalone Earok |
| T06 | `Game_German_fix_by_Earok_v1.0.lha` | German fix, version retained, no inferred language |
| T07 | `Game_v1.0_De_German_fix_by_Viddi.lha` | German language and Viddi fix independently |
| T08 | `Game_v1.0_Kernal_Version.lha` | Variant only |
| T09 | `Game_v1.0_Ross_Lemon.lha` | Two distinct credits |
| T10 | `Game_v1.0_UnknownThing.lha` | UnknownThing preserved at index 2 |
| T11 | `Acid.lha` | Valid title alone |
| T12 | Elvira example | Consume indices 3 to 6 only in prescan. AGA remains at 7 |
| T13 | Ross adjacency example | No invented German fix |
| T14 | `Game_AGA_De.lha` and `Game_De_AGA.lha` | Equivalent metadata |
| T15 | `Game_Hack_by_Earok_German_fix_by_Viddi.lha` | Correct contributor and role pairs |
| T16 | `Game_Ross_Ross_AcidRain.lha` | One Ross fact with two occurrences. No Acid credit |
| T17 | `Game_German__fix_by_Earok.lha` | Empty component reported. No phrase across gap |
| T18 | `_v1.0_AGA.lha` | Missing title error |
| T19 | Synthetic A_B and A_B_C in different fields | Longer rule wins even if shorter has earlier priority |
| T20 | Same phrase and priority with incompatible outputs | Reject definitions. At runtime block and report |
| T21 | `Game_hAcK_By_EAROK.lha` | Recognise under ASCII folding and preserve spelling |
| T22 | Inputs at and beyond configured limits | Accept valid boundary input. Reject excess without partial output |

### Platform and audit tests

Use the starter definitions in section 6. Ignore rules mentioned in these fixtures are test data only.

| ID | Fixture | Expected result |
|---|---|---|
| T23 | `Lotus_v1.1_CD32.lha` | Source platform CD32. The tag alone supplies no mandatory AGA or media requirement. |
| T24 | Synthetic `Game_v1.0_CDTV_CD.lha` | CDTV is the platform and CD is the medium. Neither is a chipset. |
| T25 | `Xenon_v0.2_Arcadia.lha` | Arcadia, A500 base, arcade yes. No cabinet requirement inferred. |
| T26 | `Classic&BabyArcadia_v1.1_1017.lha` | Protect the complete title. No Arcadia platform match from a substring. |
| T27 | `CandyPuzzle_v1.0_CD32.lha` | Correct CD32 to CuboCD32. Find by Cubo, arcade and CD32 family. Preserve exact filename. Test independently supplied AGA and 68020 requirements against a 68000 ECS profile. |
| T28 | Both reference Up Scope archives | Only `UpScope_v1.01_Arcadia.lha` receives the UpScope correction. The untagged variant remains unchanged. |
| T29 | Future Candy Puzzle release, different pack or missing expected tag | No correction. Report the stale or unmatched rule in the appropriate pack audit. |
| T30 | Overlapping corrections, unknown platform ID or blank reason | Reject invalid definitions before activation. CSV order cannot change the result. |
| T31 | Missing versus header-only ignore file | Identical classifications, unresolved counts and catalogue bytes with fixed build metadata. |
| T32 | Ignore `ExampleMarker` in Games only | Count an ignored metadata token in Games, an unresolved token in Demos and no suppression in a protected title. Round-trip the original names. |
| T33 | Ignore rule for a recognised tag or a phrase split by a consumed token | Recognition wins. Report a redundant rule. Never bridge the gap or hide a blocked ambiguity. |
| T34 | Two unknown case variants in one archive and one in another | One folded key, three occurrences and two affected archives. Repeated passes must not inflate totals. |

### Release checks

1. Freeze representative DATs and old definitions. Record pack types, versions and baseline results. Include Games and Games Beta & Unofficial and verify field enablement separately.
2. Validate migrated definitions and run all fixtures. Shuffle CSV rows and compare normalised outputs to detect hidden ordering dependencies.
3. Compare old and new records by original archive name. Count changed titles, credits, modifications, variants, unknowns, ambiguities and rejections. Inspect every title change and lost credit.
4. Verify queries for all Earok work, German fixes, hacks and unique contributors. Check source rows 9, 11 and 12 individually. Confirm ID 13 cannot create a person.
5. Confirm title exceptions, schema, migration mapping and storage limits against real data. Measure elapsed time, peak memory and lookup counts on the target Amiga before claiming performance gains.

**Acceptance condition**

Each non-empty token has exactly one outcome. It belongs to the protected title, recognised metadata (including phrases), a deliberately ignored span with a reason, or a reported unresolved item. No metadata match crosses a gap or reuses a token. Every credit traces back to an original input span and a validated definition. Platform corrections change only the resolved fact and leave the source span and exact filename intact.
