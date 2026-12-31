# Stage 5D | Resident browser qualification

## Decision

For interactive v2 use `--v2 --cache-policy page --cache 80`. V1 remains
the default. All formats still work with zero optional result storage.
The page reduces the cost of fetching the first Contains results and uses
5,728 fewer payload bytes than a complete Games list. A complete list can
help repeated deep searches. The experiment does not establish a general
winner for output speed.

## Physical A600 results

Connected Workbench, AmigaOS 3.2, 68040/FPU, EClock 709,379 Hz, 65,536
bytes of process stack verified from bounds. All times here are milliseconds.
Each row uses six release samples. For each pack, alternate v1 / v2 off /
v2 page / v2 packed with the reverse order. The three comparisons share
a v1 control. Exclude a separate warmup and tracked run per configuration.
All 64 transcripts matched the tested host executable byte for byte.

READY starts immediately before controlled open and ends after session
setup. First flush includes the blank query, index page, formatting, decoding
and redirected output. Decode is the sum of 20 instrumented display calls.
The client defers timing log formatting until after the command. These are
in-process measurements. Neither OS process launch nor physical screen
rendering is captured on Amiga. The host runner measures external elapsed
time for the entire scripted process, including exit.

| Pack and policy | READY | First flush | Blank count | Decode | Next blank indices | Close |
|---|---:|---:|---:|---:|---:|---:|
| Demos v1 | 1606.442 | 1672.416 | 30.964 | 2.780 | 1.577 | 0.499 |
| Demos v2 off | 324.371 | 336.703 | 0.090 | 1.696 | 0.090 | 0.400 |
| Demos v2 page | 323.916 | 339.873 | 0.090 | 1.696 | 0.089 | 0.420 |
| Demos v2 packed | 325.688 | 339.166 | 0.092 | 1.694 | 0.089 | 0.414 |
| Games v1 | 1694.235 | 1817.991 | 110.623 | 3.093 | 1.641 | 0.570 |
| Games v2 off | 1223.195 | 1234.422 | 0.091 | 1.761 | 0.090 | 0.412 |
| Games v2 page | 1226.322 | 1237.481 | 0.090 | 1.752 | 0.089 | 0.426 |
| Games v2 packed | 1228.337 | 1240.570 | 0.092 | 1.752 | 0.090 | 0.435 |

Games uses L, Lo, Lot, Lotu and Lotus. Demos uses five successive edits
ending in 1001 Stolen Ideas. Typing sums the five query calls within each
session before taking the median. Through flush sums the five direct edit
intervals. Worst is the median of each session's slowest of those edits.
Backspace, clear, Exact and miss include output. Inspect sums archive-name
decoding for the exact hit.

| Pack and policy | Typing | Through flush | Worst | Backspace | Clear | Exact | Miss | Inspect |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Demos v1 | 3.323 | 15.335 | 3.769 | 2.525 | 68.430 | 2.730 | 1.632 | 0.182 |
| Demos v2 off | 5.924 | 19.774 | 4.467 | 3.487 | 10.936 | 17.116 | 2.169 | 0.155 |
| Demos v2 page | 2.304 | 11.504 | 3.584 | 2.556 | 23.654 | 2.775 | 2.171 | 0.157 |
| Demos v2 packed | 2.368 | 37.742 | 29.313 | 2.625 | 39.174 | 2.740 | 2.159 | 0.157 |
| Games v1 | 11.518 | 66.914 | 28.109 | 5.651 | 124.531 | 4.329 | 2.174 | 0.321 |
| Games v2 off | 19.908 | 75.475 | 30.377 | 7.211 | 9.867 | 6.349 | 2.846 | 0.280 |
| Games v2 page | 14.902 | 65.405 | 28.522 | 5.001 | 19.354 | 4.372 | 2.868 | 0.279 |
| Games v2 packed | 16.791 | 64.666 | 37.629 | 4.789 | 11.089 | 4.065 | 2.854 | 0.282 |

Games Lo took 2.793 ms with page storage and 5.898 ms packed. The 113
L hits exceeded the window, so the page strategy used a fresh prefix lookup.
For Lot, packed narrowed 24 hits in 1.405 ms while the page strategy used
2.425 ms. Once five hits remained, both narrowed. Lotu and Lotus took
0.438 and 0.344 ms with page storage. No new threshold was introduced.
V1 still has lower Games typing query cost. The 64.666 versus 65.405 ms
packed/page typing difference through flush is small relative to output
variance. Keep both strategies available.

| Pack and policy | Contains count | Contains indices | Contains through flush |
|---|---:|---:|---:|
| Demos v1 | 88.835 | 0.193 | 90.574 |
| Demos v2 off | 69.164 | 0.217 | 70.689 |
| Demos v2 page | 68.598 | 0.076 | 69.990 |
| Demos v2 packed | 68.819 | 0.076 | 70.212 |
| Games v1 | 359.154 | 192.602 | 562.371 |
| Games v2 off | 267.097 | 142.117 | 412.825 |
| Games v2 page | 267.565 | 0.082 | 279.062 |
| Games v2 packed | 267.148 | 0.083 | 271.701 |

Contains still scans all spellings to count. The direct edit intervals
include output and cannot be reconstructed by adding medians. Workbench
output stalls are included. Ranges below show minimum to maximum, with
no slow samples removed.

| Configuration | READY | First flush | Typing through flush | Contains through flush |
|---|---:|---:|---:|---:|
| Demos v1 | 1584.16–2500.30 | 1631.47–2574.03 | 14.17–155.18 | 90.01–128.82 |
| Demos v2 off | 323.35–325.19 | 335.76–362.11 | 19.09–46.36 | 70.35–107.99 |
| Demos v2 page | 323.10–329.54 | 335.37–437.66 | 10.42–70.86 | 69.47–71.18 |
| Demos v2 packed | 322.49–349.56 | 334.45–362.71 | 10.86–170.59 | 69.46–76.38 |
| Games v1 | 1693.51–1903.31 | 1817.20–2027.02 | 51.99–97.95 | 554.09–637.14 |
| Games v2 off | 1222.26–1224.31 | 1233.96–1245.88 | 60.73–165.16 | 411.45–450.60 |
| Games v2 page | 1223.23–1228.04 | 1234.27–1239.17 | 54.44–82.03 | 269.66–389.13 |
| Games v2 packed | 1224.72–1264.50 | 1235.77–1275.58 | 46.70–167.16 | 269.44–342.34 |

## Profile builds

Initial resident snapshot in bytes. Peak counts project heap only. The
optional payload is included in live bytes. The tracked profile switches
to the other pack and back before exit. All eight runs released every block.

| Pack and policy | Payload | Live | Peak | Largest request | Blocks |
|---|---:|---:|---:|---:|---:|
| Demos v1 | 0 | 110360 | 110360 | 28828 | 13 |
| Demos v2 off | 0 | 81712 | 81712 | 24332 | 12 |
| Demos v2 page | 80 | 81792 | 81792 | 24332 | 13 |
| Demos v2 packed | 1594 | 83306 | 83306 | 24332 | 13 |
| Games v1 | 0 | 427076 | 427076 | 129656 | 14 |
| Games v2 off | 0 | 326638 | 330879 | 94242 | 12 |
| Games v2 page | 80 | 326718 | 330879 | 94242 | 13 |
| Games v2 packed | 5808 | 332446 | 332446 | 94242 | 13 |

For Games with a page, the first resident snapshot reported Chip
2,056,712 free / 2,056,400 largest and Fast 48,570,880 / 48,423,008.
Full per-phase samples are in the native summary. Unloading before opening
a new pack kept the overall peak at the Games high-water mark even with
Demos loaded first. These numbers exclude runtime, stack and system storage.

## Switching and traversal

An ABBA run used three round trips per process and six samples per
direction for each backend. Durations include old-session cleanup, open
and the first output flush. Both backends also traversed 2,904 Games and
797 Demos rows through the last page. Both complete transcripts and all
switches matched host output.

| Switch | V1 median (range) | V2 page median (range) |
|---|---:|---:|
| Games to Demos | 1681.131 (1629.111–1998.896) | 349.150 (334.968–669.889) |
| Demos to Games | 1895.069 (1821.245–2307.128) | 1268.228 (1236.184–1817.979) |

## Reproduction

The ignored campaign is `build/s5d-run/`. The baseline was 9fecd73
plus partially completed uncommitted Stage 5D work. Existing Stage 5C
campaigns and reports are separate. No catalogue writer changed. The pinned
manifest still has SHA-256
`9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa`.
Offline Amiga writer parity remains prior evidence. This campaign ran the
readers against PC-built inputs.

```bat
make verify
make TARGET=host search-test search-v2-test browse-test
python -m unittest tests.test_search_benchmark_summary
make TARGET=amiga amiga-search-v2 browse-test
make TARGET=amiga MEMPROFILE=1 browse-test
python tools/browse_benchmark.py --client build/host/release/catalogue_browse.exe --v1 build/s5d-run/up/Games.v1.cat --v2 build/s5d-run/up/Games.v2.cat --pack Games --titles 2904 --condition page --output build/replay-new.jsonl
python tools/summarize_browse_benchmark.py build/replay-new.jsonl
python tools/browse_native.py build/s5d-run
python tools/browse_native.py build/s5d-run --extra
```

For a fresh campaign, supply the ten matching Pack.v1.cat and Pack.v2.cat
files. Stage once using a unique unused local and Amiga directory.

```bat
python tools/browse_native.py build/new-run --stage Workbench:WHDBench/new-run --inputs build/s5d-run/up
```

Follow the connected A600 rules in the assignment. Take the turn, check
identity, storage and jobs, create the private target, copy up/ in binary
and verify each readback. Execute run5, extra and compact as separate jobs
using the fully qualified paths. Check completion before starting the next.
Each script sets Stack 65536 and its own working directory. The output
files append, so never repeat a script in place. Retrieve log, raw, out,
swout, sw0 through sw3, pages1, pages2 and checks. Release the turn.
Use the two native analysis commands above with the new local directory.
Check the five compact test counts and failure totals independently.

Original campaign readbacks are in readbacks.json, paired EClock data in
raw, client output in out, min/median/max arrays in summary.json and the
separate switch samples in switches.json. Keys ending 0/1/2/3 mean v1,
v2 disabled, page and packed respectively. One profile per configuration
is separate from release timing. The 68000 release and profile browser
SHA-256 values were respectively
`937833aa2d73b9dd09ad583d2e7a9389399c64d35312122ef38cc9572b36761e` and
`3dda06c0c179a431f96a0e693572fdb1de98551846e275454fce307c4664c717`.

## Verification boundaries

WinUAE (68020, OS 3.1) replayed the v2 Games page script and matched
the A600 smoke transcript. Host tests cover all five packs, independent
display/variant checks, 1/10/20 rows, bad switches, retry, invalid lines,
EOF, failed allocations, sparse cancellation, concurrent read-only inputs
and no leftover scratch directories. Each mode retains 13,130 paired
search comparisons plus 175 synthetic cases. A separate host policy probe
checked 0, 65,536 and 65,537 title counts without creating huge images.
Original-speed 68000 execution, 2 MiB, fragmentation and minimum safe
stack remain Stage 5E work.

## Campaign close

The Games and Demos v1 and v2 inputs matched the final Stage 5C campaign
byte for byte. All 31 deployed files were read back and compared. Host
release, profile and debug passed make verify including the browser, 19
reporting tests, release symbol checks and three original-68000 cross-builds.
The six host benchmark conditions completed six pairs each.

On the physical A600 in `Workbench:WHDBench/d5-1231-1901`, job 4 reported
return code 20 because the fixture expected fputc to return the character
even though the byte read back correctly. The failed log is preserved as
`checks`. Amigent continued to label the job running with no corresponding
test process. It was left untouched. With a counted write and readback, job
6 passed 107 compact comparisons on each pack, 535 total (`checks7`).
The final test-only refinement explicitly copies the parent path because
vbcc printed the entire source basename for a zero-precision string. Job
7 verified that change with a long DemosBeta filename, 107 further
comparisons (`checks8`). The engine and browser did not change between
these tests. The turn was released with zero deliberate or unexpected
restarts.
