# Stage 5E.1 | Where Games search spends time

## Scope

31 December 2026, baseline 21b94c1. Connected WinUAE6804, AmigaOS
3.1. C:CPU and live sysinfo reported 68000 and no CPU cache. The Amigent
summary still reported 68020. The selected WinUAE file specifies PAL,
68000, real speed, cycle exact and JIT cache size 0. No independent
hardware-speed validation. Live memory was 2 MiB Chip and 8 MiB Fast.
Immediately before the first client the guest reported 2,017,768 Chip
and 6,927,928 Fast bytes free. Files were on the PC: shared volume.
No claim about where individual allocations landed.

All numbers are guest milliseconds at 709,379 EClock ticks/s. The release
client and Games image were copied unchanged from the Chip-only trial.
One process per policy, three repeats per session. Order was page, standalone
diagnostic, packed result list, disabled. These are exploratory measurements,
not alternating paired benchmarks. Redirected output includes formatting
and flush, excluding physical rendering and OS launch. Keep these results
separate from prior Chip-only samples and physical hardware results.

## Production browser medians

All nine Games replays matched the host transcript. Contains Lotus has
three hits. Through flush is a direct interval. Typing sums the five
Starts query calls from L to Lotus within each replay, excluding output.

| Result storage | Count | Page indices | Page output | Through flush | Typing |
|---|---:|---:|---:|---:|---:|
| Disabled | 4845.415 | 2576.456 | 21.254 | 7451.670 | 289.824 |
| Page, 80 B | 4280.221 | 0.729 | 18.915 | 4303.209 | 205.202 |
| Packed, 5808 B | 4145.557 | 0.733 | 19.027 | 4168.605 | 238.621 |

Keep the page recommendation. Either cache avoids the second scan to
recover rows. Neither avoids the count. With the page, the first L
query took a median 119 ms and the last Lotus edit took 3.83 ms.
A fresh Starts Lotus after clearing took 72.19 ms through flush.
Clear took 99.25 ms through flush despite a sub-millisecond blank count.
The output interval includes title decoding and redirected writes.
Timing ranges and executable hashes are in results.txt and manifest.json
under build/s5e-fast1.

## Independent whole-pass diagnostic

The diagnostic compiles the production search source into its own translation
unit to access private functions. No per-record timers, production changes or
new catalogue sections. Separate scans include loop overhead. Medians need
not sum to the full count time. All passes agree on three Lotus hits. The
alternative matcher verifies all 2,904 per-title decisions against the
production matcher, including handling four distinct display aliases.

| Operation | Passes | Median ms |
|---|---:|---:|
| Ordinary uncached Contains count | 3 | 4181.827 |
| Decode all title views to an array | 4 | 1345.658 |
| Existing matcher on those views | 3 | 2883.663 |
| Fold and copy from those views once | 1 | 3312.731 |
| Search pre-folded text with a simple byte comparison | 3 | 667.325 |

The standalone matcher accounts for roughly two thirds of the ordinary count
time. Decoding is also substantial. The alternative changes both data layout
and matching algorithm. It uses 39,223 of 39,235 reserved bytes for spelling
data. It still consults the diagnostic view array for alias flags and checks
against a separate oracle byte per title. A production design must represent
alias boundaries, avoid retaining that array, support cancellation and cope
with allocation failure. The trial is not a 39 KB drop-in cache.

Producing the text from an already open image required an initial 1,282 ms
decode plus 3,313 ms folding. With that setup, even a 667 ms scan is slower
for the first query than the current uncached count. Reuse could pay back
on a second similar scan. Avoid adding this setup to every launch. Next
compare a direct lightweight spelling traversal and table-based folding
against an optional lazily built spelling buffer. Measure both first-use
and repeated costs on aliases, misses, broad and incremental edits.

## Reproduction

Build the host and guest tools in the rewrite checkout.

```bat
make TARGET=amiga search-cost browse-test
make TARGET=host search-cost browse-test
python tools/search_cost.py build/s5e-fast1
```

For a new trial create a fresh directory containing Games.v2.cat and
both Amiga executables. Generate its repeat file using
`python tools/search_cost.py DIRECTORY --write-replay`. Run the following
in that directory through Amigent start, one at a time with output
redirected. Allow the guest to finish before starting the next command.

```text
Stack 65536
catalogue_browse <repeat >pageout --v2 --cache 80 --cache-policy page --timing-file pagetime Games.v2.cat
search_cost >phases Games.v2.cat Lotus
catalogue_browse <repeat >packedout --v2 --cache 5808 --cache-policy packed --timing-file packedtime Games.v2.cat
catalogue_browse <repeat >disabledout --v2 --cache 0 --cache-policy disabled --timing-file disabledtime Games.v2.cat
```

Use the same analysis command with the new directory after retrieving the
files. The diagnostic uses unsigned low-word subtraction for whole passes
shorter than one wrap. Host clock resolution is inadequate for timing
this workload. Host checks covered all five packs with Lotus, L, zzzzzz,
4th and Inches, IK+, MANIAC MANSION, A-A and ABABA. The existing host v2
differential suite and 19 reporting tests also passed.
