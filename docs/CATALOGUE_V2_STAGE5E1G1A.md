# 5E.1G.1A | Reuse validated title data

1 January 2027. Baseline efb3b31, isolated implementation 97bd17a.
The [previous profile](CATALOGUE_V2_STAGE5E1G1.md) motivated the test.
The production reader, catalogue bytes and defaults remain unchanged.

## What can be done once

Import already resolves the title groups. In builder.c the v2 writer
records the current file position in the offset table and writes a
12-byte header with first variant, raw length, count, display kind and
payload length. It pads the record to an even size. It emits exceptions
when the folded leading pair differs from the significant search pair
or an alias needs its own entry. A second owner table would duplicate
existing data and itself require validation. No new format is warranted.

The private prefix build computes the raw key once per title and reuses
it for both directory and exception checks. The significant key is
still computed separately. The combined build additionally uses each
certified offset to read just raw length and variant count during archive
validation. v2_validate_titles has already checked every offset against
the running cursor, header and payload bounds, padding, nonempty owner
ranges, contiguous first variants and the final total. The image stays
resident and immutable. Therefore exactly one new owner is needed at
each boundary. The variant pass retains the title limit and final totals.
No new allocations, native unaligned loads or per-query work. Combining
validation phases instead could change error precedence and polling.
The independent verifier remains unchanged.

## Reproduction

Use a fresh ignored build/e1g1a and the previous campaigns' inputs.
From the repository root in PowerShell, check each exit code.

~~~powershell
$d = 'build/e1g1a'
New-Item -ItemType Directory $d
Copy-Item build/e1g1/*.cat $d
make verify
$mk = '-f','Makefile','-f','benchmarks/open.mk','-f','benchmarks/preferences.mk','-f','benchmarks/validation.mk'
$packs = (Get-ChildItem $d/*.cat).FullName
foreach ($debug in 0,1) {
    $mode = @('release','debug')[$debug]
    make @mk validation-check TARGET=host MEMDEBUG=$debug
    foreach ($b in 'catalogue_v2_reader_test','reader_fast') {
        & build/host/$mode/$b.exe @packs
    }
    foreach ($p in $packs) {
        foreach ($b in 'plain','prefix','fast') {
            & build/host/$mode/$b.exe $p verify
        }
        foreach ($b in 'search_v2_test','search_fast') {
            & build/host/$mode/$b.exe $p
        }
    }
}
make @mk validation TARGET=amiga
make @mk validation TARGET=amiga MEMPROFILE=1
Copy-Item $d/Games.v2.cat $d/games
Copy-Item benchmarks/validation.run $d/run
foreach ($b in 'plain','prefix','fast','selector','quick') {
    Copy-Item build/amiga/release/$b $d/$b
    Copy-Item build/amiga/profile/$b $d/m$b
}
~~~

Through Amigent on WinUAE6804 run the LF script with
Run >NIL: <NIL: Execute PC:Programming/whdload-catalogue/build/e1g1a/run.
Wait for the host complete file without guest polling. Use
python tools/validation_results.py twice to record and verify SHA256SUMS.
The reference is the [qualified method 3](CATALOGUE_V2_STAGE5E1F3.md)
transcript build/e1f3/pairs/p30. The script sets Stack 65536.
Build logs are build.log and profile.log. The open harness retains a
vbcc warning on the unused context cast.

## Host checks

make verify passed (verify.log). Release and debug passed (release.log,
debug.log). All three links opened each pack twice and passed separate
full verification. Baseline and combined reader suites passed corruption,
short reads, cancellation, resident access, and debug allocation failure
and limits. Offline search passed 13,130 comparisons per reader per mode
across Demos, DemosBeta, Games, GamesBeta and Magazines. Games tracked
open peak was 330,927 bytes on host. The host tests overlapped early guest
opens, a possible source of timing variation.

## WinUAE6804 Games

A500+ 7 MHz configuration, 68000 without FPU, AmigaOS 3.1, 2,096,128
Chip and 8,388,608 Fast bytes. PC: shared drive, EClock 709,379 Hz.
First means fresh process, repeat reopens after close. No cache flush,
physical machine, constrained-memory or cold-media qualification.
All release samples retained. Seconds shown as median (min–max).

| Reader | Processes | First | Repeat |
|---|---:|---:|---:|
| Plain | 4 | 15.895 (13.807–16.173) | 16.077 (15.875–18.064) |
| Prefix only | 2 | 15.823 (15.821–15.824) | 16.570 (15.668–17.471) |
| Combined | 4 | 14.573 (12.448–14.584) | 15.549 (12.431–16.573) |

Plain and combined alternate lead order. Combined won three first opens
and two repeats. Prefix alone is exploratory and overlaps plain. The
difference between medians cannot be attributed entirely to owner lookup.

## Combined method 3 and disposition

Two release pairs, plain first then candidate first, same one-map lazy
workload. Open here includes info and session setup.

| Reader | Open | Evaluation | Index | READY |
|---|---:|---:|---:|---:|
| Plain | 16.129 (16.063–16.196) | 6.956 (6.892–7.021) | 26.256 (25.478–27.033) | 49.341 (48.565–50.117) |
| Combined | 14.579 (14.575–14.583) | 6.907 (6.897–6.916) | 27.168 (27.161–27.175) | 48.653 (48.647–48.659) |

READY shifted by +0.081 and −1.458 seconds. Index timing varied enough
to erase the first pair's open gain. Both release pairs and the tracked
pair matched the reference including 310 ordered rows, 48 queries with
counts and exact names, and 16 profile changes per launch. One separate
tracked launch per reader for each workload showed identical peaks of
330,883 bytes for open and 418,904 for method 3, largest request 94,242,
zero live bytes and errors at close. See summary.txt and SHA256SUMS.
The 900 s turn expired before the unattended script finished. Amigent
confirmed no holder on give. Pause restored. Allow 1,500 s on rerun.

**Reject adoption in this stage.** Prefix reuse alone is inconclusive.
Offset reuse is promising for open but repeat opens and READY did not
consistently improve beyond variation. Keep the plain reader for 5E.1G.2.
Retain the experiment for reproduction only. If 5E.1H shows validation
still dominates after index changes, retest with more alternating pairs
on a quiet host. Require repeatable gains and explicit approval to port
the two local changes to src/catalogue/reader_v2.c before integration.
No new writer, storage or selection policy. READY remains far above 10 s.
