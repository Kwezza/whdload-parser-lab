# Visual Studio agent task — Finish WHDFetch Stage 4C/4D and run Stage 4E locally

## Mission

Complete the outstanding production v2 writer work on my Windows development PC. Fix the incomplete candidate verifier, measure and bound memory use, remove quadratic extension processing, test failure recovery, and restore the regression suite. Once the host gates pass, use **the local WinUAE emulator through Amigent** for Stage 4E. Work through implementation, tests, evidence and local commits. Do not stop after a plan, a successful build or a single matching pack.

The intended result is a standalone original-68000 executable that creates and verifies the same five catalogues as the Windows C writer from local DATs and editable definitions. No Python, website, PC-generated catalogue, or v1 intermediate may be needed by the Amiga executable. Python may orchestrate tests and independently check results.

## 1. Confirm where you are running

- Use only `C:/Amiga/Programming/whdload-catalogue` on `rewrite/whdfetch`. Read `AGENTS.md`. Check working directory, Git status, branch, HEAD, staged files and untracked work before editing. Expected local HEAD at handover is `8a33b1a`, following `b620f6e`, `74270cf` and `dfa8343`. Verify ancestry if HEAD has advanced. Preserve the four local commits, this prompt, unrelated `scripts/` and other user changes. Never reset, clean, switch worktrees or replace the checkout with the remote branch.
- **The GitHub branch was four commits behind the PC at handover.** A remote job may be running in a cloud clone. Confirm the actual checkout contains the Stage 4 writer and corrected manifest before editing. If the requested local checkout is unavailable or missing those changes, report the exact environment and missing prerequisites. Do not recreate the writer on an older branch, modify another checkout, publish anything or treat cloud localhost as my PC.
- Confirm Windows host tools, Python, GNU Make, GCC, vbcc and the installed Amigent runtime. If only emulator access is missing, finish Windows work, cross-builds and a ready-to-run native campaign. No need to wait for me to be at home.
- Read `docs/CATALOGUE_V2_STAGE4.md`, `docs/CATALOGUE_V2_SPECIFICATION.md`, `docs/CATALOGUE_V2_VALIDATION.md`, `docs/STATUS.md`, `docs/DECISIONS.md`, `docs/MEMORY.md`, `docs/JOBS.md`, `docs/BENCHMARK_OPTIMISATION.md` and relevant Stage 3B.1 findings. Inspect the current implementation and tests before accepting the report's claims.
- Keep v1 commands, build defaults and installed data untouched. Use the opt-in v2 path only. No new format, mask acceleration, Stage 5 reader/search implementation, GUI, hardware profiles, external messages, remote publication, PR or push. Use separate local commits for coherent changes. Stage only files belonging to this task.

## 2. Protect the acceptance baseline

Use unique, ignored evidence directories under `build/catalogue-v2/completion/<run-id>/`. Preserve earlier runs. Record source revision, change fingerprint, tools, compiler flags, hashes, exact commands and phase boundaries. Never automatically edit or regenerate the tracked golden manifest to make a candidate pass.

Pinned manifest: `tests/fixtures/catalogue_v2_reference.json`

Expected SHA-256: `9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa`

| Pack | Archives | Titles | Bytes | Catalogue CRC32 |
|---|---:|---:|---:|---|
| Games | 3,973 | 2,904 | 325,072 | 22e6b6ed |
| Demos | 904 | 797 | 80,144 | 500a9442 |
| Magazines | 104 | 103 | 8,424 | 2f26c1e0 |
| GamesBeta | 128 | 107 | 10,396 | eaae0e09 |
| DemosBeta | 12 | 11 | 1,580 | e51b768b |

Confirm the baseline before changes. Reproduce the host build, independent acceptance and source-check failure. Use actual supported CLI options and isolated outputs. Starting points:

~~~bat
git status -sb
git log -5 --oneline
make TARGET=host catalogue-v2-test
python tools/catalogue_v2_acceptance.py --help
python -m unittest tests.test_analyse_catalogue_v1 tests.test_model_catalogue_v2 tests.test_model_catalogue_v2_stage3a tests.test_stage3b1_campaign tests.test_catalogue_v2_reference -v
make TARGET=host source-check
~~~

The previous review found 30 matching Windows outputs. That is useful baseline evidence, not proof of robust failure handling or native operation. If a baseline mismatch exists, explain it, preserve evidence and avoid silently changing expected answers.

## 3. Complete standalone C candidate verification

Inspect `src/catalogue/v2_verify.c` and the verification/activation path in `src/catalogue/builder.c`. The existing C verifier mainly covers header, directory, gaps, CRC, lengths and some extension checks. Complete the checks required by the frozen contract on a closed, reopened candidate **before activation**. Keep reusable functions suitable for Stage 5 without building a full resident search engine.

- Check actual length, header, rules, features, required/optional sections, canonical placement, exact padding, reserved values and all arithmetic before seeking, allocating or indexing. Reject impossible counts using remaining section bytes before allocating count-sized buffers. Avoid unsigned subtraction underflow on short records and multiplication or conversion overflow on 32-bit targets.
- Verify title offsets and starts, exact raw ordering with case-only identities preserved, prefix ranges and terminal boundary, contiguous variant ownership, direct references, display kinds, insertion coordinates, literal equivalence and canonical representation. Separate raw sorting from relaxed matching.
- Consume title-ordered exception records as titles are validated. Prove completeness, canonical kind order and exact prefixes, including raw-plus-alias cases and aliases outside the ordinary range. Avoid a rebuilt expected list or full normalisation of raw and spacing-only displays. Count actual work. Games has ten literal pairs, four searchable aliases and zero raw-prefix exceptions. Never hardcode these as limits.
- Validate canonical definitions and offset directory, local references and expected domains, legal zero cases, platform references, Contributor-to-Modification qualifiers, Memory pool tags and all remaining fact fields. Check dictionary entry bounds, exact token/escape decoding, archive bounds, output limits, expanded filename length, CRC availability flags and version references.
- Validate shared extension starts, first-use order, exact backward reuse, end boundaries and orphans. Allow A/B/A reuse. Reject interior pointers, forward skips and malformed tails. Prove exact deduplication during full verification using bounded candidate lookup and full byte equality. Do not rely on writer maps, fingerprints alone or CRC alone.
- Use the existing project I/O abstraction where needed for reliable fault injection. Distinguish malformed data, unsupported version, low memory, cancellation and I/O failure. In particular, make `v2_payload_equal()` or its replacement distinguish read/seek errors from genuine unequal bytes. Propagate failure without promotion.
- Allow cancellation during long verification phases. Ensure the public verifier and writer use the same core checks. A corrupt or unreadable active file must not cause an unrelated file or valid backup to be overwritten. Preserve v1 protection and existing recovery guarantees.

Add a C verification test harness that consumes actual positive and mutated candidate files. Recompute CRCs independently for structural mutations. Assert the expected error class and that a malformed candidate cannot be promoted. Demonstrate that mutations of title offsets, alias coverage, fact domains and archive tokens previously missed are rejected. Run the independent Python decoder as a second check, never as a production dependency.

## 4. Measure and remove quadratic processing

Instrument the current writer and verifier first using separate diagnostic builds. Record comparison counts, payload reads, seeks, hash probes, byte comparisons and allocation peaks for Games and Demos. The reviewed writer scans every prior unique descriptor; the verifier compares each record against all earlier records. Games has 2,376 unique extensions, yielding 2,821,500 prior-pair checks in the verifier alone.

Replace both unconditional all-prior scans. Evaluate a small bounded hash index or another measured, maintainable method. Use the same safe primitives where useful but build verifier state from candidate bytes independently. Resolve collisions using complete length and payload equality. Preserve canonical first-use order regardless of hash size, workspace budget or spill boundaries.

- Add an explicit workspace limit with a practical default, a smaller supported budget and a controlled way to exercise both from tests/CLI. Keep existing command syntax compatible. Distinguish essential memory, optional acceleration and the minimum supported scratch budget.
- Bound all metadata, mapping arrays, temporary payloads, open handles and run tracking. Address the old/new title offset arrays and per-record extension mapping, not only the hash table. Provide a tested low-memory path for inputs exceeding the budget. Reuse the Stage 3B.1 bounded-run research if useful, avoiding its fixed record slots and unbounded group tables. Do not build unnecessary machinery if a simpler bounded disk strategy works.
- Demonstrate actual spill or equivalent bounded external processing under a forced-small budget. For oversized legal records provide streaming comparison or an explicitly supported bounded path. Reject unsupported sizes safely. No hidden fixture-specific limits.
- Test all-unique, identical, nonadjacent duplicates, near-identical metadata, forced hash collisions, oversized records, small and empty legal cases and run-boundary duplicates. Validate every resulting mapping. Games should produce 2,376 unique payloads and Demos 387. Report worst-case behaviour separately from normal measured performance.
- Record before/after operation counts on identical data. Include Windows wall time for engineering context only. Do not infer 68000 elapsed time from host performance.

## 5. Complete reliability and memory testing

Use the existing unified memory, job, file and activation test facilities. Ensure long loops poll cancellation at bounded intervals and remain responsive. Exercise:

1. Individual allocation failures, failed growth, persistent exhaustion, zero optional budget and repeated successful builds.
2. Cancellation during parsing, sorting, extension lookup/spill/merge, remapping, section assembly, verification and immediately before activation. Test late cancellation using established job semantics.
3. Partial reads/writes, short files, failed seek, simulated disk full, failed flush/close, verification failure, promotion rename failure and rollback failure. Use isolated fault adapters, never fill a real disk.
4. A previously valid v2 active image and backup, an existing v1 file and an unrelated sentinel. Hash the originals before/after failures. Require exact preservation or explicitly recoverable state under rollback failure. Verify exact-once closure and cleanup of owned temporary files only.
5. Forced fingerprint collisions and a comparison I/O failure. Distinct payloads must remain distinct; a read error must abort.

Measure actual simultaneous project allocations and peak per phase, largest request, allocations, final live blocks, temporary files and disk high-water, bytes read/written, handles and pass counts. Report Games, Demos and worst pack. Distinguish host pointer sizes from 68000 projections and actual native measurements. Separate catalogue data, validation workspace, stack, executable, runtime and OS overhead. Record unknowns honestly. Do not claim 2 MiB qualification on an expanded emulator.

Resolve the reported `make verify` source guard failure in `benchmarks/stage3b1/stage3b1.c`. Prefer migrating the research code to the supported allocation API with the required link changes. If research isolation is necessary, keep it narrowly scoped and prove production allocator bypasses are still detected. Do not disable the guard or hide unrelated failures.

## 6. Windows and cross-build acceptance gate

- Run the existing and new focused tests, `make TARGET=host catalogue-test`, `make TARGET=host catalogue-v2-test`, `make TARGET=host search-test`, `make TARGET=host source-check` and `make verify`. Integrate the new v2 coverage into repeatable verification. Record exit codes and any residual failure.
- Build all five packs directly from tracked DATs and definitions in release, profile and debug. Repeat each at two different workspace budgets with at least two independent output directories. Include a forced-spill run. Require exact golden bytes, SHA-256, correct catalogue CRC, counts and independent decode. Verify all 5,121 exact archive identities and full metadata. Run the independent v2 search controls on generated bytes, including all 22,243 Games raw prefixes.
- Preserve first-difference evidence on any mismatch: byte offset, surrounding bytes, section, logical record, expected versus actual and repeat command. Never repin the manifest. Confirm the manifest hash is unchanged after testing.
- Cross-compile and link the production writer and relevant tests for vbcc `+aos68k -cpu=68000` in release/profile/debug. Check binary format, sizes, hashes, flags and release tracking elision. Preserve v1 targets. Do not mistake linking for native execution.

Proceed automatically to Stage 4E after relevant host correctness, candidate safety, golden, cleanup and cross-build gates pass. If an unrelated legacy test remains broken, isolate and explain it and assess whether native smoke tests are still valid. Never deploy a known-unsafe writer.

## 7. Stage 4E — Local WinUAE through Amigent

I authorise isolated, non-destructive testing of this writer on my local **WinUAE6804** emulator. No physical Amiga is authorised. Use the established integration in `tools/benchmark_optimisation.py` and the installed Amigent Python environment. Do not blindly reuse the Stage 3B.1 controller, which accepted the wrong CPU, mishandled selected packs and could clean up an incomplete campaign.

### Preflight

1. List registered machines. Explicitly select `WinUAE6804` for every target operation. Resolve its actual registered local endpoint; the previous address was `127.0.0.4`. Never use the default machine, scan for endpoints or fall back to a physical Amiga. If only a cloud environment is available, do not treat its loopback address as the user's emulator.
2. Check status and actual CPU/FPU, OS, available and largest Chip/Fast blocks, stack, volumes and free disk space. Record configuration dynamically. The intended timing target is an accelerated original 68000 with no FPU. The last unsuccessful campaign reported a 68020 and broken DOS assignments. Do not silently accept another CPU as the intended timing target. If the registered emulator is a 68020, restrict that run to clearly labelled compatibility smoke tests and leave 68000 timings pending.
3. Acquire an Amigent turn for the work and release it in a finally path. Respect hands-off or other users. Confirm `C:`, `SYS:`, `T:`, `RAM:` and the host share from **inside the same job context** used for builds. Verify a known-good short executable or command writes a unique nonempty report that can be retrieved and checked. Diagnose missing assignments or redirection before starting the campaign.
4. If WinUAE is unavailable, finish all local work and provide a tested host preflight plus exact native resume command. Do not reset, reboot, change emulator settings, reinstall software, alter DOS assignments, use keyboard/mouse automation or touch DF0:. Do not repeat prolonged unsuccessful deployment attempts.

### Deployment, native builds and verification

- Use a new short campaign-owned child of `SYS:WHDBench/` or a verified equivalent native scratch volume. Refuse an existing directory. Create and read back a unique ownership token. Confirm disk space against measured scratch peaks before staging. Reserve a 32,768-byte stack initially and document any necessary change.
- Transfer only the selected 68000 executable, local definitions, original DATs and required test helpers. Validate transferred bytes. Run the actual Amiga writer from native storage with native input, scratch and output paths. No access to the PC during creation, no prebuilt golden image as input and no production activation. Use the PC share for staging and retrieval only.
- Use Amigent background jobs, explicit return codes and unique per-run completion markers. Avoid status polling or transfers during timing. On timeout inspect the existing job before retrying. Do not launch duplicate builds. A missing/empty report, wrong mode, mismatched identity or incomplete output is a failed attempt.
- Start with DemosBeta. After a verified smoke run proceed through Magazines, GamesBeta, Demos and Games. Run release for all five. Run profile for Games and Demos and at least one small debug test. Compare default and constrained budgets on representative packs; extend if practical. Only run requested packs when resuming.
- Retrieve each complete native catalogue to a unique host path. Independently check length, SHA-256, catalogue CRC and byte identity against the 4A manifest, matching Windows output and independent decoder. Preserve failures and report the first mismatch. Do not count a host-generated file as a native result.
- Capture native build time with EClock or a documented native timer where possible. Separate import, composition, deduplication, final verification and external transfer time. Keep host wall time separate. Distinguish one-off smoke timings from repeatable performance claims. For any claimed optimisation use comparable workloads, warm-up, at least five valid samples and ranges. Do not delay correctness acceptance for a broad performance campaign.
- Record Chip/Fast and largest-block snapshots before and after, tracked peaks, scratch usage and residual files. Check repeated build cleanup. Treat 2 MiB-only and physical-machine tests as later work.

### Safe retrieval and cleanup

Create an explicit expected-output manifest before deployment. Cleanup requires a nonempty expected set, every required job successful, every expected file retrieved and verified, and a fresh matching ownership token for the exact workspace. An empty results list or a partial success must never authorise deletion. If any check fails, preserve the native campaign and host staging evidence for diagnosis. Never bulk-delete RAM, other jobs, prior campaigns or unrelated files. Verify cleanup and release the Amigent turn even if the campaign fails.

## 8. Deliverables and stopping point

Update `docs/CATALOGUE_V2_STAGE4.md`, `docs/STATUS.md` and `docs/DECISIONS.md` with actual outcomes. Add concise Windows and native runbook instructions, one repeatable host acceptance command and one native preflight/run/resume workflow. Keep generated evidence out of Git. Separate verification, performance/low-memory, reliability and native automation work into coherent local commits.

In the final reply provide:

- A clear verdict: **ready for Stage 5**, **host complete, native evidence pending**, or **writer work still required**.
- A five-pack table showing Windows and Amiga results separately, exact byte counts, hashes or manifest matches, modes and tested budgets.
- Before/after extension work, memory and disk high-water values, fault-injection coverage and remaining risks.
- Exact regression results, skipped checks and reasons. If Amigent failed, give the last successful step, actual error, remaining workspace and exact resume command.
- Evidence and documentation paths, changed files, local commit IDs, final Git status and confirmation that no push, default migration or physical machine operation occurred.

Stop after this Stage 4 completion report. Do not implement Stage 5 or publish the work.
