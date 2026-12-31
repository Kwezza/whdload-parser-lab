# Stage 5E.1D | Editing and paging a resident catalogue

31 December 2026 on rewrite/whdfetch, starting at bb730f5.
See the [initial comparison](CATALOGUE_V2_STAGE5E1ABC.md) and
[research recommendations](SEARCH_68000_RESEARCH.md).

## Implementation

* 4821328 replaces the full-view binary search with direct, big-endian
  section-3 offset comparisons. The selected prefix range is walked in
  section 2. The reader already certified lengths, boundaries, padding
  and offsets. Each raw hit is still merged with section-10 exceptions
  in ordinal order, including alias-only groups.
* A successful page records its end rank and the next title ordinal.
  If a token asks for that rank, a Contains scan resumes at the validated
  offset. A prefix scan bounds its raw range by this ordinal and ignores
  older exceptions. Bitmap pages resume there and skip empty bytes.
  The public token stays unchanged. Restart or use of a copied token at
  a different rank replays safely. A failed page advances neither token
  nor hint. A previous hit cannot be emitted a second time via its alias.
* 516c5f8 reuses a successful count when the normalised bytes and mode
  are unchanged. It still polls cancellation and issues a new generation.
  No optional storage is needed for count reuse. The client still asks
  for and prints the first page. An uncached client can still scan while
  retrieving it. No keystroke queue or pending-total API was introduced.
  Each CLI command requests a distinct response, even when it normalises
  to the same query.
* For Starts-with, moving from one to two significant bytes looks up a
  new prefix group. For Contains, a previous result above one eighth of
  the pack triggers a fresh sequential scan. Games L (1,332 matches)
  exceeds this cutoff of 363 titles. LO (144) falls below it. This is
  a conservative heuristic between the measured workloads. No universal
  crossover was established. Smaller complete sets narrow by checking raw
  and alternate spellings directly at the stored ordinals. Bitmap filtering
  skips zero bytes. The exhaustive oracle continues to perform full scans.
* d9d4988 retains a stack of complete results within unused PAGE or PACKED
  slots. Active ordinals grow from the front and history grows from the
  back. A snapshot is admitted only if its entire list fits in both the
  active area and the remaining tail. Two slots between snapshots hold
  the older prefix length and count. The newest metadata is in the session.
  Packed lists can hold at most 65,536 entries, so saved counts at most
  32,768 and prefix lengths at most 256 fit in u16. Equal-sized subsets
  need no duplicate snapshot.
* Each key is a prefix of the still-current query in the same mode and
  session. On backspace or replacement, discard incompatible descendants
  before replacing query bytes. Restore an exact saved list or filter the
  nearest compatible one. Truncated pages never narrow. Mode changes,
  clearing, cancellation of a query and fresh scans discard old history.
  Switching packs closes the old session. BITMAP has no spare list space
  and DISABLED never stores results. Neither retains backspace history.
* 68026c2 allows a zero-hit prefix or substring result to narrow even
  without storage. This is safe because no extension can introduce a
  match. Exact extensions always recompute. Prefix and Exact now poll
  within exceptionally long spellings, as Contains already did.

For example, with twenty Amiga page slots the ten LOT ordinals occupy
slots 0–9. Extending to LOTU saves them at 10–19, leaving three active
ordinals at 0–2. Extending again to LOTUS saves those three at 5–7 and
the previous metadata at 8–9. Backspace to LOTU and LOT can now use both
snapshots. Backspacing farther to LO requires searching for all 144 hits.

## Measurement conditions

Amigent targeted WinUAE6804 only. Both live system info and C:CPU
reported a 68000, no instruction cache. AmigaOS 3.1, Kickstart 40.63,
2 MiB Chip and 8 MiB Fast. Initial Avail reported 2,017,768 Chip and
6,869,800 Fast bytes free. Same expanded emulator as the previous stage.
No independent CPU-rate or allocation-placement measurement. No physical
machine, Chip-only or minimum-stack qualification.

The guest used PC: shared files, Stack 65536 and redirected output in a
fresh build/e1d directory. Each launch script ran under an Amigent turn,
released on completion. Completion checks used host files. No guest
polling during timed batches. Browser timing headers confirmed a 65,536-byte
stack span. All durations are guest milliseconds, computed once from
((high << 32) + low) × 1000 / frequency for each individual operation.
The EClock was 709,379 Hz. Query timings include normalisation and count.
Edit through flush adds indices, display decode, formatting and redirected
output. Physical rendering, terminal input delay and OS launch are excluded.

## Final paired browser results

The 80-byte page retained twenty Amiga ordinals. One warmup pair was
discarded before six alternating pairs of fresh browser processes.
All 14 outputs matched byte for byte. Verification builds had finished
before the timed pairs. Each entry is the median [minimum–maximum] in ms.
The comparison is bb730f5 against 68026c2.

| Operation | Before | After |
|---|---:|---:|
| Open and setup | 16015.89 [13855.10–18472.24] | 16212.32 [13841.57–18193.60] |
| Starts L count | 129.87 [119.45–135.05] | 73.82 [63.07–77.26] |
| Starts LO count | 42.83 [39.60–47.49] | 23.54 [23.29–30.82] |
| Fresh Contains L count | 1175.54 [1036.56–1303.89] | 1219.68 [1025.99–1295.25] |
| Contains L page two indices | 34.18 [33.06–38.65] | 12.56 [11.56–14.91] |
| Contains L page three indices | 37.23 [34.76–39.26] | 6.45 [6.33–7.22] |
| Equivalent l- count | 1146.47 [1036.79–1301.40] | 0.60 [0.60–1.48] |
| Equivalent l- through flush | 1260.86 [1138.29–1417.23] | 113.76 [107.27–271.96] |
| Extend LO count | 1073.51 [971.06–1227.59] | 1076.30 [968.87–1094.87] |
| Extend LOT count | 808.77 [730.84–832.54] | 806.72 [738.10–814.46] |
| Extend LOTU through flush | 46.76 [39.97–50.17] | 43.64 [37.11–46.70] |
| Extend LOTUS through flush | 30.68 [27.27–35.79] | 30.17 [27.30–37.07] |
| Back to LOTU count | 728.75 [656.61–2972.26] | 2.02 [1.58–3.81] |
| Back to LOTU through flush | 754.49 [685.12–3001.92] | 28.59 [25.68–35.51] |
| Back to LOT count | 805.16 [730.96–962.19] | 2.47 [2.47–2.47] |
| Back to LOT through flush | 875.71 [795.92–1031.30] | 67.21 [60.05–2316.33] |
| Sum of 12 edit intervals | 7114.30 [6432.47–9165.19] | 4363.52 [3823.53–6605.34] |

The median sum fell 38.7%. Each sample sums that process's edit-to-flush
intervals, including clear, mode change and one equivalent edit. Standalone
next commands and opening are excluded. This workload deliberately includes
expensive repeat and backspace cases. Do not extrapolate to all typing.
The large final LOT output outlier is retained. Its count still took 2.47.
Fresh Contains L was 3.8% slower at the median with overlapping ranges.
LO and LOT still scan when the 20-row page is incomplete. They remain
well above the desired latency. Prioritise broad first edits in 5E.1E
and keep the bounded page as the interactive recommendation.

## Storage comparisons

Each cell gives one baseline / candidate observation. Host verification
overlapped some of these runs. Results include scheduling variation. All
four policies at 20 rows produced identical output across builds, including
two inspected Lotus archives, restarts, mode
changes, sparse results and misses. The candidate here is d9d4988, before
the separate zero-budget miss optimisation.

| Operation | Disabled | Page 80 | Bitmap 363 | Packed 5808 |
|---|---:|---:|---:|---:|
| Starts L count | 125.77 / 68.61 | 117.05 / 64.75 | 131.45 / 75.20 | 131.17 / 236.09 |
| Starts LO count | 40.91 / 22.55 | 45.18 / 21.06 | 179.07 / 24.19 | 87.03 / 23.48 |
| Exact Lotus count | 37.60 / 17.62 | 33.41 / 17.68 | 38.29 / 20.29 | 43.49 / 20.15 |
| Contains L fourth-page indices | 61.72 / 24.02 | 57.86 / 23.78 | 13.64 / 2.81 | 1.41 / 1.46 |
| Equivalent l- count | 1121.95 / 0.60 | 1038.20 / 0.60 | 1777.74 / 0.60 | 1805.70 / 1.48 |
| Extend to LO | 1063.32 / 1072.92 | 1209.31 / 1191.95 | 2522.06 / 1095.31 | 2503.79 / 1227.08 |
| Extend to LOT | 809.24 / 812.12 | 962.54 / 962.69 | 349.02 / 225.40 | 240.43 / 187.56 |
| Back to LOTU | 736.91 / 903.29 | 879.13 / 1.58 | 880.92 / 888.84 | 883.07 / 1.58 |
| Back to LOT | 968.17 / 813.03 | 832.63 / 2.47 | 812.13 / 831.21 | 832.70 / 2.48 |
| Back to LO | 1224.14 / 1071.72 | 1230.86 / 1078.59 | 1095.23 / 1076.22 | 1228.94 / 23.25 |

The packed Starts L sample regressed. Uncached and bitmap backspace still
require full scans and some samples were slower. No broad fresh Contains
speedup is claimed. The intermediate single-snapshot build 516c5f8 took
200.1 and 193.8 ms to re-filter the packed LO set on backspace to LOTU
and LOT. Keeping multiple snapshots removed that repeated work.

Clear took 0.74 ms to count and 111.86 through flush with PAGE. Output
of twenty rows dominates this operation. A faster empty-query path alone
would have little effect.

For the zero-budget follow-up, extending NOHIT999 to NOHIT9999 took
579.07 ms to count on the baseline, 737.77 before the empty-set change
and 1.59 with 68026c2 (11.58 through flush). All outputs matched.
The initial miss still required a full scan, 604.46 ms on the final run.

## Memory and contracts

The tracked page run used 326,742 resident project bytes in 13 blocks,
20 bytes above 5E.1C for cursor and history metadata. Peak stayed at
330,883 and the largest request stayed at 94,242. All 17 allocations had
already occurred by READY, with zero failures and zero live blocks or
bytes after close. The final release browser is 63,392 bytes on disk,
up 1,132 bytes from the 62,260-byte control. No new index, query allocation,
catalogue I/O, public ABI or file-format change. The v1 and zero-budget
defaults are unchanged. The tracked policy batch ended with the same
free memory as at launch. Across the longer paired release script guest
Avail showed 24 fewer Fast bytes free, with unchanged largest block and
Chip availability. Avail is system-wide. The project tracker reported
no outstanding allocation in the separate profile run.

## Verification

* Host release, profile and debug verification includes 13,130 paired
  comparisons and 175 synthetic cases per mode. Additional tests for
  copied and stale tokens, mixed page sizes, equivalent queries and
  history branching run outside these counters. Failure injection and
  tracked cleanup remain in the suite.
* The original bitmap cancellation test used Z to ZZZZ. The new second-byte
  lookup could finish before its second callback. The test now primes LO
  and extends to L-O-T-U to exercise bitmap filtering after work begins.
  Separate tests cancel a resumed page, an equivalent edit and a packed
  restore mid-operation. They check continuation validity and retry.
* The public browser verifier checks full ordered pages, every visible
  spelling, totals, MORE and restarts following 29 edits per replay on
  five packs, three capacities (1, 10, 20) and four storage policies.
  A local seeded Games stress replay additionally checked 29,358 edits
  and 403,179 rows across seven budgets and three capacities against the
  independent Python reader. The seed and script are in build/e1d/stress.py.
* On WinUAE the portable ordinal replay passed the private matcher checks
  and all 5,994 ordered ordinals over 80 queries across the five packs.
  The optional assembly configuration was cross-compiled. The Amiga
  timing and ordinal runs used portable C. The writer was untouched.
  This stage did not repeat full native writer or hardware qualification.

## Reproduction

    make TARGET=host search-v2-test browse-test search-cost search-pairs
    make TARGET=amiga amiga-search-v2 browse-test search-cost search-pairs
    make TARGET=amiga MEMPROFILE=1 browse-test
    make TARGET=amiga SEARCH_TRIAL=3 amiga-search-v2 browse-test search-cost search-pairs
    python -m unittest tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
    make verify

The release build uses vbcc +aos68k -c99 -cpu=68000 -O2. Stage commands
below create a new directory only. Substitute a fresh short name each time.

    python tools/search_edits.py build/newedit --stage PC:Programming/whdload-catalogue/build/newedit

Supply the pinned Games.v2.cat, the bb730f5 release browser as before,
the current release browser as client and the profile browser as tracked.
Use Amigent on WinUAE6804 with a turn and Execute runbefore, runpolicy
and runpaired separately from the shared directory. Confirm completion
from done files and final Avail before releasing the turn. The scripts
contain Stack 65536 and specify their working directory.

    python tools/search_edits.py build/newedit
    python tools/search_edits.py build/newedit --paired

For the separate native oracle replay run contains_test >Games.ord
Games.v2.cat on one line and repeat for the other four pack names.
Then run python tools/contains_verify.py build/newedit.

Campaign evidence is in ignored build/e1d. The local paired script uses
the name final for the 68026c2 executable while retaining client output
suffixes. The earlier storage comparison used client for d9d4988 and
after for 516c5f8. The tracked and ordinal runs used d9d4988. The final
script also repeats the disabled edit replay after the paired runs to
measure extending a miss. See campaign.json for full SHA-256 identities.

| File | SHA-256 |
|---|---|
| Games.v2.cat | 3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301 |
| before | 338ebc3d66e3224fbb470a991b10ca34517fc473601d97f74b38a7baba467e88 |
| after | e65dd83416dba3ef91ab6cb0ac3f06b73e292ed972fe4575e54f696d1ac44ac7 |
| client | 2e1fe01d84cebe29d62a738ddf88a181516c9181e1852b712e796e510442a991 |
| final | 7368c349f03e30ab6bd35a737eff9c96a7f04868930b22778ee37f3b21d70dc6 |
| tracked | a8ac13121dca1f79e37806f10973c821dcd13a78d250e2691d462db835cc315b |
| ord | 9cad647f4c4dd326513cd0078e85288584c858bd6d6af5e5dbf79917c11a6957 |
