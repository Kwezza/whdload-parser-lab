# WHDFetch | Stage 5B.1 performance investigation and Stage 5C resident search

## Assignment for the Visual Studio agent

Implement, test, benchmark and document both stages in the local checkout C:\Amiga\Programming\whdload-catalogue on rewrite/whdfetch. Work autonomously through Stage 5B.1 and then Stage 5C. No routine approval between phases. Use my real A600 through Amigent with the recovery permissions below. Stop after 5C, before application integration or changing any defaults.

The main question is how long it takes a user to go from a catalogue on disk to a usable search and the first matching page. Establish this for v1 and v2 on the same machine with identical query semantics. Also investigate why v1 Demos opens more slowly than v1 Games and why v2 Games currently loses on ordinary open. Preserve correctness even if v2 loses a benchmark. Measure before choosing an optimisation.

## 1. Baseline and constraints

- Inspect applicable AGENTS.md, git status, history and local toolchain. Expected baseline 66ac004 following 9caca81. Preserve newer work, unrelated tracked changes, untracked prompts, scripts and previous campaigns. No branch switching, reset, clean, remote publication or installing defaults. Only work in the catalogue checkout plus the dedicated A600 test workspace. Commit your own work locally in focused changes. Keep raw campaign outputs out of source commits.
- Read STATUS.md, DECISIONS.md, SEARCH.md, CATALOGUE_V2_SPECIFICATION.md, CATALOGUE_V2_VALIDATION.md, CATALOGUE_V2_STAGE4.md, CATALOGUE_V2_STAGE5A.md and CATALOGUE_V2_STAGE5B.md under docs. Inspect include/search.h, include/catalogue.h, src/catalogue/search.c, reader.c, reader_v2.c, CLI, memory/I/O hooks, Makefile, benchmarks/search_bench.c, catalogue_compare_bench.c, catalogue_v2_bench.c, tests and tools/search_verify.py. Earlier assignment documents are historical evidence.
- Keep the frozen v2 wire format, search rules, golden fixtures, v1 ABI and current default commands. Preserve portable C, vbcc +aos68k -cpu=68000, no later CPU or FPU requirement, safe unaligned decoding and checked arithmetic. No changes to the writer format or offline PC/Amiga generation capability. No mandatory network or external data access during search.
- Review build/catalogue-v2/qualification/native-a600-s4f5a5b-20261230/ including its manifest, raw logs, deployed files and launch scripts. Archive exact baseline binaries before rebuilding. Verify tests/fixtures/catalogue_v2_reference.json hashes to 9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa. Never rewrite expectations to match output.
- The preserved deployed reader matches baseline 1E342246…C98D while the final local release in the manifest is EB6E7A86…A7D7. Resolve by a fresh labelled transfer and readback of the correct binary. Preserve both histories. The writer release was 0FB47E2C…B2E97. Verify full hashes, including benchmark/test executables, per run.
- Previous A600 six-pair medians in ms were Demos 1444 v1 / 345 v2 and Games 1166 v1 / 1354 v2. Games v2 project peak 330879 bytes, largest request 94242, zero live blocks. Previous Games/Demos comparison digests 3432978734 / 3860445617 apply to that harness only. These are comparison points, never pass thresholds. Historical accelerated 68000 READY 5073 ms is a different platform.
## 2. A600 operating authority and recovery

1. Discover available Amigent operations. Check registered machine identity, status, current user/turn, uptime or boot identity, OS, CPU, free and largest Chip/Fast blocks, writable storage, space and volume health. Expected A600 is a physical 68040/FPU, AmigaOS 3.2, approximately 64 MiB Fast. Resolve discrepancies before deployment. Never substitute WinUAE or another Amiga. Respect hands-off requests and other users.
2. Acquire the A600 turn for exclusive operations. Release it in a finally path, including failures, and during extended host work. Use a fresh short unique directory under Workbench:WHDBench/ per campaign, with short children and Amiga-safe components at most 30 characters. Keep an ownership manifest on the PC. Use only disposable copies of inputs and outputs. You may replace your own binaries, logs and scratch files there after checking no job uses them. Preserve failure evidence first. Never recursively delete a shared parent.
3. Transfer in binary mode. Retrieve and compare SHA-256 of actual deployed executables and inputs before use. Check pack identity, definitions and DAT versions. Use supported background jobs with unique IDs, status, exit codes and separate logs. Set the stack in the actual launching context. Verify it inside the process where possible. A separate shell's Stack command proves nothing about another job.
4. On timeout or loss of contact, check the existing job, boot identity, connection and output before resubmission. Distinguish transport loss, timeout, process failure, user reboot and confirmed machine restart. Do not launch duplicates. Keep a host-side checkpoint before each operation. Preserve last completed phase, job ID, time, input, stack, executable, output and any available crash information.
5. Automatic reconnection, turn reacquisition, fresh test directories, redeployment, diagnostic changes and controlled software restart are authorised. If already rebooted, do not reset again. Use only supported Amigent restart facilities when necessary for recovery, with exclusive ownership, no unrelated work, no active disk writes and no evidence of volume damage. Allow at most one deliberate recovery restart per incident, two in the assignment. No forced power cycling, startup edits, OS patching, volume repair, formatting, repartitioning, permanent configuration changes or changes to unrelated data.
6. After recovery, recheck identity, availability, filesystem validation, free space, memory, old jobs and partial outputs. Wait for normal validation to finish. Prove basic health with a small disposable write/readback and known-good minimal executable before heavier runs. Resume from the last verified checkpoint. A lost turn must be reacquired before using the machine again.
7. Allow at most three unexpected machine restarts across this assignment, counting from this new campaign. Persist the count across sessions. After each incident change a meaningful variable or add diagnostics. Never blindly repeat a crashing command. After two consecutive failures at one operation suspend that path until a materially different mitigation has been verified on the host. At the third unexpected restart, persistent filesystem errors, unrelated instability or repeated boot failures, stop all physical testing and report. Keep working on independent permitted host tasks. Do not bypass limits by renaming a campaign.
8. One writer failure does not cancel reader work. After the health checks, use known-good PC-generated catalogues in a separate reader workspace. If the A600 is unavailable, complete independent Stage 5B.1 and 5C host work and prepare resumable commands. Record any unrun A600 checks as pending.

## 3. Stage 5B.1 | Reproduce and explain the measurements

### 3.1 Evidence and stack checks

- Create a timestamped campaign under build/catalogue-v2/qualification/ and a matching short native workspace. Record host commit, working diff identity, compiler versions, flags, mode, execution context, commands, machine, media, exact input/binary hashes, return codes, run IDs and logs. Verify after transfer by retrieving the files. Keep baseline, instrumented prototypes and final binaries separate.
- Prepare v1/v2 pairs for Games, Demos, Magazines, GamesBeta and DemosBeta using identical pinned inputs and definitions. Verify each independently including full integrity checks outside timing. Run the paired semantic comparator on all five. Compare ordered identities and values, including aliases, titles, display, variants, reconstructed archive names, facts, qualifiers and definitions. Use an independent decoder for v2-only fields. Give first-difference diagnostics. Compare native and host semantic digests with canonical byte encodings. Investigate mismatches before trusting timings.
- The earlier writer requested 128 KiB and reader script 32 KiB, yet a reader harness observed 64 KiB. Record process bounds and sampled stack use inside each relevant executable, including writer where feasible. Check runtime startup and launch context. Use conservative initial requests of 128 KiB writer and 64 KiB reader/bench, raising them if justified. Measure on diagnostic builds, not in timed loops. Do not deliberately trigger overflows or write into live stack. Report requested, observed and minimum supported sizes separately. One successful sample cannot prove a minimum or the cause of the old restart. One diagnostic writer run on disposable Demos is sufficient if needed. Do not reopen writer optimisation.

### 3.2 Timing protocol shared by both stages

1. Use the physical A600 68040, AmigaOS 3.2, same volume, comparable paths and matching compiler settings. Measure Workbench storage and RAM: separately for Games and Demos. Use only a fresh owned RAM: subdirectory with adequate free memory. Check copies after any restart. Document filesystem, cache and free memory conditions. Preserve first observed samples separately. Do not call them cold-cache without evidence.
2. Use ReadEClock with measured frequency, correct high/low subtraction, wrap and overflow-safe conversion. Keep raw ticks, iteration counts and timer overhead. Batch short operations to exceed resolution. Keep transfers, printing, validation digests, logging and polling outside timed intervals. Consume results to prevent optimisation. Keep instrumentation/profile data separate from release timings.
3. Use one warm-up per configuration then at least six measured paired samples balanced AB/BA. Also alternate Demos/Games and run isolated per-pack invocations to investigate ordering. Close each session and catalogue before opening the other version. Verify restored memory. The old open_pair held the first handle during the second open. Reproduce that separately as a control. The old comparator ran a semantic pass before timing. Isolate that effect too. Keep workload, page size and cache policy equivalent.
4. Record every sample, order, median, min/max, paired deltas, dispersion and v1/v2 speed ratio. Define positive time saving as (v1 - v2) / v1. Compute ratios from unrounded measurements. Report ties and noisy observations honestly. Never discard inconvenient samples silently. No cross-CPU speed claims.
5. Automate repeatable host builds, staging, result collection and table generation with existing tools. Use resumable checkpoints if Amigent needs agent calls. Produce CSV or JSON plus a small summariser. Validate calculations on synthetic samples and saved raw ticks. Profile peak requested bytes, live bytes after open and after preparation, largest request, optional cache usage, post-close blocks, executable sizes, stack and free/largest Chip/Fast blocks separately.

### 3.3 Explain ordinary open before changing it

Implement opt-in phase timing for v1 and v2. Establish standalone raw sequential read using equivalent buffers and actual bytes, file size and throughput. Separately time normal opens without an extra read or explicit verification inside that interval. Record open/seek/read/close counts, bytes, chunk sizes and any repeated scans.

Break down file open, header and directory, allocation, reads, CRC if performed, titles, prefixes, alias/exception proofs, definitions, dictionaries, extension validation, variants, archives, finalisation and file close. Map each phase to the actual implementation. Mark absent phases N/A. Include work counters and non-overlapping totals with unexplained residual. Time explicit full verification separately. Preserve structural validation and each format's integrity policy.

Test whether the Demos outlier follows file contents, storage, order, process lifetime, memory pressure, allocation patterns or data-dependent validation. Compare RAM: and Workbench, file reads and validation-only costs. Recheck all paths and return codes. Report measured contributions, hypotheses and unresolved questions. Do not tune the v1 baseline to create a favourable result. If a benchmark defect is found, retain original data and repeat corrected comparisons for both versions.

### 3.4 Extension and fact access experiment

Inspect whdf_catalogue_v2_extension and whdf_catalogue_v2_fact. Repeated boundary walks may affect browsing and filtering independently of open. Count walked records and calls for sequential extension enumeration, all facts once, multiple facts per extension, shared offsets, deterministic random lookups and a complete variant metadata traversal. Compare Games and Demos. Use identical sequences and output checksums.

Compare the current implementation against at least a validated sequential cursor or reusable validated view and retention of the existing start bitmap where technically feasible. Derive exact bitmap cost from section length and alignment. Consider sparse indexing only if justified. Never trust a caller-fabricated view or unchecked offset. Retain rejection of interior offsets, truncation, invalid handles, wrong owners, missing sentinels and out-of-range facts. No dangling pointers after close. Test optional allocation failure and a correct low-memory fallback.

Record speed, resident and peak memory, largest allocation, ordinary-open effect, executable growth and complexity for each candidate. Keep only a measured, useful improvement. Prefer no additional permanent memory for title-only search. A negative result with evidence is acceptable. Do not put extension traversal in the title search hot path.

### 3.5 Transition to Stage 5C

Record the measured baseline, diagnosis, selected changes and evidence in docs/CATALOGUE_V2_STAGE5B1.md. Run regression and all-pack parity before and after changes. Separate benchmark fixes from production optimisation commits. Proceed directly once the reader is correct and stable. An unexplained timing difference, lack of a winning optimisation or an unproved minimum stack does not block 5C. Repair correctness failures first. If the A600 becomes unavailable, continue independent host work and cross-builds on the last verified stable reader, leaving native qualification pending. Never override the physical stop rules.


## 4. Stage 5C | Implement resident v2 title search

### 4.1 Public contract

Provide an opt-in reader-only C API and CLI for v2. Follow include/search.h conventions. Keep existing v1 commands and signatures usable. Prefer small shared pure helpers for folding, matching and CLI parsing where regression-tested. Keep the independent oracle separate. Do not link the parser, writer, XML, CSV, network or GUI into the reader-only application.

- A search session borrows one validated open catalogue. Session setup acquires bounded mandatory storage and explicitly budgeted optional cache. Document lifetime and close session before catalogue. Support simultaneous independent sessions, repeated close via cleared handles, failure cleanup, reset and cooperative cancellation. No global mutable query state.
- Mirror explicit modes, length-delimited input, options, complete match totals, row indices, continuation reset and paging. No heap allocation or file access during a query or page. No per-query validation of the whole file, metadata decoding or archive expansion. Use bounded scratch for display spellings, with correct length bounds independent of the query limit.
- Preserve CLI grammar for plain text, trailing star, surrounding stars, leading equals, escapes and literal --mode. Match invalid syntax handling, return codes and cancellation. Shell-quote for the actual platform. C API receives literal bytes plus explicit mode.
- Implement blank browse, Starts-with, Contains and Exact. Blank input lists every title in directory order. Reject embedded NUL, raw input over 256 bytes and nonempty separator-only input. Fold ASCII a-z only. Ignore exactly ASCII space, hyphen-minus and apostrophe. Preserve digits, plus, ampersand, punctuation and high bytes. No locale or Unicode transformations.
- Match raw titles and genuine alternate spellings. Return each title once even when both match. Keep different groups distinct even if their relaxed spellings coincide. Preserve directory order, no ranking. Verify exact matches against the entire normalised spelling. Never treat Contains as a prefix-only operation.
- Match v1 pagination, count and error semantics. Reject stale, corrupt, invalid or overrun continuations. Ensure cancellation cannot publish partial counts or poison future queries. Test interleaved sessions and explicit restart of paging.

### 4.2 Algorithm order

1. Implement a simple bounded exhaustive v2 path first. Use it as the internal fallback and selectable oracle. Validate against v1 exhaustive and independent expected results before acceleration.
2. Implement automatic Starts-with and Exact using the prepared raw prefix directory and section 10 exceptions. Respect title-section byte offsets versus ordinals. Handle one-character ranges, short keys, empty normalised titles, zero-padded prefixes, high bytes, missing ranges and the last sentinel. Include both raw-prefix corrections and genuine aliases even when outside the ordinary range. Merge in directory order, deduplicate by title index and confirm actual bytes after normalisation. Prove completeness against exhaustive output.
3. For Contains start with a correct bounded scan over the stored spellings. Avoid reconstructing every display when genuine alias metadata already identifies necessary work. Check punctuation and matches spanning ignored separators. Measure before adding optional skip tables or accelerators. No wire-format changes or mandatory normalised catalogue copy.
4. Use prepared v2 metadata directly. Do not rebuild the v1 alias list or prefix index at session startup. Make blank total and first page cheap. Avoid rescanning prior pages when a forward continuation is valid.
5. Optional incremental narrowing is allowed only when prior candidates are complete and the new query is provably a subset. Test append, backspace, replacement, clearing, mode switches, Exact extensions, cancellation and cache exhaustion. Recompute when uncertain. A zero optional budget or failed optional allocation must retain correct results. Do not weaken structural validation for speed.

### 4.3 Correctness and negative tests

Create a repeatable differential test runner across all five paired catalogues. Compare v1 exhaustive, v1 automatic, v2 exhaustive, v2 automatic and an independent reference implementation where available. Compare ordered identities, counts, duplicates, page contents, display spellings and error results. Report pack, exact query bytes, mode, cache, page, first mismatch and expected/actual identity. If an existing v1 defect conflicts with the written contract, isolate it, document and add a reproducer. Do not silently change semantics or golden results.

Host coverage must include the following.

- Every title key and alternate spelling in Exact mode, all distinct nonempty raw and relaxed prefixes including exceptions, one-byte keys, all genuine aliases, representative substrings at start/middle/end and across separators, absent keys, high-hit and zero-hit cases. Reconcile Games raw prefix coverage with the historical 22243 where the corpus definition matches. Deduplicate equivalent test inputs while retaining coverage counts.
- Blank, spaces-only, apostrophes, hyphens, mixed case, punctuation, embedded NUL, lengths 255/256/257, high bytes, empty and singleton catalogues, normalisation collisions, duplicate alias/raw hits. Include Lotus, IK+, IK, 4th&Inches, 4th and Inches, StripPoker2 and Maniac Mansion. Verify literal star and equals. Generate deterministic random tests with recorded seeds.
- Page capacities 1, 10, 20, exact boundary, final partial page, beyond end and invalid arguments per contract. Concatenated pages equal full ordered results. Test stale tokens after changing or cancelling a query. Exercise cache disabled, bounded cache, optional allocation failure, mandatory allocation failure, maximum-request caps and interleaved handles.
- Verify no query/page allocations or I/O with project hooks. Exercise read-only access after source removal on disposable copies, cancellation during long scans, subsequent recovery, close after failures and repeated lifecycle. Guard output buffers. Keep existing writer, reader and v1 tests green.

On A600 run a compact deterministic all-pack parity corpus with host-matched digests, explicit error cases and repeated lifecycle. Include all four modes, raw exceptions, aliases, pages, cancellation and no-cache fallback. Report exact host and native coverage separately. Do not require the entire expensive host corpus on physical hardware. If mismatched, narrow to the first differing identity before accepting timings.

## 5. Main deliverable | Same-machine READY and search results

Build a reusable paired native harness. Measure the actual user path with one live catalogue and one session per trial. Use identical validation defaults, fresh application state, query corpus, ordering and page capacity for v1/v2. Keep v1's existing production behaviour. Do not time two simultaneous sessions as normal preparation. Use the Stage 5B.1 timing protocol and both media for Games and Demos. Run a smaller functional/timing sweep on the other three packs.

### Required configurations

- Both versions with zero optional cache using AUTO. Zero disables optional preparation and need not disable already resident v2 metadata.
- Both versions with the same explicit nonzero optional byte ceiling chosen from existing v1 benchmark practice. State exact bytes permitted and consumed. Also show the recommended production setup for each if it differs.
- Exhaustive controls for correctness and comparison. Label these independently of ordinary use. Report if a requested cache silently falls back. Include every mandatory preparation cost.

### Required timing boundaries

| Measurement | Definition |
|---|---|
| Raw read | Separate sequential read of that file, outside the normal launch |
| Open | Immediately before ordinary open until validated resident handle is returned |
| Prepare | Session creation and any required search setup |
| READY | Direct uninterrupted interval before open through usable session, excluding first query |
| Query | Submission through complete ordered match count, no printing |
| First page | Retrieval of up to 20 result rows after query, with display decoding timed separately |
| First usable result | Direct interval from before open through query and first page with display text resolved, excluding rendering |
| Full browse | Complete page traversal and result count, distinguish index-only from text decoding |
| Close | Release session then catalogue and confirm restored allocations |

A separate direct READY measurement prevents instrumentation gaps. Cross-check against open plus preparation. If work is lazy, identify it and include it in the first-use result. Never add raw read twice. Do not substitute a sum of unrelated medians for a direct interval. This measures catalogue readiness, not OS executable startup.

For each main pack benchmark Blank, Starts Lotus, Contains Lotus and Exact Lotus even if no matches. Add real pack-specific hits, genuine alternate spelling, common one-character prefix, a miss, punctuation and an incremental L → Lo → Lot → Lotu → Lotus sequence followed by backspace and a mode change. Distinguish independent fresh queries from repeated identical queries and incremental edits. Record hit counts and check ordered results. Include a realistic first-use query and blank first page. Do not let the benchmark accidentally time reuse of the preceding answer.

Publish a table per pack, medium and cache policy with v1/v2 median ms, absolute change, percentage saving, ratio and hit count. Add memory and executable comparisons. Include raw paired samples, first-observed runs, uncertainty and an explanation of any regression. Compare the original accelerated 68000 only as historical context. Do not infer stock Amiga speed or minimum memory from the expanded A600.

## 6. Verification, automation and handover

Inspect actual target names and local compiler setup. Starting commands are below. Build modes sequentially to avoid shared scratch collisions.

~~~text
git status -sb
git log -5 --oneline
make TARGET=host MODE=release catalogue-v2-reader-test
make TARGET=host MODE=release catalogue-v2-benchmark
make TARGET=host MODE=release catalogue-compare-benchmark
make TARGET=host MODE=release search-test
make TARGET=host MODE=release search-benchmark
python tools/search_verify.py --help
python tools/catalogue_v2_acceptance.py --help
make verify
~~~

Run the actual verification tools with the documented arguments. Check what each target builds versus executes. Pass all five explicit image paths to tests where required. Add repeatable v2 search tests, CLI, paired benchmarks and summary targets. Run release/profile/debug host suites, Python regression and acceptance, source allocation guards and all original-68000 cross-builds. Confirm reader-only link dependencies and frozen reference hashes. Rerun affected final A600 checks after binary changes. Never attribute timings to a later untested binary.

Maintain docs/STATUS.md, docs/DECISIONS.md, docs/SEARCH.md and dedicated Stage 5B.1 and 5C reports. Document API usage, benchmark methodology, commands, evidence paths, limits and a minimal resume sequence. Preserve final executable readbacks separately from earlier versions. Inspect final git status and diff. Release the Amigent turn and list any remaining owned native files.

End with a concise report answering these questions.

1. Which Stage 5B.1 and 5C checks passed, failed or remain blocked? Which commits and executables were tested?
2. Why did Demos and Games behave differently? What portion is storage, validation, preparation or unresolved? Which changes were kept or rejected and why?
3. Do all five packs return equivalent ordered results? Give test counts and any discrepancies.
4. How much faster or slower is v2 for READY, first usable page and the four original search cases on the A600? Include both time and memory trade-offs.
5. What remains unproven about stack, original 68000, fragmented memory and 2 MiB configurations? List recovery incidents and evidence locations.
6. What single next optimisation or integration task is justified by the results?

Stop after Stage 5C. Do not implement ranking, compatibility filtering, selection, a GUI, downloads, a new database format or default application migration.
