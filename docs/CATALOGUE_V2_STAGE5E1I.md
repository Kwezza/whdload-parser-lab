# 5E.1I | Optional local Contains index

1 January 2027. Approved after [qualification](CATALOGUE_V2_STAGE5E1H.md).
Baseline 2578107, implementation f91a336, tests 02cbb03. Adopted for
explicit v2 AUTO sessions and catalogue_browse --index file. See
[usage](SEARCH.md#precompute-on-the-windows-host). No change to v2,
default scanning, runtime preparation, reader validation or selection.

## Placement and validation

Generate on the Windows host after grouping and finalising the catalogue.
Earlier DAT order cannot identify the eventual title ordinals. The host
decoder checks the complete image and normalises raw and display names
independently. Each symbol or adjacent pair contributes at most once
per title. The writer never joins two spellings. No profile data enters
the file. One host generation replaces repeated discovery, counting and
posting passes on the 68000.

The installer writes a unique same-directory temporary file, flushes and
syncs it, then runs a separate C verifier. That program opens the v2
image, builds the existing combined index, loads the candidate through
the production loader and compares the alphabet, codes, counts, offsets
and all posting bytes including padding. It ignores construction cursors.
The host compares both files again before os.replace. Failures before
replacement preserve the installed copy and remove the temporary file.
This is per companion on a local filesystem with atomic rename. No
transaction spans catalogue and index, or multiple packs. Run with a
single writer. Regenerate after changing a catalogue or search rules.

### WIX2 layout

All header integers after the magic are unsigned big-endian 32-bit values.

| Offset | Field |
|---:|---|
| 0 | ASCII WIX and binary revision 2 |
| 4 | v2 search rules revision 1 |
| 8 | Catalogue stored integrity value |
| 12 | Title count, 1 through 65535 |
| 16 | Posting data length |
| 20 | Standard CRC32 of resident title section including padding |
| 24 | Standard CRC32 of bytes 0 through 23 followed by bytes 28 through EOF |
| 28 | 256 one-byte symbol codes, zero absent, dense keys 1 through A |
| 284 | A character entries followed by A squared pair entries in row order |

Each directory entry uses three big-endian words for count, offset and
zero reserved cursor. The cursor preserves the native six-byte layout
for direct reads. Character offsets are bytes. Pair offsets are words
from the start of posting data. A map occupies ceil(titles/8) bytes,
low bit first. Pad the character region and each pair map to even length.
Pairs use a map whenever two bytes per hit would cost at least as much
as a map. Otherwise store increasing big-endian 16-bit title ordinals.
Empty pairs have zero offset. WIX1 experiment files fall back to scanning.

The caller sets a ceiling for all three index allocations. The loader
checks dimensions before directory and data allocation, bounds I/O and
CRC work to 2048-byte chunks, checks cancellation during decoding,
verifies exact length, checks ordinals and layout and closes the file
before publishing. A failed load frees all staged memory. A retry is
possible before the first query. Queries need no file or heap operations.
CRC protects against accidental damage. The loader trusts the local
installation check for semantic completeness. Do not accept untrusted
files with regenerated checksums. No network or publication support.

## Host evidence

Raw evidence under build/e1i. Run make verify and, for focused reruns,
make index-test and make index-test MEMDEBUG=1. The tests generate all
five catalogues from the DATs and exercise the installed path. Expected
negative cases reject a forged bitmap even with a corrected file CRC,
simulate replacement failure and verify the old file remains intact.
The Games / mismatched Demos / Games switch selected 4 / 0 / 4 and
matched unindexed output. All five covered absent, stale, incompatible,
corrupt, oversized and truncated input, zero and tight ceilings, all three
index allocation failures, constrained live and largest-block limits,
short reads, close error and cancellation at every observed poll. Both
success and fallback drained pages against scanning with file opens denied.

| Pack | Extra disk bytes | Host index bytes | Cancellation points | Delayed reads |
|---|---:|---:|---:|---:|
| Games | 79824 | 79828 | 127 | 43 |
| Demos | 26032 | 26036 | 54 | 17 |
| GamesBeta | 9806 | 9810 | 32 | 9 |
| DemosBeta | 3546 | 3550 | 16 | 6 |
| Magazines | 9270 | 9274 | 31 | 8 |

The slow-storage fixture sleeps 10 ms per read including the EOF probe.
Games therefore adds 430 ms of requested delay. Cancellation is cooperative
between calls and cannot interrupt a blocked OS read. This tests delayed
I/O correctness, not the speed of a physical disk. See index0.log and
index1.log. On the host, three Games installs took 0.366 to 0.387 s
including verification. A separate tracemalloc run peaked at 9824240
Python bytes excluding the C child and interpreter overhead (cost.txt).
Games adds 24.6% to the 325072-byte image. DemosBeta more than doubles
in size. Retain explicit opt-in.

## WinUAE6804 production browser

Build the following from the root. Use a fresh ignored build/e1i for
stage. The recorded campaign used byte-identical copies of the verified
Games input from build/e1h and the new host companion.

~~~powershell
make index-check build/host/release/catalogue_browse.exe
make TARGET=amiga build/amiga/release/catalogue_browse
make TARGET=amiga MEMPROFILE=1 build/amiga/profile/catalogue_browse
python tools/index_guest.py stage build/e1h/Games.v2.cat
~~~

Through Amigent on WinUAE6804 only, check status, take an 1800 s turn
and run Run >NIL: <NIL: Execute PC:Programming/whdload-catalogue/build/e1i/run.
Wait on the host for complete containing DONE. Give back the turn and
run python tools/index_guest.py check twice to verify SHA256SUMS.

Live AmigaOS 3.1, 68000 without FPU, 2 MB Chip and 8 MB Fast, running
A500+ 7 MHz configuration. No independent speed calibration. LF script,
65536-byte stack confirmed in every timing header. Host-mounted PC:
files may be warm. No guest polling. The marker arrived during the turn.
By the time of the final check the turn had expired. Amigent confirmed
no holder on give. Emulator left running.

| Launch | Index seconds | READY seconds | Tracked peak bytes |
|---|---:|---:|---:|
| b0 runtime | 21.7942 | 37.3903 | |
| f0 file | 5.8499 | 22.3102 | |
| f1 file | 5.7320 | 22.3151 | |
| b1 runtime | 26.1815 | 42.8195 | |
| mb runtime | 23.9635 | 38.3452 | 406482 |
| mf file | 4.9769 | 18.8560 | 406482 |
| fallback absent file | 0.0070 | 13.8952 | |

READY covers validated open, session and index before first output.
Release median 40.105 to 22.313 s, about 44% faster than constructing
the same index. Both tracked launches used 79816 index bytes, largest
request 94242, zero blocks and bytes after close. All seven complete
transcripts matched host scanning including ordered pages, exact archive
inspection, mode changes and misses. See results.txt and t-prefixed
JSON lines. These production timings exclude the experimental selector.

The absent-file launch reached READY sooner, but Contains LOTUS took
630 ms versus 31 ms on f0. Leave scanning as default for short sessions.
No claim about cold media, 2 MB without Fast RAM, native fragmentation,
manual Ctrl-C or other CPUs. The 10 s READY goal remains unmet. The two
loaded launches spent 16.46 and 16.58 s outside index preparation.
Next retest the [reader candidate](CATALOGUE_V2_STAGE5E1G1A.md) in
isolation using this production load path and longer paired runs.
Require separate approval before reader or selector integration.
