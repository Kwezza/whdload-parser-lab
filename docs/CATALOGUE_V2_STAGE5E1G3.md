# 5E.1G.3 | Initial membership and main-profile returns

1 January 2027. Baseline f75166f, pilot ed063a7, refinement 17fe336. Both arms load
the [same optional index](CATALOGUE_V2_STAGE5E1G2.md) after ordinary
validated open and use method 3 with lazy winners. No production changes.

## What moves and why

Import already puts the language mask and extension sentinel in each
12-byte variant. The private reader borrows the validated group header
and variant table. Without relevant extension facts, only language, required
platform and strict certainty can reject in these benchmark profiles.
Skip display, archive metadata and rank construction on that path. Fall
back to the full evaluator for conflicts and other facts and resolve winners as before.
Keep this predicate tied to the experimental policy. Any new rejection
rule needs a parity check here. Persisting profile results at generation
would also require binding catalogue, policy revision and local settings
at installation and invalidating on edits. No extra writer pass, disk
bytes or new trust boundary is needed for this trial.

The [earlier five maps](CATALOGUE_V2_STAGE5E1F3.md) front-loaded work
for fixed lanes. Instead save the main bitmap and count on departure
inside the staged allocation if it fits. A direct return copies those
bits into a new generation with empty winner slots. Rank-only edits still
reuse membership. Moving between two unrelated profiles drops the saved
copy. A selective update from one bit cannot tell which rejected sibling
would become eligible on relaxation. A broader dependency index would
need per-variant facts and extra validation. Defer that cost unless
arbitrary changes dominate the qualification workload.

## Reproduction

Use a fresh ignored build/e1g3/refined. Preserve the original evidence separately.
Run make verify and retain build/verification/results.json. From PowerShell

~~~powershell
$d = 'build/e1g3/refined'
New-Item -ItemType Directory $d
Copy-Item build/e1g2/*.cat,build/e1g2/games,build/e1g2/side $d
Copy-Item benchmarks/recent.run $d/run
foreach ($m in 0,1) {
    make -f Makefile -f benchmarks/preferences.mk -f benchmarks/side.mk recent TARGET=host MEMDEBUG=$m
    make -f Makefile -f benchmarks/preferences.mk -f benchmarks/side.mk recent TARGET=amiga MEMPROFILE=$m
}
foreach ($b in 'restore','recent') {
    Copy-Item build/amiga/release/$b $d/$b
    Copy-Item build/amiga/profile/$b $d/m$b
}
python tools/recent_trial.py host
~~~

Through Amigent on WinUAE6804 only, confirm status, take an 1800 s turn
and issue Run >NIL: <NIL: Execute PC:Programming/whdload-catalogue/build/e1g3/refined/run.
The LF script sets Stack 65536. Wait for host file complete containing
DONE, give back the turn and run python tools/recent_trial.py guest twice
to check the SHA256SUMS manifest.

## Host results

make verify passed. Release and debug matched all five loaded controls
on query counts, reported membership, rows and first archive names.
The debug candidate checked every membership bit against full resolution
for the initial and changed profiles including the 24-profile audit.
Tracked runs checked cancellation, allocation failure, retry, no query
allocation and clean shutdown. Zero budget used demand selection. A
ceiling of exactly one block omitted the snapshot without changing results.
Raw transcripts are under build/e1g3/refined/{debug,release}/PACK.v2. Both versions passed.

| Pack | Control peak bytes | Candidate peak bytes |
|---|---:|---:|
| Demos | 111336 | 111436 |
| DemosBeta | 6910 | 6912 |
| Games | 419008 | 419371 |
| GamesBeta | 22430 | 22444 |
| Magazines | 19904 | 19917 |

Games used 412837 tracked bytes at READY in both host runs. The extra
363 bytes are one bitmap during replacement. The 8192-byte limit applies
per generation. Two allocations overlap. Guest release executable size
rose from 76400 to 77128 bytes. Tracking excludes code, static storage,
stack and library costs.

## Pilot and refinement

The pilot checked for an absent extension. None of the five packs had
any such variants. In build/e1g3/results.txt the two control launches
took 27.127 and 29.044 s to READY against 30.640 and 30.728 s for
the pilot. Evaluation including binding took 5.870 and 6.984 s against
6.675 and 6.711 s. Reject the sentinel alone as a startup shortcut.
Eight direct main returns across two launches fell from 6843-6881 ms
to 9.85-12.09 ms. One rank-only reuse still took 167 ms in the pilot,
and a control count took 377 ms. Retain the original captures and
manifest at build/e1g3. Check them with python tools/recent_trial.py pilot.
To reproduce the pilot use ed063a7 and omit the refined subdirectory.

The refined predicate walks the 13-byte facts after the six-byte header
and accepts only fields 22 and 23 with clear conflict bytes, or no facts.
Counting qualifying variants in section 4 using offsets into section 9
gave 2381 of 3973 Games variants, including 2365 with field sequences
(22) or (22,23). Demos had 104/904, DemosBeta 1/12, GamesBeta 67/128
and Magazines 1/104. See both coverage.txt files. These are possible
hits. Membership stops at the first survivor in each title.

Both batches used one Amigent turn on running WinUAE6804. Live AmigaOS
3.1, 68000 without FPU, 2 MB Chip and 8 MB Fast matched the saved A500+
7 MHz configuration with real speed and cycle exact enabled. Live clock
speed was not independently measured. No guest polling during timings.
Each batch used fresh process launches in control, candidate, candidate,
control order and one tracked launch of each. Host-mounted files can be
warm. These runs cannot establish physical or constrained-memory timings.

## Refined Games results

Seconds except the last column. Initial includes binding and staging.
See build/e1g3/refined/results.txt and SHA256SUMS. Both checkers passed
twice. All twelve launches loaded the index, matched the host workload
including 48 queries per launch and completed. Amigent confirmed the
turn was released. The running emulator was left running.

| Launch | Open and session | Initial | Load | READY | Fresh median / worst ms |
|---|---:|---:|---:|---:|---:|
| control first | 14.542 | 7.091 | 5.575 | 27.209 | 34.15 / 222.74 |
| refined first | 18.412 | 3.109 | 5.731 | 27.251 | 22.11 / 215.49 |
| refined repeat | 18.434 | 3.158 | 5.723 | 27.315 | 22.11 / 220.75 |
| control repeat | 16.193 | 9.226 | 5.578 | 30.996 | 22.10 / 220.37 |

Median evaluation fell from 8.16 to 3.13 s. READY medians were 29.10
and 27.28 s. The first pair regressed 42 ms and the reverse pair saved
3.68 s. Open varied by almost four seconds. No repeatable READY gain.
The first 21 fresh counts met both targets in this batch.

Four returns per launch from lanes 1, 3, 4 and 6 fell from 6853-7031 ms
to 8.98-12.09 ms across release runs. Timing includes the copy on return.
Saving the bitmap is included in departure time. The seven rebuilds per
candidate launch took 2.98-3.29 s including departure or arbitrary edits.
The cost of copying alone was not isolated. Rank-only changes took
6.74-12.69 ms on the refined path.

Tracked control and candidate READY were 28.894 and 25.242 s. Both used
412733 bytes at READY, 94242 largest request and zero live bytes or errors
at close. Peaks were 418904 and 419267. One tracked return from lane 4
took 2186.84 ms. Its cause is unknown. Repeat with switch distributions
and separate allocation and copy timing if the stall recurs in 5E.1H.

Shortlist the refined path for qualification on consistent evaluation
and release return gains. Retain the loaded one-map control. Neither
meets 10 s READY or 2 s evaluation. Require full parity and pressure
tests before any adoption. Production integration would require explicit
approval for the private reader access, policy equivalence and cache
lifetime rules in addition to the optional index lifecycle.
