# Catalogue v2 Stage 5C resident title search

Stage 5C adds an opt-in reader-only search surface for format-v2 catalogues.
It does not change v1, defaults, writer bytes, parsing, ranking, filtering,
selection, UI or network/application integration.

## Public and CLI contracts

`include/search_v2.h` mirrors the v1 mode, option, continuation and row
conventions:

- blank ordered browse;
- Starts-with, Contains and Exact;
- literal length-delimited bytes, no C-string trimming;
- optional candidate cache and explicit AUTO/exhaustive selection;
- bounded session state borrowed from one validated v2 catalogue;
- cooperative cancellation, interleaved sessions and cleared close handles;
- generation/guard-bound continuation with reset and forward paging.

Query and page operations do not allocate, perform I/O, validate the whole
image, decode archive metadata or expand variants. Session open allocates one
mandatory session object and, only when the explicit budget permits, one title
index array. Optional allocation failure remains correct through exhaustive
resident scan.

`catalogue_search_v2` preserves the existing plain/trailing-star,
surrounding-star, leading-equals, escape and literal `--mode` grammar. It
prints title indices and resolved display text, and links only reader/search
objects. The v1 command and signatures are unchanged.

## Algorithm

The correctness path walks each validated resident v2 title in directory order.
It checks raw text and only kind-3 distinct display literals, then deduplicates
the title.

AUTO narrows Starts-with and Exact through the stored prefix directory. V2
prefix values refer to title-section byte boundaries, so they are converted
with checked binary search to title ordinals rather than treated as v1
ordinals. Section-10 kind-1 and kind-2 exceptions supply raw-prefix corrections
and genuine aliases; the raw and exception streams are merged by title index and
duplicates are suppressed. Actual normalised bytes are confirmed before a
candidate is emitted.

Contains remains a bounded resident exhaustive scan. No extension, fact,
variant, archive or definition is traversed by title search. No normalised
catalogue copy or permanent index was added. Starts-with/Contains append
narrowing uses a candidate list only when its prior coverage is complete;
backspace, replacement, mode switches and Exact extensions recompute.

Normalisation folds ASCII `a-z` only, ignores exactly space, hyphen-minus and
apostrophe, and preserves digits, plus, ampersand, punctuation and high bytes.

## Host verification

Release, profile and debug host suites pass:

- 12,670 paired v1/v2 comparisons over all five packs;
- 9,068 Games comparisons, including every title in all three modes;
- all distinct genuine alternate spellings;
- every retained distinct raw and relaxed prefix with exception coverage;
- Games' 22,243 raw-prefix corpus remains reconciled by the existing oracle;
- 255/256/257-byte input, high bytes, embedded NUL, separator-only input;
- `Lotus`, `IK+`, `IK`, `4th&Inches`, `StripPoker2` and `Maniac Mansion`;
- deterministic random seed `5c31a7ed`;
- capacities 1, 10 and 20, final/beyond-end pages and stale/corrupt tokens;
- incremental typing/backspace, mode switch, restart and interleaved sessions;
- mandatory and optional allocation failure, cache-disabled fallback and
  maximum request checks;
- source removal after open, 10,000 query-loop allocation checks and
  cancellation recovery.

All five paired catalogues preserve ordered identity, count and display digest.
There were no discrepancies. The synthetic corpus covers raw/display
exceptions outside a prefix range and duplicate raw/alias hits.

## A600 qualification

The final 68000 release CLI was 33,904 bytes, SHA-256
`19a4fe0979afa0c9e55b9dee0503ac2b820230c75c6ef6af0a529ffdbcf9c862`; the
compact/all-purpose test was 66,132 bytes, SHA-256
`9b847b0ff485df3f5ee752930e6ee73bc50bb80683ad42eb4586f2d87da26150`.

The compact physical runner completed 15 paired AUTO/exhaustive/CLI queries,
guards, pages, interleaving, incremental edits, no-cache fallback and
cancellation on each pack: 75 paired native cases total, all with zero
failures. The full 12,670-case corpus remains host-only by design after one
over-broad native run proved impractical and was cleanly stopped by a
controlled restart.

## READY and first result

Work with the final reviewed benchmark produced:

| Pack | medium / cache | READY v1 ms | READY v2 ms | first result v1 ms | first result v2 ms |
|---|---|---:|---:|---:|---:|
| Games | Workbench / 0 | 1,595.979 | 1,352.416 | 1,711.668 | 1,414.715 |
| Games | Workbench / 11,616 | 1,520.192 | 1,302.038 | 1,636.564 | 1,365.991 |
| Games | RAM / 0 | 1,207.839 | 1,035.295 | 1,323.498 | 1,098.480 |
| Demos | Workbench / 0 | 1,544.905 | 343.304 | 1,578.493 | 361.290 |
| Demos | Workbench / 11,616 | 1,542.754 | 343.022 | 1,576.175 | 361.400 |
| Demos | RAM / 0 | 1,505.393 | 274.021 | 1,539.332 | 292.029 |

Thus v2 saves about 15.3% of Games and 77.8% of Demos for no-cache READY,
and 17.4%/77.1% for the first usable page.

## Original four query cases

Games, no cache, Workbench, final six-pair medians:

| Query | hits | v1 query ms | v2 query ms | v2/v1 | interpretation |
|---|---:|---:|---:|---:|---|
| blank | 2,904 | 0.112 | 0.060 | 0.537 | v2 faster |
| Starts `Lotus` | 3 | 0.00140 | 0.00254 | 1.806 | v2 prefix/ordinal mapping costs more |
| Contains `Lotus` | 3 | 0.386 | 0.269 | 0.735 | v2 faster bounded scan |
| Exact `Lotus` | 1 | 0.00139 | 0.00252 | 1.804 | v2 slower on this sub-3 us operation |

Demos has no Lotus hits, but the same no-cache shape holds: blank
0.0301/0.0164 ms, Starts 0.00069/0.00125 ms, Contains
0.0894/0.0681 ms and Exact 0.00071/0.00125 ms (v1/v2).

The 11,616-byte candidate list makes repeated paging and incremental
backtracking cheap and materially helps the first Starts query. It costs
resident title-index storage and is optional. No search default was changed.
For a launch followed by one simple query, zero cache remains adequate; for an
interactive paging/typing session, the explicit 11,616-byte ceiling is the
measured candidate setup to consider after application integration.

## Stage 5C.1 through 5C.4 final qualification

### Reporting and fixture safety

The reviewed test no longer removes either command-line source catalogue. It
creates uniquely named owned copies, opens and removes those copies, and Python
verification compares source hashes before/after with a read-only v2 source.
The staging tool rejects existing destinations and colliding input basenames.

The summariser converts raw 64-bit ticks once into microseconds, labels the
unit explicitly, rejects duplicate/incomplete pairs and impossible tick words,
and validates query mode/text/hits. A zero-hit display has no denominator and
is rendered N/A, never as a fabricated one-row value. Independent fixtures
cover one second, one millisecond, 125 microseconds, low-word rollover,
non-unit operations and invalid denominators. Current commands:

```bat
python -m unittest tests.test_search_benchmark_summary -v
python tools\summarize_search_benchmark.py RAW.jsonl --format query-csv
```

Historical raw query values were microseconds, but several handovers had
presented them as milliseconds. Correct reproductions from the reviewed
six-pair raw report are 0.112 ms v1/0.060 ms original-v2 blank, 0.386/0.269 ms
Contains `Lotus`, and 0.00139/0.00254 ms Starts. Open and READY figures in the
earlier report already used milliseconds and were not rescaled.

### Blank browse and cache selection

Blank query total now reads `title_count` once; a blank page copies consecutive
ordinals and performs no title scan, exception merge or candidate allocation.
A blank candidate list is never considered complete narrowing input. The
original post-blank regression is gone even when cache storage exists.

Budget selection is strict and query/page remain allocation-free:

| Games budget | Selected result storage | Native use |
|---:|---|---|
| 0 | exhaustive | no optional bytes |
| 80 | first 20 32-bit ordinals | low-memory first page |
| 363/400 | one bit per title (363 B) | correct, slower sparse Starts pages |
| 5,808 | all 2,904 16-bit ordinals | preferred complete interactive list |
| 11,616 | still 5,808 actual | caller ceiling, no silent 32-bit use |

The final A600 Games medians were:

| Policy | blank query | Starts Lotus query | Contains Lotus query | Contains first index page |
|---|---:|---:|---:|---:|
| original v2 / 0 B | 60.718 ms | 2.341 ms | 267.825 ms | 143.306 ms |
| final v2 / 0 B | 0.070 ms | 2.575 ms | 295.802 ms | 144.927 ms |
| final v2 / 80 B | 0.070 ms | 2.370 ms | 270.917 ms | 0.076 ms |
| final v2 / 5,808 B | 0.073 ms | 2.373 ms | 270.686 ms | 0.078 ms |

The 80-byte result window is therefore recommended for low memory. The packed
complete list is recommended for typing/paging sessions because later appended
Starts queries narrow stored complete results (for `Lotu` to `Lotus`,
0.401/0.303 ms native in the 5,808 B trial). The 363-byte bitmap was rejected
for sparse paging despite correctness.

### Ordinary open

Prefix keys, boundaries and final title extent are now proved during the
existing title traversal rather than by a second complete title walk. The
release Games/Demos open-phase median changed from 1309.497/351.034 ms to
1279.724/327.806 ms. The prefix phase changed 107.279/30.740 ms to
1.327/0.901 ms; definitions, facts, extensions and archive token checks remain
complete. All repaired-CRC mutation and allocation-failure suites pass.

No normalised title copy, extension index, deferred semantic validation or
trusted-local installation path was added. Contains counting remains about
271–296 ms for Games because exhaustive resident spelling checks remain complete;
no matcher rewrite was retained without a measured native gain.

### Native final evidence

The final physical campaign used Workbench: on the registered 68040/FPU A600,
AmigaOS 3.2, with 65,536 B requested in each job's launching shell. The
compact runner sampled 107 comparisons per pack, 535 native paired cases
total, all with zero failures. The turn was released; no restart, crash,
filesystem damage or new abandoned job occurred. Historical job 57 remained
untouched and had no matching process.

Final no-cache paired medians were:

| Pack | v1/v2 READY ms | v1/v2 first page ms | v1/v2 open ms | v1/v2 prepare ms |
|---|---:|---:|---:|---:|
| Games | 1,562.293 / 1,264.841 | 1,677.018 / 1,266.129 | 1,170.821 / 1,264.636 | 393.474 / 0.142 |
| Demos | 1,599.045 / 322.206 | 1,633.004 / 323.434 | 1,501.046 / 322.001 | 96.779 / 0.145 |

Six-sample final Games v2 c0 READY was 1218.828–1352.648 ms; c80 was
1218.280–1292.593 ms. Demos c0 READY was 321.078–378.272 ms (one isolated
slow sample); c80 was 320.556–323.393 ms. The c5808 Demos/Games timing medians
were 322.076/1322.228 ms READY, so packed storage is justified by paging and
typing, not by open speed.

Profile evidence: Games v2 c0/c80/c5808 peaks were 330,879/330,879/332,422
bytes, largest request 94,242 bytes, 12/13/13 resident blocks and zero
post-close blocks. Optional payload consumption is 0/80/5,808 bytes;
single-high-water changes do not equal consumed bytes. Demos v2 c0 was 81,688
bytes peak, 24,332 largest and zero live after close.

The final release benchmark was
`0e626f9584056653535a4ee06dafb756667c0d51dda674fbf182571ac2e810a6`; open
phase was
`d821b1994882a59cf45950fa23bcd883e9687824074446007c7565ba57f42776`; compact
test was
`e6f1a7cc3405ade6c6195be2bf8a85eb54e9e629bbe496c8b7c4f8129b4305d8`; profile
benchmark was
`d2515b2dba80f1c6c01c38d06d0e624e8d56a69c14aeb28325fcd42f1e75bbf5`.
The reader-only CLI read back as
`a5c583c9e47a3df92eaa58a813c7126558a17161a90d8f071299d7e632386bef`.
Original release comparison remained the reviewed
`4b0ffcb406eb4fd5babae8cd8e7c3b33691f0b589cbc1028fa84274765de74e4`.

## Limits

Original 68000 execution, 2 MiB configurations, stack minimum, fragmentation
and production original-68000 timings remain unproven. The A600 result is an
expanded 68040/FPU result only. The benchmark profile is separate from release
timing. No ranking, compatibility filtering, GUI, download or application
migration was added.

This final v2 implementation is ready for opt-in Stage 5D integration. The
highest-value next step is an interactive cache-policy surface that selects
zero, 80 or the complete packed list explicitly; startup/open, validation and
search correctness are now independently qualified.
