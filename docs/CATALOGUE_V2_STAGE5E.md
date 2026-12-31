# Stage 5E | First 2 MiB WinUAE trial

31 December 2026, 8d8afbf. WinUAE6804 via Amigent, Workbench 3.1,
Kickstart 40.63, no Fast RAM. Exec reported 2,096,128 bytes of Chip
memory. C:CPU and live sysinfo reported a 68000 despite a conflicting
68020 label in the Amigent summary. The EClock frequency was 709,379 Hz.
The saved PAL configuration specifies real speed and cycle-exact timing
but differs in RAM from the live machine. The guest clock alone cannot
establish cycle accuracy or physical A500+ speed.

## Memory and correctness

The Stage 5D profile client used v2 with an 80-byte result window. From
Games it queried Lotus, inspected the first result, switched to Demos,
DemosBeta, GamesBeta, Magazines and back to Games, then queried again.
Both transcripts matched the host byte for byte. Each run peaked at
330,879 project bytes, had a largest request of 94,242 bytes and ended
with zero live blocks. No file was staged in RAM:.

| Run | Stack | Free before client | Free with Games | Largest free with Games |
|---|---:|---:|---:|---:|
| normal | 65,536 | 731,448 | 330,736 | 294,504 |
| full (under pressure) | 24,576 | 450,928 | 50,192 | 16,000 |

The first captured job (profile) had only 406,648 bytes before the
client and failed opening Games. Another captured job (trial) had 130,272
bytes and failed opening Demos. Both reported open code 3, one allocation
failure and zero tracked blocks after cleanup. The first job's background
process lingered after the client exited. The lower-overhead Amigent
background start with redirection succeeded even while memory was tight.
Available memory rose after the earlier process disappeared. These
observations do not isolate stack size as the cause or establish a safe
minimum. The normal run returned to 731,448 bytes free after exit.

## Reproduction

Raw files are under ignored build/s5e-1942. The PC: shared volume mapped
to C:/Amiga. Executables and catalogue bytes matched the Stage 5D inputs.
The scripts use AmigaDOS Execute via Amigent start, with separate input,
output, EClock and Avail files. Copy the inputs and scripts to a fresh
shared directory and update the CD path before repeating. Do not reuse
timing paths. Run one script at a time, waiting for the second Avail
snapshot. From the campaign directory run
`python check.py normal full low game demo base page` to compare each
successful transcript with the host browser and check cleanup and timing
sequence. The two failed jobs are separate evidence.

## First release timings

Single sequential Games runs (base then page), 65,536-byte verified
stack, 20 rows. Milliseconds from guest EClock. First page starts before
catalogue open. Through flush includes formatting and redirected output.
No OS launch, screen rendering or human delay is measured.

| Operation | V1 off | V2 page |
|---|---:|---:|
| READY | 24539.384 | 14865.659 |
| First blank page through flush | 26386.810 | 14986.440 |
| Clear through flush | 1863.891 | 112.075 |
| Starts Lotus after clear through flush | 86.994 | 64.896 |
| Contains Lotus count | 6837.747 | 7121.464 |
| Contains Lotus through flush | 10608.043 | 7147.340 |

The separate 24,576-byte v2 run took 16.555 s to first Games page
and 5.221 s for Contains through flush. Demos took 4.453 s to first
page in its 24,576-byte release run. All seven successful transcripts
matched the host. This spread warrants repeated alternating pairs before
making performance claims. Contains counting and ordinary open are the
main candidates for investigation.

Amigent still listed job 2 as running at release despite no matching
test process. The turn was released. The partial Workbench:s5e-1942
transfer was unused. No settings or physical hardware changed. Writer
qualification, controlled fragmentation, stack bounds, repeated timing
and independent A500+ testing remain open.
