# 5E.1F.3 | Selector limits and combined caching

1 January 2027. Baseline ae12265 on rewrite/whdfetch. Measured release
and profile sources 07ed6e2. Separate debug failure experiment 7824f48.
Only the private benchmark and its tools changed. The format, catalogue
writer, resident reader, production browsing and defaults are unchanged.

## Selector contract

* Up to 64 variants use the existing fixed scratch. Larger titles stream
  through three slots of the same array, evaluating resident siblings again
  as needed. Both paths use the same dominance predicate and tie breakers.
  This bounds space, not latency. Worst-case sibling work is quadratic.
  The pre-existing 65,535 image count guard and 16-bit winner encoding
  remain. No allocation or file access is needed on a page.
* Bind each interpreted vocabulary entry by field and exact reviewed
  description. Use this image's references and language bits. Only the
  listed values for languages, chipsets, platforms, variant tags and video
  are supported. PAL and Synthetic PAL are aliases of one meaning.
  A missing entry is normal in a sparse pack. An empty, unknown, duplicate
  or ambiguous entry in these domains disables the experimental selector
  with a diagnostic. Other fields retain raw evidence. This deliberately
  conservative contract requires review for new spellings. V2 has no
  original tokens to authenticate a misleading but recognised description.
  Trust in the definitions used to build the pack remains essential.
* Within equal confidence, compare memory only among equivalent siblings.
  Match the version, language mask and unordered multiset of non-memory
  facts, including occurrence counts, strength and conflict. Exclude RAM,
  LowMem and archive identity. Preserve platform, chipset, media, video,
  edition and all other features. Rank surviving representatives by the
  existing policy. No change to the user-facing preference order is proposed.
* Method 3 owns one membership bitmap and one lazy winner array. Method 5
  prefixes five maps with the same aligned winner array. Both keep a
  same-profile hit intact. A covered change selects a map, clears winners
  and invalidates query state. Main, priority and low share one map.
  English, ECS, PAL and ceiling-off have individual maps. Arbitrary profiles
  replace the bundle with a single bitmap plus lazy winners. Returning
  from one requires rebuilding the bundle. Each generation is budgeted
  separately. Atomic staging can temporarily hold two generations.
  Cancellation keeps the old generation valid. Allocation failure drops
  to demand resolution and the same profile may be retried.

## Checks and reproduction

Ignored evidence is under build/e1f3. Original build/e1f and build/e1f1
campaigns were preserved. Copy the five original *.v2.cat images from
build/e1f1 into a new build/e1f3 before reproducing in a fresh checkout.
Run serially from the repository root in PowerShell.

~~~powershell
python -m unittest tests.test_selector tests.test_preferences tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
make verify
make -f Makefile -f benchmarks/preferences.mk selector TARGET=host
make -f Makefile -f benchmarks/preferences.mk selector TARGET=host MEMDEBUG=1
make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga
make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga MEMPROFILE=1
make -f Makefile -f benchmarks/preferences.mk selector TARGET=amiga MEMDEBUG=1
$writer = 'build/host/release/catalogue_build_v2.exe'
python tools/preference_fixtures.py $writer build/e1f3/synthetic
python tools/preference_fixtures.py $writer build/e1f3/ext2 --selector
python tools/selector_limits.py $writer build/e1f3/edge build/host/release/selector.exe build/host/debug/selector.exe
foreach ($mode in 'release','debug') {
    foreach ($dir in '.','synthetic','ext2','edge') {
        python tools/preference_verify.py --combined build/e1f3/$dir --host build/host/$mode/selector.exe
    }
}
python tools/selector_guest.py build/e1f3/pairs --combined
python tools/selector_guest.py build/e1f3/retry --retry
~~~

36 focused tests and make verify passed. See check.log, verify.log and
final.log. Release and debug passed 858 comparisons (11 images × 13
configurations × 3 page sizes × 2 builds). The five real packs were Games,
GamesBeta, Demos, DemosBeta and Magazines. Three forward/reverse synthetic
pairs include groups of 63, 64, 65 and 97, reordered facts, repeated records,
coalesced occurrences, a distinct NoIntro feature, swapped language IDs
and absent explicit English. Both builds rejected renamed, ambiguous and
empty descriptions. The parser coalesced duplicate NTSC tokens in the first
fixture attempt. The final edge fixture covers both that encoding and a
separate duplicated record with corrected image CRC. Earlier lim1, lim2
and limits directories are development iterations.

The independent decoder checked complete ordered pages and archive ordinals,
reasons in debug, page sizes 1/10/20, stale continuation rejection,
cancellation, injected failure, retry and zero budgets. Debug traps post-open
reads and tracks allocations. The native verifier additionally pins the first
two Games hits as title/archive 1/1 (1000Miglia_v1.2.lha) and 22/28
(7Colors_v1.1_0956.lha) to catch the earlier vbcc -O2 pointer regression.

## Native protocol

WinUAE6804 was paused. Resumed the existing emulator without reset.
Amigent reported 68000, no FPU, AmigaOS 3.1, 2,096,128 bytes Chip and
8,388,608 bytes Fast. The configuration title identified a 7 MHz A500+
with 2 MiB Chip and 8 MiB Fast. These are emulation results. Simulated
profiles do not change physical memory. No hardware timings or constrained
machine qualification. The debug build emitted vbcc warnings about unused
parameter casts and missing returns after abort in the existing I/O traps.

Take a turn on WinUAE6804 and use Amigent jobs to Execute each staged run
under PC:Programming/whdload-catalogue/build/e1f3 in order. Wait for each
host done file before the next job and release the turn afterwards.
LF scripts set Stack 65536. The shared index ceiling was 81,920 bytes,
index payload 79,816 bytes, page storage 80 bytes and generation ceiling
8,192 bytes. Raw EClock ticks, binaries, scripts, pack copies, verified
results and SHA256SUMS are in the campaign directories.

~~~powershell
python tools/preference_verify.py --combined build/e1f3/pairs
python tools/selector_summary.py build/e1f3/pairs
python tools/preference_verify.py --retry build/e1f3/retry
~~~

## Results and recommendation

All 15 paired-campaign outputs matched the independent oracle, including
the vbcc regression checks. Discard one labelled warm-up. Alternate order
across six independent release pairs. Keep every outlier. Two separate
memory-profile launches supply allocation figures. EClock was 709,379 Hz.
Medians below are milliseconds, with selected minima and maxima in
parentheses. See summary.txt for full ranges and indexed Tukey outliers
and pairs/summary.tsv for per-metric samples and ranges.

| Games measure | One map + lazy | Five maps + lazy |
|---|---:|---:|
| Open | 16,211 | 16,179 |
| Initial evaluation | 6,898 (6,884–7,048) | 8,259 (7,200–10,233) |
| Index preparation | 26,448 | 25,169 |
| READY | 50,194 (48,195–50,218) | 50,550 (48,079–51,508) |
| Fresh counts, 96 per method | 40.60 (2.50–239.51) | 39.84 (2.50–352.69) |
| First L count / page / winners | 50.72 / 1.41 / 63.10 | 53.56 / 1.41 / 61.55 |
| Repeated L count / page / winners | 0.51 / 1.41 / 1.38 | 0.51 / 1.86 / 1.38 |
| First / repeated L through redirected flush | 225.72 / 113.74 | 226.52 / 113.50 |
| Already active | 0.35 | 0.39 |
| English | 6,701 | 7.66 |
| Priority | 8.95 | 7.46 |
| ECS | 6,938 | 8.34 |
| PAL | 6,813 | 7.67 |
| Low memory preference | 7.16 | 8.91 |
| Ceiling off | 6,888 | 7.67 |
| Uncovered 1 MiB / 2 MiB / expanded | 6,785 / 6,807 / 6,876 | 6,831 / 6,791 / 6,804 |
| Selector generation in bytes | 6,171 | 7,623 |
| Tracked live at READY / final peak in bytes | 412,733 / 418,904 | 414,185 / 420,356 |
| Live bytes / errors after close | 0 / 0 | 0 / 0 |

Switch times cover change alone. After the same-profile hit, Ishar3 winner
lookup took 0.21 ms for either cache. After switching to English it took
7.28 / 7.55 ms with the new winner, separate from the map switch.
The first L is q0 and the immediate repeat is q31. The intervening q30
already has warm winners. Fresh counts use q0–q15 only. Both tracked runs
used 21 allocations by READY and a largest request of 94,242 bytes.
The tracked heap excludes stack, static scratch and executable size.

Retain one bitmap plus lazy winners as the experimental baseline. Five
maps cost another 1,452 bytes and increased initial evaluation in all
six pairs (median paired increase 1.29 s). READY favoured each method
three times. Five maps are attractive for frequent switches among those
specific profiles. Every covered transition including returns took under
15 ms, meeting the 100 ms goal. Arbitrary changes still took seconds.
Both missed 10 s READY and 2 s evaluation. Both met the typical 50 ms
count target. Five maps exceeded 250 ms on one fresh count. The outlier
does not establish a causal slowdown. Profile open, file access and
validation next, before choosing a production cache or changing the format.

## Failure and cleanup

One separate native debug launch per method forced allocation failure
when leaving main for the 1 MiB lane. The failed change took 6.37 / 1.64 ms
(one / five). The demand page still returned title 1286, archive 1763,
Ishar3_v1.5_Fr_2664.lha. Retry on that same lane rebuilt 2,794 members
in 7.11 / 7.15 s. Returning to main cost 7.14 / 8.51 s. Both passed
oracle verification with zero live bytes and errors at close. These are
single debug observations, not paired release estimates. Debug host
comparisons passed again after the retry hook (debug-final.log and
binding.log). The Amigent turn was released and the original paused
emulator state restored. No physical machine, push or external publication.
