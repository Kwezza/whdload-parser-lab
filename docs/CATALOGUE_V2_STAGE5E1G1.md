# 5E.1G.1 | Ordinary v2 open on the 68000

1 January 2027. Branch rewrite/whdfetch, baseline 0d8d285, isolated
benchmark b43ed9e. No production source, catalogue or default changed.

## Scope and interpretation

Measure the reader call from just before entry to just after return.
It closes the file before return. Catalogue info, reporting, unload and
optional full verification are outside that interval. The previous
[method 3 baseline](CATALOGUE_V2_STAGE5E1F3.md) also included info and
search-session setup in its 16.21 s open figure. This trial stops before
selector evaluation or index construction. It cannot estimate a new READY.

The plain binary links the ordinary reader. The observed binary links its
existing diagnostic build and records inclusive phase ticks in static
storage. Neither prints during open. In catalogue_open_diag.h order,
PUBLIC contains file open, header, directory, section allocation, section
read, FINALISE and file close. FINALISE is the whole resident validation.
Sum prefixes, titles, dictionary, definitions, extensions and variants
only within that parent. Exceptions span the title loop, facts span the
extension loop and archives span the variant loop. Adding them again would
almost double validation. Aliases have no standalone span. The gaps in
summary.txt include transitions and timer costs. PUBLIC also covers
temporary cleanup. Only successful runs supply timings.

The header includes file sizing and the first read. Directory processing
mixes small allocations, reads, gap checks and layout validation. Section
allocation includes ordering, and section reading includes positioning,
4 KiB chunk handling and cancellation checks. Extension validation owns a
temporary bitmap. A separate calls binary wraps all reader fread, fseek,
whdf_malloc and whdf_calloc calls through the same project APIs. Those
totals overlap the phase tree. They exclude ftell, free and library-internal
allocations. The ordinary path never computes the whole-file CRC. Full
verification includes CRC, separate I/O and additional structural work.

## Reproduction

Use a fresh ignored build/e1g1. The retained raw files are local to this
checkout. Run from the repository root in PowerShell, checking exit codes.

~~~powershell
$d = 'build/e1g1'
New-Item -ItemType Directory $d
Copy-Item build/e1f3/*.v2.cat $d
make verify
python -m unittest tests.test_open_trial
$packs = (Get-ChildItem $d/*.cat).FullName
foreach ($mode in 'release','debug') {
    $debug = [int]($mode -eq 'debug')
    make -f Makefile -f benchmarks/open.mk open-trial open-calls open-check TARGET=host MEMDEBUG=$debug
    foreach ($b in 'catalogue_v2_reader_test','reader_observed') {
        & build/host/$mode/$b.exe @packs
    }
    foreach ($p in $packs) {
        foreach ($b in 'plain','observed','calls') {
            & build/host/$mode/$b.exe $p verify
        }
        foreach ($b in 'search_v2_test','search_observed') {
            & build/host/$mode/$b.exe $p
        }
    }
}
make -f Makefile -f benchmarks/open.mk open-trial open-calls TARGET=amiga
make -f Makefile -f benchmarks/open.mk open-trial TARGET=amiga MEMPROFILE=1
python tools/open_trial.py $d/native --stage
python tools/open_trial.py $d/probe --stage --probe
~~~

Resume the existing WinUAE6804 and confirm configuration via Amigent.
Take a turn and use an Amigent job on that machine for each LF script,
serially. Execute PC:Programming/whdload-catalogue/build/e1g1/native/run
then the equivalent probe/run. Both set Stack 65536. Wait for the host
file complete in each directory without guest polling. Release the turn.
Run the following twice to create and then check the SHA256SUMS files.

~~~powershell
python tools/open_trial.py $d/native > $d/summary.txt
python tools/open_trial.py $d/probe --probe > $d/probe.txt
~~~

The original paired binaries preceded the extra probe and host wrapper.
Compared with the final rebuild, only the embedded CHECK failure line
numbers differed (six bytes per release binary, seven per profile binary).
vbcc warned about an unused callback context cast. The archived binaries
and raw EClock ticks remain alongside each script.

## Host evidence

make verify passed (verify.log), as did both summary unit tests.
The five input images matched the preceding campaign byte for byte.
All three binaries opened each twice and passed separate full verification
in release and debug (final-host.log). Host clock resolution is too coarse
for phase estimates. The host-only GNU linker wrapper directs ordinary
reader and search test opens through the observer. Controlled opens still
use the usual controlled entry point. Both reader suites passed malformed
and CRC-only cases, short I/O, cancellation, empty image and resident access.
Debug exercised allocation failures, limits and cleanup. See check-release.log
and check-debug.log. Each search suite deletes its private input copy
before final resident queries. Counts below are per build and reader.
Tracked peaks are for open alone through unload, excluding stack and code.

| Pack | Titles | Bytes read | Host peak bytes | Search comparisons |
|---|---:|---:|---:|---:|
| Demos | 797 | 80,144 | 81,280 | 2,724 |
| DemosBeta | 11 | 1,580 | 1,915 | 203 |
| Games | 2,904 | 325,072 | 330,927 | 9,160 |
| GamesBeta | 107 | 10,396 | 10,784 | 557 |
| Magazines | 103 | 8,424 | 8,795 | 486 |

## WinUAE6804

Existing 7 MHz A500+ configuration, 68000 without FPU, AmigaOS 3.1,
2,096,128 Chip and 8,388,608 Fast bytes. Games on PC:, EClock 709,379 Hz.
Four release pairs alternate plain-first and observed-first. Retain every
sample. First means a fresh process with no resident image. Repeat means
a second open in the same process after closing and reporting the first.
Host and guest disk caches were not flushed. This is neither cold media
nor physical hardware or low-memory qualification.

Median milliseconds and full ranges follow. Each column has four observations
per row. Each median is independent, so rows need not sum to the total.

| Interval | First | Repeat |
|---|---:|---:|
| Plain open | 16,882 (16,148–17,123) | 16,974 (16,124–17,180) |
| Observed open | 17,001 (16,708–19,455) | 16,606 (13,829–17,195) |
| Paired observed minus plain | +451 (−331 to +2,559) | −47 (−3,082 to +158) |
| File open | 6.4 (6.3–9.8) | 6.9 (6.7–35.9) |
| Header | 22.1 (12.6–38.3) | 12.2 (11.9–14.7) |
| Directory | 18.9 (18.5–19.1) | 20.3 (18.5–47.2) |
| Section allocation | 9.7 (8.5–11.9) | 13.3 (8.5–16.5) |
| Section reads | 457 (280–468) | 378 (282–443) |
| Resident validation | 16,529 (16,240–18,923) | 16,139 (13,484–16,660) |
| Within validation, titles and exceptions | 7,463 (6,819–9,216) | 6,655 (5,696–6,944) |
| Variants and archives | 6,156 (5,558–6,357) | 6,049 (5,021–6,315) |
| Extensions and facts | 3,287 (2,708–3,296) | 3,260 (2,666–3,428) |
| File close | 3.7 (3.7–6.3) | 3.7 (3.6–4.5) |

The outer timer exceeded PUBLIC by about 0.46 ms. The median uncovered
time inside PUBLIC was 5.55 ms, including cleanup, and inside FINALISE
2.29 ms. These gaps exclude callbacks inside measured spans. Pair deltas
include code layout and emulator variation. The slow o1 first title pass
and fast o2 repeat affect opposite tails. Four pairs cannot isolate a
fixed overhead or establish a repeat benefit. No correction was applied.

Two separate memory-profile launches, each opening twice, both peaked at
330,883 project bytes with a 94,242-byte largest request, zero live bytes
and zero errors after each close. These are process high-water marks.
The release observed executable occupied 40,760 bytes versus 38,672 plain.
No conclusions about fragmentation or fit on a 2 MB machine follow.

## What to change next

Validation accounted for about 97% of observed open. Even eliminating
all section read time on this device would leave open above the entire
10 s READY target. Keep the required checks. In a separately authorised
validation experiment, measure reuse of the raw prefix calculated twice
per title in v2_validate_titles. Investigate sharing the title walk with
variant owner validation, which decodes the same title headers and advances
the same offsets again. Extension validation also scans variant references
before the archive pass. Combining those checks would have to retain the
start bitmap through that pass, enforce first-use order and maintain safe
failure cleanup, cancellation and error precedence. The measured spans
include necessary work and cannot be treated as potential savings.

Proceed with 5E.1G.2, the planned precomputed-index experiment. Compare
against runtime construction including the cost of validating any new
data. A faster index alone cannot meet READY. Keep the one-map lazy
baseline and leave profile restoration and production changes deferred.

## Separate call-level probe

One additional release process opened twice. First and repeat elapsed
17.044 and 17.233 s. Across 88 reads of 325,072 bytes the totals were
416.28 and 449.39 ms. Thirteen seeks cost 108.11 and 102.75 ms. Fifteen
project allocations including validation scratch cost 24.71 and 17.52 ms.
Clock calibration averaged 186.47 microseconds including loop overhead.
Two extra clock reads per wrapped call imply roughly 43 ms for 116 calls,
with about half inside the call spans. Treat these as indicative raw
measurements only. A single subsequent full verify passed in 74.761 s.
That figure cannot isolate CRC time and contributes zero to ordinary open.

Both completion markers and manifests verified. The first 300 s turn
expired during the 338 s campaign. The job finished unattended. A fresh
turn covered the separate probe. Allow 600 s for the paired job on rerun.
Amigent confirmed the turn was given back. The previously paused emulator
was paused again via host IPC. No physical machine or remote publication.
