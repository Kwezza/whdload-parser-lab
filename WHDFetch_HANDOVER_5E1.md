# WHDFetch handover | Stage 5E.1A–C — 68000 search optimisation

## Start here

Continue as the implementing Codex agent. Review the current checkout, then implement and test the search improvements below. Search responsiveness is the priority. Database opening comes second. Start with a measured portable C path, then evaluate optional 68000 assembly against it. Keep work inside resident title search and browsing. Make focused local commits, update the project documentation and report the results. Do not push.

Use only **C:/Amiga/Programming/whdload-catalogue** on **rewrite/whdfetch**. Do not work in parser-lab or the separate WHDFetch project. At handover the branch was 29 commits ahead of origin, with no tracked changes. Preserve all untracked handovers, prompts, scripts and existing evidence. Check for newer changes before editing.

~~~powershell
Set-Location C:/Amiga/Programming/whdload-catalogue
git status -sb
git log -5 --oneline
~~~

| Commit | What it contains |
|---|---|
| 1b2f71f | Latest reviewed HEAD. Standalone character-search research report |
| 9ade8a3 | Stage 5E.1 profiling tools and expanded WinUAE results |
| 21b94c1 | Initial 2 MiB Chip-only WinUAE trial |
| 8d8afbf | Stage 5D qualification of the interactive browser |

**The research has not been integrated.** Stage 5D is complete. Stage 5E hardware and minimum-memory qualification remains open.

## Read before implementing

1. AGENTS.md, docs/STATUS.md, docs/SPECIFICATION.md section 8, docs/DECISIONS.md and docs/SEARCH.md.
2. **docs/SEARCH_68000_RESEARCH.md**, especially the implementation sequence and Appendix C. Read docs/CATALOGUE_V2_STAGE5E1.md alongside it to distinguish production measurements from laboratory results.
3. docs/CATALOGUE_V2_SPECIFICATION.md, docs/CATALOGUE_V2_VALIDATION.md and the Stage 5C, 5D and 5E reports.
4. Inspect src/catalogue/search_v2.c, src/catalogue/reader_v2.c, src/catalogue/format.c, include/search_v2.h, include/catalogue.h, src/cli/catalogue_browse.c, Makefile, tests/search_v2_test.c, tools/search_v2_verify.py and tools/catalogue_browse_verify.py.
5. Review benchmarks/search_cost.c, benchmarks/search_compare_bench.c, tools/search_cost.py and tools/browse_native.py. The cost diagnostic compiles search_v2.c directly to access private helpers. Keep it buildable if splitting modules.

The independent CharLab31 sources and raw logs live outside the checkout in **WHDFetch-CharLab31.zip**. If available, verify SHA-256 before using it:

~~~text
bfb34fe665f34606c7e11f5d34429082ef56b803c0633003e451e772603bd364
~~~

The previous review verified database statistics independently but did not inspect that archive or recalculate its timings. If missing, proceed with portable C from the report. Request the archive if needed to inspect or reuse the original assembly. The lab programs trust a restricted fixture. Do not run them on arbitrary catalogues.

## Current implementation and evidence

V1 remains the default and comparison baseline. The v2 browser is opt-in. **Zero optional result bytes is the default.** The recommended interactive setting is:

~~~text
catalogue_browse --v2 --cache-policy page --cache 80 Games.v2.cat
~~~

Games has 2,904 titles, 3,973 archives and four genuine searchable display aliases. The 325,072-byte v2 image has SHA-256:

~~~text
3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301
~~~

The reviewed fixture has 36,232 raw spelling bytes and no ignored separators in the raw titles. This is a property of this image only. Retain support for arbitrary valid future packs. Display kinds 0/1/2 are equivalent after normalisation. Kind 3 requires a separate spelling check and deduplication at the original ordinal.

Fresh Contains currently decodes a full title view per record and runs streaming KMP with per-byte helpers. Starts-with and Exact already use the prefix directory and section-10 exceptions. A complete prior result can narrow appended Starts-with or Contains queries. An incomplete page cannot. Without result storage, page recovery can require another scan.

### Games Contains LOTUS, three hits, milliseconds

| Measurement | WinUAE6804 |
|---|---:|
| Production v2 with 80-byte page, count | 4,280.221 |
| Retrieve cached indices | 0.729 |
| Production through redirected flush | 4,303.209 |
| Uncached through redirected flush | 7,451.670 |
| Diagnostic decode all title views | 1,345.658 |
| Diagnostic matcher over decoded views | 2,883.663 |
| Earlier folded-text scan after about 4,595 ms setup | 667.325 |
| CharLab raw C Horspool count plus first indices | 536.95 |
| CharLab raw C Sunday count plus first indices | 589.96 |
| CharLab raw assembly Horspool count plus first indices | 223.57 |
| CharLab prepared assembly rare-anchor count plus first indices | 180.63 |

The production runs used 2 MiB Chip and 8 MiB Fast. The independent diagnostic passes include loop overhead. The lab starts from a prepared query and excludes actual browser output, live cancellation and some setup. Its C counts use assembly for alias verification. **Do not claim a 19× production speedup yet.** The later lab prepared its 39,223-byte folded stream much faster than the earlier diagnostic, roughly 668–840 ms. Compare like-for-like timings.

Local evidence is under build/s5e-fast1/ (results.txt, phases, manifest.json and raw logs), build/s5e-1942/ (Chip-only) and build/s5d-run/ (physical 68040 A600). Preserve these. Use a new ignored directory for every campaign.

## Implementation sequence

### 5E.1A — Sequential title traversal

- Preserve an untouched baseline executable, input hashes, build flags and oracle output before rebuilding. Add a test-only selector so each candidate can be compared independently. Keep exhaustive KMP and current public contracts intact.
- Give search a private, read-only traversal over validated section 2 while the reader retains ownership. Maintain the title ordinal and advance by align_even(12 + raw_length + payload_length). Read lengths at offsets 4 and 10, kind at 8 and raw bytes from 12. Use checked wide arithmetic and reject invalid bounds or progress. Avoid clearing full views, variant decoding and random lookups. The current title_next still calls the full decoder.
- During existing validation, record whether raw titles contain ignored separators. No extra full pass. For unsafe records or packs use a correct streaming fallback. Check kind-3 aliases separately only when raw misses. Never join spellings or substitute AND globally for &.
- Preserve existing match emission, cache completeness, result order and cancellation. Measure traversal with the original matcher first to isolate its contribution. Keep public random access and visible display reconstruction unchanged.

### 5E.1B — Portable C matcher

- Compare a 256-entry unsigned byte folding table, direct short-query matching and case-aware Boyer–Moore–Horspool for longer contiguous spellings. Trial an anchor for one or two significant bytes and Horspool from three. Measure the crossover. Sunday is optional.
- Fold ASCII a–z only. Ignore exactly ASCII space, hyphen-minus and apostrophe. Preserve digits, punctuation, plus, ampersand and high bytes. Skip ignored bytes in the general matcher. Never use fixed-offset matching across ignored separators without handling them correctly.
- Keep streaming KMP for unsafe, long or repetitive inputs where appropriate. Ensure positive shifts and represent length 256 safely. Sunday may require a shift of 257. Check overlaps and the final legal start. Avoid preparing unused KMP tables only if all fallback paths remain valid.
- Measure fully portable C including aliases. Keep query/page operations free of allocation and catalogue I/O. Maintain the current cache ceiling and correct zero-budget fallback.

### 5E.1C — Optional original-68000 assembly

- Compare against the same integrated C path. Keep orchestration, error handling, cancellation, aliases and storage policy in C. Use bounded batches and poll within exceptionally long records.
- Preserve vbcc calling conventions and registers. Check zero counters, 16-bit loop/displacement limits, odd pointers, big-endian access and final bytes. No unaligned word or longword loads. Fall back to C outside proven bounds. No 68020+ or FPU dependencies.
- Keep assembly optional. Adopt only after paired end-to-end gains, exact result parity and memory evidence justify maintenance. Do not change defaults or the on-disk format.

## Testing and measurement

~~~powershell
make TARGET=host search-v2-test browse-test search-cost
make TARGET=amiga amiga-search-v2 browse-test search-cost
python -m unittest tests.test_search_benchmark_summary
make verify
~~~

Use the original browser and benchmark scripts as controls. The existing search_cost.py expects the original diagnostic layout and exact Games replay. Keep old evidence readable. Add a dedicated comparison harness if needed.

- Compare full ordered ordinals, counts, pages, visible text and inspected archive identities against exhaustive search and the independent decoder. Cover all five packs. Stage 5D reference coverage was 13,130 paired cases plus 175 synthetic per host mode and 535 compact native cases. Explain changes to counts.
- Test empty browse, separators-only rejection, embedded NUL, 255/256/257 bytes, internal separators, high bytes, odd addresses, alias-only hits, raw/alias double hits, overlapping patterns, long records, empty packs, cancellation after work begins, retry, stale tokens, interleaving, switching, allocation failure and tracked cleanup.
- Exercise disabled, 80-byte page, 363-byte Games bitmap and 5,808-byte Games packed list. Test capacities 1, 10 and 20. Include L, LO, LOT, LOTU, LOTUS, E, ER, THE, IK+, &, 4THANDINCHES, KOLUMBUS, MANSION, ABABA, ZZZZZZ and misses. Contains LOTUS progression has 1,332 → 144 → 10 → 3 → 3 hits. Measure fresh and incremental queries separately.
- Target six alternating baseline/candidate pairs per main condition. Separate warmups, release timing and memory tracking. Record raw EClock words, frequency, operation counts, medians, ranges, hashes and identities. Convert once to milliseconds. Measure open, preparation, count, indices, decode, first flush, typing, backspace, clear and paging. Avoid guest polling during timed batches. Redirected flush does not establish physical screen latency.
- Initial goals are under 500 ms for fresh Contains across a representative distribution, around 200 ms for LOTUS, 100 ms for single-character Contains and 30–50 ms for edits. Treat these as aspirations. Report regressions and mixed results. Preserve PC and offline Amiga generation parity.

## Machine and operating notes

Use Amigent with **machine set explicitly to WinUAE6804**. Never rely on the saved default. The user reserves the real A500+ for independent one-off testing. Leave physical hardware untouched during this implementation phase.

Check status, jobs, turn, guest C:CPU and Avail. Last configuration was a nominal PAL 68000, 2 MiB Chip, 8 MiB Fast, OS 3.1, real speed, cycle-exact and JIT off in the selected configuration. The Amigent summary has sometimes said 68020 while live sysinfo and C:CPU said 68000. Report discrepancies. Verify current settings. Do not infer actual CPU speed from the 709,379 Hz EClock.

Acquire the turn before running jobs and release it in a finally path. The emulator previously mapped PC: to C:/Amiga. Verify before use. A typical guest directory is PC:Programming/whdload-catalogue/build/NEW-RUN. Use fresh short paths, disposable copies and unique output names. Verify binary identity. Never overwrite earlier evidence. Set Stack 65536 in the launching script and check reported bounds. This is a test setting, not a qualified minimum.

Amigent start with redirected files previously used less memory than captured jobs. Check completion via the output files and final Avail snapshot. Confirm live job state before retrying. Never clear a job solely on an old number. Distinguish expanded emulator results from actual 2 MiB Chip-only runs and standalone physical hardware.

## What to leave for later

5E.1D covers incremental filtering, backspace history, paging and interaction. 5E.1E covers optional character bitmaps, pair postings or prepared text. 5E.1F covers final comparative qualification. The 14,157-byte character bitmap and 56,022-byte hybrid pair postings estimates exclude directories and overhead and remain unmeasured. Defer persistent indexes and format changes.

Still outstanding beyond search work are database opening optimisation, controlled fragmentation, minimum safe stack, native 2 MiB writer parity, and genuine A500+ standalone validation. Do not start GUI, networking, profiles, ranking or selection.

Finish with a concise report of changes, exact commands, tests, timings, memory costs, failures, remaining limitations, local commits and the recommended next decision. Keep the original search path available until the evidence supports adoption.
