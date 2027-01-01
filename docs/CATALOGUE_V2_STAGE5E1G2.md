# 5E.1G.2 | Precomputed Contains index, completed trial

1 January 2027. Baseline 8be79b4, trial e79cf2c, LF rule b819497.
Keep the plain reader and method 3 with one eligibility map, lazy winners
and an 8192-byte cache ceiling. Production and v2 bytes are unchanged.

## Placement and cost

After import, the final grouped title order and display aliases determine
all postings. Running the existing discovery, count and fill passes on the
finished validated catalogue avoids duplicating normalisation in the DAT
parser or indexing groups before their ordinals settle. This trial pays
for an additional host open and a full runtime build once per generation.
It writes a separate file so that installed packs remain readable and
missing indexes cost only a failed open before resident scan fallback.
Embedding it would require a versioned format decision. Profiles can
change independently of the shared index.

WIX revision 1 stores a 20-byte header, 256 symbol codes, six bytes per
entry including the unused cursor and the original aligned maps and
lists. Words are big endian. Only the little-endian host writes. Two
checks bind the exact resident title section and protect the index
including its header. The title value is the uncomplemented CRC32 state.
The loader checks lengths against the 81920-byte budget before allocation,
then directory layout and sparse ordinal bounds before publishing.
The file closes before queries. Rejected loads free partial allocations.
CRC detects accidental corruption. It cannot certify semantic completeness
against deliberately regenerated checksums. Only use trusted local builds.
A production proposal would need independent installation verification,
normalisation version control, cancellable reads and checks, project I/O,
atomic replacement and explicit approval. No format proposal yet.

| Pack | Catalogue bytes | Extra bytes | Host peak bytes for either path | Compared records per launch |
|---|---:|---:|---:|---:|
| Demos | 80144 | 26024 | 111336 | 292 |
| DemosBeta | 1580 | 3538 | 6910 | 107 |
| Games | 325072 | 79816 | 419008 | 374 |
| GamesBeta | 10396 | 9798 | 22430 | 248 |
| Magazines | 8424 | 9262 | 19904 | 221 |

Games adds 24.6%. Small packs can more than double in size. The host
writer launch had the same tracked peak as each reader. Tracking excludes
stdio, stack and the static 1024-byte CRC table on 32-bit targets. The
1 ms host clock cannot reliably resolve these phases. Retain the raw
READY and SIDE lines under build/e1g2/{release,debug}/PACK.v2.
SIDE reports loaded flag, open through payload read including allocation,
then remaining checks, conversion and close. READY splits ordinary open
including session setup, initial evaluation, index and total in ticks.
No estimated 68000 savings.

make verify passed. Both host modes matched runtime rows, counts, names
and membership on valid, absent, truncated, extended, wrong revision,
damaged, stale title fingerprint and invalid directory files. The last
two have recomputed file CRCs. Debug additionally failed each of three
allocations separately. All tracked closes clean. The Games host control
matched the previous guest s0. These are the selector workload queries,
not exhaustive parity or a new guest measurement.

## Reproduce in PowerShell

Use a fresh ignored directory for a rerun. The current build/e1g2 already
contains the prepared guest files. Stop on any failed command.

~~~powershell
make verify
$d = 'build/e1g2'
New-Item -ItemType Directory $d
Copy-Item build/e1g1a/*.cat $d
$mk='-f','Makefile','-f','benchmarks/preferences.mk','-f','benchmarks/side.mk','side'
foreach ($m in 0,1) {
    make @mk TARGET=host MEMDEBUG=$m
    make @mk TARGET=amiga MEMPROFILE=$m
}
foreach ($b in 'selector','restore') {
    Copy-Item build/amiga/release/$b $d/$b
    Copy-Item build/amiga/profile/$b $d/m$b
}
Copy-Item benchmarks/side.run $d/run
python tools/side_trial.py
~~~

## Guest reproduction and initial connection issue

WinUAE started paused. The saved 7 MHz configuration specifies a cycle-exact
68000, 2 MB Chip and 8 MB Fast. Host IPC became unavailable during resume
attempts. The debugger is unconfigured. Amigent status timed out and no
turn was taken. Live settings were initially unconfirmed.
No restart attempted. Check for an open emulator menu and resume first.

Confirm live status and take a 1500 s turn through Amigent explicitly
targeting WinUAE6804. Launch Run >NIL: <NIL: Execute PC:Programming/whdload-catalogue/build/e1g2/run
via amiga_exec. The LF script sets Stack 65536. Wait on host file
build/e1g2/complete only. Give back the turn and preserve the starting emulator state.
Run python tools/side_results.py twice to check results and manifest.
Compare both release pairs and tracked closes, query times, index phase,
ordinary open and total READY. Decide whether the extra storage and
validation justify qualification before moving to 5E.1G.3.

## WinUAE6804 results, 1 January 2027

Amigent reconnected on retry. Live 68000, no FPU, AmigaOS 3.1,
2 MB Chip and 8 MB Fast matched the named 7 MHz configuration.
The emulator was running at retry and was left running. Took a 1500 s
turn, launched the script above, waited on host files only and gave the
turn back after DONE. Amigent confirmed no holder. The checker at
9b66f2e ran twice. All six launches matched the host control including
48 query records each. All three restores reported a successful load.
See build/e1g2/results.txt and SHA256SUMS. Times below are seconds.

| Launch | Open and session | Evaluate | Index | READY | Fresh count median / worst ms |
|---|---:|---:|---:|---:|---:|
| b0 runtime | 15.85 | 5.87 | 25.15 | 46.87 | 34.18 / 220.84 |
| r0 load | 17.49 | 6.02 | 4.76 | 28.27 | 22.63 / 195.65 |
| r1 load | 16.17 | 6.90 | 7.76 | 30.83 | 22.30 / 220.91 |
| b1 runtime | 16.04 | 7.03 | 27.08 | 50.15 | 22.10 / 220.94 |

Median release READY fell from 48.51 to 29.55 s (39.1%). Median
index time fell from 26.12 to 6.26 s. Reads took 0.129 and 0.144 s,
remaining validation and close 4.631 and 7.617 s. The 21 fresh counts
per launch met the targets. The query engine is shared and timings vary.
Tracked mb/mr READY was 50.25/28.73 s. Both peaked at 418,904 project
bytes with largest request 94,242 and zero live at close. Static CRC
storage and library costs remain outside this measurement.

Shortlist the optional file for 5E.1H. Both orders improved whole startup,
but two pairs on a host-mounted volume cannot establish cold-media,
fragmented-memory or physical performance. Open alone exceeds 10 s.
Keep runtime construction as the working control. For 5E.1G.3 retain
the load path for combined comparisons. Defer production integration
pending qualification and approval for writer emission, versioned file
ownership, install verification and reader fallback. No v2 changes.
