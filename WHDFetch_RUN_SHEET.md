# WHDFetch | Development run sheet

Use this file in the repository root to hand work between chats. The repository copy is authoritative. Downloaded copies are snapshots. Keep the current position short and append evidence to the log.

## Current position

| Field | Latest state |
|---|---|
| Updated | 1 January 2027 |
| Branch | rewrite/whdfetch |
| Last completed | 5E.1F.2 — selector validation and WinUAE cache comparison, report commit 3372222 |
| Active work | None in progress. The latest experiment and review are complete. |
| Next task | **5E.1F.3 — resolve selector risks and test combined caching** |
| Blockers | None known for the isolated experiment. Production selection remains deferred. |
| Main performance issue | Filtered launch took 49.58 s with lazy winners. Index preparation alone took about 26 s. |

## Start a new chat

Paste the following when ready to authorise the next task.

> Read C:/Amiga/Programming/whdload-catalogue/WHDFetch_RUN_SHEET.md from the current checkout. Resume the active task if unfinished, otherwise take the first Next task. I authorise that bounded task, including isolated experimental code, tests, benchmarks and documentation. Check AGENTS.md and the latest project evidence first. Work autonomously through that task only. Use WinUAE6804 through Amigent for guest work. Do not push or use physical Amigas. Make focused local commits. Before finishing, update the run sheet and tell me the outcome, remaining risks and next task.

### Working agreement

1. Run the checks below. Preserve user work, old handovers and benchmark evidence. If newer commits supersede the sheet, reconcile the evidence before starting. Never reset another chat's changes.
2. Read AGENTS.md, [status](docs/STATUS.md), [decisions](docs/DECISIONS.md) and the relevant [specification](docs/SPECIFICATION.md). Earlier handovers explain history. Current agreed rules take precedence over old proposals.
3. Mark the task In progress in Current position. Record a baseline revision and define completion checks before editing. Work on one stage per chat unless the user directs otherwise.
4. Keep the portable C engine compatible with vbcc and original 68000. Use project memory management. Preserve catalogue bytes, validated offline browsing, existing defaults and safe fallback. Keep production integration separate until explicitly authorised.
5. For guest runs explicitly target WinUAE6804 on every Amigent call. Confirm CPU, memory and configuration. Use a fresh ignored evidence directory, LF scripts, a 65,536-byte benchmark stack, host-side completion markers and no guest polling during timings. Release the turn. No physical machines, pushes or external publishing.

~~~powershell
Set-Location C:/Amiga/Programming/whdload-catalogue
git status -sb
git log -8 --oneline
~~~

## Completed work and evidence

Earlier groundwork included the parser and editable definitions, v1 catalogue, v2 writer and resident reader, independent reference checks, 5D scripted browsing and 5E/5E.1 performance diagnosis. See [project history](docs/STATUS.md) and [68000 research](docs/SEARCH_68000_RESEARCH.md). Later experimental results below include work completed in follow-on sessions and reviewed here.

| Done | Stage | Result and evidence |
|---|---|---|
| [x] | 5E.1A | Sequential traversal of validated resident titles. [A–C report](docs/CATALOGUE_V2_STAGE5E1ABC.md) |
| [x] | 5E.1B | Portable C matching. Fresh LOTUS count median fell from 4,317 to 633 ms across the A–C comparison. |
| [x] | 5E.1C | Compared original-68000 assembly. Retained portable C for AUTO and assembly as optional. |
| [x] | 5E.1D | Reused complete results, restored backspace history and resumed paging. [Report](docs/CATALOGUE_V2_STAGE5E1D.md), 9fecdd2 |
| [x] | 5E.1E | Optional character, pair, text and combined indexes. Shared combined index used 79,816 bytes. [Report](docs/CATALOGUE_V2_STAGE5E1E.md), 2a5ce7f |
| [x] | 5E.1F | Isolated compatibility and preference comparison. Retained shared title index and small eligibility bitmap as baseline. [Report](docs/CATALOGUE_V2_STAGE5E1F.md), 9bceb0e |
| [x] | V2 policy | Settled assumptions, memory rules, ordered preferences and offline resolver boundary. [Research](docs/VARIANT_SELECTION.md), [contract](docs/SPECIFICATION.md#compatibility-and-ranking), db61127 |
| [x] | 5E.1F.1 | Experimental selector changed 53 winners without losing titles on the main profile. 2,794 titles and 3,743 eligible archives. Hardware fit remains uncertain. |
| [x] | 5E.1F.2 | 594 host passes, paired eager/lazy launches, exploratory five-map probe. [Joint report](docs/CATALOGUE_V2_STAGE5E1F1.md), 3372222. Review verified manifests and reran 36 focused tests. |

**Implementation boundary.** Search and browsing are implemented. Revised profiles, winner selection and cache methods are experimental. No production profile parser, selector UI or download plan was delivered by these experiments.

## Next | 5E.1F.3 — selector robustness and combined cache trial

Keep this a bounded follow-up. Read the [previous handover](WHDFetch_HANDOVER_5E1F1.md) and joint report first. Inspect benchmarks/selector.h, benchmarks/preferences.c, benchmarks/preferences.mk and tools/selector_*.py. Keep historical campaigns reproducible.

- [ ] Replace the experimental 64-variant abort with bounded handling or a resident fallback. Test 63, 64 and 65+ variants, allocation failure, identical winners and no extra query allocation.
- [ ] Define how embedded definitions bind to stable meanings. Test renamed, missing and ambiguous descriptions. Prevent silent misclassification without changing v2 format or assuming IDs transfer across packs.
- [ ] Make equivalent family comparison independent of non-memory fact order. Test reordered facts, duplicates and genuine differences. Preserve language, platform, media, edition, version and other features.
- [ ] Clarify that memory selection operates within equivalent families. Keep agreed policy intact. Record any proposed user-facing change separately.
- [ ] Add a native vbcc -O2 regression for the earlier incorrect winning archive pointer. Check exact first names and ordinals on WinUAE6804.
- [ ] Compare one bitmap plus lazy winners against the five membership maps plus lazy winners. Measure cold and repeated pages, covered and arbitrary switches, invalidation, failure recovery, peak bytes and cleanup. Separate cache hits from fresh computation.
- [ ] Verify with the independent oracle, five real packs and synthetic cases. Preserve old raw data under build/e1f and build/e1f1. Use a fresh directory such as build/e1f3.
- [ ] Record findings in docs/CATALOGUE_V2_STAGE5E1F3.md, including revisions, commands, raw evidence location, limitations and recommendation. Update this sheet. Leave startup redesign to 5E.1G.

### Starting checks

Build serially. Reuse the joint report's host comparison and guest staging instructions with fresh paths and updated targets. Add tests specific to the new stage.

~~~powershell
python -m unittest tests.test_selector tests.test_preferences tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
make -f Makefile -f benchmarks/preferences.mk selector TARGET=host
make -f Makefile -f benchmarks/preferences.mk selector TARGET=host MEMDEBUG=1
make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga
make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga MEMPROFILE=1
make verify
~~~

### Comparison baseline

Games has 2,904 titles and 3,973 archives. Use the shared combined index with an 81,920-byte ceiling and 80-byte page. Prior WinUAE6804 runs used an expanded 68000 configuration with 2 MiB Chip and 8 MiB Fast. Simulating a 4 MiB profile does not demonstrate execution in 4 MiB. Compare like workloads. Use separate release and tracked runs, alternate run order, retain outliers and report sample counts.

| 5E.1F.2 lazy result | Measurement |
|---|---:|
| Median READY / profile evaluation | 49.58 s / 6.89 s |
| Fresh count median / maximum across 96 observations | 40.35 / 411.93 ms |
| First / repeated L winner lookup | 62.91 / 1.38 ms |
| First L through redirected flush | 224.91 ms |
| Priority reversal / English switch | 7.05 ms / 6.75 s |
| Bitmap plus lazy winners / tracked live at READY | 6,171 / 412,733 bytes |

Five fixed maps took 1,815 bytes and covered switches took under 1 ms in a single exploratory run. Combined maps plus lazy winners have not been measured. Targets remain under 10 s READY, 2 s initial evaluation, 100 ms cached switches, 50 ms typical counts and 250 ms worst tested counts. Report misses honestly.

## Forward queue

The following order is proposed. Revise it as evidence changes. Earlier notes used 5E.1F for qualification. That label now belongs to the completed compatibility experiment.

| State | Stage | Outcome sought |
|---|---|---|
| Next | 5E.1F.3 | Complete the checklist above and recommend a cache approach. |
| Planned | 5E.1G.1 | Profile open, file access and validation separately. Identify avoidable work and preserve malformed-input rejection. |
| Planned | 5E.1G.2 | Test precomputed search indexes against runtime construction. Measure storage, validation, load time, stale-data rejection and fallback. Decide format strategy only after evidence. |
| Planned | 5E.1G.3 | Reduce initial compatibility evaluation and profile restoration costs. Compare selective updates and recent-profile caching if justified. |
| Planned | 5E.1H | Final comparative qualification of shortlisted options. Cover low memory, fragmentation, cancellation, stack, full result parity and reproducible 68000 timings. Flag untested configurations. |
| Deferred | Production milestone 6 | Once authorised, integrate profile binding, explanations, selection, manual alternatives and owned plans. Confirm settings and defaults with evidence. |
| Deferred | Release and extensions | Reconcile outstanding importer, recovery and constrained-machine checks against the specification. Package and validate before separately scoped UI, publishing or installed-state work. |
| Later version only | WHDLoad requirements data | Potential verified archive-to-slave evidence from WHDLoad. No website lookup, supplementary database or loader in V2. Distinct from search index experiments. |

## End every chat

1. Mark only verified work complete. Update Current position, the checklist and queue together. Keep exactly one Next task unless blocked. If unfinished, keep the active stage and give the precise resume point.
2. Append a dated entry below. Link the report, record implementation commits, evidence paths, commands and pass/fail outcomes. Include regressions, untested cases and decisions still open.
3. Update docs/STATUS.md and relevant technical reports. Record durable decisions in docs/DECISIONS.md. Keep generated evidence out of Git.
4. Check links, git diff --check and git status -sb. Commit focused local changes including the sheet. Reference the preceding implementation commit rather than trying to include the sheet's own commit hash.
5. Tell the user what changed, what remains and which task to start next. Refresh any requested download copy from the repository version.

### Progress log

**1 January 2027 | Run sheet established.** Reviewed through 3372222. 5E.1F.2 closed. 5E.1F.3 proposed next. No new implementation or benchmark run in this documentation session.

### Copy for each subsequent session

~~~text
Date and stage | Complete / In progress / Blocked
Baseline and implementation commits |
Changes and decisions |
Checks run, results and measurements |
Report and raw evidence |
Remaining risks or blockers |
Next task or exact resume point |
~~~
