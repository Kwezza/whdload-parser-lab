# 5E.1F.1 and 5E.1F.2 | Resident archive selection

1 January 2027, rewrite/whdfetch. Private experiment authorised by
[the handover](../WHDFetch_HANDOVER_5E1F1.md). The shipping parser,
catalogue layout, writer, reader, search, CLI and defaults remain unchanged.
See [the policy](SPECIFICATION.md#compatibility-and-ranking),
[the research](VARIANT_SELECTION.md) and [the historical campaign](CATALOGUE_V2_STAGE5E1F.md).

## Games results

**2,794 titles, 3,743 eligible archives, 53 changed winners, no titles
lost or gained** against the original 4 MiB AGA run. Every Games choice
still has uncertain fit. Of 3,973 archives in 2,904 groups, 149 carry a
memory designation across 87 groups. 88 across 53 have a numeric amount.
Only one has a verified Chip minimum.

The old executable and oracle first reproduced 2,794 titles, 3,746
eligible archives and 142 NTSC winners. Changing only absent video to
PAL shifted 48 winners and left 94 NTSC. The ceiling alone changed one
winner. Before any other filter it removes exactly three archives from
two groups, leaving alternatives in both. The combined main result
contains those same 49 changes plus four language-first changes.

| Earlier winner | Revised winner | Deciding category |
|---|---|---|
| AfterBurner_v1.4a_NTSC_0947.lha | AfterBurner_v1.0_0095.lha | Assumed PAL before version |
| Ishar3_v1.5_AGA_2245.lha | Ishar3_v1.5_Fr_2664.lha | French |
| JamesPond3_v2.1_AGA_0688.lha | JamesPond3_v2.1_CD32_Fr.lha | French, CD32 permitted |
| SimLife_v1.0_AGA_0889.lha | SimLife_v1.0_De_0576.lha | German |
| SoccerSuperstars_v1.0_AGA.lha | SoccerSuperstars_v1.0_De.lha | German |
| WormsDirectorsCut_v1.3_AGA_12MB_0605.lha | WormsDirectorsCut_v1.3_AGA_0605.lha | Label above 4 MiB |

The following changes use **revised main** as the reference. Changed counts
include only titles present in both selections. Full exact names are in
`Games.v2.changes.jsonl` beside the staged pack, with distinct changed,
lost and gained lists. `Games.v2.trace.jsonl` contains source evidence,
assumptions, ranks, review flags and reasons for each archive by profile.

| Single change or named scenario | Titles | Changed | Lost | Gained |
|---|---:|---:|---:|---:|
| English only | 2655 | 197 | 139 | 0 |
| Chipset first | 2794 | 4 | 0 | 0 |
| ECS limit | 2724 | 122 | 70 | 0 |
| PAL only | 2700 | 0 | 94 | 0 |
| Low Memory | 2794 | 16 | 0 | 0 |
| 1 or 2 MiB, no Fast, Automatic | 2794 | 16 | 0 | 0 |
| 2 MiB Chip and 8 MiB Fast | 2794 | 0 | 0 | 0 |
| Ceiling off or Ignore | 2794 | 1 | 0 | 0 |
| Standard or Expanded | 2794 | 0 | 0 | 0 |
| 512 KiB Chip and 3584 KiB Fast | 2794 | 0 | 0 | 0 |
| Any after Fr, De, En | 2904 | 0 | 0 | 110 |
| Untagged platform and standard edition only | 2772 | 27 | 22 | 0 |
| CD32 only and Low Memory | 117 | 88 | 2677 | 0 |
| Exclude German | 2729 | 82 | 65 | 0 |
| Alternate edition preferred | 2794 | 11 | 0 | 0 |
| Version first | 2794 | 12 | 0 | 0 |
| Strict diagnostic | 0 | 0 | 2794 | 0 |

### Cases worth inspecting

- All six Flashback pairs retain their language. French moves from
  `Flashback_v3.5_Fr_1736.lha` to `Flashback_v3.5_LowMem_Fr_1736.lha`.
  English Low Memory gives `Flashback_v3.5_LowMem_1163.lha`, assumed
  English and PAL. German Automatic gives `Flashback_v3.5_De_0064.lha`.
  Ambermoon chooses `Ambermoon_v2.3_Fr.lha`, with German and assumed
  English alternatives.
- Ordinary Worms gives `Worms_v1.0_1MB_0230.lha`. CD32 Low Memory
  gives `Worms_v1.0_CD32_1MB.lha`. The corresponding 2MB archives remain
  eligible at 4 MiB. `Worms_v1.0_AVI_CD32.lha` is a separate family.
  On expanded machines the regular 1MB download is smaller. No typed
  evidence establishes better features for 2MB, so it earns no bonus.
- Both `WormsDirectorsCut_v1.3_AGA_8MB_0605.lha` and the 12MB release
  fail the 4 MiB ceiling. The survivor's demand remains unknown. At
  10 MiB the 8MB archive returns but the 12MB one still fails.
  `Intact_v1.1_15MB.lha` retains 15,360 KiB and a review flag.
  `Intact_v1.1_512k.lha` wins.
- `TennisCup_v1.3a_Fr_512Kb_1638.lha` and
  `TennisCup_v1.3a_512Kb_0737.lha` beat their 1Mb counterparts on
  Low Memory and also happen to be smaller downloads.
  `SlamTilt_v3.6_AGA_1151.lha` wins on bytes over
  `SlamTilt_v3.6_AGA_2MB_1151.lha` when both qualify. Neither an untagged
  release nor a label equal to capacity guarantees fit.
- `SoccerKid_v2.1_1MbChip_1129.lha` fails the verified 1,024 KiB Chip
  check on 512 KiB Chip even with 3,584 KiB Fast. The selected AGA
  archive `SoccerKid_v2.1_AGA_1150.lha` remains eligible.

## Policy and implementation boundaries

The selector target uses the same generated private search hooks as
5E.1F. Only the experimental driver includes `benchmarks/selector.h`.
The resident reader supplies validated extension starts. Extraction
borrows the evidence records, keeps the variant view including length
and CRC flags/value, and uses the open pack and title to recover exact
names on demand. No ordinal travels between images. The Python oracle
decodes the image independently. Its optional manual override accepts
only an eligible (name, size, CRC presence, CRC) within the open title.
No UI, plan, live metadata, new file format or supplementary database.

V2 embeds descriptions and external IDs, without the original editable
token strings. Bind supported descriptions once to local references and
language bits using external language ID minus one. Sparse packs need no
English or PAL definition to represent absence. Chipset levels come from
named hardware capabilities. This bounded vocabulary depends on the
supplied descriptions and would need a binding contract for renamed
definitions. The lanes are compiled fixtures, not a general profile parser.

Only required evidence constrains hardware. Pool 0 is an unspecified
pool, tested as a lower bound on total when required. Chip, Fast and Slow
have separate limits. Slow uses the simulated other RAM allowance.
General expansion can use Fast plus other RAM. V2 supplies no independent
general expansion value, so that path has a synthetic host check only.
Known bits distinguish zero from absence. Conflicts and hints are retained.
An unambiguous optional label above total gets a separate reason.
Ignore disables that ceiling and memory ranking. Explicit language options
are masked for exclusions before the first allowed match, with Any only
when requested. PAL-only accepts absent video. Contradictory explicit
standards count as uncertain and do not qualify as assumed PAL.

Within confidence tiers, compare language, video, chipset, memory, edition
and numeric version. The main lane uses Fr, De, En and PAL, Any with AGA,
ECS, Any. Memory operates only within an equivalent family before global
ranking. The implementation compares version, mask and retained non-memory
facts in stored order, excluding the archive number. A different ordering
of otherwise identical facts can conservatively split a family. In each
family eliminate disfavoured LowMem or regular siblings first and, when
reducing, larger numeric labels among comparable survivors. Untagged
demand stays tied with a numeric amount. Compare the remaining representatives
by the ordered non-memory keys, then bytes, exact name and CRC identity.
Thus moving memory within the order cannot trade away language or version.
No verified enhancement field exists here. Standard, Expanded and expanded
Automatic prefer regular siblings over LowMem, with no preference for
higher demand. The Low Memory and small Automatic lanes prefer reduced
builds. Reversing groups' archive order preserves the selected identities.


## 5E.1F.2 measurements

Live Amigent status for WinUAE6804 showed 68000, no FPU, AmigaOS 3.1,
Kickstart 40.63, Workbench 40.42, 2,096,128 bytes Chip and 8,388,608
Fast. This agrees with the nominal 2/8 MiB in the running configuration
name. Its 7 MHz label and the earlier PAL setup are configuration evidence.
The guest measured 709,379 EClock ticks/s. No independent clock-speed
qualification. Profile changes simulate hardware limits on the same
running emulator. Amigent stayed active. All files ran from PC: with
65,536-byte stack. Only host-side files were monitored during timing.

Two failed warm-ups are retained in g1 and g2. They returned archive
zero on the Amiga and failed the first name lookup, despite correct host
results. Changing the empty sentinel did not cure it. In the vbcc -O2
assembly the winning pointer addressed the embedded facts 32 bytes into
the choice. Keeping a group index and indexing the base array corrected
the observed code generation. No failed samples enter the measurements.

The g3 campaign at ea329bb used a labelled discarded lazy warm-up,
one unfiltered control, six independent pairs alternating lazy-first
and eager-first, one bitmap and one fully uncached launch, then separate
MEMPROFILE launches. All used the historical 16 fresh terms, five probes,
blank/L/next/LO/LOT/LOTU/LOTUS/LOTU/LOT and original switches. Two
consecutive L queries were added before switches. Every switch queried
ISHAR3. Bitmap added isolated PAL, Low Memory and ceiling switches with
main restores, then 1, 2 and 10 MiB scenarios. The shared combined
index used 79,816 of 81,920 bytes and page storage was 80 bytes.
Search intersects membership before counting and paging.

### Paired release launches

Median (minimum–maximum). Six launches per column except 96 individual
counts per column for the mixed fresh rows. Values include outliers.
Flush is cumulative from query start through display formatting and
fflush to a redirected file. Inspection recovers the first archive
name after flush. Output alone subtracts count, page and winners per
sample before aggregation.

| Measurement | Eager | Lazy |
|---|---:|---:|
| Open, s | 16.21 (14.42–18.21) | 16.32 (15.86–16.43) |
| Initial profile, s | 10.17 (8.67–12.18) | 6.89 (5.90–6.99) |
| Index, s | 26.42 (22.68–27.47) | 26.34 (23.51–27.44) |
| READY, s | 53.79 (47.46–53.89) | 49.58 (46.77–50.71) |
| Sum of 16 fresh counts, ms | 810 (718–902) | 807 (698–889) |
| Individual fresh counts, ms | 40.73 (2.50–393.57) | 40.35 (2.50–411.93) |
| First L count, ms | 56.11 (49.80–57.72) | 49.48 (44.68–57.42) |
| First L page retrieval, ms | 1.41 (1.41–1.41) | 1.53 (1.41–9.16) |
| First L winners, ms | 1.38 (1.38–1.38) | 62.91 (51.57–66.67) |
| First L output alone, ms | 110.42 (109.79–110.58) | 110.52 (109.58–118.43) |
| First L through flush, ms | 169.04 (162.40–171.02) | 224.91 (223.85–231.94) |
| First L inspection, ms | 1.85 (1.85–4.09) | 1.85 (1.85–1.85) |
| Blank count after probes, ms | 0.69 (0.69–0.69) | 0.69 (0.69–0.69) |
| Typed L winners, ms | 1.38 (1.38–3.62) | 1.38 (1.38–1.38) |
| Next L page winners, ms | 1.38 (1.38–3.61) | 51.63 (45.39–202.02) |
| Consecutive repeat L winners, ms | 1.38 (1.38–160.16) | 1.38 (1.38–1.38) |
| Repeat L through flush, ms | 113.69 (112.87–271.79) | 115.55 (112.48–121.06) |
| Already active main, ms | 0.28 (0.28–0.28) | 0.28 (0.28–0.28) |
| English, ms | 9713 (9559–11585) | 6752 (6628–8820) |
| Main after English, ms | 10083 (9716–10181) | 6584 (5882–6887) |
| Chipset first, ms | 10054 (8718–12418) | 7.05 (6.61–7.50) |
| Main after priority, ms | 10083 (9940–12179) | 6.91 (6.62–14.79) |
| ECS limit, ms | 10018 (9862–12041) | 6105 (5804–7029) |

Lazy reached READY first in five pairs. Median paired saving 3.12 s,
range −1.16 to 7.11 s. The first L page starts cold. The later typed
L reuses its winners, while next encounters new rows. The 50 ms typical
count goal held, the 250 ms worst-case goal failed. THE reached 411.93
ms in p30 and 393.57 ms in p23. Its other ten counts were 214.85–227.09
ms. Other conspicuous spikes included the p35 next-page lookup and p25
repeat above. The summary script reports 1.5 IQR outliers with inclusive
quartiles, retaining all samples. Causes are unverified.

### Single release controls and costs

- Unfiltered READY 43.81 s, fresh median 15.31 ms, maximum 226.45 ms.
  Fully uncached READY 42.10 s, fresh median 56.11 ms, maximum 7.55 s.
  Blank count took 10.25 s. Fresh-query resets also browse blank outside
  the reported count timers. Switching the on-demand method costs about
  0.52 ms because the work moves to queries.
- Bitmap prepared in 7.01 s, READY 50.52 s, fresh median 42.51 ms,
  maximum 220.90 ms. First, typed and repeat L winners took 63.04, 62.78
  and 57.88 ms. Priority and Low Memory each took 0.45 ms. English, ECS,
  PAL-only and disabling the ceiling took 6.71, 8.88, 6.06 and 6.93 s.
  The 1, 2 and 10 MiB steps took 6.78, 6.78 and 6.80 s.
- Historical 5E.1F bitmap preparation and READY were 8.47 and 52.42 s.
  Historical fresh median/maximum were 37.79/244.57 ms, priority
  bitmap/eager 0.39/8430 ms and typed L winners 47.94/1.30 ms.
  The revised bitmap example regressed on typical count, priority
  and typed winner time. Lazy's cold lookup is more expensive than
  a cache hit. These historical comparisons mix different policies
  and sample sizes. No initial filtered method meets 2 s.

### Storage

One memory launch per method. Requested project bytes exclude the
stack, static storage, tracking overhead, OS and allocator costs.
All g3 runs had a largest request of 94,242 bytes, zero new project
allocations in the initial queries and zero errors/live bytes at close.

| Method | Cache payload | READY live | Allocations | Peak with replacements |
|---|---:|---:|---:|---:|
| Demand | 0 | 406562 | 20 | 406562 |
| Bitmap | 363 | 406925 | 21 | 407288 |
| Eager | 6171 | 412733 | 21 | 418904 |
| Lazy | 6171 | 412733 | 21 | 418904 |

Lazy pays the full 5,808 bytes for 2,904 aligned 16-bit slots.
Zero denotes unresolved or absent, distinguished by membership.
Index plus one allows 65,535 variants, maximum index 65,534.
There is no separate validity allocation. Rank-only changes clear
the slots and invalidate stale results. The driver holds one active
generation plus a temporary replacement. Cancellation discards the
replacement. Allocation failure falls back to demand. The bounded
group scratch is a separate static cost, 64 × 140 = 8,960 bytes in
the paired executable, plus profile, pointers, counters and the existing
search harness. Largest real group across the packs was 45. Larger
groups would trip the experiment's explicit check.


## Selective predicate trial and recommendation

The g4 follow-up at 5aae28d uses the later conflict handling, explicit
cache budget, expanded checks and optional five-map method. It repeats
the workload with one discarded warm-up and one release run each for
maps, bitmap, lazy and eager, plus one tracked map run. These are
exploratory samples, excluded from the six pairs. The fixed neighbourhood
uses one membership map each for main, English, ECS, PAL and ceiling
off. During evaluation, test changed predicates on each surviving
archive before combining at title level. This avoids combining, for
example, language from one release with hardware from another. Stop
when all five have a match. Priority and Low Memory share main's map.
Switching selects a slice and its population and invalidates the query.
An unrelated profile replaces the bundle. This trial precomputes these
specific changes rather than refreshing arbitrary new predicates.

| Metric, ms except where shown | Bitmap | Five maps |
|---|---:|---:|
| Profile build, s | 6.86 | 8.37 |
| READY, s | 47.41 | 50.41 |
| Active main | 0.34 | 0.38 |
| English | 7904 | 0.58 |
| Restore main from English | 5794 | 0.58 |
| Chipset first | 0.54 | 0.59 |
| ECS limit | 6548 | 0.59 |
| PAL only | 6866 | 0.59 |
| Low Memory | 0.54 | 0.59 |
| Disable label ceiling | 6774 | 0.80 |
| 1 MiB no Fast | 6831 | 6978 |
| 2 MiB no Fast | 8958 | 6941 |
| 10 MiB | 6869 | 6950 |
| Fresh median / maximum, n=16 | 33.33 / 200.71 | 43.92 / 218.65 |

The bundle used 1,815 bytes, 1,452 above bitmap, plus five static
32-bit counts and a flag. Tracked READY 408,377 bytes in 21 requests,
peak 408,740 including replacement, largest 94,242, clean close.
The revised scratch includes a separate expansion slot, adding 256
static bytes over g3. The optional selector ceiling defaults to 8,192
bytes per generation in this test target. Atomic staging can hold two.
In the follow-up, lazy/eager READY were 47.04/52.45 s and the first
L winner lookups were 58.58/3.62 ms. Both repeated in 1.38 ms.

**Keep the shared index and one bitmap as the experimental starting
point.** For repeated browsing on a stable profile, lazy winners save
most of eager's setup premium while matching its median repeat lookup.
Eager benefits cold pages. For known frequent filter switches the four
extra maps recovered their 1.50 s setup premium on the first English
switch here. Only covered filters met the 100 ms target. Arbitrary
changes still take seconds. Do not extrapolate the single map comparison
to general workloads. No combined map-plus-lazy measurement, physical
hardware qualification, live 1/2 MiB test, fragmentation test, startup
redesign or production recommendation to change defaults.

## Verification and reproduction

The 36 focused tests and make verify passed. Host validation ran 33
configurations per image per build across Games, GamesBeta, Demos,
DemosBeta, Magazines and two synthetic pairs, 594 passes. Each pair
reverses input within the title. The extended fixtures include explicit
zero versus missing Fast, contradictory video without a conflict bit,
a lone LowMem release, a rejected singleton, an other-RAM minimum,
multilingual exclusion, identical ranks, v1.10 versus v1.9 and no
single match. A follow-up after the paired run fixed the contradictory
video case. Games contains no such explicit PAL/NTSC combination.

Host runs drain blank, Starts, Contains, Exact, aliases and edits at
page sizes 1, 10 and 20. They cover next, restart, backspace, changes
with a live continuation, stale-token rejection, cancellation with
the old generation usable, zero budget and failed allocation with
retry. Debug checks deny catalogue reads after open and compare reason
bits, assumption flags, review flags and successful preference keys
against the oracle for combined-index caches and demand. Ordered pages
and winners agree in both builds. Tracking checks no new query allocations
and clean close. Guest validation checks the pack hash, READY arithmetic,
profile totals, query sequence, ordered displayed IDs, exact first names,
time fields, frequency and tracked cleanup. It does not time a UI.

Use a fresh ignored build/e1f1 with copies of the five verified
*.v2.cat packs. Keep historical build/e1f/g3 intact. Build serially
from the rewrite root. The old preference target and commands remain
in the [5E.1F report](CATALOGUE_V2_STAGE5E1F.md).

    python -m unittest tests.test_selector tests.test_preferences tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
    make verify
    python tools/preference_reference.py build/e1f1/Games.v2.cat
    python tools/selector_reference.py build/e1f1/Games.v2.cat
    python tools/preference_fixtures.py build/host/release/catalogue_build_v2.exe build/e1f1/synthetic
    python tools/preference_fixtures.py build/host/release/catalogue_build_v2.exe build/e1f1/ext2 --selector
    make -f Makefile -f benchmarks/preferences.mk selector TARGET=host
    make -f Makefile -f benchmarks/preferences.mk selector TARGET=host MEMDEBUG=1
    foreach ($mode in 'release','debug') {
        foreach ($pack in 'build/e1f1','build/e1f1/synthetic','build/e1f1/ext2') {
            python tools/preference_verify.py --selector $pack --host build/host/$mode/selector.exe
        }
    }
    make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga
    make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga MEMPROFILE=1
    python tools/selector_guest.py build/e1f1/newpairs
    python tools/selector_guest.py build/e1f1/newprobe --probe

For each run use Amigent with WinUAE6804 explicitly, confirm live status,
take a turn, submit the LF script as a job, watch the host-side done
marker and give back the turn. PC: maps to C:/Amiga. Replace newpairs
with newprobe for the second job.

    Execute PC:Programming/whdload-catalogue/build/e1f1/newpairs/run

Then on the host without Python optimisation run

    python tools/preference_verify.py --selector build/e1f1/newpairs
    python tools/preference_verify.py --probe build/e1f1/newprobe
    python tools/selector_summary.py build/e1f1/newpairs
    python tools/selector_summary.py build/e1f1/newprobe

For exact historical measurements use the recorded revisions and staged
binaries. The ignored g3 and g4 directories under build/e1f1 contain
the scripts, raw ticks, status, Avail, executables, JSON and SHA256SUMS.
The top-level manifest also covers the packs, host logs and traces.
The 32 entries in the original build/e1f/g3 manifest still match.

| SHA-256 | Value |
|---|---|
| Games | `3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301` |
| g3 release | `04af51bb2788d0eea67a63094b96e2332498c65b45bd532a1ca4a8d8a1818f46` |
| g3 profile | `342a3701513fe6eba170689efb38745a606ff533226cf33c4993909176bd4856` |
| g4 release | `6d3af26d9641c7130cf3cda86beee79a9f36063dd29a09239781d7c3d9f623c4` |
| g4 profile | `082865d3061daf73b316436707bc999a8af665b41bedb1a60f7bd42dd4655ac3` |
