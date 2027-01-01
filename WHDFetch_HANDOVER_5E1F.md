# WHDFetch handover | 5E.1F compatibility and preference experiment

1 January 2027. No experimental work has started.

## Start the new session

Paste this instruction with the file attached, or use the copy in the repository root.

> Read WHDFetch_HANDOVER_5E1F.md in C:/Amiga/Programming/whdload-catalogue. I authorise the isolated filtering and preference experiment described there, including experimental code, tests, WinUAE6804 benchmarking via Amigent, documentation and focused local commits. Review the research and real catalogue records first. Work autonomously through the experiment. Preserve the database format and defaults. Keep production selector integration deferred. Do not push or use physical Amigas.

## Question and boundaries

Can a PAL user with 4 MiB RAM prefer AGA, then ECS, then any compatible chipset, and French, then German, then English, while retaining fast interactive search on a 7 MHz-class 68000? How much startup time and memory do we trade for that speed?

5E.1F is the proposed experiment label. Older documents reserve it for final qualification. Cross-reference this change in the report. Proposed follow-ons are 5E.1G startup optimisation and 5E.1H comparative qualification. Both are outside this task.

AGENTS.md defers profiles and ranking. The new-session instruction explicitly authorises a bounded experiment only. Use a separate benchmark or test executable with private helpers. Keep the shipping CLI, production selector, writers, on-disk format, default budgets, network and UI unchanged. No game downloads.

## Checkout and research

~~~powershell
Set-Location C:/Amiga/Programming/whdload-catalogue
git status -sb
git log -8 --oneline
~~~

Use rewrite/whdfetch. HEAD at handover was 4f485b5 (ordered preferences specification), following 2a5ce7f (5E.1E results). Check for newer work. Preserve all existing changes, untracked handovers, scripts and evidence. Avoid the separate WHDFetch and parser-lab projects.

1. Read AGENTS.md, docs/STATUS.md and docs/DECISIONS.md.
2. Review docs/SPECIFICATION.md under Compatibility and ranking, especially Ordered preferences and resident filtering, cache invalidation, language masks, confidence and selection lanes. Profile syntax is illustrative.
3. Review docs/PARSER.md, docs/CATALOGUE.md, docs/SEARCH.md, the v2 reader and independent decoder. Check which fields actually survive into v2.
4. Consult docs/SEARCH_68000_RESEARCH.md, docs/CATALOGUE_V2_STAGE5E1ABC.md, docs/CATALOGUE_V2_STAGE5E1D.md, docs/CATALOGUE_V2_STAGE5E1E.md and docs/BENCHMARKS.md.
5. Inspect include/search_v2.h, src/catalogue/search_v2.c, src/catalogue/contains_index.h, tools/catalogue_v2_verify.py, tools/search_edits.py, tools/search_indexes.py and tests/search_v2_test.c.

## 5E.1E baseline

Games contained 2,904 titles and 3,973 archives. Verify current hash and counts. Use the same 20-row page and 80-byte result cache. Index and profile budgets are separate.

| Index | Index bytes | Prepare | READY including setup | 16 fresh counts |
|---|---:|---:|---:|---:|
| Off | 0 | 0 | 13.87 s | 13.31 s |
| chars | 14,667 | 9.96 s | 23.99 s | 2.98 s |
| pairs | 65,424 | 24.72 s | 39.37 s | 4.04 s |
| text | 42,411 | 2.65 s | 16.66 s | 12.29 s |
| both | 79,816 | 24.75 s | 40.35 s | 0.47 s |

Single broad runs. Across six typed sequences in two combined-index launches, median counts for L, LO, LOT, LOTU and LOTUS were 7.4, 6.2, 42.3, 16.4 and 3.5 ms. Corresponding medians through redirected output were 121.3, 124.7, 111.6, 41.5 and 30.7 ms. A fresh LOTUS took 33 ms. Separate fresh and incremental measurements.

Existing evidence is under ignored build/e1e with SHA256SUMS. Use fresh directories. No filtered timings exist yet. Earlier estimates are hypotheses.

## 1. Find real test games

Group the Games fixture by title ordinal and inspect every variant using embedded typed definitions and relevant extensions. Preserve exact archive names. Never infer requirements from substrings, file size, platform name or emulator hardware.

Generate a reproducible inventory and a small table of representative real games. Record title, archive, version, language mask, chipset, CPU, video, Chip/Fast/total RAM, provenance and confidence. Summarise coverage, missing values and groups offering meaningful alternatives.

Look for separate French, German and English releases, multilingual masks, untagged releases, AGA versus ECS/OCS, PAL versus NTSC, differing memory needs, numeric version ties, conflicting preferences and titles with no qualifying variant. Discover examples automatically. For gaps use labelled synthetic fixtures separate from real performance results. Document unavailable v2 fields without changing the format.

## 2. Establish an independent reference

Prefer a simple host reference independent of the optimised C implementation. Return ordered title ordinals, exact winner identities, rejection reasons and fallback explanations.

- Apply hard constraints to each individual archive. Check CPU, chipset, Chip RAM, Fast RAM and total memory. AGA preference cannot enable AGA on ECS. Compare strict and uncertainty-permitted policies. Show how unknowns affect counts.
- Prefer PAL with compatible fallback in the main run. Also test strict PAL.
- Within equal confidence compare preference positions in category order. The first differing category wins. Try chipset then language then video and language then chipset then video. Use the specification's deterministic tie rules.
- Chipset order is AGA, ECS, any remaining compatible. Language order is Fr, De, En. A multilingual release takes its highest matching language once. An absent language means assumed English for selection. Preserve the original mask. An explicit unrelated language never becomes English. Test a trailing Any separately.
- A title qualifies only if one variant satisfies all hard constraints. Never combine French support from one release with low RAM requirements from another. Preserve catalogue order.
- With equal confidence German AGA beats French ECS under chipset-first ranking and loses under language-first ranking. If German AGA requires 8 MiB on a 4 MiB profile, French ECS wins either way if eligible. Reverse archive input order to test tie stability.

## 3. Simulate representative profiles

| Profile | Chipset | RAM | Language order |
|---|---|---:|---|
| A500 | OCS | 1 MiB | En |
| A500+ | ECS | 2 MiB | En |
| Expanded A500+ | ECS | 4 MiB | Fr, De, En |
| A600 | ECS | 8 MiB | De, En |
| A1200 | AGA | 2 MiB | En |
| Expanded A1200 | AGA | 8 MiB | Fr, De, En |
| Control | Unrestricted | Unlimited | Any |

Add an AGA-capable 4 MiB profile to exercise every chipset rank. Start at 2 MiB Chip plus 2 MiB Fast and vary the split with total fixed. Record CPU, memory split, video policy and uncertainty settings explicitly. Change language alone, toggle chipset filtering and reverse category priority. Count cases where the winner changes but title membership stays identical.

## 4. Compare implementations

| Experimental method | Extra Games payload |
|---|---:|
| Evaluate variants on demand | No persistent filter cache |
| Eligible title bitmap, resolve winner on demand | 363 B |
| Bitmap plus one 16-bit winner per title | 6,171 B |
| Above plus five variant maps and their intersection | 9,153 B |

Estimates exclude bookkeeping, ranking tables and scratch. Reserve a no-winner sentinel and guard ordinal width. Use the project allocator. On failed optional allocation preserve semantics through the reference path. Test cancellation and retry. Publish only complete generations.

Intersect eligibility before counting and paging. Filtering just the displayed page produces wrong totals. Preserve whole-spelling verification, alias deduplication, blank browsing, exact, starts-with, Contains, next, restart and backspace. Invalidate affected continuations, counts, histories and winners on profile changes.

Compare a shared full index plus eligibility with an index built over eligible titles only. Charge the latter for mapping back to original ordinals and for rebuilds on profile changes. Include an unindexed control. Compare chars at 16,384 bytes and both at 81,920 bytes. Screen alternatives on host first and time meaningful comparisons on the guest.

## 5. Verify and benchmark

Add focused experimental tests alongside these existing checks. Build vbcc targets serially for the original 68000.

~~~powershell
make TARGET=host search-v2-test browse-test search-cost search-pairs
make TARGET=amiga amiga-search-v2 browse-test search-cost search-pairs
python -m unittest tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
make verify
~~~

Check all five packs where applicable. Compare full ordered pages, totals, archive winners and explanations against the reference. Include empty results, page sizes 1/10/20, zero optional memory, failed allocations and profile changes mid-page. Verify no query-time catalogue I/O, no stale results, no tracked leaks and unchanged catalogue bytes.

**WinUAE6804 only through Amigent.** Explicitly select that machine on every call. Never use a default machine or physical Amiga. Confirm CPU and memory. Prior configuration was PAL real-speed cycle-exact 68000, no JIT, OS 3.1, 2 MiB Chip and 8 MiB Fast. Record differences. A simulated 4 MiB profile does not measure actual execution in 4 MiB.

Use fresh PC: staging, LF scripts, Stack 65536, an Amigent turn released on completion and host-side completion markers. Avoid guest polling during timing. Log hashes, EClock frequency and raw ticks. Separate release timing from memory tracking. Alternate baseline and candidate order, discard a labelled warm-up and aim for six paired observations on shortlisted strategies. Report sample counts, medians, ranges and outliers. Separate independent launches from repeated edits.

Reuse the 16 fresh terms in tools/search_indexes.py with clear before each. Replay L, next, LO, LOT, LOTU, LOTUS, inspection and backspaces. Add profile-sensitive real games found in step 1. Keep inputs identical for filtered and control runs. Record separately:

- Open and validation, index construction, profile evaluation and total READY.
- Cold and cached profile changes, priority reversal, language and chipset changes.
- Counts, first and later page indices, winner lookup, inspection and time through redirected output. Make no physical display claims.
- Eligible titles and variants, uncertain cases, fallback use, changed winners and excluded groups.
- Requested and peak bytes, largest allocation, allocations after READY and live bytes after close.

Evaluate aspirations of under 2 s initial profile evaluation, 100 ms cached changes, 50 ms typical filtered counts and 250 ms worst tested counts. These are goals only. Quantify how much browsing or how many switches justify each setup cost. Report negative findings.

## Deliverables and stopping point

Produce discovery tooling and examples, independent reference and fixtures, isolated C experiment, repeatable guest scripts and timing verifier. Keep bulky raw evidence ignored with a hash manifest. Document commands, inputs, examples, correctness, memory, timings, limitations and recommendation in docs/CATALOGUE_V2_STAGE5E1F.md or a distinct experiment report if already used. Update STATUS.md and record evidence-backed decisions.

Make focused local commits. Recommend the smallest useful cache and whether profile-specific index construction pays off. List outstanding qualification work. Stop before production integration or startup redesign. Do not push.
