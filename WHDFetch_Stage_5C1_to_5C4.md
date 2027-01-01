# WHDFetch | Stages 5C.1 through 5C.4

## Assignment for the Visual Studio agent

Complete all four stages as one autonomous assignment in C:\Amiga\Programming\whdload-catalogue on rewrite/whdfetch. Implement, measure, test and document the work. Start with trustworthy measurements and safe tests. Then improve blank browsing, cache selection, database opening and Contains searches. Compare unchanged v1, the original v2 and the final v2 on my physical A600 via Amigent. Work through the stages without routine permission requests. Stop before Stage 5D application integration.

The decision at the end is which v2 implementation to integrate and which optional cache policy to offer. Report a negative or mixed result honestly. A well-tested decision to reject an optimisation counts as a useful result. Do not trade search correctness, file validation or low-memory operation for a target time.

## 1. Baseline, scope and working rules

- Verify the checkout, branch, applicable AGENTS.md, git status and recent history. Reviewed baseline is 2410463 following bde89aa and 99b76a1. If newer work exists, inspect and preserve it, document the actual baseline and do not silently attribute it to 2410463. No checkout switching, resetting, cleaning, overwriting user files or modifying the parser-lab checkout. Preserve all untracked prompts, scripts and earlier evidence. Make focused local commits of your own changes. No push, installation, publishing or changing the default application.
- Read docs/STATUS.md, docs/DECISIONS.md, docs/SEARCH.md, docs/CATALOGUE_V2_SPECIFICATION.md, docs/CATALOGUE_V2_VALIDATION.md and the Stage 5A, 5B, 5B1 and 5C reports. Treat prior task prompts as historical context. Inspect include/search*.h, include/catalogue*.h, src/catalogue/search*.c, reader.c, reader_v2.c, v2_verify.c, the CLIs, memory and I/O hooks, benchmarks/search_compare_bench.c, benchmarks/catalogue_open_phase_bench.c, tests/search_v2_test.c, tests/test_search_benchmark_summary.py, tools/search_v2_verify.py, tools/stage_search_benchmark.py, tools/summarize_search_benchmark.py and Makefile.
- Preserve the frozen catalogue format, search spelling rules, pinned manifest, PC generation and independent offline Amiga generation. Verify tests/fixtures/catalogue_v2_reference.json SHA-256 9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa. Never regenerate expectations to excuse a mismatch. Keep v1 as the stable comparison implementation. Maintain opt-in v2, existing public contracts, reader-only linkage, portable C and vbcc +aos68k -cpu=68000. No later CPU/FPU dependencies, unsafe unaligned loads or unchecked size arithmetic.
- Preserve build/catalogue-v2/qualification/native-a600-s5b1s5c-20261231-0007/ and its native-reviewed-* reports. These are the reviewed results. The older native-final-* files represent a different run. Never pool them. The reviewed paired benchmark readback SHA-256 is 4b0ffcb406eb4fd5babae8cd8e7c3b33691f0b589cbc1028fa84274765de74e4. Check the readback, source revision, input files and corpus before rebuilding. Keep labelled copies of binaries, build flags, exact commands and input hashes.
- Create a new ignored campaign directory, machine-readable manifest and resumable run ledger. Keep an untouched v2 baseline build. If the benchmark needs correction, run both original and optimised engines with the same corrected harness. Report the historical data separately. No generated binaries or large raw reports in Git. Commit small reproducible fixtures, tooling, tests and concise generated summaries.
## 2. A600 operating authority and recovery

1. Discover available Amigent operations. Check registered machine identity, status, current user/turn, uptime or boot identity, OS, CPU, free and largest Chip/Fast blocks, writable storage, space and volume health. Expected A600 is a physical 68040/FPU, AmigaOS 3.2, approximately 64 MiB Fast. Resolve discrepancies before deployment. Never substitute WinUAE or another Amiga. Respect hands-off requests and other users.
2. Acquire the A600 turn for exclusive operations. Release it in a finally path, including failures, and during extended host work. Use a fresh short unique directory under Workbench:WHDBench/ per campaign, with short children and Amiga-safe components at most 30 characters. Keep an ownership manifest on the PC. Use only disposable copies of inputs and outputs. You may replace your own binaries, logs and scratch files there after checking no job uses them. Preserve failure evidence first. Never recursively delete a shared parent.
3. Transfer in binary mode. Retrieve and compare SHA-256 of actual deployed executables and inputs before use. Check pack identity, definitions and DAT versions. Use supported background jobs with unique IDs, status, exit codes and separate logs. Set the stack in the actual launching context. Verify it inside the process where possible. A separate shell's Stack command proves nothing about another job.
4. On timeout or loss of contact, check the existing job, boot identity, connection and output before resubmission. Distinguish transport loss, timeout, process failure, user reboot and confirmed machine restart. Do not launch duplicates. Keep a host-side checkpoint before each operation. Preserve last completed phase, job ID, time, input, stack, executable, output and any available crash information.
5. Automatic reconnection, turn reacquisition, fresh test directories, redeployment, diagnostic changes and controlled software restart are authorised. If already rebooted, do not reset again. Use only supported Amigent restart facilities when necessary for recovery, with exclusive ownership, no unrelated work, no active disk writes and no evidence of volume damage. Allow at most one deliberate recovery restart per incident, two in the assignment. No forced power cycling, startup edits, OS patching, volume repair, formatting, repartitioning, permanent configuration changes or changes to unrelated data.
6. After recovery, recheck identity, availability, filesystem validation, free space, memory, old jobs and partial outputs. Wait for normal validation to finish. Prove basic health with a small disposable write/readback and known-good minimal executable before heavier runs. Resume from the last verified checkpoint. A lost turn must be reacquired before using the machine again.
7. Allow at most three unexpected machine restarts across this assignment, counting from this new campaign. Persist the count across sessions. After each incident change a meaningful variable or add diagnostics. Never blindly repeat a crashing command. After two consecutive failures at one operation suspend that path until a materially different mitigation has been verified on the host. At the third unexpected restart, persistent filesystem errors, unrelated instability or repeated boot failures, stop all physical testing and report. Keep working on independent permitted host tasks. Do not bypass limits by renaming a campaign.
8. One writer failure does not cancel reader work. After the health checks, use known-good PC-generated catalogues in a separate reader workspace. If the A600 is unavailable, complete independent Stage 5C.1 through 5C.4 host work and prepare resumable commands. Record any unrun A600 checks as pending.

The previous campaign reported stale Amigent job 57. Inspect current identity and live job state. Never kill or clear a job on the basis of an old number. Preserve Workbench:WHDBench/s5c-20261231-0007/ and any old RAM: evidence. Use a new short owned RAM: directory and verify free space and copies after any restart.

Start with a 65536-byte request for the benchmark and adjust safely with evidence. Verify effective process bounds and sampled stack use inside the relevant executable. Prior sampled use of 3182 bytes did not establish worst-case consumption. Do not deliberately overflow a stack. Retain 131072 for any necessary writer diagnostic. No routine writer stress or minimum-stack campaign. Report physical 68000 timing, fragmentation and 2 MiB operation as unproven unless genuinely tested.

## 3. Stage 5C.1 | Repair reporting, protect fixtures and establish controls

### 3.1 Protect inputs before any test execution

The reviewed tests/search_v2_test.c calls remove on both command-line catalogue paths to demonstrate resident operation. Until repaired, run it only on disposable copies. Fix the test itself so user-supplied paths are always read-only. Create unique owned copies, open those, remove only those after load, then prove queries, pages and display resolution work. Preserve original files even on partial copy, cancellation, failed open, existing name, short write or cleanup failure. Track ownership, support parallel runs and Amiga path limits. Add regression assertions for original hashes, foreign sentinels, read-only sources and no orphaned owned files. Audit other new test and staging helpers for the same hazard.

### 3.2 Correct the unit error at source

The summariser emits microseconds. The Stage 5C report labelled seconds as milliseconds for the original queries. Opening and READY numbers were already in the correct units. Trace ticks through C output, Python, CSV, Markdown and the handover. Fix the reporting layer that is wrong. Do not multiply already-correct data. Preserve raw logs.

- Reconstruct ticks from high/low words, check frequency and operations, handle rollover, reject impossible pairs. Per-operation milliseconds = ticks × 1000 / (frequency × operations). Microseconds use 1000000. Convert once, label every column, retain precision until display. Treat display-per-row and page-per-query as different metrics. A zero-hit display measurement has no per-row denominator. Report N/A where appropriate.
- Generate Markdown and CSV from one tested data model. Give cache bytes, version, algorithm, pack, medium, query index, preceding query, hit count, operation count and units. Distinguish ratio of medians from median paired ratio. Report positive time saving as (baseline - candidate) / baseline. Never compare percentages from rounded inputs.
- Add independent fixtures for one second, one millisecond, sub-millisecond precision, non-unit iterations, word rollover, invalid denominators, wrong hit counts, missing samples and AB/BA imbalance. Include a tiny reviewed raw-tick example so regression tests catch a 1000-fold mistake. Test the rendered table as well as the numerical helper. Audit related documentation for the same error and incorrect cache conclusions. Include a correction note and exact regeneration command.

Reproduce these historical medians before interpreting new runs. Values below are milliseconds, Games Workbench AUTO, no optional cache, six pairs.

| Boundary | v1 | original v2 |
|---|---:|---:|
| Open | 1184.874 | 1352.040 |
| Prepare | 391.851 | 0.142 |
| READY measured directly | 1595.979 | 1352.416 |
| First usable blank page | 1711.668 | 1414.715 |
| Blank query in corpus | 111.639 | 59.916 |
| Starts Lotus after blank | 1.404 | 2.535 |
| Contains Lotus query | 385.976 | 268.710 |
| Contains Lotus first page, indices only | 195.100 | 142.904 |
| Exact Lotus | 1.393 | 2.516 |

Demos READY was 1544.905 / 343.304 ms and Contains Lotus 89.360 / 68.150 ms with zero hits. Games v2 with 11616 bytes gave 129.321 ms for Starts Lotus after blank, 264.865 ms for Contains and 0.063 ms for its index page. Verify exact sequence including the initial blank page and later repeated blank. Do not assume cache causes cross-run open improvements. Cache allocation happens after open.

### 3.3 Establish the common measurement protocol

- Freeze paired inputs, definitions and deterministic query corpora for Games, Demos, Magazines, GamesBeta and DemosBeta. Establish matching logical contents and verified bytes before timing. Keep the v1 exhaustive oracle and an independent normalisation/reference path. Use the same filesystem, page size, validation policies and build flags for comparable runs. Keep one catalogue/session live per trial. Release all allocations before the other version.
- Run physical A600 Games and Demos on Workbench and RAM: for opening/READY, with zero budget and the historical 11616-byte ceiling on Workbench. Test the chosen final policy too. Run functional and lighter timing sweeps for all five. Focus CPU-only microbenchmarks on one medium once equivalence is established. Keep the full combinatorial matrix on the PC. Do not repeat the previous overly broad native corpus.
- Use ReadEClock and actual frequency, measure timer overhead, batch short operations safely, keep raw ticks and operation counts. Batching must not turn fresh queries into identical cached repeats. Use separate reset/control trials or distinct sessions where necessary. Keep checksums, printing, transfer, polling, profiling and diagnostics outside release timing. Consume results and verify identity. Capture first observed samples separately, then warm up and run at least six balanced alternating paired trials per material comparison. Balance baseline and candidate run order and repeat noisy cases. No unsupported cold-cache claims.
- Capture direct intervals for ordinary open, prepare, READY, first blank page including 20 resolved displays, first nonblank usable page from launch, query to exact count, page indices, display decoding, full browse and close. Time query-through-resolved-page directly as well. Do not add separately measured medians and call that an observed latency. Raw read and explicit whole-file verification are separate controls. Record lazy costs in first use.
- Separate fresh queries, blank → Lotus, blank → L → Lo → Lot → Lotu → Lotus, identical repeats, backspace, mode switches, paste/replacement, clear, broad prefixes, no matches and browsing multiple pages. Record the preceding state. Compare each query and each complete user sequence. Distinguish setup after session creation from reissuing blank with a populated cache.
- Report samples, median, min/max, paired differences, variability, absolute and percentage savings. For profile builds capture resident and peak requested bytes, mandatory session, optional budget and bytes consumed, largest request, executable size, stack, live blocks and Chip/Fast snapshots. Separate allocated bytes from changes in peak. Baseline Games peaks v1/v2 427076/330879 and largest 129656/94242, zero live after close.

## 4. Stage 5C.2 | Constant-time blank browse and adaptive candidate selection

### 4.1 Blank fast path

- Inspect normalise, invalidate_query, can_narrow, scan, continuation guards and paging. Preserve explicit mode semantics. A valid blank should obtain total directly from resident title_count, keep an implicit directory-order range, and map a requested page to consecutive title indices. No complete title traversal, comparison, exception merge, candidate filling or per-query allocation. Preserve a true independent exhaustive oracle for testing.
- Check initial state, zero titles, every supported blank mode, capacity zero, last partial page, beyond end, invalid continuation, reset, stale generation, interleaving, cancellation and recovery. Nonblank separators-only input remains invalid. Reject NUL and oversized raw input before fast paths. Avoid overflow in range and cursor arithmetic. Clear stale cache state when switching to or from blank.
- Demonstrate no work proportional to catalogue size for blank count and work proportional to returned rows for a page. Use counters in diagnostic builds. Verify equivalent ordered rows and resolved text.

### 4.2 Choose the cheaper correct search path

The old can_narrow permits a blank candidate list containing every title to be rescanned when the next query is Starts. Reproduce and confirm with counts before fixing. Keep 0-byte AUTO using the existing prepared metadata.

- For Starts and Exact measure raw prefix span, conversion of byte boundaries to ordinals, relevant raw and alias exceptions and actual candidate visits. Compare a complete previous result set against fresh prefix search, including exception merge and verification cost. A blank, invalid, cancelled, truncated or first-page-only cache is never a complete narrowing source. Do not rescan all titles merely because a cache exists.
- Narrow only when proven safe under normalised append and mode rules. Exact extension, arbitrary replacement, backspace and mode changes must recompute unless independently proved correct. Handle equal queries, case-only changes, ignored separators, no matches and clearing. Keep identity/order and deduplicate raw/alias hits. Preserve one-character, short, absent and high-byte prefix semantics. Contains may start anywhere.
- Measure binary prefix/ordinal lookup and exception processing for the 2.5 ms Starts/Exact path. Prototype a cheap improvement only if the regression matters after adaptive selection. Do not add a large permanent index for a one-millisecond gain. Document the chosen simple decision rule and fallback with path counters and examples.
- Test cache sizes 0, tiny, one byte below capacity, exact capacity and larger, with failed optional allocation. Compare against v1 and original v2. Report blank → Starts and full typing sequence separately. Verify the historical 129 ms regression has been removed without sacrificing the fast cases.

## 5. Stage 5C.3 | Reduce ordinary open cost without weakening validation

This is the main startup investigation. Previous Games raw read took about 41 ms, ordinary open 1352 ms and RAM: READY 1035 ms. About 454 ms was attributed to archive plus prefix validation. Recheck phase boundaries and do not treat total minus raw read as pure CPU cost. No search-preparation work may be hidden in the first query.

### 5.1 Profile before changing code

- Use catalogue_open_phase_bench and the optional observer. Audit timer overhead, overlapping intervals and residual time. Record file operations, seeks, bytes, chunk sizes, per-section allocations, zeroing, traversal counts, duplicate decoding, binary searches, bytes compared and cancellation poll frequency. Keep instrumented and release data separate.
- Break down header/directory, gaps and alignment, allocation/read, title and inline display validation, raw order, prefix proof, alias/exception completeness, definitions, dictionaries, shared extensions and facts, variant ownership, archive tokens, close and temporary cleanup. Identify the top independent costs. Compare Games and Demos on both media. Keep v1 Demos sequential definition lookup as a historical control, not a new v1 development task.
- Correct the extension documentation. In the reviewed source the temporary start bitmap is freed at the end of validation. The public extension lookup walks record boundaries and fact access calls it again. Confirm current code, measure sequential, shared, repeated facts and random lookups separately from startup and title queries. Compare a validated internal cursor/view and temporary versus resident bitmap cost using actual section lengths. Preserve rejection of interior offsets and invalid references. Do not add permanent metadata storage without demonstrated user benefit. If deferred, state exactly what was measured and why.

### 5.2 Prototype safe, evidence-led improvements

Prioritise the measured bottlenecks. Test the most promising changes independently before combining them. Examples include checked sequential traversal, retaining already decoded scalars locally, reducing redundant accessor work, using monotonic prefix and title cursors, consolidating compatible validation passes, streamlining archive token checks, and reusing bounded temporary validation state. Review section read buffering only where I/O evidence warrants it. Avoid unbounded automatic arrays, extra full-file copies and large contiguous allocations. Check cancellation latency, alignment and 32-bit overflow.

Maintain a coverage map from each previous invariant to the new check and its regression tests. Preserve the structural acceptance/rejection contract, completeness of prepared search metadata, canonical boundaries, sentinels, ordering, reference integrity, CRC policy, error classes, cancellation and failure cleanup. Validate malformed images with repaired CRCs as well as damaged checksums. Explicit full verification must remain independently available. Compare old and new readers against the existing mutation corpus and generated boundary inputs. No publishing partially validated handles.

Evaluate three strategies in the design report.

1. Fully equivalent faster structural validation. This is the production path eligible for adoption in this assignment.
2. Deferred noncritical semantic validation. Model the maximum saving from isolated phase costs and the resulting first-access, lifetime and error-handling obligations. Keep experimental work isolated from production. Never process invalid offsets or expose unchecked data.
3. Verified local installation. Explain exact-content identity, modification detection, invalidation, interrupted installation, offline generation and resource costs. A name, timestamp, size, CRC or adjacent mutable marker alone cannot establish authenticity. This is design analysis only. No trust bypass, new format, background service or installation changes.

Use measured release comparisons on the final combined path. Keep equal-validation gains that survive repeat trials without disproportionate memory or code-size costs. If no change qualifies, retain the working implementation and report the bottleneck rather than weakening checks.

## 6. Stage 5C.4 | Contains, first-page latency and bounded result storage

### 6.1 Identify the cost of searching twice

Measure matching, counting, result retention and paging separately. The old no-cache Games Contains Lotus query was about 269 ms and its index page a further 143 ms. Verify how many titles are revisited, including sparse late hits. Measure the true end-to-end interval before and after. Distinguish first page, continuation, page reset, later pages and complete browse.

### 6.2 Compare storage strategies under explicit budgets

Prototype or model all of the following on host, then benchmark viable finalists on the physical A600. Include the unchanged baseline and a memory-versus-latency table. State which rows are measured or projected.

| Strategy | Indicative Games payload for 2904 titles | Questions |
|---|---:|---|
| No optional storage | 0 B | Correct bounded fallback and cost of rescanning |
| First 20, 40 or 100 indices | 80, 160 or 400 B with 32-bit indices | Can the initial scan fill the first page while counting all hits? |
| One bit per title | 363 B plus state | Cost of set, clear, iteration, page reset and incremental narrowing |
| Packed 16-bit list | 5808 B where representable | Sentinel and maximum index, widening and fallback |
| Current full 32-bit list | 11616 B | Fast paging and reusable complete candidates |
| Adaptive combination | Measure actual bytes | Which option gives best first page, browsing and typing per byte? |

- Zero budget must retain its existing meaning. Do not hide optional cache bytes in a larger mandatory session. Report total memory including metadata, alignment and high-water. Keep caller budgets strict. Perform checked size arithmetic before allocation. Select storage at setup. No heap allocation, file access or archive decoding in query or page.
- First-page-only storage must retain a complete total, never act as a full candidate list when truncated, and handle arbitrary page capacities, page boundaries, later continuation, resetting and cancellation. Consider forward traversal from the last consumed title to avoid rescanning earlier pages. Preserve continuation validation and independent sessions.
- For bitmaps mask final unused bits, test 0/1/7/8/9 and large counts, sparse/dense and no-hit cases. Avoid assumptions about byte order or CPU-specific bit instructions. For 16-bit lists test representation boundaries and any reserved sentinel explicitly. Fall back cleanly for unrepresentable catalogues. Preserve duplicate suppression and exact directory order for every path.
- Compare actual allocations at budgets 0, 80, 160, 363, 400, 5808 and 11616 plus strategy-specific cutoffs and injected failures. Use representative subsets on hardware. A small first-page buffer may be the best compromise. Do not preselect it or enable a default cache without evidence and separate approval for default migration.

### 6.3 Optimise the matching loop only where measured

Profile normalisation, raw/title retrieval, alias exception handling, substring matching and repeated visits. Review the existing filter-prefix implementation before proposing a replacement. Try cheap single-byte and short-query paths, streaming folded comparisons, reusing query preprocessing and avoiding unnecessary display reconstruction where the data supports it. Test both common hits and worst-case repetitive/no-hit strings. Preserve all Matches across ignored separators and genuine aliases. Do not restrict Contains to a prefix region, materialise a normalised catalogue, change on-disk metadata or require a full index.

Compare independent and incremental Contains searches, including L → Lo → Lot → Lotu → Lotus, repeated input, backspace and replacement. Verify complete candidate reuse only when mathematically valid. Include late matches, matches in the middle, zero results, punctuation, aliases and high-byte characters. Retain only measured wins with acceptable executable size and worst-case latency.

## 7. Non-negotiable regression and acceptance checks

Run these checks after relevant changes and again on the selected combined implementation.

- Compare v1 exhaustive, v1 AUTO, preserved v2, new v2 exhaustive and all new AUTO/cache paths. Keep independent expected results. Run the existing full host corpus covering all five packs, previously 12670 paired comparisons plus 83 synthetic cases. Report actual coverage and added cases. Verify ordered identities, complete counts, display spelling and page concatenation, not just checksums. Print exact query bytes, mode, prior state, budget and first differing row. Investigate any pre-existing discrepancy separately.
- Preserve ASCII-only folding and removal of exactly ASCII space, apostrophe and hyphen. Distinguish plus, ampersand, digits and high bytes. Include IK+, IK, 4th&Inches, 4th and Inches, StripPoker2, Maniac Mansion, Lotus, raw/alias duplicate hits, collisions, zero/one-title files, leading disabled prefixes, high bytes, literal wildcard and equals, invalid CLI syntax, embedded NUL, separator-only and 255/256/257-byte inputs. Exercise CLI as well as C API.
- Exercise capacity zero, one, 20, arbitrary page sizes, empty/end pages, stale and fabricated continuations, mode changes, cancellation during candidate creation and paging, cancellation recovery, repeated open/close and interleaved handles. Verify no stale hits, hidden allocations or post-open I/O. Test mandatory and optional allocation failures, capped blocks, leaks, partial I/O and error cleanup. Use available sanitizers on host where practical. Never mutate or delete original input fixtures.
- On A600 rerun at least the compact 75-case equivalent over all five packs plus targeted new cases for every selected strategy. Use disposable verified inputs, bounded jobs and host-matched canonical outputs. Include repeated session lifecycles on Games/Demos and memory snapshots after close. Maintain the recovery limits throughout. Record skipped or unavailable tests separately.
- Record absolute timings and relative changes for each optimisation alone and combined. If a candidate wins only on host, label it experimental or exclude it. Prefer the simplest solution when differences fall within normal variation. Keep optional cache failure correct even after a faster implementation wins.

### Research ambitions on this A600

These are exploratory Games Workbench targets, not acceptance gates. Label the cache policy for every value. No weakening validation, omitting work, prewarming hidden state or redefining timing boundaries to claim a target.

| Operation | Historical v2 | Research ambition |
|---|---:|---:|
| READY, no cache | 1352 ms | below 1000 ms |
| Blank query | 59.9 ms | below 1 ms |
| Starts Lotus, no cache | 2.535 ms | below 2 ms |
| Exact Lotus, no cache | 2.516 ms | below 2 ms |
| Contains Lotus count | 268.7 ms | below 150 ms |
| Starts Lotus after blank, 11616 B | 129.3 ms | below 5 ms |
| Contains Lotus first index page with bounded cache | 142.9 ms without cache | below 1 ms with stated budget |

## 8. Build and handover

Inspect the actual Makefile targets and distinguish build-only targets from test execution. Starting commands follow. Run modes sequentially and protect source fixtures first.

~~~text
git status -sb
git log -5 --oneline
python -m unittest tests.test_search_benchmark_summary -v
python tools/summarize_search_benchmark.py --help
make TARGET=host MODE=release search-benchmark-tools-test
make TARGET=host MODE=release search-v2-test
make TARGET=host MODE=release search-compare-benchmark
make TARGET=host MODE=release catalogue-open-phase-benchmark
make TARGET=amiga MODE=release amiga-search-v2
make TARGET=amiga MODE=release amiga-search-compare-benchmark
make TARGET=amiga MODE=release amiga-catalogue-open-phase-benchmark
make TARGET=host verify
~~~

Run actual host acceptance, Python regressions, v1 identities, v2 reader/writer and search suites, allocation guards, release/profile/debug suites and 68000 cross-builds. Verify what the umbrella target covers and fill gaps. Use the real arguments required by the checked-in runners. Add a reproducible command for regenerating historical and current Markdown reports. Hash every final native executable readback. Repeat affected native measurements after any code change. Never attribute an older binary's evidence to a newer build.

Update docs/CATALOGUE_V2_STAGE5B1.md and docs/CATALOGUE_V2_STAGE5C.md with clearly labelled historical corrections. Add a concise optimisation report, update docs/SEARCH.md, docs/STATUS.md and docs/DECISIONS.md. Include architecture, selected/rejected prototypes, repeat commands, measurement boundaries, evidence locations, exact versions and caveats. Check the final Git diff/status and explicitly release the Amigent turn. Preserve recoverable workspace information.

Finish with a self-contained report answering these questions.

1. What passed, failed, was rejected or remains blocked in each of 5C.1, 5C.2, 5C.3 and 5C.4? Give commit IDs, verification totals, final hashes and evidence paths.
2. Which historical figures or claims were wrong? Show corrected units and tested reproduction steps.
3. For Games and Demos, how do v1, original v2 and final v2 compare for open, prepare, READY, usable blank page, fresh first search, Blank, Starts, Contains, Exact, complete browsing and typing? Include sample variability, media, hits, budgets and peak/largest/live memory. Include a compact all-pack comparison.
4. What caused the post-blank slowdown, how was it fixed, and what is the measured cost for a full typing and paging session? Which cache is recommended for zero-budget, low-memory and interactive use?
5. Which validation costs were removed while retaining all protections? Which work remains expensive? What did the metadata experiment establish?
6. Were there any restarts, failures, abandoned jobs or residual files? Was the turn released? Give minimal repeat/resume commands and distinguish A600 evidence from remaining original-68000, minimum-stack, fragmentation and 2 MiB work.
7. Is the selected v2 implementation ready for opt-in Stage 5D integration? Name the highest-value next step and justify it with evidence.

Stop after Stage 5C.4. No application integration, GUI, ranking, hardware filters, selection, downloads, file-format migration, installation or default changes in this assignment.
