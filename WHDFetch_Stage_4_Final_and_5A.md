# Visual Studio agent task — Finish WHDFetch Stage 4 on the real A600, then implement Stage 5A

## Assignment

Complete the outstanding Version 2 writer reliability, memory and native qualification work. Use my **physical A600 through Amigent** to test the final writer across all five packs. Then implement, verify and measure the **Stage 5A resident Version 2 loader** on Windows and the same A600.

I authorise isolated deployment, execution, measurement, retrieval and cleanup of this task's own files on the registered A600. This supersedes earlier instructions limiting native work to WinUAE. Do not use WinUAE, the physical A500+, the default Amiga or any other target for this task.

Work autonomously through both stages, with separate local commits and evidence. Do not stop after planning, a successful build, one native smoke test or the Stage 4 report. If the A600 is unavailable, finish all independent Windows work and cross-builds for both stages, preserve a resumable native campaign and report exactly what remains. Do not claim original-68000 timing, 2 MiB qualification or full search readiness from an expanded A600.

## 1. Environment, scope and preservation

- Run on my Windows development PC in `C:/Amiga/Programming/whdload-catalogue`, branch `rewrite/whdfetch`. Read `AGENTS.md`. Check repository root, HEAD, status, staged files and recent history. The handover baseline is `c901399` with nine local commits ahead of GitHub. Confirm it is present or an ancestor of the live revision. Do not replace this checkout with an older remote clone. If running against a stale cloud clone, report that explicitly and do not reconstruct missing work there.
- Preserve existing work, including `WHDFetch_Stage_4_Completion.md`, this prompt, `scripts/RestartWINUAE.ps1`, other untracked files and all earlier campaigns. Do not reset, clean, switch branches, modify the legacy/parser-lab checkouts or commit user files.
- Read `docs/CATALOGUE_V2_SPECIFICATION.md`, `docs/CATALOGUE_V2_VALIDATION.md`, `docs/CATALOGUE_V2_STAGE4.md`, `docs/STATUS.md`, `docs/DECISIONS.md`, `docs/MEMORY.md`, `docs/JOBS.md` and relevant parts of `docs/SPECIFICATION.md`, `docs/SEARCH.md`, `docs/BENCHMARKS.md` and `docs/BENCHMARK_OPTIMISATION.md`.
- Inspect the v1 resident reader and public API, `src/catalogue/builder.c`, `src/catalogue/v2_verify.c`, `src/cli/catalogue_build_v2.c`, `include/catalogue.h`, project memory/I/O wrappers, Makefile, tests, Python reference and acceptance tools. Inspect prior Amigent automation and the archived evidence under `build/catalogue-v2/completion/native-a600-s4e-20261230/` and `native-s4e-20261230-1138/`. These are historical controls only.
- Keep the approved v2 bytes, v1 default behaviour, installation paths and public v1 contracts unchanged. No GUI, network features, profiles, ranking, selection, optional masks, normalised stream, Stage 5B public iteration APIs or Stage 5C searching. No external publication, push or PR. Follow local commit guidance, staging only your own work.
- Keep generated images, binaries, raw logs, native readbacks and manifests under unique ignored campaign directories, for example `build/catalogue-v2/qualification/<run-id>/` and `build/catalogue-v2/reader5a/<run-id>/`.

## 2. Immutable acceptance controls

Pinned manifest: `tests/fixtures/catalogue_v2_reference.json`

Expected SHA-256: `9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa`

| Pack | Archives | Titles | V2 bytes | Catalogue CRC32 |
|---|---:|---:|---:|---|
| DemosBeta | 12 | 11 | 1,580 | e51b768b |
| Magazines | 104 | 103 | 8,424 | 2f26c1e0 |
| GamesBeta | 128 | 107 | 10,396 | eaae0e09 |
| Demos | 904 | 797 | 80,144 | 500a9442 |
| Games | 3,973 | 2,904 | 325,072 | 22e6b6ed |

At handover the fixed release writer SHA-256 was `B934CAC6B4CC7B69B160EFFA2D79156AF14C62597CD2EF3A847487F42569004F`. The previous archived executable readbacks instead identified an earlier build beginning `D425B313`. Do not infer which binary generated an output from its filename. Record the actual new build hash, verify the deployed binary by retrieving it before execution and bind every result to that verified hash. Rebuilds may legitimately change executable hashes. Catalogue bytes must remain identical.

Reproduce baseline controls using isolated outputs. Confirm actual command options before use.

~~~bat
git status -sb
git log -5 --oneline
make TARGET=host catalogue-v2-test
python tools/catalogue_v2_acceptance.py --help
python -m unittest tests.test_analyse_catalogue_v1 tests.test_model_catalogue_v2 tests.test_model_catalogue_v2_stage3a tests.test_stage3b1_campaign tests.test_catalogue_v2_reference -v
~~~

Use the documented tracked-input bootstrap if ignored prerequisites are missing. Do not silently repin reference files, relax comparisons, change checksums or alter the binary contract to accommodate implementation errors. Preserve mismatches, identify the first different byte and field, and explain the cause.

## 3. Stage 4 follow-up — Finish writer reliability

### 3.1 Temporary paths and ownership

The previous native fix changed scratch names to 21-character hashed siblings and avoided zero-precision string formatting on vbcc. Review all paths, including the remaining appended `.candidate` and `.backup` suffixes and both synchronous and cooperative paths. The current scratch helper removes a deterministic pre-existing path before opening it. Eliminate the risk of deleting a foreign file or another build's working data.

- Keep generated Amiga filename components within 30 characters, including long but legal output names. Reject unsupported output names safely. Preserve correct handling of relative paths, root-volume paths, nested AmigaDOS paths, Windows drive prefixes and separators. Check negative and truncated formatting results before using any buffer.
- Use an ownership-safe sibling scheme. Distinguish unique temporary work from the recoverable backup. Choose an exclusive reservation or collision-safe refusal protocol suitable for Windows and AmigaDOS. A random or hashed name alone is not proof of ownership. Do not truncate, erase or claim an existing foreign file. Handle two builds targeting the same output without a check-then-delete race.
- Preserve existing valid v1 and v2 files and recognised backups. Keep rollback discoverable after interruption. Document handling of old backup names, abandoned candidates, collisions, insufficient path capacity and cleanup failures. Maintain same-volume rename semantics.
- Add regressions for the actual vbcc relative-path case, long names and nested paths, simultaneous or interleaved builds, forced name collision, pre-existing sentinel and cancellation at different stages. Verify contents and hashes of unrelated files and active/backup data. Run risky collision and fault injection on the host. Run safe path cases in the isolated A600 workspace.

### 3.2 Measure and reduce peak writer allocations

The earlier Windows profile showed a 1,030,888-byte peak with a 798,720-byte largest request at 1 MiB workspace. The 768 KiB case still peaked at 1,018,408 bytes with a 786,240-byte largest request. The workspace flag is not a total-process RAM ceiling. The current floor is 768 KiB. Confirm the limiting phase instead of assuming the extension index is the bottleneck.

1. Capture a before profile on Windows and, if available, a controlled A600 Games/Demos profile using the preserved baseline build. Use a unique short output name. Do not deploy a known-unsafe path test before ownership hardening.
2. Attribute actual high-water allocations to parse/classification, prefix-range sorting, temporary names, definition mapping, extension sharing, section composition, candidate verification, promotion and cleanup. Inspect `BuildItem`, `range_append()`, fixed-capacity names/fact arrays, range lifetime, geometrical growth and any realloc overlap. Record item size on each ABI, maximum live range, capacity and useful versus reserved bytes. Separate required storage from optional buffers.
3. Address the dominant avoidable contiguous allocation. Compare compact sortable descriptors referencing packed variable payloads against a bounded run/spill route. Prefer the smallest maintainable change that materially reduces peak and largest-block demand. Avoid a new quadratic scan or one expensive seek per comparison. Preserve correct ordering and deterministic ties across partitions.
4. Provide and exercise a genuine constrained-memory route when practical. Test 1 MiB, 768 KiB and at least one materially smaller supported budget. Investigate 512 KiB and 256 KiB as engineering targets. If unsafe or unsupported, identify the exact minimum, limiting allocation and a concrete remedy. Do not simply lower the numeric guard or choose a budget that bypasses the hard case. If a large range cannot fit, exercise a bounded spill path or explicitly document the unresolved limitation. Never silently drop records.
5. Retain indexed extension lookup and independent complete byte equality. The prior Games results were 2,445 writer probes, 1,597 exact comparisons and 278 verifier probes. Check for regressions and forced collisions. Preserve 2,376 unique Games extension records and 387 Demos records. Verify that I/O errors cannot masquerade as mismatches.
6. Use the project allocation API. Measure project peak, largest allocation, live blocks, reallocations, scratch files, actual temporary disk high-water, open handles and reads/writes. Report host and native observations separately. State what is estimated, sampled or unmeasured. Do not add non-overlapping peaks or ignore simultaneous existing catalogue, candidate and backup disk usage.

### 3.3 Host acceptance before final native writer runs

- Retest cancellation, individual and persistent allocation failures, partial I/O, seek/flush/close failures, validation failure, rename/rollback failures, interrupted builds and repeated cycles. Exercise recovery with existing valid destinations. Use injected failures and owned test files. Never fill a real disk.
- Run all five packs directly from tracked DATs and definitions in release, profile and debug, two output directories and at least two workspace budgets. Include the new constrained path. Require byte equality, pinned SHA-256, CRC, independent decode and all 5,121 archive identities. Keep the production path independent of Python, v1 intermediate files and website availability.
- Run `make verify` and explicit v2 acceptance checks. Preserve the source allocation guard. Cross-compile final writer and relevant tests with the established vbcc `+aos68k -cpu=68000` settings in release/profile/debug. Confirm no FPU or later CPU requirement. Preserve hashes, maps, flags and sizes. Do not treat cross-compilation as execution.
- Commit writer fixes and tests separately from reader work. Tag each campaign in its manifest with the exact source revision and any working-tree delta. Use the same final release executable across all five A600 writer runs.

## 4. A600 operating procedure — applies to both stages

### Preflight and guardrails

1. List registered Amigent machines, check current status and explicitly select **A600** on every target operation. Use the registry's current address. Do not hardcode an old IP or fall back to another machine. Previously the physical A600 reported AmigaOS 3.2, 68040/FPU and 64 MiB Fast RAM. Record actual CPU, FPU, OS, total/free/largest Chip and Fast blocks, storage volumes, free disk space and EClock frequency. Report the previously owner-described 35 MHz only as historical unless independently confirmed.
2. Verify identity, responsiveness and available workspace. If status indicates a crash, restart, another active user, hands-off request or mismatched machine, diagnose safely. Acquire an Amigent turn for exclusive operations and release it in a finally path. Do not hold it during extended host development. No remote mouse or keyboard use, resets, system changes, Amigent updates, volume assignments, startup edits, DF0: changes or reconfiguration.
3. Confirm `C:`, `SYS:`, `T:`, `RAM:` and the intended native scratch volume inside the same job context used for the tests. Do not assume the A600 has the WinUAE `PC:` mapping. Prefer supported Amigent file transfer. Use a small non-destructive command to verify return codes, report redirection and retrieval before deploying a campaign.
4. Create a unique short campaign child beneath `SYS:WHDBench/` or another suitable native scratch location with adequate free space. Refuse any pre-existing child. Write a unique ownership token and read it back. Keep every generated path component within the Amiga filesystem limit. Leave all previous workspaces intact, including the two preserved 30 December campaigns.
5. Use the supported background-job mechanism for long-running commands and explicitly set a 32,768-byte stack in the execution context. Check the actual stack where possible. Do not rely on undocumented launch defaults. On timeout, identify the submitted job and check its state before retrying. Never launch duplicate work because the host wait expired. If the machine becomes unstable or restarts, stop further native stress, preserve evidence and continue independent host work.

### Evidence and cleanup

- Automate via the established Amigent integration. Provide an explicit `--machine A600` or equivalent required selector and refuse unspecified or different targets. Include preflight, smoke, run, resume/retrieve and offline comparison. Preserve the previous workflows. Do not assume old Stage 3B.1 cleanup or pack selection is correct.
- Record expected jobs and files before launch. Hash each executable on the PC, transfer, retrieve a separate readback and verify identical bytes **before** using it. Use distinct release/profile/debug names or hash-qualified directories. Bind each native report to the actual binary hash, input manifest, target, command, workspace budget, stack, start/end, return code, unique run ID and output hash. Never rely on inferred filenames or an earlier readback.
- Verify DATs, CSVs and staged catalogues after transfer. Collect raw output, native return codes and completion markers. Reject empty, partial, stale or mismatched reports. Retrieve every required file to a unique PC directory and validate it independently. Maintain a campaign manifest and a concise resume command.
- Cleanup only after confirming the expected set is nonempty, all expected jobs are complete, every required report and output is retrieved and verified, and the fresh ownership marker and exact path still match. Delete only this campaign's owned files and directory. Never purge unrelated RAM files, job files or earlier workspaces. On a failed or ambiguous run preserve the workspace and list residual paths. Always release the turn.

### Measurement discipline

- Use native EClock timestamps and actual frequency where possible. Capture raw ticks, handle wrap safely and batch operations below timer resolution. Keep logging, transfer, console rendering and live Amigent polling outside timed intervals. Separate instrumented/profile runs from release timing. Keep the A600 connected but idle during measurements.
- Separate native storage, RAM staging, host orchestration and transfer times. Record the storage interface/filesystem if known. A RAM-disk catalogue consumes memory in addition to the resident reader. Report it separately. Never extrapolate physical 68000 performance from this A600.
- Use one warm-up and at least five fresh measured samples per configuration for material timing comparisons, alternating order where appropriate. Record individual samples, median, min/max and paired differences. A single functional smoke sample is not a performance claim. Limit unnecessary writes to the physical machine. Use repeat timing mainly for reader open/close; avoid repeated full imports unless needed for a decision.

## 5. Finish Stage 4E on the physical A600

Run in this order: DemosBeta, Magazines, GamesBeta, Demos, Games. Start with a verified smoke build and use fresh output paths. The A600 writer must consume only local DATs and definitions, with native scratch/output and no PC assistance during execution. Do not transfer a prebuilt golden catalogue as writer input.

- Run the final release writer for every pack at its default budget. Repeat Games and Demos at 768 KiB and at the smaller supported budget. Run profile builds for Games and Demos and at least one small debug lifecycle test. Use the existing CLI form `catalogue_build_v2 defs Pack input.dat output.cat [workspace-bytes] [--stats]` or document actual changes.
- Exercise relative and volume-qualified outputs, long legal filenames and a safe existing-output rebuild inside the owned workspace. Confirm no missing scratch files, unrelated deletions, silent fallbacks or surviving incomplete outputs.
- Retrieve the actual A600 output from every successful run. Verify full file bytes, pinned SHA-256 and catalogue CRC, decode independently on Windows and compare against the host C writer and all logical references. Preserve all five verified A600-generated images on the PC for Stage 5A.
- Report total native creation time and available phase timings, largest allocations, peak and post-close memory, scratch usage, disk space and failure details. Keep release timing separate from tracking. Record any differences between Windows and Amiga ABI sizes, file handling or formatted strings.
- Produce an explicit Stage 4 verdict. Do not describe the A600 as original-68000 qualification. Keep WinUAE's earlier Games restart unresolved unless new evidence establishes its cause.

**Continue directly to Stage 5A** after the Stage 4 results. If the A600 is unavailable or an unrelated writer-only issue remains, continue the independent reader work with the pinned host reference images. Never use an invalid or unverified writer output as reader acceptance evidence.

## 6. Stage 5A — Production resident v2 loader

### Objective and interface

Implement a small reader-only portable C module for ordinary opening, structural validation, resident ownership, basic metadata, cancellation and closing of a v2 catalogue. Provide an opt-in CLI and tests. Preserve existing v1 APIs, binaries and default behaviour. Do not silently change an existing v1 function to reinterpret v2 data.

Follow current naming conventions. A reasonable public surface is:

~~~c
typedef struct WHDF_CatalogueV2 WHDF_CatalogueV2;

WHDF_CatalogueCode whdf_catalogue_v2_open(
    const char *path, WHDF_CatalogueV2 **out);
WHDF_CatalogueCode whdf_catalogue_v2_open_controlled(
    const char *path, const WHDF_CatalogueControl *control,
    WHDF_CatalogueV2 **out);
void whdf_catalogue_v2_close(WHDF_CatalogueV2 **catalogue);
~~~

Add a typed read-only info accessor for pack, counts, versions, identities, file size and stored integrity. Reuse existing structures only if semantically compatible. The precise names may change to avoid collisions. Keep ownership opaque and document borrowed lifetimes. Do not expose writable section buffers. Distinguish a stored CRC from a CRC that was actually checked.

Build a reader-only executable, for example `catalogue_read_v2`, with an ordinary open/info/close path and appropriate quiet or machine-readable diagnostics. Reuse the existing explicit full verifier as a separate command or binary. Keep the small reader build independent of the parser, XML, CSV, writer, build jobs, search, GUI and network modules. Inspect host symbols and Amiga linker maps. Report executable size and linked dependencies.

### Loading and memory ownership

1. Initialise output to NULL. Open once, obtain actual file length using the proven portable host/Amiga I/O pattern and read only the bounded header/directory before large allocations. Check magic, version, search rules, flags, IDs, counts, section arithmetic, alignment, extents, canonical gaps and physically possible upper bounds. Never use untrusted counts for unchecked multiplication, addition, alignment or narrowing.
2. Validate directory relationships including unknown required/optional behaviour. Allocate required resident sections independently, largest practical requests first, using the unified memory API and the project's memory policy. Do not require a contiguous full-image block, a second image, Fast RAM or a catalogue-sized stack buffer. Handle empty sections according to the contract.
3. Read required sections in physical order using bounded cancellable chunks. Avoid repeated seeks, rescans and reopening. Skip truly optional independent data safely. Any temporary read/validation buffers must have explicit sizes and lifetimes. Do not allocate a search session, mask table, complete candidate cache or redundant v1 offset/owner arrays during ordinary open.
4. Validate the resident bytes through shared safe, side-effect-free record helpers where practical. Refactor common validation from `v2_verify.c` only with regression coverage for the existing full verifier. Do not invoke the full file verifier and reload the catalogue. Avoid permanently linking writer-only or installation-only processing into the reader.
5. Close the underlying file before publishing a successful resident handle. On failure, cancellation, short read, unexpected close failure or missing essential memory, release every partial allocation exactly once and leave no published object. Make closing a NULL/already-closed handle safe and clear the caller's pointer.
6. After successful open, all Stage 5A metadata access and test-only inspection must use resident memory. No file handle, deferred disk access, reopened DAT, definitions or temporary files. Keep raw section bytes in their portable representation unless a justified conversion improves measured cost. Respect 68000 alignment and use byte helpers for unaligned fields.

### Structural validation versus full verification

Implement the ordinary-open obligations of the approved specification and validation matrix. Preserve full verification during creation, installation and explicit verification. Do not weaken safety or change the contract to improve timings.

| Operation | Ordinary resident open | Full verification |
|---|---|---|
| Header, required features, lengths and safe bounds | Required | Required |
| Record boundaries, alignment, indexes and reference domains | Required | Required |
| Title ordering, display and exception completeness | Bounded structural proof | Full semantic checks |
| Shared extension references and first-use order | Required | Required |
| Complete image CRC | Avoid on ordinary open of a previously verified local image | Required |
| Exact source/DAT comparisons | No external source dependency | Independent acceptance where inputs are available |

Follow the actual contract for canonical duplicate detection and archive token/length validation. Do not drop a required check. If the documented classification is ambiguous, retain safe checks and describe the precise decision needed. Explicitly document what ordinary open cannot detect, including some structurally valid byte changes. Treat a new or replaced unverified file as requiring installation verification.

- Validate raw title ordering with the production raw comparator and exact-byte tie-break. Keep case-only groups distinct. Validate direct title offsets, contiguous variant ownership, terminal prefix range and correct folded raw prefix membership.
- Validate the inline display descriptor and title-ordered exception stream in one bounded traversal. No writer maps or reconstructed expected exception list. Derive only necessary significant prefix bytes. Prove inserted-space display equivalence structurally. Fully compare normalised spellings only for literal overrides. Support both exception kinds on one title and cross-prefix aliases. Reject omitted, extra, stale, duplicated or reordered exceptions.
- Validate variant/archive offsets, dictionary bounds, version and absent sentinels, definition directory, canonical stable keys, one-based local domains, qualifier rules and extension references. Ensure no later accessor can follow a pointer into the middle of a record.
- Use a bounded start-position map or equivalent proved algorithm for shared extensions. Mark only validated starts, allow exact backward reuse and reject interior, forward-skipping and orphan references. Reuse current validation logic where suitable. Record the actual temporary memory. Avoid a quadratic duplicate scan.
- Avoid reconstructing all visible display names, expanded archive names or metadata strings unless the contract explicitly requires that operation at ordinary open. Avoid making one title lookup scan all preceding records.
- Support cooperative cancellation inside long loops, not just phase transitions. Preserve distinct result codes for unsupported format, malformed data, I/O, allocation and cancellation. No silent drop to disk-backed query operation.

### Stage 5A scope boundary

Implement only enough internal access to validate and prove resident data will be usable by Stage 5B. Use a test-only section digest or inspection hook to compare resident contents without adding public iteration/search APIs. No Stage 5B title, variant or archive API rollout. No Starts-with, Contains, Exact, UI, masks or ranking implementation. Do not call the loader's timing READY. READY includes search preparation, which is later work.

## 7. Stage 5A correctness and reliability tests

### Host

- Open and close all five pinned reference images, all five Windows-generated images and all verified A600-generated images. Compare header info, counts, identities and test-only resident section digests with the independent decoder. Use representative synthetic collections and empty legal cases.
- On isolated test copies, rename or remove the catalogue after successful open, then read resident metadata and verify section digests before close. Use I/O instrumentation to prove no open file or subsequent disk reads. Do not delete golden evidence. Demonstrate repeated open/close, interleaved independent handles and stable allocation counts. Profile and debug builds must end with no live project blocks.
- Sweep required allocation failures, persistent exhaustion and fragmented or capped-maximum-block simulations using existing test hooks. Test cancellation at multiple points, I/O failures, short reads, seek/close failure and cleanup with no partially published handle. Check stack-sensitive code and alignment.
- Mutate real or small fixtures and repair integrity fields as appropriate. Cover header versions/count overflow, overlapping sections, padding, optional features, bad title offsets/order, missing exceptions, wrong descriptor kind, invalid prefixes, interior extension references, orphan data, invalid definition domains, invalid qualifiers, archive lengths, dictionary tokens and absent sentinels. Require the documented failure at the correct layer.
- Include a controlled structurally valid data alteration that only full CRC or source comparison can detect. Explicitly differentiate a correct ordinary-open result from full-verification rejection. Do not label all byte corruption detectable at open.
- Run all relevant release/profile/debug host suites and `make verify`. Provide repeatable v2 reader targets. Recheck v1 and Stage 4 functionality after refactoring. Verify the golden manifest remains unchanged.

### Cross-build and physical A600

- Produce reader-only and test binaries in original-68000 release/profile/debug modes with vbcc. Check maps for accidental writer/parser dependencies and record sizes/hashes. Confirm target code and reader link options remain original-68000 compatible.
- Follow the A600 operating procedure above. Use the same verified A600-generated catalogues where available, otherwise label the source accurately. Run all five release opens, Games/Demos profiles and a small native debug lifecycle test. Include safe repeated opens and at least one owned malformed-input rejection test. No deliberate hardware memory exhaustion or crash tests.
- Time the complete ordinary-open interval from before file open to validated resident handle with file closed. Separately measure raw read, header/directory, section allocation/read, title/exception proof, definition validation, extension validation, variants/archives and close where practical. Take phase timings in a separate instrumented run if necessary. Do not add a separate raw read or explicit verifier into ordinary-open time.
- For Games and Demos, compare v1 and v2 ordinary open on the same A600 under matching conditions using the corresponding byte-verified images. Where possible compile a small common research driver using the existing v1 and new v2 APIs. Disable search preparation for both. Record raw reads and file sizes, alternate order, use fresh handles and identical storage. Prefer RAM for CPU-focused comparison, then separately measure native storage if available. Report omitted checks or unequal workloads. Never compare v2 open against historical v1 READY.
- Measure peak requested memory, temporary bytes, required resident memory after open, largest allocation and post-close restoration. Report native executable, stack allowance and Chip/Fast free/largest block snapshots separately. Give ranges and medians. If native timing is unavailable, keep all independent host and cross-build work and report the exact blocker.

## 8. Acceptance, documentation and handover

Update `docs/CATALOGUE_V2_STAGE4.md`, create `docs/CATALOGUE_V2_STAGE5A.md`, and update `docs/STATUS.md` and `docs/DECISIONS.md`. Separate the historical 68020/68040 evidence from the new final-binary A600 campaign. Include exact commands, per-run provenance, known limits, API ownership, ordinary/full check matrix, native recovery guidance and paths to ignored evidence.

Keep local commits separate for writer reliability, writer memory improvements, A600 automation/evidence summary and resident reader plus tests. Verify the final Git status and that the frozen manifest and unrelated user files are unchanged. No push or external publication.

### Final response

Lead with two independent verdicts: **Stage 4 writer status** and **Stage 5A reader status**. Include:

1. Five-pack Windows and physical A600 results, binary hashes, actual workspace budgets, return codes and byte equality. Identify exactly which executable produced each result.
2. Before/after writer memory, largest allocation, time, disk use, constrained path and any unresolved filename or native issues.
3. Reader-only executable sizes, proof of resident operation, native Games/Demos v1 versus v2 open timings, resident memory and largest allocations. Distinguish native measurements from host observations and projections.
4. Passed, failed and skipped checks, regressions, source changes, local commits, evidence links, residual native files and confirmation that the Amigent turn was released.
5. Minimal repeat/resume commands and a recommendation on readiness for Stage 5B. Identify any outstanding physical 68000, minimum-memory, fragmentation or WinUAE checks without implying they ran.

**Stop after Stage 5A.** Do not install the binaries as defaults, start Stage 5B or publish remotely.
