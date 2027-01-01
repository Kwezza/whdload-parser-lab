# Stage 5E.1E | Resident Contains indexes

1 January 2027 on rewrite/whdfetch. Starting point 9fecdd2.
See [the research estimates](SEARCH_68000_RESEARCH.md),
[5E.1D](CATALOGUE_V2_STAGE5E1D.md) and [browser options](SEARCH.md).

## Recommendation

Keep zero additional bytes by default. For a long Games browsing session
where time after READY matters most, try both with 81,920 index bytes and
an 80-byte page. For a tighter budget, chars with 16,384 index bytes was
the fastest choice here when combining opening with one set of 16 fresh
counts. Normal scanning avoids setup for short visits. A budget is a
ceiling. Pack contents and target structure sizes affect actual selection.

## What changed

acff6c4 added optional one-time preparation on the resident AUTO session.
538cd26 added the combined index and shared the 5E.1C short raw matcher.
The initial character experiment took 7,024 ms for 16 counts with general
verification. The final pass took 2,978 ms. A single comparison is
directional. No change to either catalogue writer, v2 sections or defaults.

* Fold and skip the same bytes as Contains. Process a genuine alias
  separately and suppress duplicate title membership. Character bitmaps
  directly answer one byte. Intersect up to eight maps for longer queries
  and verify each surviving title.
* Discover the alphabet, count distinct titles per pair and fill in title
  order. Use a 16-bit list or word-aligned bitmap according to size.
  The rarest adjacent pair supplies candidates. Two bytes give an exact
  set. Longer queries still check the whole spelling. Combined mode builds
  character maps during the final pair pass. The two-byte lookup can skip
  filtering an earlier complete character result.
* Prepared text reserves two length bytes per title plus the unfiltered
  spelling lengths. Lengths delimit each folded spelling. A source spelling
  over 255 bytes declines this option. All indexes decline packs above
  65,535 titles and unsupported directory offsets fall back to scanning.
* No extra query or page allocations. Charge the session-owned structure,
  directories and payload against a separate ceiling. Discard partial
  allocations on failure or cancellation. Scan normally after a budget
  miss. The session gained a pointer even with no index. The release
  browser grew from 63,392 to 68,612 file bytes.

## Games measurements

Amigent on WinUAE6804 only, 68000 NoCache, 2 MiB Chip plus 8 MiB Fast,
65,536-byte stack, 709,379 Hz EClock, redirected PC: files. The guest
ran unattended between launch and completion. One broad run per build
and strategy, 2,904 titles, 80-byte page, 20 rows. Clear before each
term. Times in ms, rounded independently. READY includes preparation.
Fresh sums the 16 query intervals and excludes page rendering, commands,
clears and inspection. Different sessions show timing variation.

| Build / index | Index bytes | Prepare | READY | L | LO | LOTUS | Worst | Fresh |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 5E.1D | 0 | 0 | 13840 | 1031 | 1232 | 841 | 1314 | 14163 |
| 5E.1E off | 0 | 0 | 13870 | 1025 | 964 | 626 | 1291 | 13308 |
| chars | 14667 | 9961 | 23991 | 7 | 547 | 135 | 813 | 2978 |
| pairs | 65424 | 24722 | 39366 | 1194 | 6 | 38 | 1232 | 4044 |
| text | 42411 | 2651 | 16659 | 773 | 728 | 695 | 1058 | 12289 |
| both | 79816 | 24750 | 40348 | 10 | 8 | 33 | 184 | 467 |

Combined mode met 500 ms on 16/16 terms and 100 ms on 15/16. THE was
slowest. Its READY penalty versus off was 26.48 s and it saved 12.84 s
per set of fresh counts. At that mix, it takes just over two such sets
to recover launch time. Actual edit reuse changes this calculation.
The 210 ms difference between chars and off for READY plus counts is
small enough to treat as a tie. No Chip-only run, physical measurements,
allocation placement claim or final 5E.1F qualification.

## Repeated edits and memory

Run order was 5E.1D, both, both, 5E.1D. Each launch ran three sequences
including clear, next, inspection and two deletions. Six observations
per build share two sessions. Count shows median [minimum to maximum]
in ms. Flush is the median from edit through redirected output, which
includes formatting and I/O. Retain the slow first-letter outlier.

| Edit | 5E.1D count | Both count | 5E.1D flush | Both flush |
|---|---:|---:|---:|---:|
| L | 1218.9 [1135-3217.9] | 7.4 [6.7-12.6] | 1331.4 | 121.3 |
| LO | 1150.1 [969.8-1246.7] | 6.2 [5.8-14.0] | 1268.8 | 124.7 |
| LOT | 809.9 [732.7-960] | 42.3 [37.6-50.2] | 877.2 | 111.6 |
| LOTU | 16.4 [14.1-19.2] | 16.4 [13.2-22.3] | 43.7 | 41.5 |
| LOTUS | 3.5 [3.5-4.3] | 3.5 [3.5-4.3] | 29.7 | 30.7 |
| Back to LOTU | 1.6 [1.6-3.9] | 1.6 [1.6-1.6] | 28.8 | 27.6 |
| Back to LOT | 2.5 [2.5-10.6] | 2.5 [2.5-2.5] | 69.1 | 66.6 |

Median next-page index retrieval dropped from 13.1 to 6.2 ms.
Combined preparation took 27.49 and 27.43 seconds in these sessions.
The separate combined profile peaked at 406,562 requested project bytes
with a largest request of 94,242. Allocation count stayed at 20 from
resident to close, with zero failures and zero live bytes after close.

## Verification and reproduction

361a152 exercises exact and one-byte-short ceilings, cancellation, retry,
debug allocation failures, option validation, fallback and retained cache.
Host release, profile and debug search-v2-test and browse-test passed.
The edited page oracle checks all five packs, three page sizes, four
cache policies and all five index settings. make verify passed. The
68000 release and trial 3 search, browser and cost/pair targets built.

The independent host decoder agreed with all 5,994 ordered ordinals
per index across five packs. The four WinUAE contains_test Games outputs
matched the corresponding host lines including all 4,601 ordinals per
index. Browser output matched 5E.1D byte for byte, including inspection.

Run the following from the project root using a fresh staging directory.

    python -m unittest tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
    python tools/search_indexes.py build/indexrun --stage PC:Programming/whdload-catalogue/build/indexrun

Supply Games.v2.cat, before (5E.1D release), br (5E.1E release) and pr
(5E.1E profile) there. Execute runbroad then runrepeat through Amigent
on WinUAE6804, waiting for each done file. Validate on the host.

    python tools/search_indexes.py build/indexrun
    python tools/search_indexes.py build/indexrun --repeat

Local evidence under ignored build/e1e uses the same broad commands
split between runtrial (earlier experiments and before) and runfinal
(final release and ordinal checks), then runrepeat. SHA256SUMS records
the raw files and executables. Release SHA-256 digests follow.

    7368c349f03e30ab6bd35a737eff9c96a7f04868930b22778ee37f3b21d70dc6  before
    67c99ad47c4e36b553e3665b4625b52c2038a4c103180ba73bc993e51811cb21  br
