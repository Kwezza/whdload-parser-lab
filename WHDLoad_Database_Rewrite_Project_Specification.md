# WHDFetch | WHDLoad database rewrite
## Project specification

**Draft 1.0 · 24 December 2026 · Amiga WHDLoad database creation**

**Decision record.** The previous catalogue was never released. The replacement may discard its TLV layout, IDs, internal APIs and configuration syntax. Rebuild from source DATs. Do not spend development time on a legacy decoder, hash fallback or migration tool. This decision applies to the database project. It does not authorise unrelated changes to released software or deletion of user data.

**Success means** an Amiga user can point the importer at a local Retroplay DAT, watch a cancellable build, open the result offline, search readable titles, select appropriate variants for their machine and recover the exact archive names for download. The same user can choose a prebuilt catalogue for convenience. If the Pi 5 and website permanently disappear, the local path still works.

This is the umbrella specification. Sections 1 to 11 define the system. Appendix A contains the detailed filename contract and tests. Required outcomes are expressed as requirements. Names, APIs, thresholds, scores and physical layouts labelled proposed are starting points for implementation and measurement.

### Contents

1. [Scope and architecture](#1-scope-and-architecture)
2. [Settings, packs and sources](#2-settings-packs-and-sources)
3. [Native and hosted import](#3-native-and-hosted-import)
4. [Progress, responsiveness and cancellation](#4-progress-responsiveness-and-cancellation)
5. [Names, parsing and title presentation](#5-names-parsing-and-title-presentation)
6. [Definitions and typed metadata](#6-definitions-and-typed-metadata)
7. [Catalogue layout and compression](#7-catalogue-layout-and-compression)
8. [Search, profiles and selection](#8-search-profiles-and-selection)
9. [Publishing, updates and installed games](#9-publishing-updates-and-installed-games)
10. [Performance and verification](#10-performance-and-verification)
11. [Delivery plan and open decisions](#11-delivery-plan-and-open-decisions)
12. [Appendix A](#appendix-a) · [Evidence and scope](#evidence-and-scope)

## 1. Scope and architecture

Build one portable C engine with separate import and runtime modules. A normal catalogue reader must be usable without linking the XML importer, CSV compiler, network client or GUI. Share the format, typed decoders, comparison rules, verification routines and operation reporting across all clients. Keep platform file, clock, network and event handling behind small adapters.

| Component | Responsibility | Boundary |
|---|---|---|
| Settings and source resolver | Resolve packs, providers, local paths and overrides | Returns an input description independent of UI |
| Import library | Read DAT, compile definitions, classify names, group, encode, validate | Accepts local input without a network connection |
| Catalogue reader | Verify and iterate groups, seek prefixes, decode selected names | No external definition files required |
| Selector | Bind profiles, check compatibility, rank candidates and explain choices | Same rules for CLI, Workbench and reports |
| Transfer and installation | Resolve exact archive, verify, extract if requested, update local state | Never infer a URL from a prettified title |
| WHDFetchImport (proposed) | Small standalone Amiga CLI for local builds and audit runs | Owns arguments, console rendering and return codes |
| Workbench client | Drive the same operation from an event loop | Owns gadgets, messages and user interaction |
| Pi 5 or desktop client | Repeatable builds, audits and optional publication | Uses the same engine and on-disk contract |

**Packaging.** Ship the native importer and all required editable definitions alongside the runtime as independently usable components. Installing only the reader is a valid space-saving choice. Installing the importer must never require a remote build service. A future GUI can link the importer module or communicate with a worker using structured events. Never scrape CLI text to recover progress.

**First release boundary.** Build, verify, browse, select and produce an exact archive plan locally. Provide the progress and cancellation interfaces from the first importer milestone. A finished GUI, automated publishing, delta patches and full installation management can follow independently. Design their interfaces now.

## 2. Settings, packs and sources

Replace the mixed responsibilities of the existing prefs.ini and pack_types.ini with four logical areas. The proposed filenames are editable text, with one shared loader and validator for all clients.

| Proposed file | Settings |
|---|---|
| WHDFetch.ini | Default pack, profile and mode, catalogue and index caches, XML/DAT/ZIP work directories, archive and extraction destinations, log level, retry count, timeout, parallel transfer limit, CRC and extraction policy, memory mode |
| Sources.ini | Named catalogue, DAT and archive providers, discovery method, base URL or local root, manifest or index location, ordered mirrors, path templates and provider-specific limits |
| PackTypes.ini | Stable pack ID, label, DAT identifier and decoded prefix, provider references, catalogue filename, parser ruleset, enabled fields and install subdirectory |
| Parser.ini | Field types, CSV sources, aliases, defaults, pack scopes, recognition priorities, multiplicity, phrase rules and overrides |

Keep human-readable selection profiles separate from network settings and embedded catalogue facts. Proposed precedence is explicit invocation or GUI choice, then pack-specific setting, then global default. Show the effective settings in diagnostic mode. Reject unknown references, duplicate identifiers, invalid values and conflicting destinations with file, section and key. A missing optional provider must not prevent a local build.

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

The native path is a first-class build target. Use bounded streaming passes, reopening or rewinding local input as needed. Avoid holding a complete XML tree or every parsed variant in RAM.

| Phase | Work and output |
|---|---|
| Prepare | Resolve pack, paths, settings and definitions. Check input readability, destination and scratch capacity. Create private work files. |
| Pass 1 | Stream the DAT, verify collection identity, count archives, inspect ordering, gather required definitions and versions, and establish group boundaries. Spool sortable keys and source offsets to disk if required. |
| Plan | Finalise per-pack tables, version references, suffix dictionary and sorted traversal. Prefer a predefined compact suffix dictionary for constrained imports. Embed the actual dictionary used. |
| Pass 2 | Read records in planned order, decode names, parse, validate and emit each complete group to a temporary file. Collect diagnostics without retaining the entire audit in memory. |
| Finalise | Finish the index, section offsets, counts and checksum. Close and reopen the candidate using the production reader. |
| Verify and activate | Validate section bounds, groups, references, counts, exact reconstructed names and integrity. Commit only after successful validation. Return a structured summary. |

If input is unsorted or variants are separated, use a bounded disk-backed sort and merge or an equivalent verified ordering plan. A host may sort in memory. Never assume DAT order is title order. Ensure that the source has not changed between passes. For non-seekable input spool a local copy first. Report insufficient scratch space explicitly.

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

Decode XML entities once. Preserve case, punctuation and extension, including LHA versus LZX. Retain archive size and available DAT checksums. A filename, ordinal or display title alone cannot distinguish all changes. Represent source identity separately from local paths.

**Parser order.** Resolve the title span once under the pack rules, protect it, match contiguous multi-token phrases across definitions, then classify remaining tokens without assuming field order. Recognise language Es whether before or after AGA. A German fix credit does not imply a German-language game. Record unfamiliar material in the importer review queue. Appendix A supplies the matching algorithm and 22 tests.

The old grouping heuristic used the prefix before an underscore followed by v or V and a digit. Compare differences with the new protected-title rule across all packs. Flag keys with embedded underscores, missing versions, ambiguous boundaries or apparent collisions. Resolve with explicit grouping rules before merging unrelated titles. Editorial spelling changes never determine group membership.

### Display formatter

1. Feed the raw group key to one formatter used by lists, reports, search and the GUI. Format visible rows on demand into caller-provided buffers. Signal insufficient capacity.
2. Replace the old three-column ID/key/title source with a two-column raw-key/replacement CSV. The earlier loader misread the ID as a key. Support quoted commas, doubled quotes, surrounding whitespace and case-insensitive lookup. Reject conflicting duplicates. Embed applicable exceptions once per group.
3. Without an exception use a bounded pass. Preserve units, ordinals, dimensions, model codes and appropriate Mc prefixes. Split lower-to-upper word boundaries, acronym-to-word transitions, sequel numbers and model-to-word transitions. Space ampersands consistently. Preserve original language and use overrides for punctuation or genuine exceptions.
4. Audit every one of the 52 historical rows before pruning. Review duplicate AlienBreed3D2 entries, unmatched spellings and redundant overrides. Test 1000ccTurbo → 1000cc Turbo, 5thGear → 5th Gear, ManiacMansion → Maniac Mansion, ATrain → A-Train and D-Day punctuation. Raw and suffixed inputs must reach the same formatter key. Do not globally rewrite matching substrings.
5. Generate a title review CSV with pack, key, sample archive, automatic title, override, final title and status. Include unmatched entries, duplicates, suspicious capitals or digits and unresolved XML escapes. Review all 2,904 reference Games groups before accepting broad formatting changes.

## 6. Definitions and typed metadata

Editable CSVs are build inputs. Compile the schema, canonical tokens, defaults, required aliases, hardware facts and needed descriptions into each pack. Omit unused tables, comments and parser-only spellings. A user with a prebuilt catalogue can bind a profile and read results with no CSV directory. A native rebuild ships with its own definitions.

The reviewed source set comprised 22 files, 648 rows and 19,614 bytes. An exploratory compact subset of 17 Games tables used 1,422 bytes for token data alone. This excludes headers and hardware facts. Avoid the old per-table allocation overhead and repeated profile-time CSV opens.

| Field family | Required treatment |
|---|---|
| Language | Stable 16-bit big-endian mask, bit ID minus one. Validate range. Use one typed decoder for ranking, exclusion, display and reports. Distinguish absent language from explicit English. |
| CPU and SPS | Recognise known 68020, 68040 and 68060 forms before numeric SPS identifiers. Support combined SPS IDs. Distinguish optimisation from verified minimum CPU. |
| Chipset and platform | Model OCS, ECS and AGA capabilities separately from CD32, CDTV and media. RTG does not grant AGA compatibility. |
| RAM | Store pool, numeric KiB and whether the value is a requirement, hint or unknown. Check Chip, Fast and total constraints separately. |
| Video and display | Keep PAL and NTSC separate from screen resolution and display mode. |
| Versions | Store original spelling and a numeric comparison policy. Handle suffixes and unknown versions explicitly. |
| Editions and extras | Classify LowMem, NoIntro, modifications, contributors, crack and demo groups, publisher, software house, disk count, audio, media, layout and archive form where enabled. Preserve complete IDs above 255. |

Use one canonical spelling per ID within a table and explicit aliases. Reject conflicting case-folded keys. Audit duplicate demo and magazine group labels including Fairlight, NorthStar and Anarchy. Do not compare unrelated ID namespaces. Distinguish format compatibility from definition semantics. A comment-only edit must not prevent use of a self-contained catalogue.

Provide importer audit output for unknown token, frequency, pack, positions, example names, unresolved credits and suspicious classifications. Record unmatched and overlapping rules. Keep the review queue outside the compact runtime data. Report missing or invalid definitions before activation.

## 7. Catalogue layout and compression

**One self-contained, sorted binary catalogue per pack.** Store the title once and place all variants immediately after it. Keep the benefits of length-delimited data where useful. There is no requirement to use a TLV header for every small value.

| Section | Proposed contents and reader behaviour |
|---|---|
| Header | Magic, format version, pack identity, catalogue release, DAT date, definitions revision, parser/build revision, total byte length, section offsets and lengths, group and variant counts, content checksum |
| Embedded definitions | Typed field schema, widths, defaults, meanings, profile aliases and compatibility attributes |
| Dictionaries | Version strings and bounded suffix expansions, with literal escape support |
| Alphabetical index | Validated offsets into group boundaries for initial character ranges, plus an end boundary |
| Group | Byte length for direct skipping, raw key, optional display exception, variant count and contiguous variants |
| Variant | Byte length, exact name encoding, size and available archive checksums, version reference, common flags and typed optional metadata |

Write integers explicitly in big-endian order. Use byte-safe reads even at odd addresses on a 68000. Never serialise native structs, pointers or compiler padding. Use a bitmap or compact fixed-width values for common properties and bounded length-delimited fields for variable data. Choose widths from validated domains. Do not truncate IDs or assume a four-byte field minimum.

Before freezing the format specify every width, byte offset, text encoding, absent value, count limit, checksum coverage, extension rule and version rejection policy. Supply annotated fixtures including odd offsets and invalid lengths. Reject overflow, overlapping sections, illegal references, invalid counts, truncated streams and unsupported required features before activation.

### Compression and exact recovery

- Store repeated versions once. A prototype used 107 version strings and estimated roughly 19.8 KiB saved. Keep metadata references independent of spelling needed to reconstruct an archive name.
- Remove an exact group prefix only when it matches byte for byte. Encode the remainder including extension using a small suffix dictionary. Start with 32 entries. Provide literal full-name fallback for non-prefix cases and escaped literals for reserved bytes. No recursive expansions.
- A predefined dictionary simplifies native builds. A host may experiment with generated entries if the file embeds them and every reader supports the same decoding rules. Compare identical settings for reproducibility. Never reuse encoded groups against changed dictionary meanings.
- Bound both input and expanded output. Verify every filename against the decoded DAT during testing. Decode only selected or displayed variants in ordinary use. Keep both EmeraldMines_v1.0_CD archive extensions distinct.

### Ordering and index

Use the same comparator for build, search ranges and update merge. Proposed ordering is folded raw key with deterministic exact-byte tie-breaking, then exact archive name and identity. Define digit, letter and miscellaneous ranges consistently. Verify that groups are complete, unique and sorted. The Games sample had 170 adjacent raw-title order differences despite filename sorting, including AbandonedPlaces2 versus AbandonedPlaces.

A compact initial-character index can narrow anchored raw-prefix searches. Never apply a raw-key restriction that could hide a display override. Search display text sequentially where necessary. Substring queries remain sequential. Store offsets into complete groups so readers can skip without decoding each variant. Avoid a runtime sort and the earlier roughly 15.5 KiB Games sort index.

## 8. Search, profiles and selection

Offer a low-memory sequential reader and an optional resident mode with the same results. Read one group at a time, skip irrelevant groups by length and keep only required candidate state. Support repeated scans or disk-backed handling for unusually large groups. The largest reference group contained 12 variants. This is not a limit.

**Profile binding.** Resolve human-readable choices once against embedded definitions. Precompute integer preference tables. Reject unknown tokens with context. Apply exclusions and positive preferences using the same typed values. Provide a trace showing reasons, score components, fallback use and winning archive per group.

1. Check hard requirements even for single-archive groups. Reject confirmed incompatibility before scoring. Label missing or ambiguous requirements as uncertain. Prefer confirmed candidates and let profiles control automatic use of uncertain fallbacks. Explain groups with no eligible variant.
2. Rank eligible variants using bounded per-field scores. Proposed maxima are language 100, chipset 80, video 40, edition 30, memory suitability 20 and media 10. Extra fallback languages must not increase the category maximum. Never award extra points just for more metadata or greater RAM demand.
3. Resolve ties deterministically by requested or standard edition, newest applicable numeric version, smaller download, then exact filename and identity. Compare v1.10 after v1.9. Input order must not influence results.
4. Default to one winner per group. Preserve optional multiple selections for shared collections. Commas express ranked alternatives within a lane. A slash requests separate lanes. Combining `AGA/ECS,OCS` with `En/De` produces four combinations. Suppress duplicate archive output and report overlapping choices.
5. Return an exact download plan with pack, group, archive, size, checksums, reason and destination. Selecting or previewing results must not itself download, extract or remove anything.

For the A640 A600, permit suitable OCS/ECS and 68040 builds. Exclude verified AGA or 68060 requirements even when RTG is available. Test a PAL preference, explicit multilingual masks, insufficient Chip RAM despite plentiful Fast RAM and uncertain CPU tags.

## 9. Publishing, updates and installed games

### Optional Pi 5 and website

The proposed unattended process checks configured DAT sources daily, compares releases, downloads changed inputs, builds via the shared engine, runs verification and publishes validated files before updating a small manifest. Record failures without replacing the last good release. This is a deployment design, not an active schedule.

Include pack ID, release, DAT revision, format and definitions revisions, file size, integrity value and download location in the manifest. Skip unchanged downloads. Allow manual offline copies and locally rebuilt catalogues. Keep service addresses configurable so changing provider requires no recompile.

### Safe replacement and future deltas

1. Prefer a clean rebuild or full catalogue download initially. Compare exact names, sizes and content identifiers to detect additions, deletions, renames and same-name corrections.
2. Write a sibling candidate on the destination volume. Close, reopen and verify it. Preserve the previous valid file during the switch and through the next successful load. If rename replacement is unavailable, use a recoverable backup sequence. At startup validate candidates and restore a known-good file after interruption.
3. Add patches only if measured savings justify complexity. Require an exact base release and compatible schema, token IDs, dictionaries, parser and applicable overrides. Otherwise request a full file or rebuild locally.
4. Express additions, replacements and deletions as complete groups. Merge sequentially into a new sorted file, regenerate offsets and checksum, and compare against a clean rebuild. Never append out-of-order variants or patch variable-length records in place. This avoids split groups, holes and fragmentation.

**Local state.** Maintain installed archive identity, chosen variant, pin, profile, path and available update status outside the catalogue. Preserve save data and local choices through refreshes. Flag a removed or renamed item for review. No catalogue deletion authorises removal of an installation.

## 10. Performance and verification

| Measure | Evidence or planning target |
|---|---|
| Reference Games dataset | 3,973 archives in 2,904 groups. Original TLV 261,591 bytes, about 255.5 KiB. |
| Earlier text-only projection | 188.6 KiB with 32 suffix entries versus 185.7 KiB with 128. These figures retain other old layout costs. |
| Later grouped prototype | Reported 129.2 KiB with 32 entries and 3,973 records round-tripped. Recheck full exact names and all metadata in the production writer. |
| Complete Games catalogue | Provisional 135 to 145 KiB target including embedded data. Correctness takes priority. |
| Runtime working memory | Explore about 30 KiB streaming or 160 KiB resident. Define what is included when measuring. |
| Native importer | Aim for 128 to 256 KiB in low-memory mode and below 512 KiB normally. Record scratch disk requirements separately. |

These figures come from different experiments and planning estimates. Do not add the savings together or treat them as native measurements. Measure executable footprint, stack, heap, buffers, peak Chip and Fast use, largest free block, temporary disk space, time to first result, import duration, full scan, prefix and substring search, redraw cost and cancellation latency. Record build flags, CPU, OS, storage, catalogue checksum, mode and profile. Compare cold, warm and repeated runs.

### Acceptance matrix

| Area | Required evidence |
|---|---|
| Independence | Disconnect networking. Build each pack on Amiga from local DATs and definitions. Open prebuilt files without CSVs. Repeat with a changed source path. |
| Reproducibility | Compare native and host builds with fixed inputs, revisions and dictionary settings. Compare decoded results across different compression modes. Build packs separately and in shuffled batches. |
| Names | Round-trip every archive across all five packs, preserving XML-decoded ampersands, case, extension and identity. Run Appendix A and title audits. |
| Reader | Test truncated, corrupt, oversized, odd-aligned and unsupported files, dictionary escapes, group counts above 12, IDs above 255 and unordered DATs. |
| Selection | Compare resident and streamed winners, traces and exclusions. Test singleton failure, all rejected, ties, language, lanes, unknowns and shuffled source order. Keep Breathless, OutRun Amiga Edition, Agony, Turrican and Emerald Mines as fixtures. |
| UI and recovery | Exercise quiet, redirected, interactive and GUI-like observers. Inject cancellation, disk full, failed source, wrong pack, wrong base, interrupted replacement and restart. Verify installed games remain intact. |
| Real machines | Baseline 68000 A500+, ECS A600 including A640, expanded AGA PiStorm A1200 and a constrained stock configuration. Compare with host results and launch representative selected games. |

## 11. Delivery plan and open decisions

| Milestone | Deliverable and exit condition |
|---|---|
| 1. Contracts and fixtures | Capture five reference DATs, expected names and selection cases. Agree job lifecycle, observer and cancellation tests. Exercise a thin CLI and simulated GUI before implementing long operations. |
| 2. Settings and parser | Load local sources and pack definitions, validate CSVs, implement title protection, prescan, standard matching, formatter and audit reports. Review differences. |
| 3. Binary baseline | Write the byte-level format specification and golden fixtures. Produce an uncompressed grouped reader and writer. Round-trip all packs and reject malformed files. |
| 4. Compact self-contained build | Add version and filename dictionaries, typed hardware metadata, defaults, aliases and alphabetical offsets. Confirm offline use and measure compression. |
| 5. Native importer | Complete bounded passes, disk sorting, progress, safe replacement and recovery. Demonstrate an offline build on an Amiga. |
| 6. Runtime and selector | Implement streaming, resident comparison, profiles, search, explanations and exact download plans. Validate machine-specific winners. |
| 7. Release validation | Benchmark real hardware, verify cancellation and resource cleanup, package definitions and document local recovery. |
| 8. Extensions | Workbench front end, optional Pi publishing, installed-state reconciliation and measured evaluation of group patches. |

**Before freezing version 1**, decide the final binary widths and encoding, grouping exceptions, dictionary policy, resource ceilings, checksum coverage, profile defaults, CLI return codes, acceptable GUI latency and whether the Workbench build links the importer or starts a worker. The project does not depend on retaining any old catalogue IDs.

## Evidence and scope

Consolidated from the 23 to 24 December rewrite discussion, the catalogue and title review, filename prescan design and the [repository selector review](https://github.com/Kwezza/whdload-parser-lab/blob/main/PROJECT_REVIEW_2026-12-23.md). The [reviewed repository revision](https://github.com/Kwezza/whdload-parser-lab/tree/e415c9ebea59a7aa49f7c3f0f4ee2cf3da505c6a) is a reference for existing behaviour. Existing filenames and function names are illustrative where the replacement API remains open. No implementation, publication or hardware benchmark is claimed by this specification.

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
8. **Validate and emit.** Keep distinct repeatable values and deduplicate identical facts while retaining all source occurrences. Withhold conflicting single-valued fields and report both candidates. Preserve unknown text and indices. Emit validated facts once in stable source order.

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

Validate on the host before distributing definitions. Reject empty keys, duplicate rule IDs, missing references, invalid outputs and incompatible equal-priority rules in overlapping scopes. Report duplicate normalised keys within and across dictionaries, contained phrases and partial overlaps. Require explicit precedence for intentional conflicts. Disjoint pack scopes may use different meanings.

### Implementation

```text
prepare validated rule caches once per definition set
for each archive:
    split stem once and protect title
    for length in supported phrase lengths, longest first:
        for priority in ascending order for this length:
            for start in original order after title:
                skip out-of-bounds windows and unavailable tokens
                look up exact span across eligible fields at this rank
                block unresolved ties and record candidate details
                commit a unique match and consume its original span
    classify remaining available tokens individually
    check field cardinality, credit links and token accounting
    emit validated record and diagnostics
```

#### Amiga performance

- Use a bounded array of offset, length and state descriptors. Array position supplies the original index. Keep the source buffer alive throughout processing.
- Retain cached CSV dictionaries, precomputed lengths and minimum and maximum window limits. Skip unsupported lengths and windows longer than the remaining input.
- Hash spans directly with delimiter boundaries and verify exact equality after a hash hit. Avoid allocations, repeated string reconstruction and compaction inside the search loop.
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

### Release checks

1. Freeze representative DATs and old definitions. Record pack types, versions and baseline results. Include Games and Games Beta & Unofficial and verify field enablement separately.
2. Validate migrated definitions and run all fixtures. Shuffle CSV rows and compare normalised outputs to detect hidden ordering dependencies.
3. Compare old and new records by original archive name. Count changed titles, credits, modifications, variants, unknowns, ambiguities and rejections. Inspect every title change and lost credit.
4. Verify queries for all Earok work, German fixes, hacks and unique contributors. Check source rows 9, 11 and 12 individually. Confirm ID 13 cannot create a person.
5. Confirm title exceptions, schema, migration mapping and storage limits against real data. Measure elapsed time, peak memory and lookup counts on the target Amiga before claiming performance gains.

**Acceptance condition**

Every non-empty token belongs to exactly one protected title, recognised phrase, single tag or reported unresolved item. No metadata match crosses a gap or reuses a token. Every credit traces back to an original input span and a validated definition.

