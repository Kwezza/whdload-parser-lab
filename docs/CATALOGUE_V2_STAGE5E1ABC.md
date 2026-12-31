# Stage 5E.1A–C | Resident v2 Contains on WinUAE6804

31 December 2026. Starting checkout 1b2f71f. Reviewed the
[production profile](CATALOGUE_V2_STAGE5E1.md) and
[standalone experiments](SEARCH_68000_RESEARCH.md). The CharLab
archive was unavailable in the searched locations. The 68000 routine
is new. No lab code, prepared streams or on-disk changes were used.

## Decision

Keep portable C for v2 AUTO. The six-pair LOTUS count median fell
from 4,317 to 633 ms (6.82×). Even the best integrated results leave
substantial work to reach 200 ms for LOTUS, 100 ms for one character
or routine edits below 50 ms. Keep assembly optional. Preserve v1 as
default, zero optional result bytes and the 80-byte page recommendation.

## Conditions

Amigent addressed only WinUAE6804. OS 3.1, Kickstart 40.63, 2 MiB Chip,
8 MiB Fast. Live sysinfo and C:CPU identified a 68000, no instruction
cache. Initial Avail showed 2,017,768 Chip and 6,870,840 Fast bytes free.
The selected configuration (SHA-256 986da50c5c4d5ffc3c5957d95c57f065512bcb4c6c5f8e61bee7d3316a13ab55)
specified PAL, 68000, real speed, cycle exact and JIT cache size zero.
Actual CPU rate and allocation placement were not independently measured.
Guest stack bounds spanned 65,536 bytes. This is a test setting.

Each campaign used a turn, Stack 65536, shared PC: files in the fresh
ignored build/e1abc directory, local file completion and a final Avail.
No guest polling during timing. Host builds overlapped exploratory runs
and the in-process comparison. Scheduling variation is visible in the
ranges. The final browser pairs ran separately after verification.
All durations below are milliseconds. Browser JSON records high and low
EClock differences, frequency 709379 and operation counts. The paired
diagnostic records unsigned low start/end words for each single call
modulo 2^32 (well below one wrap). Convert ticks once by multiplying
by 1000 and dividing by frequency. Redirected flush includes formatting
and output, excluding physical screen rendering and process launch.

## Implementation and cost

* 1bcf910 introduced the private reader loan. The validation NUL check
  certifies raw contiguity. Each step checks header availability,
  computes an even stride in unsigned long from two u16 lengths and checks
  remaining bytes. Initial host tests exposed the extra two bytes possible
  at the end of a four-byte-aligned section. The final check accepts only
  zero or two remaining bytes, already validated as padding.
* 4fcf559 added a 256-byte read-only ASCII fold table and 256 bytes of
  automatic shift storage. Shifts are in 1..32. One and two bytes use
  direct comparison. Queries over 32, raw spellings over 1,024, packs
  containing ignored raw separators and kind-3 aliases use KMP. This bounds
  repetitive verification and avoids truncating a 256-byte query. Build
  KMP prefixes once per query for aliases, narrowing and fallback. Query
  normalisation and shift preparation are inside the reported count.
  No extra heap, catalogue I/O or persistent index per query or page.
* be8da86 added optional byte-only 68000 matching. C protects short inputs,
  owns bounds, aliases, storage and cancellation every 64 titles. Long
  KMP spellings poll between 1,024-byte chunks. The vbcc call site pushes
  six long arguments and removes 24 bytes. Assembly saves d2–d4/a2–a3
  (20 bytes), uses byte accesses and checks the last legal window.
  Indexes stay below 1,024. DBRA starts at length minus query length
  or query length minus two after checking the branch bounds. No 68020
  instructions or FPU. No changes to random access or display.
* Profiled C with the 80-byte page used 326,722 resident project bytes
  in 13 blocks, 330,883 peak, largest request 94,242. Both resident and
  peak are four bytes above Stage 5D. There were 17 allocations, zero
  failures, and zero live bytes or blocks after close. Release file sizes
  were 60,804 original, 62,260 final C and 62,116 assembly bytes.
  Stack samples do not measure the high-water mark.

## In-process comparisons

One validated Games open, 80-byte page, one warmup pair then six pairs
per row in alternating order. Clear before each measured public query.
Compare counts and first-page ordinals outside timing. Trial 0 selects
the original scan in the new engine. It shares the revised chunked KMP,
reader and diagnostic layout. The preserved binary is timed separately.

| Query | First strategy, median [range] | Second strategy, median [range] |
|---|---|---|
| LOTUS | Full view 4316.99 [4236.07–4793.23] | C 632.78 [628.99–703.94] |
| LO | Direct 1170.35 [1088.33–1240.27] | Horspool 1124.53 [974.92–1149.25] |
| LOT | Horspool 899.43 [819.03–979.16] | Direct 1114.97 [1033.32–3221.46] |
| LOTUS | C 788.12 [701.44–860.65] | Assembly 760.07 [753.21–911.20] |
| L | C 1244.97 [1159.31–1335.11] | Assembly 1247.49 [1099.41–1253.22] |
| LO | C 1162.99 [1085.91–1265.35] | Assembly 1070.28 [982.49–1142.88] |

Crossover evidence supports skipping at three. Two-byte results overlap.
Keep the LOT outlier and compare within rows. The same C strategy varied
between blocks. The diagnostic has no live break hook. Native browser
runs include the existing cancellation hook.

## Redirected browser observations

All three broad replays had byte-identical output, SHA-256
1bd7612a37f4abbb0989806d35b5f6033ee3003822fb56596980f523af553c8e.
The traversal-only build used the shorter LOTUS replay. Single samples
include open/setup under READY and all query work under count.

| Build | READY | LOTUS count | Through flush | Median over 16 fresh terms |
|---|---:|---:|---:|---:|
| Untouched release | 15339.42 | 4385.39 | 4413.28 | 4828.91 |
| Sequential KMP | 13850.05 | 3051.63 | 3075.42 | — |
| Initial portable C | 14919.23 | 707.61 | 733.00 | 793.96 |
| Optional assembly | 16699.54 | 631.82 | 657.04 | 695.56 |

LOTUS indices took 0.73 in each broad replay. Decoding its three rows
took 2.24 / 2.24 / 4.48 respectively. Second-page L indices took
112.09 / 31.46 / 33.34. No reliable open improvement is established.

### Final browser pairs

One warmup pair and six alternating pairs of separate processes. The
14 outputs were identical. Each process started with a fresh session,
then cleared between queries. Median [minimum–maximum], 80-byte page.

| Measurement | Final C | Optional assembly |
|---|---:|---:|
| READY | 16223.77 [16212.45–18313.49] | 16352.48 [14535.71–18496.05] |
| LOTUS count | 690.55 [686.19–844.43] | 633.32 [630.32–790.88] |
| LOTUS through flush | 718.03 [711.69–869.71] | 665.48 [656.50–816.10] |
| L count | 1151.49 [1142.85–1297.71] | 1126.93 [975.10–1132.68] |
| L through flush | 1264.36 [1256.20–1411.08] | 1241.14 [1088.21–1247.90] |
| LO count | 1227.18 [1077.04–3353.26] | 859.69 [855.51–861.81] |
| LO through flush | 1346.00 [1193.05–3472.13] | 977.95 [976.22–978.90] |

Both builds returned median indices in 0.73 for LOTUS and 1.38 for L
and LO. Assembly saved 7.3% through flush for LOTUS and 27.3% for LO,
but only 1.8% for L. The C LO outlier is retained. The in-process
results show smaller gains and a slight L regression. This term-dependent
benefit and limited native coverage favour retaining an explicit opt-in.
Final Avail matched the pre-run snapshot.

### Cache and edit replay on final C

One release process per policy. Capacities differ to exercise page bounds.
Each process returned 1,332 → 144 → 10 → 3 → 3 while typing, then
inspected Lotus archives 2122 and 2123 (Lotus_v1.1_0774.lha and
Lotus_v1.1_CD32.lha), backspaced to LOTU, cleared and entered LOTUS fresh.

| Bytes / rows | L | LO | LOT | LOTU | LOTUS | Back | Clear | Fresh LOTUS | Fresh indices | Fresh through flush |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Disabled 0 / 1 | 1012.88 | 1018.78 | 728.53 | 656.14 | 618.58 | 659.20 | 0.68 | 692.99 | 365.86 | 1075.60 |
| Page 80 / 20 | 1148.46 | 1124.39 | 806.48 | 18.80 | 4.15 | 890.13 | 0.70 | 858.24 | 3.20 | 888.66 |
| Bitmap 363 / 10 | 1215.97 | 2671.13 | 334.20 | 114.49 | 253.38 | 732.49 | 3.35 | 842.51 | 88.46 | 955.70 |
| Packed 5808 / 20 | 1324.11 | 4820.24 | 238.11 | 180.56 | 3.90 | 733.87 | 0.70 | 684.17 | 0.73 | 715.56 |

The 80-byte page became complete after LOT. LOTU and LOTUS through
flush then took 52.33 and 32.90. Early narrowing over 1,332 random
views was costly for complete caches. Timings include guest scheduling
noise. Test rescanning versus narrowing in 5E.1D before adding more
optional storage. This work does not change the narrowing policy.

## Verification

* Host release, profile and debug verification passed, with the existing
  13,130 paired comparisons plus 175 synthetic per mode. The combined
  suites cover switches, visible text, inspection, capacities 1/10/20,
  stale continuations, interleaving and failure cleanup. A separate AUTO
  cancellation check stops after 64 titles then retries, outside the
  existing comparison counter.
* The private boundary test checks odd and even input, final positions,
  all lengths 1–32, high bytes, overlap, a 256-byte needle and cancellation
  across an ignored-separator boundary. Existing API coverage includes
  NUL, 255/256/257, alias and separator-only cases. A 212-byte empty image
  following tests/catalogue_v2_reader_test.c returned zero for all 16 terms
  on host and guest.
* To exercise broad Contains results without repeated full-view rescans
  on each guest page, a separate native assembly replay exported all
  ordinals using packed storage. The independent decoder verified the
  same 16 terms on each pack in both host C and guest assembly. Games
  4,601, Demos 1,056, Magazines 145, GamesBeta 175 and DemosBeta 17
  gave 5,994 ordered ordinals per implementation. DemosBeta also passed
  107 compact v1/v2 guest comparisons. The previous 535-case compact
  guest campaign was not repeated in full. The 80 Contains transcripts
  exercise a different workload and are counted separately.
* The first verify run linked an incomplete parser_test.o with no main.
  A forced rebuild restored the object. Two subsequent verify runs passed,
  including the final test changes. No writer code or database layouts
  changed. Offline writer binaries cross-compiled. This campaign did not
  requalify an Amiga-generated image, physical hardware, Chip-only operation,
  fragmentation or minimum stack.

## Reproduction

From the checkout, use these commands. The compiler is vbcc +aos68k,
-c99 -cpu=68000 -O2, with vasm -m68000 -Fhunk only for trial 3.

    make TARGET=host search-v2-test browse-test search-cost search-pairs
    make TARGET=amiga amiga-search-v2 browse-test search-cost search-pairs
    make TARGET=amiga SEARCH_TRIAL=3 amiga-search-v2 browse-test search-cost search-pairs
    python -m unittest tests.test_search_pairs tests.test_search_benchmark_summary
    make verify

Release executables go under build/amiga/release. SEARCH_TRIAL=N adds
a trialN subdirectory. Select 0 for full views, 1 for sequential KMP, 2
for ordinary C, 3 for 68000, 4 for direct through three bytes and 5 for
Horspool from two. Original walk and portable runs used commits 1bcf910
and 4fcf559 respectively. The original baseline is the untouched br
from build/s5e-fast1. Do not overwrite these directories.

In a fresh shared directory stage Games.v2.cat and the other four v2
packs, ordinary catalogue_browse as pc, trial3 catalogue_browse as asm,
trial3 search_pairs as pairs and trial3 contains_test as ord. Use only
WinUAE6804 through Amigent. Acquire a turn, check jobs, set Stack 65536
in the Execute script, CD to the shared directory and record Avail
before and after. Release the turn on completion.

    pairs >rows Games.v2.cat
    ord >Games.ord Games.v2.cat
    ord >Demos.ord Demos.v2.cat
    ord >GamesBeta.ord GamesBeta.v2.cat
    ord >DemosBeta.ord DemosBeta.v2.cat
    ord >Magazines.ord Magazines.v2.cat
    pc <three >opc0 --v2 --cache 80 --cache-policy page --timing-file tpc0 Games.v2.cat
    asm <three >oasm0 --v2 --cache 80 --cache-policy page --timing-file tasm0 Games.v2.cat

Use LF script files. The file three contains mode contains, query LOTUS,
clear, query L, clear, query LO, quit on separate lines. Repeat the last
two launches with fresh suffixes 1 through 6 and reverse launch order
on odd rounds. For the broad replay use mode contains, then clear and
query for each term in tools/contains_verify.py order, clear, type the
five successive prefixes with query, query LOTU, clear, query L, next,
quit. The edit replay uses mode contains, five successive prefixes,
inspect 1, query LOTU, clear, query LOTUS, quit. Set --page-size,
--cache and --cache-policy from the table. Keep the profile build separate.

    python tools/contains_verify.py DIRECTORY
    python tools/search_pairs.py DIRECTORY

Local build/e1abc contains the original manifest, build flags and logs,
run scripts, .ord files, rows, o* output, t* timing, Avail snapshots and
report.py for exploratory observations. The retained manifest.json
belongs to the earlier s5e-fast1 control. Campaign hashes are in
campaign.json. Key SHA-256 values follow.

| File | SHA-256 |
|---|---|
| Games.v2.cat | 3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301 |
| base | 937833aa2d73b9dd09ad583d2e7a9389399c64d35312122ef38cc9572b36761e |
| walk | b7e5f2ef8ab20df268434f3669078a4d72716232ab467fd12f748565beba1ea5 |
| port | 985345c0eebe92700eb5668eb72b646cc8e775cccff18740fc4374c52718947e |
| pc | 338ebc3d66e3224fbb470a991b10ca34517fc473601d97f74b38a7baba467e88 |
| asm | 8a5afdbf9dae2788492b0395f982a71c64f0ee59afe9062ed786f96c1aa87e70 |
| pairs | 0d0af420331a607667d9a3e6f574ed708e2528d4373b6aa89d34368416748d32 |
| ord | fd0d4630e0cc8575bd82235e578caedc8942cf9ca1cb05cd24f52ed9ab57d157 |
