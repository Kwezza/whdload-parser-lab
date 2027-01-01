# WHDFetch | Stage 4F, Stage 5A.1 and conditional Stage 5B

## Assignment for the Visual Studio agent

Work autonomously in C:\Amiga\Programming\whdload-catalogue on rewrite/whdfetch. Implement, test, measure and document the work below. Use my physical A600 via Amigent. You have permission for bounded crash recovery, diagnostic builds, varying process stacks, and automated reruns within the limits below. This supersedes the previous prompt's fixed 32 KiB stack and campaign-wide stop after one restart. No routine approval is needed within scope.

Start with writer stack investigation. Run reader qualification independently, even if the writer remains unresolved. Once the reader passes the stability gate, proceed directly to Stage 5B in this assignment. Stop before Stage 5C. Do not wait for my approval between stages.

The PC builds downloadable catalogues. The Amiga must also remain able to generate them offline if the website disappears. Keep both paths portable. The expanded A600 is the development machine. Its results cannot establish stock 68000 speed, a 2 MiB system minimum or performance on other storage.

## 1. Establish the exact starting point

- Check working directory, git status, branch, history, applicable AGENTS.md and local build instructions. Expected reviewed HEAD is 8b38731 following 0fa2b7d, 8e81b0a and 16f78ca. Inspect any newer work, preserve it, and adapt without resetting or switching branches. If the checkout is wrong, resolve it before writing. Do not use the parser-lab checkout.
- Read docs/STATUS.md, docs/DECISIONS.md, docs/CATALOGUE_V2_SPECIFICATION.md, docs/CATALOGUE_V2_VALIDATION.md, docs/CATALOGUE_V2_STAGE4.md, docs/CATALOGUE_V2_STAGE5A.md and the relevant Stage 3B evidence. Use the previous prompt for context only. Inspect Makefile, include/catalogue.h, memory and I/O hooks, builder.c, reader_v2.c, v2_verify.c, existing v1 accessors, CLI commands, tests, reference decoder and native timing harnesses.
- Preserve all untracked user files, previous campaigns, scripts and prompts. No git clean, reset, force operations, push, publication, installation or change of default catalogue. Make focused local commits of your own source, tests, automation and docs. Avoid generated binaries and large evidence in Git. Keep a machine-readable run manifest with reproducible commands and relative evidence paths.
- Keep the frozen v2 format and v1 API/defaults intact. Never regenerate expected results to make a failure pass. Resolve disagreements against the specification and independent evidence. If a change to the format is genuinely required, document it for my decision and continue unaffected work.

### Evidence to verify before rebuilding

| Item | Expected SHA-256 |
|---|---|
| tests/fixtures/catalogue_v2_reference.json | 9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa |
| Reviewed release writer | 0FB47E2C0AF5C66D7C70A78DD029112FA21B8A570316F838824B68DFCD6B2E97 |
| Earlier deployed writer | A0D1B4EDD5FE25CBD9DA77E272DF9557399CF7927427C2A90028BF495FB38796 |
| Reviewed release reader | 1E3422464D65C80B209F54C4875B6171C4983151DA218AC07872B83C7E54C98D |

Check actual hashes against the repository evidence. Preserve baseline copies before replacing builds. Record differences and associate each result with the exact executable used. The earlier A600 ran three small packs successfully, then restarted during Demos. No guru was retained. The subsequent v1 fix changed the release writer. No native reader run was established.

Previous evidence lives under build/catalogue-v2/qualification/native-a600-s4s5a-20261230/ and Workbench:WHDBench/s4s5a-20261230-1540. Preserve the old workspace, including two reported empty candidate directories, unless exact ownership and safe cleanup can be proved. Never use a stale lock or partial file as proof of success.

## 2. A600 operating authority and recovery

1. Discover available Amigent operations. Check registered machine identity, status, current user/turn, uptime or boot identity, OS, CPU, free and largest Chip/Fast blocks, writable storage, space and volume health. Expected A600 is a physical 68040/FPU, AmigaOS 3.2, approximately 64 MiB Fast. Resolve discrepancies before deployment. Never substitute WinUAE or another Amiga. Respect hands-off requests and other users.
2. Acquire the A600 turn for exclusive operations. Release it in a finally path, including failures, and during extended host work. Use a fresh short unique directory under Workbench:WHDBench/ per campaign, with short children and Amiga-safe components at most 30 characters. Keep an ownership manifest on the PC. Use only disposable copies of inputs and outputs. You may replace your own binaries, logs and scratch files there after checking no job uses them. Preserve failure evidence first. Never recursively delete a shared parent.
3. Transfer in binary mode. Retrieve and compare SHA-256 of actual deployed executables and inputs before use. Check pack identity, definitions and DAT versions. Use supported background jobs with unique IDs, status, exit codes and separate logs. Set the stack in the actual launching context. Verify it inside the process where possible. A separate shell's Stack command proves nothing about another job.
4. On timeout or loss of contact, check the existing job, boot identity, connection and output before resubmission. Distinguish transport loss, timeout, process failure, user reboot and confirmed machine restart. Do not launch duplicates. Keep a host-side checkpoint before each operation. Preserve last completed phase, job ID, time, input, stack, executable, output and any available crash information.
5. Automatic reconnection, turn reacquisition, fresh test directories, redeployment, diagnostic changes and controlled software restart are authorised. If already rebooted, do not reset again. Use only supported Amigent restart facilities when necessary for recovery, with exclusive ownership, no unrelated work, no active disk writes and no evidence of volume damage. Allow at most one deliberate recovery restart per incident, two in the assignment. No forced power cycling, startup edits, OS patching, volume repair, formatting, repartitioning, permanent configuration changes or changes to unrelated data.
6. After recovery, recheck identity, availability, filesystem validation, free space, memory, old jobs and partial outputs. Wait for normal validation to finish. Prove basic health with a small disposable write/readback and known-good minimal executable before heavier runs. Resume from the last verified checkpoint. A lost turn must be reacquired before using the machine again.
7. Allow at most three unexpected machine restarts across this assignment, counting from this new campaign. Persist the count across sessions. After each incident change a meaningful variable or add diagnostics. Never blindly repeat a crashing command. After two consecutive failures at one operation suspend that path until a materially different mitigation has been verified on the host. At the third unexpected restart, persistent filesystem errors, unrelated instability or repeated boot failures, stop all physical testing and report. Keep working on independent permitted host tasks. Do not bypass limits by renaming a campaign.
8. One writer failure does not cancel reader work. After the health checks, use known-good PC-generated catalogues in a separate reader workspace. If the A600 is unavailable, complete independent Stage 4F and 5A.1 host work and prepare resumable commands. Do not invent a native pass or start 5B without its gate.

## 3. Stage 4F | Investigate and qualify the writer

### A. Establish the cause before optimising further

Treat stack exhaustion as a hypothesis. Inspect the real v2 synchronous call chain from catalogue_build_v2 through build_internal, parser, sorting, composition, verification and activation. Builder contains scratch[20][512] and owned_directory[512], with a local candidate[512] in build_internal. Identify nested buffers and recursion. Exclude v1-only frames and mutually exclusive paths from v2 totals. Inspect compiler output, frame sizes, library calls, optimisation effects, callbacks and qsort depth. Compare against the previously successful c901399 implementation without changing the checkout.

- Establish actual process stack bounds and current stack pointer using supported Amiga facilities or a small reviewed diagnostic helper. Report configured size, observed usable size, peak observed usage and minimum sampled headroom per phase. Distinguish sampled lower bounds from a proven worst case. Do not overwrite live stack memory, probe outside bounds or deliberately induce overflow. If bounds cannot be measured, explain exactly what is known.
- Add low-overhead opt-in phase markers around input inspection, range growth/sort, scratch creation, write, definitions, extensions, verification, promotion and cleanup. Flush diagnostic checkpoints outside timing runs. Record last successful phase even if the final log is lost. Avoid logging inside every record loop.
- Audit compact payload reallocations, stale pointers, offsets, arithmetic and ownership, comparator stability, alignment, scratch naming, cleanup, native runtime differences and I/O failures. Run host sanitizers or equivalent diagnostics where supported. Exercise synthetic large prefix groups and repeated growth. If needed isolate the failing DAT range with reproducible reduced inputs. Keep synthetic evidence separate from golden results.
- Start native diagnostics with 131072 bytes, first a small pack, then Demos at 1048576 workspace bytes. Change one variable at a time where safe. Try 65536 and then 32768 only if measured headroom or conservative analysis supports it. Skip unsafe reductions and explain. A larger-stack pass alone cannot prove stack overflow. Do not reproduce a destructive failure merely to complete a table.
- If justified, move oversized automatic storage into checked project-managed allocations, shorten buffer lifetimes or share non-overlapping scratch buffers. Account for all added memory and workspace limits. Cover every allocation failure and cleanup path. Preserve v1 behaviour, error categories, lock ownership, rollback, existing active output and cancellation. Keep instrumented builds separate from release results. Recommend a supported stack with documented margin.

### B. Verify the final writer

Run host writer acceptance, fault tests and v1 regression tests. Compare with previous Games peak 510864 bytes and largest allocation 94242 bytes. Repeat all five host packs twice at 286720 bytes and probe 276480 bytes. Record actual outcomes, including any change in accounting. Do not sacrifice stability or hide allocations to meet 256 KiB. No further tuning to that target is required.

Using one verified final 68000 release writer at a justified stack, run DemosBeta, Magazines, GamesBeta, Demos and Games on the A600 with 1048576 workspace bytes. Use a fresh destination each time. Check return code, retrieve every file, compare full bytes, size and SHA-256 with independent golden data and run the independent decoder/full verification. Record runtime, stack, storage, budget, CPU and memory. After stable success, try a constrained Games run at 286720 if supported. Keep that result separate from baseline qualification. Avoid needless repeated physical writes.

A changed writer binary requires requalification for a final five-pack claim. If blocked, state exactly which hash and packs passed. Leave reproducible recovery instructions and proceed to 5A.1 whenever the physical safety conditions permit.

## 4. Stage 5A.1 | Native resident reader and benchmark

### A. Reproducible fixtures and tests

Use independently verified PC-built v2 files for all five packs regardless of writer status. Build matching v1 Games and Demos files from identical inputs, rules and definitions. Verify counts and semantic equivalence before comparing times. Keep full-image CRC verification separate from ordinary open. Do not weaken structural checks or change the meaning of integrity_checked.

- Re-run host reader tests in release, profile and debug with explicit paths to all five images. Inspect the test driver. Running without arguments may exercise only synthetic fixtures. Verify empty files versus legal empty catalogues, corrupt inputs, unsupported features, cancellation, read/seek/close errors, allocation failures, repeated and interleaved handles, resident access after source removal, and complete cleanup.
- Add deterministic maximum-single-allocation controls independent of the total budget. On Games and Demos test just below, at and above the observed largest request with ample total budget. Exercise varied failure positions and fragmentation simulation with live allocations where feasible. Require a clean error, NULL unpublished handle and restored live allocation baseline on failure. Label simulations honestly. Do not exhaust physical system RAM.
- Run final native reader CLI on all five images, smallest first. Check metadata against the independent decoder. Use release for functionality and separate profile/debug runs for memory and fault diagnosis. The release CLI's --stats does not provide allocator statistics. Check actual process stack for reader and harness separately.
- Run a bounded in-process lifecycle test on Games and Demos, at least 25 successful open/info/close cycles each with no outstanding project blocks, invalid frees, metadata drift or unexplained persistent system-memory loss. Test interleaved handles and a resident read after closing/removing a disposable source copy. Include a safe malformed fixture and cancellation check. Never delete a pinned input. Repeat affected tests after fixes.

### B. Build a reusable native benchmark

Implement a small opt-in portable benchmark harness and repeatable host orchestration using existing project conventions. Reuse existing timing utilities where suitable. Keep release reader-only CLI independent of parser, writer, GUI and benchmark dependencies. Put v1/v2 comparison in a separate test executable. Document every build, transfer and invoke command. Where Amigent requires agent tools, provide a resumable checklist and machine-readable run state rather than claiming nonexistent unattended APIs.

1. On A600 use native EClock ticks and actual frequency, safe rollover handling and sufficient precision. Measure timer overhead. Keep console output, transfer, polling and diagnostics outside timed intervals. Record storage, stack, compiler flags, build identity and idle conditions. Use the same volume and comparable paths. Describe cache conditions. Do not reboot to simulate cold caches.
2. For Games and Demos measure raw read of each file, v1 ordinary open, v2 ordinary open, info access and close separately. Time from before open to a validated resident handle with file closed for v2. Document differences in v1 work, file lifetime and integrity policy. Measure explicit full verification separately. No alias preparation, search or UI in these intervals. Never label ordinary open READY.
3. Use one warm-up per configuration and at least five measured paired samples, alternating order. Record individual ticks, milliseconds, min/median/max, paired differences and speed ratios with clear denominators. Report first observed opens separately. Retain failures and anomalies. Use batches for sub-resolution operations. No speed targets and no comparison ratios across different CPUs.
4. In separate instrumented runs break down header/directory, allocation/read, titles and exceptions, definitions, extensions, variants/archives and cleanup where practical. Avoid double counting. Record peak requested bytes, live bytes after open, temporary overhead, largest request, allocation count, after-close baseline, executable size, stack and free/largest Chip/Fast blocks. Distinguish OS snapshots from allocator counters.
5. Compare against Stage 5A host Games/Demos peaks 330919/81272 bytes, resident section totals 324880/79952 and largest allocations 94242/24332. Report resident sections separately from the handle and other live allocations. Investigate unexplained regressions. Keep the old accelerated 68000 READY figure of 5073 ms as historical context only.

### C. Explicit gate for starting Stage 5B

Record PASS, FAIL or BLOCKED for each item in a short evidence table before writing Stage 5B production code.

- Current host reader regression, corruption, cancellation, allocation and capped-block tests pass. Original-68000 cross-builds succeed.
- Verified A600 release reader opens all five correct images and returns expected metadata. The A600 Games/Demos repeat tests pass with clean project memory accounting, no unexplained instability and adequate stack margin.
- Native Games and Demos ordinary-open samples are captured and reproducible. A problem confined to the v1 comparator or optional timing instrumentation may be reported separately if v2 correctness, repeated operation and native v2 timing are established.
- No unresolved reader corruption, crash or machine-wide safety stop. A separately isolated writer issue, 256 KiB target, WinUAE, 2 MiB or physical 68000 qualification does not block the gate.

If passed, record the baseline commit, hashes and evidence, then proceed immediately. If failed, diagnose, repair and repeat within the recovery limits. If blocked, complete independent 4F/5A.1 tasks and leave exact next commands. Do not waive a reader stability failure to reach 5B.

## 5. Stage 5B | Resident catalogue access only

Provide the smallest useful typed, read-only API for browsing the resident v2 data and supporting later search. Start with a short design note mapping each accessor to the specification, v1 semantics, expected cost and ownership. Implement it in this assignment once the gate passes.

### A. API and behaviour

- Preserve opaque WHDF_CatalogueV2 handles, opt-in whdf_catalogue_v2_* naming, established return codes, ordinary-open semantics and v1 ABI. Keep all mutable cursor state with the caller. Document zero-based public indices, on-disk sentinels, widths, lifetime, invalid arguments, absent optional values, output state on errors and buffer sizing. Never expose private structures or assume on-disk strings are NUL terminated.
- Support sequential traversal and direct title access, raw key, exact display spelling, inline display reconstruction, first variant and count. Provide efficient next-record traversal where byte offsets are used. Avoid rescanning from the beginning for every title.
- Decode variants and their archive associations, versions, flags, optional fields, lengths, CRC state and all metadata defined in the specification. Recover exact XML-decoded archive names into caller storage. Report required capacity including terminator consistently. No silent truncation.
- Resolve local definitions, dictionaries and shared extension records with their facts, qualifiers, ordering, absent values and reuse semantics. Distinguish local IDs from semantic values. Exercise multiple variants sharing one extension. Never interpret a byte offset as an ordinal.
- Expose raw folded two-byte prefix directory entries and safe title ranges, correctly translating title-section byte boundaries. Cover the final sentinel, empty catalogue, one-character and non-ASCII keys. Provide read-only access to validated raw-prefix and alias exception records needed by later search. No query engine, result masks, ranking or alias rebuilding.
- Use checked fieldwise big-endian reads, safe arithmetic and bounds, including odd addresses on the 68000. Reuse validated helpers where possible. No file access after open, global scratch storage, unbounded recursion, per-record heap allocation or mandatory second catalogue copy. Prefer borrowed byte spans and caller buffers. Document borrowed data expiry on close. Preserve interleaved independent handles.
- Do not add a large eager index, change the file format or move expensive preparation back into open. If a lookup is inherently sequential, document complexity and measure it. Record any justified extra memory or startup cost.

### B. Verification and performance

1. Add reader-only tests and a deterministic semantic dump or digest harness. Use the independent reference decoder and matching v1 data as oracles. Compare every title, display, variant, reconstructed archive name, field, flag, definition, qualifier, shared extension, dictionary value, raw prefix range and exception across all five packs. Compare logical identities and ordering where specified. Explain intentional representation differences. A matching count or digest alone is insufficient for host acceptance. Produce first-difference diagnostics and totals.
2. Cover legal empty and singleton catalogues, first/last and out-of-range indices, invalid handles and arguments, exact fit, one-byte-short and zero-size buffers, long names, shared records, absent metadata, unusual bytes, and specification sentinels. Include interleaved traversal and repeat access after removing a disposable source. Use guard bytes and allocation/I/O counters to detect writes outside buffers, hidden allocations or reopening. Keep malformed-image rejection tests intact.
3. Run the final 68000 native traversal harness on all five verified files. Compare host and A600 canonical semantic counts and digests using explicit field encodings, never raw C struct bytes or pointer values. Include known spot checks. On mismatch retrieve enough data to localise the first difference. Recheck the actual final reader CLI and lifecycle tests after changes.
4. For Games and Demos time full title traversal, display decoding, all variants, archive-name reconstruction and representative deterministic random lookups. Consume results to prevent dead-code elimination. Separate validation/digest overhead from access timing. Repeat the 5A.1 ordinary-open and memory measurements with identical conditions. Report any regression, its cause and trade-off. Preserve the standalone footprint comparison.
5. If native instability returns, follow the same cumulative recovery policy. Preserve the last passing baseline and distinguish host implementation, cross-build and native qualification. Do not start Stage 5C.

## 6. Build, evidence and handover

Check the actual Makefile and tool paths before use. Start from these commands and add precise targets for new tests and benchmarks. Run modes sequentially because tests may share scratch paths.

~~~text
git status -sb
git log -5 --oneline
make TARGET=host MODE=release catalogue-v2-test
make TARGET=host MODE=release catalogue-v2-reader-test
python tools/catalogue_v2_acceptance.py --help
python -m unittest tests.test_analyse_catalogue_v1 tests.test_model_catalogue_v2 tests.test_model_catalogue_v2_stage3a tests.test_stage3b1_campaign tests.test_catalogue_v2_reference -v
make verify
~~~

Run the actual acceptance campaign using its documented arguments, not just --help. Repeat relevant tests for release, profile and debug, including explicit five-image reader tests, source allocation guard, existing v1 identities and prefix checks. Confirm what make verify runs. Cross-build with established vbcc +aos68k -cpu=68000 settings without FPU or later CPU requirements. Verify final manifest hash and final Git diff/status. Preserve local evidence before any build target that replaces it.

Native command forms follow. Substitute actual verified paths in the same launch context. The stack shown is an initial diagnostic configuration.

~~~text
Stack 131072
catalogue_build_v2 defs Demos input.dat demos.v2.cat 1048576
catalogue_read_v2 demos.v2.cat
catalogue_read_v2 --stats demos.v2.cat
~~~

Update docs/CATALOGUE_V2_STAGE4.md, docs/CATALOGUE_V2_STAGE5A.md, docs/STATUS.md and docs/DECISIONS.md. Add docs/CATALOGUE_V2_STAGE5B.md if reached. Include a concise reproducible runbook and host-side evidence manifest. Record any remaining failure without overwriting historical results.

Finish with a short report containing the following.

1. Separate verdicts for Stage 4F, Stage 5A.1, its stability gate and Stage 5B. Distinguish passed, failed, skipped and blocked.
2. Stack diagnosis, confidence, phase evidence, fixes, measured or estimated margin, recommended stack and recovery history including restart count.
3. Per-pack host/native results, verified executable hashes, pinned output comparisons, memory and final-binary coverage.
4. Games/Demos v1 and v2 timing table, raw sample location, memory, 5B traversal results and comparison against the 5A.1 baseline.
5. Changes, tests, local commit IDs, evidence paths, residual owned files, confirmation the Amigent turn was released, and minimal repeat/resume commands.
6. Remaining risks and readiness for Stage 5C. Keep physical 68000, minimum-memory and real fragmentation claims separate.

Stop after Stage 5B. Leave the default application, website and installed catalogues unchanged.

