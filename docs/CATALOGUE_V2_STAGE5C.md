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

## Limits

Original 68000 execution, 2 MiB configurations, stack minimum, fragmentation
and production original-68000 timings remain unproven. The A600 result is an
expanded 68040/FPU result only. The benchmark profile is separate from release
timing. No ranking, compatibility filtering, GUI, download or application
migration was added.
