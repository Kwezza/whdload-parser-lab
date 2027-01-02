# Status

Parser/definitions, the first versioned catalogue/resident reader and
Milestone 6 title search/browsing are implemented on the memory/logging/job
foundation. Production profiles, ranking and selection remain deferred.
The active development branch is `rewrite/whdfetch`.

## Workbench 3 database test | 2 January 2027

The [GadTools demo](../gui_demo/README.md) uses the public V2 reader and
search session. It unloads before switching packs and keeps only the
requested prefix in the list to limit simultaneous memory use. Release,
debug and profile cross-builds target the original 68000.

A temporary profile driver on WinUAE6804 (Workbench 3.1, 2 MiB Chip and
8 MiB Fast) opened the window, exercised all eight limits on 797 Demos
titles, switched to Games (2,904 titles), found three Lotus titles and
decoded five archives. Cleanup left zero live project blocks. Games open
took 21.86 s and Contains Lotus 960 ms in this single emulator run.
Physical A500+ and A600 interaction, Workbench icon launch and constrained
memory behaviour remain for manual testing. Long operations block input.
Future consideration if hardware testing warrants it is progress feedback
during validation.

## 5E.1I | 1 January 2027

[Optional WIX2 installation and loading](CATALOGUE_V2_STAGE5E1I.md)
are implemented for [explicit v2 browsing](SEARCH.md#precompute-on-the-windows-host).
Five host packs and seven WinUAE6804 Games launches passed. Median
production READY fell from 40.105 s with runtime construction to 22.313 s
with the file at the same 406482-byte tracked peak. Default scanning
and v2 catalogue bytes are unchanged. Reader retest next. Selector
integration remains deferred.

## 5E.1H | 1 January 2027

[Qualification](CATALOGUE_V2_STAGE5E1H.md) passed full five-pack parity,
simulated fragmented and low-memory fallback and nine WinUAE6804 launches.
Games median READY was 49.21 s runtime, 30.27 s loaded and 27.53 s
refined. Startup and switch targets remain open. Seek explicit approval
for the optional local index lifecycle first. Reader and selector changes
remain separate experiments. No production changes or physical runs.

## 5E.1G.3 | 1 January 2027

The [refined selector](CATALOGUE_V2_STAGE5E1G3.md) passed five host packs
and both Games pairs. Initial evaluation fell from 8.16 to 3.13 s median.
READY gains varied. One tracked return exceeded two seconds. Carry the
candidate and control into 5E.1H qualification. Production unchanged.

## 5E.1G.2 | 1 January 2027

The [precomputed index trial](CATALOGUE_V2_STAGE5E1G2.md) passed five
host packs and six WinUAE6804 launches. Games median READY fell from
48.51 to 29.55 s at equal tracked peak, adding 79,816 disk bytes.
Shortlisted for qualification. Production unchanged. Next 5E.1G.3.

## 5E.1G.1A | 1 January 2027

The [validation trial](CATALOGUE_V2_STAGE5E1G1A.md) passed host and
WinUAE6804 parity and cleanup. Median Games first open fell from 15.90
to 14.57 s. Method 3 READY moved from 49.34 to 48.65 s within variation.
Keep the working reader unchanged for 5E.1G.2 precomputed indexes.

## 5E.1G.1 | 1 January 2027

[Ordinary open profiling](CATALOGUE_V2_STAGE5E1G1.md) isolated the v2
reader from search setup. Four WinUAE6804 release pairs measured median
first Games open of 16.88 s plain and 17.00 s observed. Resident checks
took 16.53 s, section reads 0.46 s. Both memory builds peaked at 330,883
project bytes and cleaned up. Host reader and offline search comparisons
passed on all five packs. The revised [run sheet](../WHDFetch_RUN_SHEET.md) schedules a measured
validation implementation (5E.1G.1A) before precomputed indexes (5E.1G.2).
The current reader alone exceeds the READY target. Defaults unchanged.

## 5E.1F.3 | 1 January 2027

The [selector robustness and cache trial](CATALOGUE_V2_STAGE5E1F3.md)
passed 858 host comparisons and six alternating WinUAE6804 release pairs.
Oversized groups now use bounded resident scratch, interpreted vocabulary
is checked locally and sibling matching preserves fact multiplicities.
Five maps with lazy winners made covered switches in under 15 ms at
1,452 additional bytes. Keep one bitmap plus lazy winners for baseline
measurements. Median READY remained about 50 s. Next is 5E.1G.1,
separating open, file access and validation. Production remains deferred.

## 5E.1F.1 and 5E.1F.2 | 1 January 2027

The [isolated selector report](CATALOGUE_V2_STAGE5E1F1.md) records
2,794 Games titles, 53 changed winners and no title loss against 5E.1F.
All 594 host checks and both WinUAE6804 campaigns passed after two
discarded failed warm-ups. Median lazy READY was 49.58 s. Cold and
repeat L winner lookups took 62.91 and 1.38 ms. A five-map trial
accelerated known switches. Initial evaluation and worst counts still
miss goals. Production selection and startup changes remain deferred.

## Variant selection design | 1 January 2027

[Research](VARIANT_SELECTION.md) and the [resolver decision](DECISIONS.md)
record the [agreed V2 selection rules](SPECIFICATION.md#compatibility-and-ranking).
Production selection remains deferred. The 5E.1F results describe the
earlier experimental policy. A separate WHDLoad requirements database
is outside V2.

## Stage 5E.1F isolated preference experiment | 1 January 2027

The [experiment report](CATALOGUE_V2_STAGE5E1F.md) covers five packs,
synthetic conflicts and six WinUAE6804 pairs. With the shared combined
index and 363-byte Games bitmap, median fresh counts took 38 ms after
about 52 s to READY. Every Games variant had uncertain requirements.
No production integration. Proposed follow-ons are startup optimisation
in 5E.1G and comparative qualification in 5E.1H.

## Stage 5E.1E resident Contains indexes | 1 January 2027

V2 AUTO now offers separately budgeted character maps, pair postings,
folded text and combined maps and postings. Defaults and database bytes
are unchanged. Combined Games indexing used 79,816 extra bytes and took
25 to 28 seconds to prepare on expanded WinUAE6804. Median typed L count
fell from 1,219 to 7.4 ms across six sequences per build. See the
[comparison and reproduction steps](CATALOGUE_V2_STAGE5E1E.md).
Comparative qualification remains open, now proposed as 5E.1H.

## Stage 5E.1D resident edits and paging — 31 December 2026

V2 AUTO now reuses equivalent queries, resumes forward pages and keeps
complete ancestors in unused list slots. On expanded WinUAE6804, six
alternating Games pairs with an 80-byte page reduced median backspace
through redirected flush from 754 to 29 ms for LOTU and 876 to 67 ms for
LOT. Fresh Contains L still took about 1.22 seconds to count. Keep the
80-byte interactive recommendation. Next, compare optional acceleration
for broad initial queries in 5E.1E. See [timings, limitations and commands](CATALOGUE_V2_STAGE5E1D.md).

## Stage 5E.1A–C resident Contains — 31 December 2026

The v2 AUTO path now walks titles sequentially and uses portable bounded
matching on contiguous raw spellings. Six alternating Games LOTUS pairs on
expanded WinUAE6804 measured 4,317 ms for the full-view scan and 633 ms
for portable C. The 68000 routine remains optional. Search still misses
the latency targets. Keep the 80-byte page for interactive use and measure
the cost of early narrowing next. See [results and reproduction](CATALOGUE_V2_STAGE5E1ABC.md).

## Stage 5E.1 Fast RAM search diagnosis — 31 December 2026

On WinUAE6804 with 8 MiB Fast, the 80-byte page avoided a second scan.
Games Contains Lotus still took 4.28 s to count. An experimental folded
text scan took 0.67 s after substantial preparation. No shipping engine
or format changes. See [the profiling report](CATALOGUE_V2_STAGE5E1.md).

## Stage 5E initial emulation — 31 December 2026

WinUAE6804 with 2 MiB Chip and no Fast RAM passed v2 browsing across all
five packs, including reload under pressure. Single Games runs took
15–17 s to first output and 5–7 s for Contains Lotus. See the
[initial trial](CATALOGUE_V2_STAGE5E.md) for memory failures and limits.
Hardware and minimum-stack qualification remain open.

## Stage 5D resident browsing — 31 December 2026

The new reader-only `catalogue_browse` runs v1 by default. For interactive
v2 use `--v2 --cache-policy page --cache 80`. Format bytes and both writer
paths are unchanged. On the connected 68040 A600 the median first redirected
page including flush took 1818/1237 ms for Games and 1672/340 ms for Demos
(v1/v2 page). Games Contains Lotus through flush took 562/279 ms. The full
count still dominates v2. These measurements include CLI output, exclude OS
launch and do not establish GUI rendering time or stock 68000 performance.
See [Stage 5D](CATALOGUE_V2_STAGE5D.md) and [client commands](SEARCH.md).
The next qualification target is Stage 5E.

## Catalogue v2 Stage 5B.1 / 5C final — 31 December 2026

Resident format-v2 title search is implemented as a separate opt-in API and
reader-only CLI. The v1 API/default commands are unchanged. AUTO uses v2 prefix
byte ranges and section-10 exceptions; Contains has a correct exhaustive
fallback. No format, writer, normalised catalogue copy or permanent search
index was added.

Host release/profile/debug and original-68000 cross-builds pass the expanded
budget matrix and 13,130 paired all-pack/cache comparisons plus 175 synthetic
cases. The physical A600 completed 535 compact paired cases over five packs,
independent result identity, cancellation, read-only source staging and every
selected cache fallback. Raw evidence is under
`build/catalogue-v2/qualification/native-a600-s5c-final-20261231-1200/`.

Final v2 blank count/page became constant-time/O(page), and a blank result is no
longer used to narrow the next nonblank query. An 80-byte prefix list removes
the second title scan for the first 20 matches; a 5,808-byte complete Games
candidate set uses packed 16-bit ordinals. On the A600, Games blank query fell
from 60.718 ms to 0.071 ms, and no-cache Contains first-page indices fell from
142.348 ms to 0.076 ms with 80 B. Open now validates prefix boundaries during
the title pass, saving a 2,904-title traversal without weakening validation:
the six-pass Games ordinary-open phase changed from 1309.497 to 1279.724 ms.

Final no-cache Games READY/first usable result were 1.265/1.266 s for v2 versus
1.562/1.677 s for v1 in the exact final paired run. Demos v2 was 0.322/0.323 s
versus 1.599/1.633 s. Contains counting remains the measured expensive path
at 271–296 ms for Games. No 2 MiB, fragmentation, original-68000 timing or
minimum-stack claim is made.
See [CATALOGUE_V2_STAGE5B1.md](CATALOGUE_V2_STAGE5B1.md) and
[CATALOGUE_V2_STAGE5C.md](CATALOGUE_V2_STAGE5C.md).

This is expanded-68040/FPU, OS 3.2 evidence. Original 68000 execution, a 2 MiB
configuration, fragmented memory and a proved minimum stack remain pending.
The selected v2 reader is ready for opt-in Stage 5D integration. Recommended
policy is zero optional bytes for constrained launch-only use, 80 B for a
low-memory interactive first page, and 5,808 B for Games interactive
typing/paging. No default migration was made.

## Catalogue v2 Stage 4F / 5A.1 / 5B — 30 December 2026

The new physical A600 campaign passed all five final 68000 writer outputs at
the explicit 1 MiB workspace with independently verified pinned bytes. No
unexpected restart occurred. The earlier Demos restart remains historical and
is not counted as an incident in this new campaign. The evidence is compatible
expanded-68040/FPU qualification, not stock 68000 performance.

The resident reader passed host release/profile/debug and the final A600
regression on all five images. Games and Demos completed 25 open/info/close
cycles with no live project allocations and no instability. This satisfies the
Stage 5A.1 stability gate. Stage 5B typed title, display, variant, archive,
definition, fact, extension, dictionary, prefix and exception access is now
implemented with no open-time index or I/O. See
[CATALOGUE_V2_STAGE5B.md](CATALOGUE_V2_STAGE5B.md).

## Catalogue v2 Stage 4 production writer — 29 December 2026

The opt-in `catalogue_build_v2` path now writes every v2 section directly from
the local DAT and editable definitions, verifies the closed candidate and
activates it without involving Python or a v1 image. All five production
candidates match the independently pinned reference byte-for-byte twice in
release, profile and debug host modes. The Games writer retains 2,376 complete
extension payloads from 3,973 variants with canonical backward sharing.

The original-68000 release/profile/debug writers cross-compile successfully.
Native execution, 2 MiB qualification and timing remain explicitly pending
Stage 4E. See [CATALOGUE_V2_STAGE4.md](CATALOGUE_V2_STAGE4.md).

Stage 4C/4D completion adds complete candidate semantics, collision-safe
bounded extension indexing, explicit 768 KiB/1 MiB workspace controls and fault
coverage. `make verify` passes in all modes, all five host images match at both
budgets and release/profile/debug 68000 binaries cross-compile. Host profile
Games peaks at 1,030,888 bytes at 1 MiB and 1,018,408 bytes at 768 KiB; this is
not a 2 MiB qualification.

Stage 4 writer reliability and memory work is host-complete. Candidate and
scratch ownership now use exclusively reserved short directories and an
activation lock; compact packed range payload reduces Games peak requested
memory from 1,018,408 to 510,864 bytes and largest request from 786,240 to
94,242 bytes. All packs pass twice at a tested 280 KiB workspace.

The 30 December final campaign on the physical A600 completed DemosBeta,
Magazines and GamesBeta with independently verified pinned bytes. A later Demos
attempt restarted the machine without a retained guru, so Demos/Games and
further native stress were not retried. The deployed compatibility writer was
verified but is not the final linked hash after a later v1 failure-injection
fix. Verdict: **host complete; partial A600 compatibility evidence; final
five-pack native campaign pending**.

## Catalogue v2 Stage 5A resident loader — 30 December 2026

The new opt-in `WHDF_CatalogueV2` loader reads a bounded header/directory,
allocates required sections independently, validates resident references and
title/exception structure, closes the source file before publication and
cleans every failure/cancellation path. Metadata explicitly distinguishes
stored integrity from a checked CRC; ordinary open does not compute whole-file
CRC. Existing v1 APIs/defaults remain unchanged and no Stage 5B/5C query API is
included.

The reader-only CLI and regression executable release/profile/debug builds
cross-compile for original 68000. All five pinned images and synthetic
mutation/fault cases pass on the host. Games host profile open peaks at 330,919
requested bytes with a 94,242-byte largest request and retains 324,880 section
bytes after open. See [CATALOGUE_V2_STAGE5A.md](CATALOGUE_V2_STAGE5A.md).
Physical reader execution and native v1/v2 timing remain pending after the
stop-on-instability guardrail.

## Catalogue v2 Stage 3B.2 reference contract — 29 December 2026

The host-only Stage 3B.2 checkpoint selects one coherent v2 byte layout and
provides a deterministic writer, independent byte-only verifier, bounded
ordinary-open proof, golden manifest and repaired-CRC negative tests. The
five images are 325,072 Games, 80,144 Demos, 8,424 Magazines, 10,396
GamesBeta and 1,580 DemosBeta bytes. All 5,121 archive identities, 22,243
Games raw prefixes and 18,319 display-only Games prefixes round-trip.

The initial header/directory is 192 bytes and the mandatory core includes no
mask or normalized stream. Games proof counters are one 2,904-title visit,
5,817 prefix bytes, 4,049 insertion positions, ten full spelling comparisons
and four exception records with zero title-sized workspace. Two complete
generations are byte-identical. Production C and the installed v1 image are
unchanged. See [CATALOGUE_V2_STAGE3B2.md](CATALOGUE_V2_STAGE3B2.md),
[CATALOGUE_V2_SPECIFICATION.md](CATALOGUE_V2_SPECIFICATION.md) and
[CATALOGUE_V2_VALIDATION.md](CATALOGUE_V2_VALIDATION.md).

The format remains unapproved. Native 68000/2 MiB memory, fragmentation,
creation, paging, cancellation and timing qualification remain Stage 4
acceptance evidence.

## Catalogue v2 Stage 3A host architecture research — 29 December 2026

The host-only Stage 3A campaign corrects the Stage 2 search comparison by
separating an independent v1 oracle from an image-only candidate reader. It
generates 20 inline/local-reference research images, verifies all five packs,
5,121 archives and 22,243 Games raw prefixes, and byte-compares two complete
campaigns. No production format or C implementation changed.

The recommended combined Games design is 336,684 bytes with optional character
masks: inline display descriptors, direct title offsets and catalogue-local
definition references. The core requires 325,074 modelled resident bytes and
the largest section remains 94,242 bytes. Masks stay optional pending native
benchmarks; the normalised stream is rejected from the core. See
[CATALOGUE_V2_STAGE3A.md](CATALOGUE_V2_STAGE3A.md).

Stage 3B is not yet ready to freeze a production format: the smallest remaining
experiment is a bounded 68000-sized creation/open prototype that measures
executable, stack, fragmentation and mask cost. No 2 MiB claim is made.

## Catalogue v2 Stage 2 host model — 29 December 2026

The host-only v2 modeller generates and independently decodes Compact,
Balanced and Performance research images for all five reference packs. The
shared model verifies exact v1 semantics, 5,121 archive round trips, sparse
search metadata, direct extension references, bounded definitions and
deterministic output. No production format or C implementation changed.

Balanced is recommended for Stage 3: Games is 343,684 bytes, 11.7% below v1,
with a 343,682-byte calculated required resident payload and a 94,242-byte
largest required section. Compact is smaller but has sequential display
lookup; Performance adds 68,292 Games bytes without measured 68000 benefit.
See [CATALOGUE_V2_STAGE2.md](CATALOGUE_V2_STAGE2.md). Native timing, 2 MiB
qualification and production-format freezing remain outside this checkpoint.

## Catalogue v2 Stage 1 evidence — 29 December 2026

The host-only v1 analyser and focused tests now reproduce the all-pack
catalogue counts, section sizes, CRCs, 5,121 DAT round trips and prior Games
observations. Deterministic JSON/CSV evidence is generated under
`build/catalogue-analysis/stage1/`. See
[CATALOGUE_V2_STAGE1.md](CATALOGUE_V2_STAGE1.md). Production format, writer and
reader code are unchanged. Stage 2 is not started.

## Single-pass alias preparation experiment — 28 December 2026

The optional alias-exception setup now examines each display record once. The
first genuine alias lazily allocates up to eight indexes, subsequent exceptions
use geometric growth bounded by the available alias count, and any optional
allocation failure discards partial data and preserves exhaustive resident
search. Malformed data and cancellation remain errors. Raw-prefix preparation,
normalisation, the catalogue format and resident query loops are unchanged.

Release, profile and debug host suites pass all five packs and the independent
22,243-prefix Games oracle. New synthetic suites cover zero, one, eight, nine,
24 and 70 genuine aliases, including exact capacity, repeated growth, every
record qualifying, cancellation, initial/growth allocation failure, persistent
exhaustion, repeat open/close and exhaustive-result comparison. Profile-mode
Games is at 443,796 requested project bytes peak and 129,656 bytes largest
request, with 320 bookkeeping bytes and zero live blocks. One session retains
32 bytes for Games' alias list versus 16 bytes in the exact-count baseline. The
candidate search executable is link-compatible with the original 68000 and
cross-builds in release, profile and debug modes.

The isolated baseline/candidate controller completed five measured passes per
variant on WinUAE6804. The connected 68000/no-FPU target reported AmigaOS 3.1,
1,047,552 bytes Chip RAM, 8,388,608 bytes Fast RAM and 709,379 EClock ticks per
second. Alias preparation fell from 2,573 ms to 1,297 ms (49.6%), total
preparation from 2,927 ms to 1,653 ms (43.5%) and READY from 6,610 ms to
5,351 ms (19.0%). Blank, Starts-with, Contains and Exact medians changed by
at most 0.7%.

All ten fresh sessions had matching functional checksums and no failed pass.
Alias and READY samples did not overlap between variants, and the paired READY
savings ranged from 1,248 to 1,333 ms. One separate profile pass per variant
measured 438,676/438,692 bytes peak, an unchanged 129,656-byte largest request,
120 bytes bookkeeping, 15 allocations and zero live blocks. The release 68000
candidate executable is 33,560 bytes, 64 bytes smaller than baseline.
Review hardening now releases any partial alias list on late alias-decoder
errors, refuses comparison output when functional checksums differ, and proves
unique campaign ownership immediately before recursive native cleanup.

See [BENCHMARK_OPTIMISATION.md](BENCHMARK_OPTIMISATION.md) for the raw campaign,
repeat command, limitations and projected physical-hardware effect. This
connected accelerated-emulator result is not a physical-hardware confirmation;
the 2 MiB-only baseline and physical rerun remain pending.

## Resident search/browsing milestone — 26 December 2026

`include/search.h` and `src/catalogue/search.c` add resident Starts-with,
Contains and Exact matching, ordered pages/continuations and complete-result
incremental narrowing. A selectable exhaustive path is retained as oracle and
fallback. Raw prefix ranges use the existing v1 directory; display spellings
are searchable only when their normalised bytes differ from the raw title.
There is no format revision, catalogue I/O or query-loop allocation.

The current Games catalogue contains 2,904 groups and 2,161 display records.
Setup reduces these to zero raw-prefix exceptions and four
normalisation-distinct aliases. All 22,243 distinct nonempty raw prefixes are
enumerated in the production C differential test; the historical 22,098 was
an exploratory model. Exact Lotus returns one group, Starts-with Lotus returns
three groups, blank browse returns 2,904 and the four case-only pairs remain
separate.

The independent host oracle checks all five packs and a synthetic
`3DGame` / `The 3D Game` cross-prefix alias. Resource tests remove the
catalogue after open, run 10,000 searches, compare allocation identities under
debug controls, inject setup failures and exercise stale continuations,
backspace, Exact/mode changes and cancellation. Profile-mode Games evidence
peaked at 443,748 requested project bytes, with a 129,656-byte largest
allocation, 320 bookkeeping bytes and zero live blocks. The complete optional
candidate cache is 11,616 bytes for Games; zero/smaller budgets remain correct.

Release, profile and debug host search suites pass with all five packs. Each
mode cross-compiles the reader-only `catalogue_search` and `search_test`
binaries for the original 68000. The registered 68040/no-FPU, OS 3.2 target
ran Games release/profile/debug with a 32,768-byte stack and returned rc 0 for
the full prefix differential and 10,000-search suite. Its CLI also returned
the same first three ordered rows and complete counts as the host for all five
packs: 2,904, 797, 103, 107 and 11. This is expanded-68040 evidence, not
acceptance on a 7 MHz 68000 with 2 MB. An earlier RAM directory was cleared
by an observed target restart; the final binaries were recopied to a fresh
directory and rerun. Native results are recorded under ignored
`build/verification/search-native-results.json`; meaningful 2 MB minimum-memory
query timings remain unmeasured.

### Physical performance baseline for Games

Use WinUAE for day-to-day tests. When real hardware evidence is needed,
follow the [standalone Gotek procedure and three-pass results](BENCHMARKS.md).
The physical 7 MHz A500+ took **21.42 s** to become search-ready from RAM:
(11.58 s to open and validate plus 9.84 s to prepare). The independent raw
read took 0.36 s. Contains took 5.38 s. This expanded machine establishes
our reference for CPU performance when storage is not limiting. The 2 MB
memory target still needs separate testing.

The [Lab 2.0 A500+ report](A500_PERFORMANCE.md) measured 21.517 s READY.
Alias counting and population took 8.642 s combined. The CRC plus partial
index trial did not establish a safe replacement for structural validation.

The [physical A600 Lab 2.1 comparison](BENCHMARKS.md#physical-a600-68040-vs-a500-68000)
measured 1.516 s READY at 35 MHz. Exception preparation and extension
validation lead the optimisation priorities on both CPUs.

### Historical connected and emulator measurements

The following figures predate the standalone reference. Keep them separate
when comparing changes. The same release search engine was then measured on the registered `Amiga500+`
at 68000/no FPU, approximately 7 MHz, AmigaOS 3.1 / Kickstart 40.63, with
2,096,128 bytes Chip and 8,388,608 bytes Fast RAM. The catalogue and isolated
test files used `Workbench:` for that run. `DateStamp`
provided 50 Hz wall time; the one-operation Games run also recorded memory
before/after and compared the complete operation checksum with host output.

| Games operation | Amiga500+ 68000 | Expanded 68040 |
|---|---:|---:|
| Catalogue open | 24.30 s | 20 ms, one tick |
| Uncached session preparation | 19.84 s | below 20 ms |
| Cached session preparation | 19.56 s | below 20 ms |
| Blank browse query | 2.82 s | 0.6 ms/op over 100 |
| Single-character `L` | 120 ms | below 0.2 ms/op over 100 |
| Five incremental uncached queries | 60 ms/query | below 0.04 ms/query |
| Five incremental cached queries | 200 ms/query | 0.04 ms/query |
| Fresh cached/uncached prefix | 40/60 ms | below 0.2 ms/op |
| Exact | 20 ms | below 0.2 ms/op |
| Contains uncached | 13.60 s | 2.6 ms/op |
| Contains cached, primed | below 20 ms | below 0.2 ms/op |
| No result / alias | 20 ms / below 20 ms | below 0.2 ms/op |
| First / second page | 20 ms / 20 ms | below 0.2 ms/op |

The optimized open replaced a measured quadratic extension-reference rescan
with the existing linear record count proof, reducing A500+ Games open from
1,381.46 seconds to a 23.72–24.30 second range. Contains uses one sequential
alias merge instead of a binary display lookup per title, reducing that case
from 21.10 seconds to 10.78–13.60 seconds across the two optimized runs. These
changes preserved host and native checksums.

Original-speed operation checksums matched host output for Games, Demos,
Magazines, GamesBeta and DemosBeta. Smaller-pack one-operation samples were:
Demos open 39.14 s / Contains 3.02 s, Magazines 1.00 s / 320 ms, GamesBeta
960 ms / 360 ms and DemosBeta 340 ms / 40 ms. Demos was a separate cold sample;
do not extrapolate the Games scaling ratio from it.

On the 10 MB A500+, all project allocations appeared in Fast RAM: the final
Games open reduced Fast free by 406,728 bytes, the two search sessions added
16,424 bytes, and Chip RAM was unchanged. Closing both sessions restored the
after-open snapshot; catalogue close did not consume memory and left slightly
more Fast RAM available than the initial sample. This validates original
CPU-speed behaviour but not 2 MB
minimum-memory acceptance or Chip-RAM-only performance. Prefix, Exact, alias
and page operations are within roughly 20–160 ms and likely usable for direct
title browsing; initial open/setup, blank browse and Contains remain visibly
slow and should not be presented as interactive.

The same unchanged release implementation was then validated on the registered
`WinUAE6804` target at `127.0.0.4:6804`. It reported a 68000 without FPU,
AmigaOS 3.1 / Kickstart 40.63, approximately 1 MiB Chip and 8 MiB Fast RAM.
PC: was verified as `C:\Amiga\`, and the 32,768-byte-stack all-pack benchmarks
returned the same checksums as host and physical evidence. Three Games runs had
median internal open/setup/blank/Contains timings of
14.20/12.04/12.46/1.62/6.52 seconds. Substantial measured CPU operations were
consistently about 1.5–2.27 times faster than the earlier connected A500+ run; 50 Hz values
of 0 ticks are only below-resolution observations. Windows report durations
were 55.75, 58.48 and 57.03 seconds (median 57.03 seconds).

The emulated Games open reduced Fast free by 433,040 bytes, sessions added
16,424 bytes, Chip use was unchanged and the first run recovered exactly after
close. Communication, PC: access and background jobs were reliable, apart from
one long-request MCP timeout whose job completed successfully. WinUAE GDB
timing configuration was unavailable, no emulator setting was changed and no
reset was performed. This target is suitable for functional development but is
not an uncalibrated original-speed timing authority, and the 1 MiB Chip/8 MiB
Fast configuration does not qualify a 2 MiB-only machine. Raw reports and the
repeatable procedure are retained under ignored `build/winuae6804/`; physical
evidence remains separate. The bounded reader CLI passed all five packs and
representative Games modes, while the 22,243-prefix exhaustive native run was
deferred to avoid an original-speed multi-hour session.

See [SEARCH.md](SEARCH.md) for the public contract, syntax, ownership,
normalisation and requirements traceability. Profiles, ranking/selection,
personal multi-alias data, networking and UI remain out of scope.

## Parser milestone — 26 December 2026

`src/parser/` implements CSV definitions, original-span filename classification,
streaming Logiqx DAT reading and bounded/idempotent audits. The parser audit CLI
uses cooperative jobs with progress/cancellation. Reviewed vocabulary lives in
`assets/defs/`; production ignores are empty. See [PARSER.md](PARSER.md) for
schemas, ownership, limits and deferred assertions, and
[DEFINITION_MIGRATION.json](DEFINITION_MIGRATION.json) for legacy review records.

## Catalogue/resident-reader milestone

`src/catalogue/` now provides v1 big-endian writer, structural/full verifier and
resident accessors. The reader-only CLI links without parser/XML/CSV/job/GUI
objects. The cooperative build job polls cancellation at archive boundaries,
reports progress, verifies a closed sibling candidate and uses the existing
activation barrier. Temporary files, failed candidates and backup names are
local siblings; the previous valid output survives cancellation.

Independent Python byte decoding covers deterministic all-pack builds and exact
name, size and CRC semantics:

| Pack | Archives | Titles | Prefixes | Catalogue bytes |
|---|---:|---:|---:|---:|
| Games | 3,973 | 2,904 | 269 | 389,260 |
| Demos | 904 | 797 | 174 | 99,620 |
| Magazines | 104 | 103 | 18 | 11,540 |
| GamesBeta | 128 | 107 | 77 | 13,396 |
| DemosBeta | 12 | 11 | 11 | 1,740 |

Host release/profile/debug checks now decode exact deterministic ordering,
raw-key grouping, display data, language/platform/facts and the complete embedded
definition use-set. Contributor qualifiers resolve through Modification
definitions and Memory qualifiers are validated as pool tags. Repaired-integrity
mutations cover prefix membership, extension alignment padding,
embedded NUL, fact domains, definition references, archive lengths and count
overflow. T31 verifies missing/header-only ignore byte equivalence. A resumable
build job tests external UI cancellation and chunked compose/verify work; FILE
adapter faults cover partial reads, failed writes/flush/close, exact-once job
stream close and staged rename rollback. Corrupt-active promotion retains a
verified backup. Debug tests sweep reader/build allocations, persistent
exhaustion and zero budgets and assert NULL/old-state cleanup exactly.
Original-68000 binaries cross-compile.

The faster registered `Amiga` target (68040, no FPU, AmigaOS 3.2, about 2 MB
Chip plus 128 MB Fast) ran the final release catalogue suite from an isolated
`RAM:` directory. Demos, Magazines, GamesBeta and DemosBeta returned zero
failures; Games produced the exact final image and the native reader's full
verification returned zero. Returned release bytes for all five packs are
identical to host output. Final profile and debug DemosBeta suites also returned
zero failures with cancellation and tracked-allocation checks. The Games MCP
run exceeded the tool's request timeout but completed and was separately
verified; no native timing claim is made. This is 68040 evidence, not stock
68000/2 MB acceptance.

The review-hardening build was rerun on that 68040 after the complete fix set.
Release `catalogue_test` returned zero failures for all five packs; returned
catalogues are byte-identical to the host release images. Profile and debug
`DemosBeta` regressions also returned zero failures. A complete Games release
test run (including sync/job/corruption/I/O/recovery checks, not a single pure
build timing) completed between 19:29:29 and 19:29:41 on the Amiga clock (about
12 seconds at one-second timestamp resolution). This is evidence for the
68040/expanded-RAM target only, not a 7 MHz 68000 timing claim.

The follow-up close/recovery/qualifier/padding pass is host-verified in all
three modes and cross-compiled for the original 68000. Native DemosBeta
release/profile runs on the registered 68040 verified exact-once close handling,
seven-byte truncation as a format error, full-length damaged-magic recovery and
a three-step failed-rename/rollback callback sequence. Both runs returned zero
failures. Short-file classification now uses actual `seek`/`tell` length rather
than vbcc `ferror`/`feof` state; genuine I/O failures remain fail-safe.

Run `make parser-test`, `make parser-audit` and `make verify`. The full verifier
passed after the native optional-ignore portability fix. All three modes
cross-compile for original 68000. Existing host suites and checks below still pass.

| Parser checks | Release | Profile | Debug |
|---|---:|---:|---:|
| Host | 249 | 250 | 347 |
| Faster Amiga | 249 | 250 | 347 |
| Failures | 0 | 0 | 0 |

T01–T34 pass in each mode. Additional checks cover malformed CSV/XML, bounds,
semantic errors, allocation-failure sweeps, real job inner-loop cancellation,
custom packs and shuffled CSV rows. T31 compares complete classification
fingerprints and verifies identical catalogue bytes for missing versus
header-only ignore definitions. T27 checks metadata and
explicit hardware constraints, not a completed selector. Appendix A is unchanged.

| Pack | Archives | Raw groups (host) | Review keys | Unresolved occurrences | Native requested peak bytes |
|---|---:|---:|---:|---:|---:|
| Games | 3,973 | 2,904 | 15 | 55 | 138,342 |
| Demos | 904 | 797 | 71 | 119 | 149,094 |
| Magazines | 104 | 103 | 1 | 1 | 137,446 |
| GamesBeta | 128 | 107 | 18 | 32 | 139,878 |
| DemosBeta | 12 | 11 | 8 | 9 | 137,830 |

All 5,121 exact decoded names, sizes and CRCs match an independent XML oracle.
No records were rejected or tokens ignored. Games used both platform corrections.
Unresolved counts exclude conflicts: Games also reports five conflict occurrences
around CrystalHammer version tags. Unknowns, including Files packaging tags,
remain visible for review; fallback display titles are not all human-approved.
UpScope's untagged variant reports one stale correction in addition to the applied
correction for its tagged variant.

Used registered `Amiga` at `192.168.11.100`, reported 68040 without FPU,
OS 3.2 / KS 47.102 / WB 47.5, approximately 2 MB Chip plus 8 MB Fast, with a
32,768-byte stack. Files went only into `RAM:WHDLC-Parser-b6966da-01`.
The first T31 run exposed vbcc's missing-file errno difference; checking native
AmigaDOS missing-object status fixed it. Full host and native suites then passed.
Profile mode audited every pack, with 120 bytes peak bookkeeping and zero live
allocations. Debug cancellation after three records returned 10 and zero live
allocations. Peaks exclude executable, runtime, stack and RAM-disk files.

All 15 returned native CSV reports are byte-identical to host release reports;
returned records independently pass the XML oracle. Local evidence is under
ignored `build/parser-native-results/`, `build/verification/parser-native-results.json`
and `build/verification/results.json`. Native elapsed measurements report zero
CPU ticks at 50 Hz; these cannot establish useful timing or baseline responsiveness.
The original 2 MB 68000 remains untested. The Amiga 500 was not used.

The foundation sections below retain earlier evidence; their native checks are
separate from this parser milestone.

## Current implementation

- `include/memory.h`, `src/core/memory.c`: release/profile/debug allocation API,
  ownership/guards/checkpoints/fault injection and a defensive native size bound.
- `include/log.h`, `src/core/log.c`: structured threshold-filtered optional logging,
  allocation-free dispatch, sink-failure isolation and recursive-write rejection.
- `include/job.h`, `src/core/job.c`: Begin/Step/Cancel/Summary/End, bounded worker
  scheduling, exact-once cleanup, owned terminal diagnostics, optional observers,
  phase/count/overall validation and a final cancellation/activation barrier.
- `src/cli/main.c`: deterministic synthetic demo, plain/interactive/quiet/silent
  rendering and return codes 0/5/10/20. It never reads a DAT or writes a catalogue.
- `src/platform/cli_break.c`: host SIGINT and Amiga Ctrl-C task-signal adapter,
  including vbcc's __regargs __chkabort override for cooperative cleanup.
- `tests/memory_test.c`, `tests/job_test.c`, `tools/verify.py`: shared C suites,
  isolated negatives, simulated GUI, CLI subprocess checks and all-mode builds.
- Contracts and limitations: [MEMORY.md](MEMORY.md), [JOBS.md](JOBS.md).

## Repeatable commands

From `C:/Amiga/Programming/whdload-catalogue`:

```bat
make TARGET=host
make TARGET=host test
make TARGET=host MEMPROFILE=1 test
make TARGET=host MEMDEBUG=1 test
build\host\release\catalogue.exe --demo
build\host\release\catalogue.exe --demo --quiet --cancel-after 3
make TARGET=amiga
make TARGET=amiga MEMDEBUG=1 amiga-test
make TARGET=amiga MEMPROFILE=1 amiga-test
make verify
```

The cancel-after example intentionally exits 10. `regression` aliases `verify`.
Outputs are isolated under ignored `build/<platform>/<mode>/`. `amiga-test`
compiles; it does not run remotely. `verify` requires no hardware and writes
build logs and results to `build/verification/results.json`. Native tool replies
are separately saved locally as `build/verification/native-results.json`.
No binary bundle target exists. The parser audit CLI is documented in PARSER.md.

## Host and cross-compilation evidence

GCC 15.1.0 / GNU Make 4.4.1 Windows32 / Python 3.13; vbcc at `C:/VBCC`.
Host flags: C99, `-O2 -Wall -Wextra -Werror -pedantic`.
Amiga flags: `+aos68k -c99 -cpu=68000 -O2 -DWHDF_PLATFORM_AMIGA=1`, linked
with `-lamiga -lauto`. No FPU instructions are requested. All objects remain
isolated by memory mode. The Amiga runtime and ABI compile checks pass.

| Suite | Release | Profile | Debug |
|---|---:|---:|---:|
| Host memory checks | 733 | 752 | 12,384 |
| Host logging/job checks | 6,358 | 6,359 | 6,488 |
| Failures | 0 | 0 | 0 |

All three host modes also pass 13 CLI process scenarios, covering plain and
interactive output, quiet/silent policies, warning/error/cancel return codes and
invalid arguments. Eight isolated debug allocator negatives return expected
status 20 and their required detector messages. Both C suites, CLI and benchmarks
cross-compile for the original 68000; executable HUNK headers are verified.

Lifecycle tests cover every synthetic unit's cancellation boundary, cancellation
just before activation, late cancellation inside successful activation, failure
with concurrent cancellation, aborted End, terminal immutability, bounded/zero
budgets, re-entry rejection, exact-once cleanup and every fixture allocation
failure. Successful observer configurations produce the same independently
expected bytes. Failures retain the old active byte image and release only
candidate resources. A simulated GUI coalesces paints and handles close/cancel
between Step calls. Progress tests include unknown/empty totals, phase changes,
regressions, early 100%, copied text boundaries and ULONG_MAX arithmetic.

Raw-allocation source checks, fixture hashes, mixed-mode rejection and release
tracking elision still pass. Host nm/disassembly and Amiga linker-map evidence
live under the corresponding release build directory. Memory benchmarks remain
coarse host CPU-time samples, not an Amiga speed claim. No generated evidence is
tracked. See the JSON output for the latest samples rather than treating prior
medians as performance requirements.

## Native target execution

Used registered `Amiga` at `192.168.11.100`, reported 68040 without FPU,
AmigaOS 3.2 / Kickstart 47.102 / Workbench 47.5 / Exec 47.8. Reported installed
memory: about 2 MB Chip + 8 MB Fast. Before guarded execution, free memory was
about 7.6 MB with largest Fast block 5,444,264 bytes. Commands requested a
32,768-byte stack. New executables were copied only to the isolated RAM directory
`RAM:WHDLC-Jobs-Guarded-02`; no installed program or existing file was replaced.

| Guarded native suite | Release | Profile | Debug |
|---|---:|---:|---:|
| Memory checks | 733 | 752 | 12,348 |
| Logging/job checks | 6,358 | 6,359 | 6,488 |
| Failures | 0 | 0 | 0 |

The debug memory count differs from host because size-based budget tests use
native pointer/structure sizes. All eight native negative cases returned 20
with the expected diagnostic. Native CLI plain/interactive/quiet/silent success,
warning (5), quiet error (20) and early/mid/late cancellation (10) were exercised.
The native task-break path was injected by the job suite. No mouse/keyboard
automation was used. Native tests reported maximum measured Step CPU ticks of
zero at 50 ticks/sec; the 20 ms timer resolution cannot establish actual latency
or responsiveness on a stock 68000. Reported target properties do not establish
whether it represents the required real/emulated baseline configuration.

An earlier unguarded release allocator run coincided with a target restart and
lost its RAM log/job. The cause is unconfirmed; it was not marked passed. Review
found that near-address-space requests could reach the runtime directly. A
conservative native per-allocation runtime bound (LONG_MAX/2, about 1 GiB minus
one; own prefixes deducted) now prevents that path. Host limits are unchanged.
The guarded suites above and CLI runs completed without a further restart.
This observation and the defensive change do not prove the original root cause.

The A600 was also reachable and reported a 68040/64 MB Fast configuration but
was not used for these executions. The user noted the Amiga 500 may be too slow;
it was not exercised. The connector offered Amigent 1.9.0 while this PC uses
1.8.0; the installed version was left unchanged.

## Boundaries and next step

The catalogue format, bounded writer, resident reader and verified local
activation are now implemented. Search/ranking, profiles, selection, a
Workbench window and network client remain out of scope. Parser audit reports
may remain partial on cancellation. The 2 MB 68000 baseline, expanded 68030
measurements, manual native Ctrl-C, fragmented-memory stress and search/profile
stress remain pending.

Stop before search or ranking.
The original checkout stays
clean on main at `8806a06`; the separate WHDFetch project is untouched. Legacy
material remains available in `afe20e0`; see [DECISIONS.md](DECISIONS.md).
