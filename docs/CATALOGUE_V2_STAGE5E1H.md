# 5E.1H | Comparative qualification

1 January 2027. Branch rewrite/whdfetch, baseline 1b1f054, qualification
harness ef2c6be. Compare the runtime one-map selector, the
[loaded control](CATALOGUE_V2_STAGE5E1G2.md) and the
[refined loaded selector](CATALOGUE_V2_STAGE5E1G3.md) at 17fe336.
All three use the plain validated reader, method 3, lazy winners, index
kind 4 and an 8192-byte per-generation cache ceiling. No shipping change.

## Reproduction

Use a fresh ignored build/e1h. Preserve existing campaigns separately.
The timed inputs came from build/e1g3/refined. All six previously built
guest binaries matched the rebuilds byte for byte. From PowerShell at
the repository root, check each command's exit status.

~~~powershell
$d = 'build/e1h'
New-Item -ItemType Directory $d
Copy-Item build/e1g3/refined/*.cat,build/e1g3/refined/games,build/e1g3/refined/side $d
Copy-Item benchmarks/qualify.run $d/run
make verify
Copy-Item build/verification/results.json $d
$mk = '-f','Makefile','-f','benchmarks/preferences.mk','-f','benchmarks/side.mk'
$packs = (Get-ChildItem $d/*.cat).FullName
foreach ($m in 0,1) {
    make @mk recent TARGET=host MEMDEBUG=$m
    make @mk recent TARGET=amiga MEMPROFILE=$m
    $mode = @('release','debug')[$m]
    make catalogue-v2-reader-test TARGET=host MEMDEBUG=$m
    & build/host/$mode/catalogue_v2_reader_test.exe @packs
}
foreach ($b in 'selector','restore','recent') {
    Copy-Item build/amiga/release/$b $d/$b
    Copy-Item build/amiga/profile/$b $d/m$b
}
make @mk -f benchmarks/qualify.mk pressure TARGET=host MEMDEBUG=1 'PRESSURE_LDFLAGS=-Wl,--stack,65536'
objdump -p build/host/debug/pressure.exe | Select-String SizeOfStack
python tools/qualify.py host
~~~

Only through Amigent targeting WinUAE6804, check live status and the
saved A500+ 7 MHz settings, take a 3600 s turn, issue
`Run >NIL: <NIL: Execute PC:Programming/whdload-catalogue/build/e1h/run`.
Wait on the host for complete containing DONE, then give back the turn.
Run python tools/qualify.py guest twice to create and verify SHA256SUMS.

## Host qualification

make verify passed (verify.log, results.json). An initial draft redirected
the allocator in the fixture source and failed the allocation source check
(first.log). The final make rule selects the slot backend only when
compiling the private host debug memory.c object. No exception added.
Both reader tests passed with the five pack arguments, including synthetic
cancellation and debug allocation failures and maximum-block checks.

Each release reference ran 87 queries. Debug ran 89 including failure
and retry. Independently decoded title and display spellings, 24 profiles,
every ordered title and winning variant ordinal, totals and debug reasons
matched the runtime baseline. The loaded arms matched those full traces,
including stale continuation rejection, cancellation and retry. Ordinary
runs additionally compared first archive names and zero-cache demand
selection. Audit row counts include repeated queries.

| Pack | Release rows | Debug rows |
|---|---:|---:|
| Demos | 26198 | 27788 |
| DemosBeta | 374 | 396 |
| Games | 97931 | 103241 |
| GamesBeta | 3843 | 4051 |
| Magazines | 3343 | 3549 |

See host.log and {release,debug}/PACK.v2 under build/e1h. The writer
regenerated the same Games index. Both loaders fell back to scanning
on missing, truncated, damaged, wrong-version or stale data (changed
title fingerprint with recomputed file CRC), and on failure of each of
three index allocations. Debug checked no query allocations, saved-map
cancellation and recovery, and zero live bytes and errors at exit.

Games debug used a Windows executable with a 65536-byte stack reserve
(PE 0x10000). The fixture models non-coalescing holes including tracking
overhead, one request per slot. These are artificial limits on project
allocations. Static backing space and OS costs are outside the model.

| Layout | Available bytes | Index | READY live | Peak |
|---|---:|---|---:|---:|
| whole | 436224 | loaded | 412837 | 419371 |
| split | 436224 | scan | 333009 | 342657 |
| low | 362496 | scan | 333009 | 342657 |

Replacing one 73728-byte hole with nine 8192-byte holes or removing
it denied only the 70252-byte tracked payload request. All three
completed the full refined audit. See debug/Games.v2/{whole,split,low}
and matching .log files. This does not establish actual Exec fragmentation
behaviour or fitness on a 2 MB machine without Fast RAM.

## WinUAE6804 Games

Amigent reported AmigaOS 3.1, 68000 without FPU, 2 MB Chip, 8 MB Fast.
The WinUAE title identified the saved 7 MHz A500+ configuration with
real speed and cycle exact enabled in the file. Live speed unmeasured.
LF script, Stack 65536, host completion marker, no guest polling.
Host-mounted files may be warm. Release order s0 b0 r0 r1 b1 s1,
then one tracked launch per arm. The emulator paused while minimized
during ms. Restoring the window resumed it. Exclude ms timing from
analysis. All nine matched 310 rows, 48 counts and first names and 16
changes per launch. Turn released, emulator running. See results.txt
and twice-checked guest manifest under build/e1h.

| Release arm | Open + session s | Initial s | Index s | READY s | Median READY s |
|---|---|---|---|---|---:|
| Runtime | 15.998 / 16.346 | 5.875 / 7.215 | 25.231 / 27.745 | 47.104 / 51.306 | 49.205 |
| Loaded | 18.537 / 16.342 | 7.198 / 7.221 | 5.625 / 5.611 | 31.359 / 29.175 | 30.267 |
| Refined | 16.336 / 16.503 | 5.377 / 3.184 | 5.792 / 7.862 | 27.505 / 27.550 | 27.528 |

Release minimum / median / maximum in milliseconds, pooled across both
launches. Fresh uses the first 21 queries per launch. Direct returns
from 1, 3, 4 and 6 are rebuilds for controls. Rank covers 2 and 5 both
ways. Other rebuilds include arbitrary edits. Exclude the initial no-op.

| Measure per arm | Runtime | Loaded | Refined |
|---|---|---|---|
| Fresh count (42) | 2.50 / 26.54 / 225.37 | 2.50 / 22.10 / 220.73 | 2.50 / 22.23 / 223.91 |
| Direct return (8) | 6914 / 6931 / 9199 | 6918 / 7011 / 7138 | 8.98 / 11.77 / 17.15 |
| Rank only (8) | 6.71 / 8.72 / 14.72 | 6.72 / 9.44 / 15.29 | 6.74 / 8.43 / 184.53 |
| Other rebuild (14) | 6830 / 6942 / 7198 | 6802 / 6936 / 9085 | 2988 / 3131 / 3329 |

All three tracked launches had 412733 bytes live at READY, largest
request 94242 and zero live bytes and errors after close. Peaks were
418904, 418904 and 419267 bytes respectively. The prior 2186.84 ms
refined lane 4 return took 9.10 ms this time. Tracked refined returns
from lanes 1, 3, 4 and 6 took 190.47, 11.35, 9.10 and 9.99 ms.
The seconds-long return did not recur. A separate release rank-only
switch took 184.53 ms without a bitmap copy. These samples cannot
attribute stalls to copying or scheduling. Separate allocation, copy
and invalidation timers if long returns recur before selector adoption.

## Decision and approval boundary

Recommend the optional local index first. Both pairs saved over 15 s
including validation. Generate after import and final title ordering
to amortize discovery and posting construction across launches. The
extra host open and build and 79816 Games bytes (24.6%) buy a repeatable
saving. Small packs can more than double in size. Keep v2 unchanged
and require explicit opt-in. Seek approval for a versioned local writer
and loader, catalogue and normalisation binding, independent install
verification, atomic replacement, cancellable project I/O and checks,
memory limits and resident fallback. The experimental loader lacks
cancellation and cannot establish completeness from CRC alone. Repeat
parity, damage, pressure, cancellation, slow-storage and READY tests
before deployment. No network or publishing authority.

Retain refined selection as a separate candidate. Both pairs improved
here, but the [previous pairs](CATALOGUE_V2_STAGE5E1G3.md) were mixed.
Require separate approval for private reader access, policy-equivalent
membership, cache ownership, invalidation and fallback before production
selector work. Keep profile data local. Fresh count targets passed.
READY under 10 s, initial evaluation under 2 s and all cached switches
under 100 ms remain unmet. Arbitrary edits still take seconds.

Open remains the largest refined phase. Keep the plain reader given
[earlier variable gains](CATALOGUE_V2_STAGE5E1G1A.md). Revisit validated
offset and prefix reuse with longer quiet paired runs on the chosen
load path before seeking a separate reader change. No new format.
No physical, cold-media, 68030, native low-memory, stack high-water
or native Ctrl-C qualification. Production remains unchanged.
