# WHDFetch | Development run sheet

Use this file in the repository root to hand work between chats. The repository copy is authoritative. Downloaded copies are snapshots. Keep the current position short and append evidence to the log.

## Current position

| Field | Latest state |
|---|---|
| Updated | 1 January 2027 |
| Branch | rewrite/whdfetch |
| Last completed | 5E.1I - [optional local index integration](docs/CATALOGUE_V2_STAGE5E1I.md), f91a336 and 02cbb03 |
| Active work | None. Opt-in file loading delivered. Selector integration remains separate. |
| Next task | **5E.1J - isolated reader retest on the integrated file path** |
| Blockers | None for the retest. Reader and selector integration require separate approval. |
| Main performance issue | Games browser READY median 40.105 s runtime index, 22.313 s file, 13.895 s missing-file scan (one run). Open and session still take 16.46-16.58 s with file. |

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

### Whole-engine optimisation principle

Apply this principle to every task. Trace the cost or limitation through
the database lifecycle, from source import and parsing through catalogue
creation, file layout, loading, validation, indexing, search and selection.
Consider where the work belongs. In particular, ask whether the writer
can compute something once or arrange records so the 68000 does less work
on every open or query. Revisit earlier design decisions when evidence
supports a better approach.

Compare credible alternatives against the same workload. Weigh one-time
build time and memory, catalogue size and compatibility against recurring
startup time, peak Amiga memory and query latency. Record why the chosen
approach benefits the complete system. Preserve runtime checks needed to
reject damaged or incompatible data, validated offline use and safe fallback.

Implement the best supported option within the authorised stage. If it
requires a wider writer, format or production change, identify the exact
change, compatibility plan, evidence and approval needed in the forward
queue. Keep the current format and defaults until a change is authorised.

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
| [x] | 5E.1F.3 | [Combined cache trial](docs/CATALOGUE_V2_STAGE5E1F3.md). Keep one bitmap and lazy winners as baseline. |

**Implementation boundary.** Search and browsing are implemented. Revised profiles, winner selection and cache methods are experimental. No production profile parser, selector UI or download plan was delivered by these experiments.

## Completed | 5E.1F.3 — selector robustness and combined cache trial

Original scope. Read the [previous handover](WHDFetch_HANDOVER_5E1F1.md) and joint report first. Inspect benchmarks/selector.h, benchmarks/preferences.c, benchmarks/preferences.mk and tools/selector_*.py. Keep historical campaigns reproducible.

- [x] Replace the experimental 64-variant abort with bounded handling or a resident fallback. Test 63, 64 and 65+ variants, allocation failure, identical winners and no extra query allocation.
- [x] Define how embedded definitions bind to stable meanings. Test renamed, missing and ambiguous descriptions. Prevent silent misclassification without changing v2 format or assuming IDs transfer across packs.
- [x] Make equivalent family comparison independent of non-memory fact order. Test reordered facts, duplicates and genuine differences. Preserve language, platform, media, edition, version and other features.
- [x] Clarify that memory selection operates within equivalent families. Keep agreed policy intact. Record any proposed user-facing change separately.
- [x] Add a native vbcc -O2 regression for the earlier incorrect winning archive pointer. Check exact first names and ordinals on WinUAE6804.
- [x] Compare one bitmap plus lazy winners against the five membership maps plus lazy winners. Measure cold and repeated pages, covered and arbitrary switches, invalidation, failure recovery, peak bytes and cleanup. Separate cache hits from fresh computation.
- [x] Verify with the independent oracle, five real packs and synthetic cases. Preserve old raw data under build/e1f and build/e1f1. Use a fresh directory such as build/e1f3.
- [x] Record findings in docs/CATALOGUE_V2_STAGE5E1F3.md, including revisions, commands, raw evidence location, limitations and recommendation. Update this sheet. Leave startup redesign to 5E.1G.

## Completed | 5E.1G.1 — profile open, file access and validation

Use the [5E.1F.3 report](docs/CATALOGUE_V2_STAGE5E1F3.md) for commands
and the method 3 baseline. Use a fresh ignored build/e1g1 directory.
Keep this step diagnostic. Preserve malformed-input rejection, catalogue
bytes, resident offline operation, memory tracking and production defaults.

- [x] Separate file access, allocation, reading, integrity and structural validation inside open. Account for overlapping intervals and instrumentation overhead.
- [x] Compare uninstrumented and instrumented builds on equivalent inputs. Check all five packs, corruption cases, cleanup, allocation failure and unchanged query results.
- [x] Measure Games on WinUAE6804 using the working agreement. Separate cold launches from repeated work. Report sample counts, ranges, peaks and limitations.
- [x] Document avoidable work and recommendations. Leave precomputed indexes and profile restoration to later stages. Update status, decisions and this sheet.

## Turning findings into working improvements

Use the forward queue as the single list of work. Prioritise correctness
and data safety, then measured impact on the targets below, implementation
risk and dependencies. Keep one active stage. Group related findings into
that stage or an existing queue row. Avoid opening a new study for each idea.

1. Start with the last accepted build. Record its commit, a reproducible
   baseline and the behaviour or cost to improve. State what would make
   the change worth keeping and which regressions would rule it out.
2. For an improvement task, implement a candidate and test it against that
   baseline. A report alone cannot close it. If diagnosis was the whole
   task, assign its actionable findings before choosing the next task.
3. Give each material finding one outcome in its stage entry. **Adopted**
   requires a commit in the intended working path, regression tests and
   evidence. **Rejected** needs a reason. **Deferred** needs a specific
   trigger and destination stage. For a **blocked** change name the
   dependency or permission needed. Keep minor ideas in the report.
4. Carry accepted changes into subsequent builds and rerun the combined
   workload. Record actual READY, memory and correctness alongside phase
   timings. Never add savings from separate trials or count experimental
   results as production gains. If evidence is inconclusive, retain the
   baseline and identify what new evidence would justify another attempt.
5. Where integration is already authorised, include it and its verification
   in scope. Otherwise retain a reproducible candidate and put a specific
   integration decision in the queue before unrelated feature work. State
   the exact approval needed in the handover. This rule grants no new
   production, format or publishing authority.

## Completed | 5E.1G.1A — implement and measure faster resident validation

The [open trial](docs/CATALOGUE_V2_STAGE5E1G1.md) found that ordinary
open alone exceeds the READY target. Act on that result before adding
index validation. Use fresh ignored build/e1g1a and an isolated reader
candidate. Preserve the production reader, catalogue bytes and defaults.

- [x] Trace repeated title work back to the catalogue writer and record layout. Identify what can be computed once and what the reader must independently verify. Use that comparison to guide the reader trial and route any format proposal through the forward queue.
- [x] Establish a matched plain-reader baseline. Implement reuse of the raw title prefix and test whether the second title-header walk can be reduced safely. Measure the changes separately where practical.
- [x] Preserve all structural checks, error handling, cancellation, bounded allocations and offline queries. Compare all five packs, malformed images, allocation failure, cleanup and query parity. Run make verify.
- [x] Compare uninstrumented builds on WinUAE6804 with alternating paired Games launches. Record first and repeat ranges, peak bytes and end-to-end READY with the same method 3 workload. Use phase timers only to explain differences.
- [x] Keep a tested candidate only for a repeatable gain beyond run variation without correctness or memory regressions. Record the commit, before/after results and integration decision. If it fails, document why and retain the baseline.

## Completed | 5E.1G.2 — precomputed search indexes

Read the [open trial](docs/CATALOGUE_V2_STAGE5E1G1.md) and
[optional index report](docs/CATALOGUE_V2_STAGE5E1E.md). Use a fresh
ignored build/e1g2. Keep the experiment isolated and retain the one-map
lazy baseline. Defer profile restoration and production changes.

- [x] Compare precomputed search indexes with runtime construction. Measure storage, validation, load time, memory, READY and query parity.
- [x] Host release and tracked checks passed. Check missing, stale, damaged and incompatible data, allocation failure, cleanup and safe fallback. Preserve validated resident offline browsing.
- [x] Compare all five packs on host and Games on WinUAE6804. Account for ordinary open separately. Implement a loadable candidate, compare whole-startup results and record the adoption or rejection decision before proposing a format change.
- [x] Record commands, results and limitations. Update status, decisions and this sheet.

Targets remain under 10 s READY, 2 s initial evaluation, 100 ms cached switches, 50 ms typical counts and 250 ms worst tested counts.

## Completed | 5E.1G.3 � initial evaluation and profile restoration

Use fresh ignored build/e1g3. Read the [index results](docs/CATALOGUE_V2_STAGE5E1G2.md)
and [selector trial](docs/CATALOGUE_V2_STAGE5E1F3.md). Preserve the plain
reader, one-map lazy control, production defaults and catalogue bytes.

- [x] Separate initial evaluation and restoration costs. Compare selective updates or recent-profile reuse where justified. Include build cost and memory.
- [x] Implement an isolated candidate. Check all five packs, profile changes, winners, counts, failure and cleanup. Run make verify.
- [x] Measure paired Games launches on WinUAE6804 including combined READY with the shortlisted load path. Record adoption decision, risks and evidence.

## Completed | 5E.1H - final comparative qualification

Read the [evaluation trial](docs/CATALOGUE_V2_STAGE5E1G3.md) and
[index results](docs/CATALOGUE_V2_STAGE5E1G2.md). Use fresh ignored
build/e1h. Keep production, catalogue bytes and defaults unchanged.

- [x] Compare runtime and loaded one-map controls with the refined loaded selector. Check full result and winner parity across five packs, fallback and stale data.
- [x] Exercise low memory, fragmentation, cancellation, allocation failure, stack and cleanup. Flag untested configurations.
- [x] Repeat paired Games timings on WinUAE6804. Report READY, peaks, count and switch distributions. Investigate the tracked lane 4 return outlier if repeated.
- [x] Record qualification decisions and exact approvals needed for any integration. Do not integrate in this stage.

[Qualification report](docs/CATALOGUE_V2_STAGE5E1H.md). No production changes.

## Completed | 5E.1I - optional local index integration

Approved by the user on 1 January 2027. [Report](docs/CATALOGUE_V2_STAGE5E1I.md)
and [usage](docs/SEARCH.md#precompute-on-the-windows-host).

- [x] Generate after grouping, bind catalogue and search rules, independently verify postings and atomically replace each companion on the host.
- [x] Add opt-in cancellable project I/O and bounded loading to v2 AUTO and catalogue_browse. Preserve v2, defaults and resident fallback. No selector changes.
- [x] Test five packs, damage, stale pack switching, cancellation, allocation limits, simulated slow reads and cleanup. Run paired production browser launches on WinUAE6804.

## Next | 5E.1J - isolated reader retest

Use a fresh ignored build/e1j. Read the [previous validation results](docs/CATALOGUE_V2_STAGE5E1G1A.md)
and [production index report](docs/CATALOGUE_V2_STAGE5E1I.md).
Keep production reader, search rules, defaults, index lifecycle and selector unchanged.

- [ ] Compare plain and private validated prefix/offset reuse with the same production --index file browser replay. Confirm actual file selection and full transcript parity.
- [ ] Check all five packs, malformed input, cancellation, memory failure and cleanup. Run make verify.
- [ ] Run longer alternating paired Games launches on a quiet WinUAE6804. Record READY, open/session, index, peaks, variation and any pauses. Compare first and repeat samples.
- [ ] Retain the plain reader unless gains repeat beyond variation. Document the decision and request separate approval before production reader changes.

## Forward queue

The following order is proposed. Revise it as evidence changes. Earlier notes used 5E.1F for qualification. That label now belongs to the completed compatibility experiment.

| State | Stage | Outcome sought |
|---|---|---|
| Done | 5E.1F.3 | [Selector safeguards and combined cache trial](docs/CATALOGUE_V2_STAGE5E1F3.md). |
| Done | 5E.1G.1 | [Open and validation profile](docs/CATALOGUE_V2_STAGE5E1G1.md). |
| Done | 5E.1G.1A | [Validation trial](docs/CATALOGUE_V2_STAGE5E1G1A.md). Retain plain reader. Revisit at 5E.1H only if validation remains dominant. |
| Done | 5E.1G.2 | [Precomputed index trial](docs/CATALOGUE_V2_STAGE5E1G2.md). Shortlist optional file for 5E.1H. |
| Done | 5E.1G.3 | [Refined membership and returns](docs/CATALOGUE_V2_STAGE5E1G3.md) shortlisted for qualification. |
| Done | 5E.1H | [Three-arm qualification](docs/CATALOGUE_V2_STAGE5E1H.md). Retain plain reader. Recommend optional local index first. |
| Done | 5E.1I | [Optional local index delivered](docs/CATALOGUE_V2_STAGE5E1I.md). Preserve scanning by default. |
| Next | 5E.1J | Isolated reader retest on integrated file path. Separate approval before reader integration. |
| Deferred | Refined selector | Require separate approval for private reader access, membership policy, snapshot ownership, invalidation and fallback. Investigate recurring stalls with separate allocation, copy and invalidation timing before adoption. |
| Deferred | Production milestone 6 | Once authorised, integrate profile binding, explanations, selection, manual alternatives and owned plans. Confirm settings and defaults with evidence. |
| Deferred | Release and extensions | Reconcile outstanding importer, recovery and constrained-machine checks against the specification. Package and validate before separately scoped UI, publishing or installed-state work. |
| Later version only | WHDLoad requirements data | Potential verified archive-to-slave evidence from WHDLoad. No website lookup, supplementary database or loader in V2. Distinct from search index experiments. |

## End every chat

1. Mark only verified work complete. Update Current position, the checklist and queue together. Keep exactly one Next task unless blocked. If unfinished, keep the active stage and give the precise resume point.
2. Append a dated entry below. Link the report, record implementation commits, evidence paths, commands and pass/fail outcomes. Include regressions, untested cases and decisions still open.
3. Update docs/STATUS.md and relevant technical reports. Record durable decisions in docs/DECISIONS.md. Keep generated evidence out of Git.
4. Check links, git diff --check and git status -sb. Commit focused local changes including the sheet. Reference the preceding implementation commit rather than trying to include the sheet's own commit hash.
5. Distinguish delivered changes from experiments. Report the before/after result or state that the working build is unchanged. Tell the user what changed, what remains and which task to start next. Refresh any requested download copy from the repository version.

### Progress log

**1 January 2027 | Run sheet established.** Reviewed through 3372222. 5E.1F.2 closed. 5E.1F.3 proposed next. No new implementation or benchmark run in this documentation session.

**1 January 2027 | 5E.1F.3 complete.** Baseline ae12265. Implementation
07ed6e2 and debug recovery 7824f48. [Commands and results](docs/CATALOGUE_V2_STAGE5E1F3.md).
36 tests, make verify, 858 host comparisons, five real packs and six synthetic
images passed. WinUAE6804 --combined and --retry campaigns matched the
oracle including exact names and ordinals. Both manifests verified under
build/e1f3/pairs and build/e1f3/retry. Tracked cleanup passed. Five maps
added 1,452 bytes, covered changes under 15 ms, median READY 50.55 s,
worst count 352.69 ms. Arbitrary switches still cost seconds. Retain one
bitmap plus lazy winners. Oversized groups can be slow and vocabulary
changes require review. No constrained hardware qualification. WinUAE
was restored to paused after releasing the turn. Next 5E.1G.1.

**1 January 2027 | 5E.1G.1 complete.** Baseline 0d8d285, implementation
b43ed9e. [Commands, timings and limitations](docs/CATALOGUE_V2_STAGE5E1G1.md).
make verify twice, two summary tests, five packs, corruption, allocation
failure and 13,130 search comparisons per reader and host mode passed.
Four alternating WinUAE6804 pairs, two tracked launches and a separate
call probe passed. Both build/e1g1/native and build/e1g1/probe manifests
verified with python tools/open_trial.py (add --probe for the latter).
Median first open 16.88 s plain, 17.00 s observed including 16.53 s
resident validation. Peak 330,883 bytes, zero live after close. No CRC
in ordinary open. Preserve validation and investigate repeated walks later.
First turn expired during the unattended job. Use 600 s on rerun.
Turn released, pause restored. No cold-media or hardware qualification.
Next 5E.1G.2.

**1 January 2027 | Planning revision after 5E.1G.1.** Added implementation
and adoption checks. 5E.1G.1A now precedes 5E.1G.2. Defer file buffering
work unless a new storage profile shows I/O is material at qualification.
Index construction remains assigned to 5E.1G.2 and initial evaluation to
5E.1G.3. Documentation only. No new speedup or production change.

**1 January 2027 | Whole-engine optimisation.** Added a standing rule to
consider where work belongs across the database lifecycle. Applied it to
5E.1G.1A. The next task and production boundaries remain unchanged.

**1 January 2027 | 5E.1G.1A complete.** Baseline efb3b31, isolated
implementation 97bd17a. [Commands and evidence](docs/CATALOGUE_V2_STAGE5E1G1A.md)
in build/e1g1a. make verify, five packs, corruption, cancellation, allocation
failure and 13,130 offline comparisons per reader per host mode passed.
WinUAE6804 Games first open 15.90 to 14.57 s, repeat 16.08 to 15.55 s.
Method 3 READY 49.34 to 48.65 s with one slower pair. Unchanged peaks
330,883 and 418,904 bytes, clean closes. python tools/validation_results.py
verified parity and manifest. Turn expired, give confirmed free, pause
restored. No physical qualification. Reject adoption given variation.
5E.1H would need stronger pairs and explicit reader integration approval.
Next 5E.1G.2 with plain reader and one-map lazy baseline.

**1 January 2027 | 5E.1G.2 in progress.** Baseline 8be79b4, trial
e79cf2c and LF rule b819497. [Commands and resume point](docs/CATALOGUE_V2_STAGE5E1G2.md).
make verify, host release/debug and vbcc release/profile builds passed.
python tools/side_trial.py passed five packs including fallback and
allocation failures. Games adds 79,816 bytes, host peak unchanged at
419,008 bytes. Production unchanged. No new guest timings. Two Amigent
status attempts timed out, no turn taken. Host control pipe unavailable
after resume attempts. Pause state unconfirmed. Resume with live status,
then execute the staged build/e1g2/run and check python tools/side_results.py
twice. Keep adoption open pending READY and parity. No physical runs or push.

**1 January 2027 | 5E.1G.2 complete on retry.** Baseline 8be79b4,
e79cf2c, b819497 and checker 9b66f2e. [Commands and results](docs/CATALOGUE_V2_STAGE5E1G2.md).
Amigent reconnected. Executed build/e1g2/run on WinUAE6804. All six
launches passed parity. python tools/side_results.py twice verified
SHA256SUMS. Median READY 48.51 to 29.55 s. Both tracked peaks 418,904
bytes and clean closes. Turn released. Emulator running as found on retry.
Shortlist for 5E.1H pending constrained-memory and storage tests.
No production change or physical runs. Next 5E.1G.3.

### Copy for each subsequent session

~~~text
Date and stage | Complete / In progress / Blocked
Baseline and implementation commits |
Working build and candidate commits |
Before and after, including combined READY and memory where relevant |
Findings adopted, rejected, deferred or blocked, with reasons and destination |
Checks run, results and measurements |
Report and raw evidence |
Remaining risks or blockers |
Next task or exact resume point |
~~~

**1 January 2027 | 5E.1G.3 complete.** Baseline f75166f. Rejected
sentinel-only pilot ed063a7. Shortlisted refinement 17fe336.
[Commands and evidence](docs/CATALOGUE_V2_STAGE5E1G3.md) under build/e1g3
and its refined directory. make verify and python tools/recent_trial.py
host, pilot and guest passed. Five packs, twelve WinUAE6804 launches,
clean tracked closes, turn released. Loaded Games evaluation median
8.16 to 3.13 s, READY 29.10 to 27.28 s with one 42 ms regression.
Peak 418904 to 419267 bytes. Release returns 8.98-12.09 ms, tracked
outlier 2186.84 ms. No production change. Next 5E.1H before seeking
approval for reader, optional index lifecycle or selector integration.

**1 January 2027 | 5E.1H complete.** Baseline 1b1f054, harness ef2c6be.
[Commands, decisions and risks](docs/CATALOGUE_V2_STAGE5E1H.md). Raw build/e1h.
Initial fixture failed the allocation source check. Corrected the debug
backend and passed make verify, reader tests and python tools/qualify.py
host and guest. Five packs, full oracle parity, fallback, cancellation,
pressure and 64 KiB stack checks passed. Nine WinUAE6804 launches matched.
Guest manifest verified twice. Interrupted runtime profile used for memory
only. Turn released. READY medians 49.21 / 30.27 / 27.53 s and peaks
418904 / 418904 / 419267 bytes. Lane 4 return 9.10 ms, another tracked
return 190.47 ms. No physical or native constrained qualification.
Production unchanged. Next decision is explicit optional index approval.

**1 January 2027 | 5E.1I complete.** Baseline 2578107, implementation
f91a336, tests 02cbb03. [Commands, evidence and limitations](docs/CATALOGUE_V2_STAGE5E1I.md)
in build/e1i. Adopted opt-in host installation and production browser
loading. make verify, make index-test release/debug and python
tools/index_guest.py check twice passed. Five packs, corrupt and stale
files, pressure, cancellation, delayed reads and atomic replacement
failures checked. Seven WinUAE6804 transcripts matched scanning. Games
browser READY 40.105 to 22.313 s median versus runtime indexing. Tracked
peaks 406482 bytes, clean closes. Missing file 13.895 s READY, slower
Contains queries. No physical or native low-memory qualification. Turn
expired, confirmed free on give. No selector integration. Next 5E.1J.
