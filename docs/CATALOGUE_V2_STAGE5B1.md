# Catalogue v2 Stage 5B.1 performance investigation

Stage 5B.1 measures the path from a catalogue on disk to a usable resident
search and the first displayed result page. It preserves the frozen v2 bytes,
v1 ABI, integrity policy and existing defaults.

## Native campaign

Evidence is under the ignored directory
`build/catalogue-v2/qualification/native-a600-s5b1s5c-20261231-0007/`.
The reference manifest hash was verified as
`9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa`.

The machine was the registered physical A600, not an emulator:

- AmigaOS 3.2 / Kickstart 47.111 / Workbench 47.5
- 68040 with FPU and 68040.library loaded
- 2,080,768 bytes Chip; about 64 MiB Fast; 49-50 MiB Fast initially free
- Workbench FFS and a fresh owned `RAM:s5c20261231` directory
- measured EClock frequency 709,379 Hz
- 65,536-byte requested benchmark stack

The final paired release benchmark was 64,012 bytes, SHA-256
`4b0ffcb406eb4fd5babae8cd8e7c3b33691f0b589cbc1028fa84274765de74e4`.
The profile benchmark was 64,600 bytes, SHA-256
`3b4fce896c48512adc269cc7a327f2bef984969a18db532d0bb6087b53b2007a`.
The opt-in open-phase diagnostic was 59,240 bytes, SHA-256
`57cbf9ce409e9fbb6f5af13291faa8af67f0b6dd10fee60a0aa929ca08c37253`.
Deployed files were retrieved and hashed before use.

The prior deployed reader
`1e3422464d65c80b209f54c4875b6171c4983151da218ac07872b83c7e54c98d` and
final reader
`eb6e7a86b4e11b3c9a3b64580d1464c06fa24eaf87724f167e029b40a625a7d7` were
preserved separately. A fresh labelled final-reader transfer and readback
matched the latter. The writer readback remained
`0fb47e2c0af5c66d7c70a78dd029112fa21b8a570316f838824b68dfcd6b2e97`.

One deliberate supported restart was required. A full host-style Games
differential consumed the 68040 continuously and ignored the supported break
signal after the compact native protocol was selected. No guru, volume damage,
unexpected reboot or unrelated disk activity was observed. Post-restart
identity, volume space, memory, the absence of old jobs, and a disposable
write/readback plus known-good reader were checked. The recovery count for this
campaign is one deliberate restart and zero unexpected restarts.

## Timing method

`search_compare_bench` uses separate v1 and v2 processes in each conceptual
trial, with one live catalogue and one session at a time. It records:

- an initial, labelled warm-up sample before the semantic pass;
- six measured samples, alternating AB/BA;
- direct READY from before ordinary open through a returned search session;
- direct first-result from before open through query, first page and display;
- raw sequential reads after close, outside either normal-open interval;
- query, first-page and display time per corpus entry;
- complete browse index traversal separately from display decoding;
- raw 64-bit ticks, ReadEClock frequency, operation count and timer overhead.

The semantic comparator runs outside measured samples after the recorded first
observation. Printing and JSON output remain outside the timed boundaries.
`summarize_search_benchmark.py` rejects incomplete pairs, unbalanced AB/BA,
inconsistent hits/checksums, invalid ticks and zero operation counts.

## Final A600 Workbench results

Values are medians of six balanced pairs. Positive saving is
`(v1 - v2) / v1`.

| Pack / cache ceiling | Measure | v1 ms | v2 ms | saving | v2/v1 |
|---|---|---:|---:|---:|---:|
| Games / 0 | READY | 1,595.979 | 1,352.416 | 15.3% | 0.847 |
| Games / 0 | first usable result | 1,711.668 | 1,414.715 | 17.4% | 0.827 |
| Games / 11,616 | READY | 1,520.192 | 1,302.038 | 14.3% | 0.856 |
| Games / 11,616 | first usable result | 1,636.564 | 1,365.991 | 16.5% | 0.835 |
| Demos / 0 | READY | 1,544.905 | 343.304 | 77.8% | 0.222 |
| Demos / 0 | first usable result | 1,578.493 | 361.290 | 77.1% | 0.229 |
| Demos / 11,616 | READY | 1,542.754 | 343.022 | 77.8% | 0.222 |
| Demos / 11,616 | first usable result | 1,576.175 | 361.400 | 77.1% | 0.229 |

Games v2 still loses ordinary open, but wins the direct user boundary:

| Pack / cache | v1 open ms | v2 open ms | v1 prepare ms | v2 prepare ms |
|---|---:|---:|---:|---:|
| Games / 0 | 1,184.874 | 1,352.040 | 391.851 | 0.142 |
| Games / 11,616 | 1,133.357 | 1,301.709 | 386.883 | 0.269 |
| Demos / 0 | 1,446.331 | 343.099 | 96.436 | 0.145 |
| Demos / 11,616 | 1,445.989 | 342.795 | 96.704 | 0.168 |

The 11,616-byte ceiling is the existing Games candidate-list practice. It is
fully consumed for 2,904 Games titles and Demos consumes 3,188 bytes. Magazines,
GamesBeta and DemosBeta consume 412, 428 and 44 bytes respectively. A requested
cache did not silently expand beyond `title_count * sizeof(unsigned long)`.

Magazines, GamesBeta and DemosBeta completed six-pair AUTO sweeps at both cache
settings. Every semantic digest, total and browsed count matched. DemosBeta is
resolution/noise limited: both READY medians are below 31 ms for the normal
zero-cache sweep and v2 can lose on that very small pack. No cross-CPU or
stock-memory conclusion is made from these results.

## RAM control

The first-observed cache behaviour was not labelled cold storage. The RAM
control distinguishes storage from validation:

| Pack | Medium | v1 READY ms | v2 READY ms | v1 first result ms | v2 first result ms |
|---|---|---:|---:|---:|---:|
| Games | Workbench | 1,595.979 | 1,352.416 | 1,711.668 | 1,414.715 |
| Games | RAM | 1,207.839 | 1,035.295 | 1,323.498 | 1,098.480 |
| Demos | Workbench | 1,544.905 | 343.304 | 1,578.493 | 361.290 |
| Demos | RAM | 1,505.393 | 274.021 | 1,539.332 | 292.029 |

Raw read medians were 47.623/40.543 ms for Games and 12.472/10.038 ms for
Demos (v1/v2) on RAM, versus 268.103/223.953 ms and 68.566/56.583 ms on
Workbench. The Demos v1 outlier persists on RAM, while RAM raw read is 12 ms,
so it is not an ordinary disk-read effect.

## Why Demos differs from Games

The opt-in diagnostic aggregates phase counters locally and observes the
reader without per-record callbacks:

| Pack / version | measured open ms | definitions ms | facts ms | definition records | fact records |
|---|---:|---:|---:|---:|---:|
| Games / v1 | 1,179.050 | 30.598 | 318.380 | 111 | 8,014 |
| Demos / v1 | 1,749.302 | 469.502 | 783.179 | 357 | 1,786 |
| Games / v2 | 1,342.423 | 3.781 | 183.499 | 111 | 5,661 |
| Demos / v2 | 360.649 | 10.819 | 32.029 | 357 | 821 |

V1 checks each definition against earlier definitions and validates every fact
through sequential definition lookup. Demos has 357 definitions and a
definition/fact ordering that repeatedly reaches late entries. Its median
definition plus fact contribution is about 1,252.7 ms, versus 349.0 ms for
Games despite Demos having fewer archives and titles. Diagnostic totals are
instrumented evidence and are not substituted for release READY; the release
RAM control independently confirms the outlier.

For Games v2, section reads and facts total about 535 ms, while archive and
prefix validation total about 454 ms. V1 has about 412 ms of section reads and
156 ms of archive traversal, but much less prefix validation. This accounts
for the v2 ordinary-open loss without changing the integrity policy. V2 then
avoids the v1 387-392 ms search preparation, so READY still wins.

## Memory, stack and access

Profile-mode native evidence:

| Pack / cache | version | peak bytes | largest request | resident live blocks | post-close blocks |
|---|---:|---:|---:|---:|---:|
| Games / 0 | v1 | 427,076 | 129,656 | 14 | 0 |
| Games / 0 | v2 | 330,879 | 94,242 | 12 | 0 |
| Games / 11,616 | v1 | 438,692 | 129,656 | 15 | 0 |
| Games / 11,616 | v2 | 338,222 | 94,242 | 13 | 0 |
| Demos / 0 | v1 | 110,360 | 28,828 | 13 | 0 |
| Demos / 0 | v2 | 81,680 | 24,332 | 12 | 0 |

The paired benchmark was requested with a 65,536-byte stack. Native task
samples observed 2,954-3,182 bytes in use (about 5%). That is not a proven
minimum or a 2 MiB guarantee. Original 68000 execution, fragmentation,
minimum stack and original 2 MiB operation remain unproven.

Extension/fact lookup remains reader-only and is not on the title-search hot
path. The current canonical boundary walk and its resident start bitmap were
retained. No permanent title-side, extension or sparse index was added:
no measured useful improvement justified the memory/executable complexity.

## Selected changes

Kept:

- paired release benchmark and deterministic summariser;
- opt-in phase observer and diagnostic target;
- direct v2 resident search API using existing metadata;
- no writer, wire-format or default-command changes.

Rejected:

- a normalised title copy, eager title index or extension index;
- moving structural validation into first query;
- any production search change justified only by the expanded 68040 result.

## Stage 5C follow-up correction

The earlier 5B.1 candidate/open figures remain valid historical evidence, but
the query report's unit labels were wrong: raw query values are microseconds.
The corrected Games historical values are 0.112/0.060 ms blank,
0.386/0.269 ms Contains and 0.00140/0.00254 ms Starts (v1/original v2).
The new reporting tests render zero-hit display denominators as N/A and refuse
duplicate or incomplete pairs.

Stage 5C did retain one production open change after direct native phase
evidence: prefix boundary validation was folded into the title traversal.
Games open phase fell 1309.497→1279.724 ms and Demos 351.034→327.806 ms. The
selected open still performs all structural, prefix, exception, definition,
fact, extension and archive checks. This supersedes the old blanket rejection
of reader changes; the rejected deferred/noncritical validation strategy remains
rejected.

Exhaustive controls matched AUTO and parity on Games and Demos. For ordinary
use, AUTO is correct and measurably faster for the selected boundaries. The
benchmark remains selectable, not a default application change.
