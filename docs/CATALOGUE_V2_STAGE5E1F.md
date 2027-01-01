# 5E.1F | Compatibility and ordered preferences

1 January 2027. Started at 4f485b5 on rewrite/whdfetch. This bounded
experiment takes the 5E.1F label previously reserved for comparative
qualification in [5E.1E](CATALOGUE_V2_STAGE5E1E.md). Startup work (5E.1G)
and comparative qualification (5E.1H) remain proposals. No production
selector, CLI, writer, format, default, network or UI change.

For a 4 MiB AGA profile, 2,794 titles qualify if uncertain compatibility
is acceptable. None qualifies under strict confidence. A shared combined
index and 363-byte eligibility bitmap kept the median fresh count below
38 ms, at the cost of about 8.5 s for filtering and 52 s to READY.

## Evidence and policy

Games SHA-256 `3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301`.
The independent v2 decoder returned 2,904 titles and 3,973 archives.
669 groups contain alternatives. 227 have different masks, 127 differ
on chipset evidence, 144 differ on video, one differs on required RAM
and 639 contain a repeated version string. All 234 explicit chipsets
are required AGA. There are 3,739 unknown chipsets, no explicit ECS or
OCS, 250 NTSC tags, 3,723 unknown video values and no explicit PAL.
Two CPU hints (040 and 060) and no required CPUs survive. Only one
confirmed RAM minimum survives, 1,024 KiB Chip. None specifies a
required Fast minimum. Size-only and unknown-pool evidence cannot
establish a required split. The data cannot establish actual runtime
fit, complete requirements, or which untagged release is English.

The inventory joins each archive to its own variant, dictionary version,
embedded definition IDs and extension facts. JSONL evidence tuples give
field, external ID, pool/qualifier, number, strength, conflict and
description. Zero hardware values denote missing minima. Facts retain
their source strength, including hints and conflicts. No requirement
comes from platform, archive size, emulator settings or filename text.
For this fixture the language mask uses bit (external ID minus one).
There are 3,258 zero masks, six multilingual archives in four groups,
81 groups with separate French, German and untagged releases, and no
group with all three standalone explicit masks Fr, De and En.

All examples below are uncertain. A dash denotes missing evidence.
Chip/Fast/total are lower bounds in KiB. The total includes required
pools. Names are exact recovered bytes rendered as text.

| Title | Archive | Version | Mask | Chipset | CPU | Video | Chip/Fast/total |
|---|---|---|---:|---|---|---|---|
| Ambermoon | Ambermoon_v2.3.lha | v2.3 | 0 | - | - | - | -/-/- |
| Ambermoon | Ambermoon_v2.3_De.lha | v2.3 | 64 | - | - | - | -/-/- |
| Ambermoon | Ambermoon_v2.3_Fr.lha | v2.3 | 32 | - | - | - | -/-/- |
| Bismarck | Bismarck_v1.1_EnFrDe_2563&2702.lha | v1.1 | 104 | - | - | - | -/-/- |
| Ishar 3 | Ishar3_v1.5_AGA_2245.lha | v1.5 | 0 | AGA | - | - | -/-/- |
| Ishar 3 | Ishar3_v1.5_Fr_2664.lha | v1.5 | 32 | - | - | - | -/-/- |
| After Burner | AfterBurner_v1.4a_NTSC_0947.lha | v1.4a | 0 | - | - | NTSC | -/-/- |
| Soccer Kid | SoccerKid_v2.1_1MbChip_1129.lha | v2.1 | 0 | - | - | - | 1024/-/1024 |
| Breathless | Breathless_v1.1_AGA_68060_0178.lha | v1.1 | 0 | AGA | 060 hint | - | -/-/- |

The single lane checks non-conflicting required CPU, compatible chipset
level, Chip, Fast and total for the same variant. Chipset levels assume
backward compatibility for the simulation. A typed NTSC tag excludes
a release under strict PAL even though its fact strength is unknown.
Unknown video survives strict PAL when uncertainty is allowed. PAL,Any
gives unknown video and NTSC equal fallback rank. Strict confidence
requires known chipset, CPU, both pool minima and video. It excludes
every Games variant. Permissive results are candidates for review.

Within a confidence tier compare AGA, ECS, remaining compatible, then
Fr, De, En, then PAL, Any. Language-first exchanges the first two
categories. Take the first matching mask bit once. Only a zero mask
gets assumed English. A trailing Any admits unrelated languages last.
Prefer no explicit Edition (field 21), then newest numeric components
with trailing zeros ignored, smallest download, bytewise archive name
and ordinal. Equal names with different identities are outside these
fixtures. Ignore letter suffixes when comparing numeric components.
No platform filter or multiple selection lanes were exercised.

## Profile results

Chip and Fast are simulated MiB. All use PAL,Any and allow uncertainty
except where stated. A change counts winners on titles retained in both
sets, independently of the symmetric difference in membership.

| Profile | CPU | Chipset | Chip + Fast | Languages | Titles | Variants | Membership delta | Changed winners |
|---|---|---|---|---|---:|---:|---:|---:|
| Main | 020 | AGA | 2 + 2 | Fr De En | 2794 | 3746 | 0 | 0 |
| English | 020 | AGA | 2 + 2 | En | 2655 | 3262 | 139 | 193 |
| Language first | 020 | AGA | 2 + 2 | Fr De En | 2794 | 3746 | 0 | 4 |
| ECS ceiling | 020 | ECS | 2 + 2 | Fr De En | 2724 | 3516 | 70 | 126 |
| Split | 020 | AGA | 0.5 + 3.5 | Fr De En | 2794 | 3745 | 0 | 0 |
| Strict PAL | 020 | AGA | 2 + 2 | Fr De En | 2700 | 3496 | 94 | 48 |
| Strict confidence | 020 | AGA | 2 + 2 | Fr De En | 0 | 0 | 2794 | 0 |
| Trailing Any | 020 | AGA | 2 + 2 | Fr De En Any | 2904 | 3973 | 110 | 0 |
| A500 | 000 | OCS | 0.5 + 0.5 | En | 2588 | 3056 | 206 | 302 |
| A500+ | 000 | ECS | 2 + 0 | En | 2588 | 3057 | 206 | 302 |
| Expanded A500+ | 000 | ECS | 2 + 2 | Fr De En | 2724 | 3516 | 70 | 126 |
| A600 | 000 | ECS | 2 + 6 | De En | 2656 | 3315 | 138 | 238 |
| A1200 | 020 | AGA | 2 + 0 | En | 2655 | 3262 | 139 | 193 |
| Expanded A1200 | 020 | AGA | 2 + 6 | Fr De En | 2794 | 3746 | 0 | 0 |
| Unrestricted | Any | Any | Unlimited | Any | 2904 | 3973 | 110 | 153 |
| Chipset check off | 020 | Any | 2 + 2 | Fr De En | 2794 | 3746 | 0 | 0 |

Main chooses 189 French, 145 German and 2,460 assumed English.
196 winners have AGA and 2,598 fall through to unspecified chipset.
142 winners are NTSC and 2,652 have unknown video. The 110 excluded
groups include Ace Ball with only Polish variants. Contains ACEBALL
still finds Spaceball. Priority reversal changes Ishar 3, James Pond 3,
Sim Life and Soccer Superstars. The two Ishar 3 rows above show the
switch from AGA to French. The split change removes only the tagged
Soccer Kid variant. Another eligible release still wins.

## Implementation and checks

The private make fragment replaces two linked objects only for this
benchmark. A generator checks unique source anchors and builds copies
under build/e1f. A private reader accessor uses only extension starts
from variants validated at open. This avoids walking all previous
extensions once per fact. The test driver is single-session, with
fixed fixture profiles and one active generation. A failed optional
allocation falls back to resident evaluation or the shared index.
The title and variant counts must fit 16 bits, with 65535 reserved
for no winner. Staged allocations use the project heap and keep the
previous generation live until completion. A cancellation before
publication preserves the previous continuation.

Filtered emission precedes counting and paging. For exact bitmap hits,
intersect first and count remaining bytes with a 256-byte population
table after filling the page. Retain whole-spelling checks on approximate
hits. Blank browsing walks eligible ordinals. Dense indexes use a
two-byte map per eligible title and translate before verification.
A profile change clears candidate history, count, resume position and
continuations. The bitmap can survive reversing priority because
membership cannot change. Other changes rebuild from resident facts.
The five planes cover chipset, CPU, RAM, video and language/confidence.
A sixth records their intersection. This prototype rebuilds all six
together and measures their cost without incremental reuse.

Release and debug host comparisons each ran nine combinations at page
sizes 1, 10 and 20 over Games, GamesBeta, Demos, DemosBeta and Magazines,
then two synthetic packs. Each run drained ordered pages and checked
totals and winner ordinals against independently decoded archive
identities. Debug additionally checked reason dimensions, preference
keys, assumed language, zero query allocations, no catalogue opens or
reads after setup, cancellation, retries, failed allocations and zero
live bytes after close. File hashes stayed unchanged. Cases include
blank, empty, prefix, exact, Contains, restart, later pages, alias-only
hits, no cross-spelling matches, repeated edits, backspace and stale
tokens after advancing a page. One case disables all optional storage.

Synthetic packs use copied definitions and reverse input within title
groups to respect writer order. They cover German AGA versus French ECS,
8 MiB Fast on a 4 MiB ceiling, excessive total or single pools, required
040, combined confidence, strict PAL, unrelated masks, unqualified
groups, standard versus alternate editions and numeric v1.10 versus
v1.9. They contribute no timings. The reference also reverses every
real group. Demos exposed a numeric component prefix error in the
initial oracle (v1.01 versus v1.0). Early guest pilots exposed a vbcc
include collision and a review found Variant was being used for
Edition. Both pilots were stopped and excluded. A unique generated
header and a typed Edition regression protect the corrected campaign.

## WinUAE6804 results

Only Amigent on WinUAE6804 was used. AmigaOS 3.1, Kickstart 40.63,
68000 without FPU, Chip 2,096,128 and Fast 8,388,608 bytes reported.
The matching saved 7 MHz configuration specifies PAL, real speed,
cycle-exact CPU and blitter, zero JIT cache. EClock was 709,379 Hz.
The running process did not identify its loaded configuration, so the
cycle and JIT settings are based on the saved configuration and prior
campaign. This is an expanded emulator simulating a 4 MiB profile.
No physical display, 4 MiB execution or physical hardware was tested.

Campaign g3 used commit 8bf52fa, PC: redirection, Stack 65536, a
discarded labelled warm-up and six alternating pairs of independent
launches. Each launch ran one edit sequence. No guest polling. The
timer uses unsigned low-word EClock differences for short intervals.
Open includes validation and session setup, READY includes the filter
and index. Query time includes opening the continuation. Page time
returns ordinals. Flush is cumulative from query start through winner
lookup, title rendering and redirected stdout flush. Inspection times
recovery of the first exact name separately. It excludes printing the
timing record. Clears before fresh terms are outside the query clock.
These are private driver timings, with different output from 5E.1E.

Medians with full ranges, six observations per cell. Both use the
79,816-byte shared combined index and 80-byte page. Times in seconds
except where marked.

| Phase | Bitmap | Bitmap and winners |
|---|---:|---:|
| Open | 16.50 (16.05-18.55) | 16.41 (15.04-18.53) |
| Initial profile | 8.47 (8.25-10.55) | 8.45 (8.43-10.46) |
| Index | 25.99 (24.75-27.67) | 25.70 (25.45-27.72) |
| READY | 52.42 (49.04-52.64) | 52.46 (49.19-52.67) |
| Sum of 16 fresh counts | 0.729 (0.657-0.941) | 0.726 (0.717-0.921) |
| Repeat current profile, ms | 0.26 (0.26-1.14) | 0.26 (0.26-0.26) |
| English only | 8.09 (7.78-8.22) | 8.14 (8.00-10.30) |
| Restore main | 8.40 (7.34-10.45) | 8.49 (8.41-8.50) |
| Reverse priority, ms | 0.39 (0.39-0.39) | 8430 (8403-10467) |
| Restore priority, ms | 0.39 (0.39-0.39) | 8417 (8298-10420) |
| Change ceiling to ECS | 8.39 (8.37-10.47) | 8.42 (8.23-10.55) |

Across 96 fresh counts per method, bitmap median was 37.79 ms
(2.50-244.57, 64 below 50), winners 41.72 ms (2.50-241.76, 61 below
50). Maxima were LOT and THE respectively. The combined index met the
typical 50 ms and tested 250 ms count goals in these pairs. THE alone
had medians of 222.94 and 222.76 ms. Through flush, 14 and 9 of the 96
observations respectively reached 250 ms. Initial profile evaluation
missed 2 s. Repeating the active profile met 100 ms. Returning from
English had no saved previous generation and missed it.

Each entry below gives bitmap / winners in ms, medians of six. Next
reuses the total. The last two typed rows are backspaces.

| Input | Count | Page | Winners | Through flush | Inspect |
|---|---:|---:|---:|---:|---:|
| Fresh LOTUS | 31.66 / 33.18 | 0.76 / 0.76 | 10.20 / 0.31 | 63.03 / 54.02 | 1.91 / 1.91 |
| Blank | 0.69 / 0.69 | 2.54 / 2.99 | 50.22 / 1.20 | 156.15 / 110.12 | 1.90 / 1.90 |
| L | 50.05 / 54.39 | 1.41 / 2.30 | 47.94 / 1.30 | 213.53 / 165.64 | 1.85 / 1.85 |
| Next | - | 7.62 / 8.74 | 43.82 / 1.20 | 162.10 / 118.46 | 2.44 / 2.00 |
| LO | 39.51 / 40.77 | 1.41 / 1.41 | 53.84 / 1.20 | 214.73 / 162.64 | 1.93 / 1.93 |
| LOT | 43.07 / 49.95 | 1.03 / 1.03 | 27.63 / 0.68 | 142.38 / 119.36 | 1.95 / 1.95 |
| LOTU | 15.87 / 16.56 | 0.76 / 0.76 | 7.97 / 0.31 | 48.61 / 37.58 | 1.91 / 1.91 |
| LOTUS | 3.53 / 4.29 | 0.76 / 0.76 | 9.08 / 0.31 | 33.52 / 25.86 | 1.91 / 1.91 |
| LOTU | 1.53 / 1.53 | 0.76 / 0.76 | 8.76 / 0.31 | 33.32 / 24.82 | 1.91 / 1.91 |
| LOT | 2.42 / 2.42 | 1.03 / 1.03 | 22.58 / 0.68 | 93.31 / 73.24 | 3.07 / 1.95 |

Retained outliers include a 2,320 ms blank flush with winners, 225 ms
next inspection with bitmap and 240 ms typed LOT with winners. No cause
was established. Per-event ranges are in summary.tsv. Paired median
winner-cache savings through flush were 48.22 ms for L (32.23-96.24),
44.03 ms for next (28.93-50.83) and 50.81 ms for LO (29.86-62.86).
Paired READY difference was +45 ms (-2,234 to +1,442), too variable
to establish a startup penalty. At 48 ms per broad page, one 8.43 s
priority rebuild needs about 175 such pages to recover.

## Alternatives and break-even estimates

Single independent release launches below. Times in seconds apart from
the final column. Unfiltered control bypasses winner selection. Demand
has no persistent filter allocation. Chars and plain use the bitmap.
Planes include winners. Dense uses the bitmap with eligible-only postings.
Fresh counts use the original 16 terms, excluding clears and rendering.

| Method | Open | Profile | Index | READY | 16 counts | Median count ms (range) |
|---|---:|---:|---:|---:|---:|---:|
| Unfiltered combined | 16.11 | <0.001 | 24.70 | 40.81 | 0.526 | 15 (4-210) |
| Plain | 14.55 | 8.44 | <0.001 | 23.00 | 14.435 | 847 (530-1449) |
| Chars | 16.50 | 8.51 | 9.18 | 34.19 | 3.790 | 150 (49-1141) |
| Planes combined | 16.32 | 9.86 | 26.92 | 53.11 | 0.638 | 35 (4-195) |
| Dense combined | 16.56 | 8.33 | 25.47 | 50.36 | 0.516 | 13 (3-212) |
| Demand combined | 16.40 | <0.001 | 27.66 | 44.06 | 15.297 | 55 (5-6551) |

- Demand took 8.52 s on blank and 4.29 s on typed L. One blank
  browse or about two similar L counts can pay for the 363-byte
  bitmap. At the fresh mix, 8.47 / (15.297 - 0.729) times 16 is
  about ten counts. Repeated clears increase this advantage.
- Against plain, the 14,667-byte chars index recovers construction
  after about 14 fresh counts at this mix. Combined needs about 31
  versus plain or 88 versus chars, using only index build time and
  count savings. Chars took 560 ms for typed LO.
- Dense saves 2,636 bytes of postings but needs 5,588 bytes of
  ordinal mapping, a net increase of 2,952 over the shared index.
  The index ceiling covers postings only. Typed L and LO took 8.23
  and 8.01 ms because exact posting cardinalities can be reused.
  Rebuilding after English, restore and ECS cost another 23.91,
  27.34 and 24.82 s respectively, on top of evaluation. At 213 ms
  saved per 16 counts the median rebuild needs about 1,864 fresh
  counts before another switch. A fixed profile might benefit, but
  one launch cannot establish that advantage reliably.
- The six maps add 2,982 bytes beyond bitmap and winners. This run
  showed no compelling reason to keep them. A different implementation
  that selectively refreshed individual planes would need separate
  measurements. All break-even figures depend on the terms and omit
  variable startup noise.

## Tracked memory

One separate MEMPROFILE launch each. Values are project-requested
bytes, excluding the stack, static tables, tracking overhead, allocator
metadata and OS resources. Live and peak at READY coincided. All five
had a largest request of 94,242 bytes, zero additional project allocations
during the initial query and edit workload, and zero errors and live
bytes after close. Profile replacements after READY allocate new storage
before freeing old storage. The dense peak includes overlapping mappings.

| Combined method | Profile payload | Live at READY | Allocations to READY | Peak including switches |
|---|---:|---:|---:|---:|
| Demand | 0 | 406562 | 20 | 406562 |
| Bitmap | 363 | 406925 | 21 | 407288 |
| Bitmap and winners | 6171 | 412733 | 21 | 418904 |
| Winners and planes | 9153 | 415715 | 21 | 424868 |
| Dense bitmap | 363 + 5588 mapping | 409877 | 22 | 415688 |

The 363-byte bitmap is the smallest useful filter cache here. For a
stable profile with frequent broad page rendering, consider spending
another 5,808 bytes on winners. Keep the shared index across profile
switches. A fast count does not guarantee a fast displayed page.

## Reproduction and scope

From the rewrite root, use a fresh ignored build/e1f directory and
copy the five verified *.v2.cat fixtures there. Use a new subdirectory
for each guest run. Build serially.

    make TARGET=host search-v2-test browse-test search-cost search-pairs
    make TARGET=amiga amiga-search-v2 browse-test search-cost search-pairs
    python -m unittest tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
    make verify
    python -m unittest tests.test_preferences
    python tools/preference_reference.py build/e1f/Games.v2.cat
    python tools/preference_fixtures.py build/host/release/catalogue_build_v2.exe build/e1f/synthetic
    make -f Makefile -f benchmarks/preferences.mk preference TARGET=host
    make -f Makefile -f benchmarks/preferences.mk preference TARGET=host MEMDEBUG=1
    python tools/preference_verify.py build/e1f --host build/host/debug/preferences.exe
    python tools/preference_verify.py build/e1f/synthetic --host build/host/debug/preferences.exe
    python tools/preference_verify.py build/e1f --host build/host/release/preferences.exe
    python tools/preference_verify.py build/e1f/synthetic --host build/host/release/preferences.exe
    make -f Makefile -f benchmarks/preferences.mk preference TARGET=amiga
    make -f Makefile -f benchmarks/preferences.mk preference TARGET=amiga MEMPROFILE=1
    python tools/preference_guest.py build/e1f/newrun

Use Amigent with machine WinUAE6804 explicitly on every call. Confirm
CPU and memory, take a turn, submit the following as a job, wait for
the host-side done marker, verify and release the turn. The PC: mount
must map to C:/Amiga. No physical machines.

    Execute PC:Programming/whdload-catalogue/build/e1f/newrun/run

On the host run the verifier without Python optimisation.

    python tools/preference_verify.py build/e1f/newrun

It verifies the Games hash, run sequence, totals, page ordinals, winner
IDs, first inspected filenames, selected index, timing arithmetic and
tracked cleanup. Raw ticks, LF script, executables, fixture, Avail
snapshots, per-launch JSON, summary.tsv and SHA256SUMS remain in ignored
build/e1f/g3. The inventory and explanations are in Games.v2.jsonl
one level up. SHA-256 of the release and memory executables respectively

    c4a96092671b8b22d8a2549060d4b8e43021debc02f93170e836261db5409dbd
    4fd833c339b7007a12d21fb9abb874186307afa3af5ceff898888d830cb6dbec

The first 16 fresh terms come from tools/search_indexes.py. Five more
probe ISHAR3, AMBERMOON, SOCCERKID, ACEBALL and 1869. Then blank, L,
next, LO, LOT, LOTU, LOTUS, LOTU and LOT. Each nonempty result page
includes first-archive inspection. The six switches replay main,
English, main, language-first, main and ECS, each followed by ISHAR3.
No game downloads. Qualification still needs repeated alternative
runs, actual low-memory execution and fragmentation, independent
hardware measurements, display latency, verification of live emulator
settings and better evidence for uncertain compatibility. No startup
redesign or production integration is included.
