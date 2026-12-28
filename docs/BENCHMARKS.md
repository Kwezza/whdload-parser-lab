# Games benchmarks on physical Amigas

**Baseline: 21.42 seconds from catalogue open to search-ready.** Use this
7 MHz 68000 as the project's slowest intended CPU reference when storage is
not limiting. The machine has 2 MiB Chip RAM and 8 MiB Fast RAM. These
results do not establish a worst case for every memory configuration or
qualify a 2 MiB-only machine.

See the [Lab 2.0 physical A500+ investigation](A500_PERFORMANCE.md) for the
startup breakdown, CRC and storage trials, optimisation priorities and raw log.

## Which test to use

- Use host tests and WinUAE for routine development, regression tests and
  quick comparisons. Keep emulator settings fixed within a comparison.
  Use accelerated emulation for convenience. Report emulator results separately.
- Use the standalone physical test below when a change may affect startup
  or search speed, when emulator results are uncertain, or when confirming
  a performance claim. A hardware run is optional during routine development.
- For a storage investigation, measure the actual disk separately and name
  the interface and filesystem. Keep connected Amigent tests, hard disk
  timings and emulator runs out of the standalone baseline.

## Physical reference results

The standalone WHDBench driver used the release 68000 engine at `f410144`,
Kickstart 3.1 and Games.cat (389,260 bytes, 3,973 archives, 2,904 titles).
All three passes succeeded. The table transcribes the physical disk's
`DF0:Results/Last.txt` in seconds.

| Stage | Run 1 | Run 2 | Run 3 | Median |
|---|---:|---:|---:|---:|
| Raw RAM: read | 0.36 | 0.36 | 0.36 | 0.36 |
| Open and validate | 11.58 | 11.58 | 11.58 | 11.58 |
| Prepare search | 9.84 | 9.84 | 9.84 | 9.84 |
| **READY** | **21.42** | **21.42** | **21.42** | **21.42** |
| Blank browse | 1.38 | 1.38 | 1.36 | 1.38 |
| Starts with Lotus | 0.02 | 0.02 | 0.02 | 0.02 |
| Contains Lotus | 5.38 | 5.38 | 5.40 | 5.38 |
| Exact Lotus | 0.02 | 0.02 | 0.02 | 0.02 |

READY measures a continuous interval from opening the file through successful
search setup. It excludes boot, floppy staging, the independent raw read,
queries and reporting. Open includes the reader's own file access. Raw read
uses one large read into an allocated buffer, so subtracting it from open
does not yield an exact validation time.

The 50 Hz DateStamp clock resolves 20 ms per tick. A reading of 0.02 s is
one tick. A zero-tick sample prints as `<.02`. Use batched measurements for
finer comparisons and label those separately.

## Physical A600 68040 vs A500+ 68000

**The A600 was ready in 1.516 s, 14.2 times faster than the A500+ in Lab.**
Both machines spent about two fifths of startup discovering the same four
alias exceptions. This is the first place to look for a speedup.

The [original A600 log](benchmarks/R0001-68040.txt) is the physical Lab 2.1
run 0001 on a 68040 running at an owner-reported 35 MHz (rated 25 MHz),
with 2 MiB Chip and 64 MiB Fast RAM. The FFS disk wrote the buffered report
in one operation and verified it by reading it back. Amigent retrieved it
from DF0: in WinUAE after the physical run. The log matches the photograph,
including the byte count. All completed checks passed. Free Chip and Fast
memory and their largest blocks matched at start and finish. These snapshots
do not measure peak usage.

- Original file size 4,419 bytes, SHA-256
  `d36d9a9acfa1f9e38a74030b5248e3369ab834794ed02c613ff2569bcd9deae0`.
- [A500+ Lab 2.0 evidence](A500_PERFORMANCE.md#original-evidence) and A600
  Lab 2.1 both report engine `f410144`, 709,379 EClock ticks/s and the
  389,260-byte Games catalogue (CRC32 `f321a941`, 3,973 archives, 2,904 titles).
  Use the Lab measurements below for comparisons. The original WHDBench
  baseline above uses a different driver and timer.
- Compare whole machines. CPU, memory, OS and driver versions differ.
  The A500+ used OFS and the A600 used FFS for the Lab floppy tests.

### RAM results in milliseconds

Each row uses the median of three fresh passes. READY measures open through
search preparation and excludes the separate raw read and queries. Its
median is calculated per pass, so the stage medians need not sum to READY.

| Stage | A500+ 7 MHz | A600 35 MHz | A600 passes |
|---|---:|---:|---|
| Raw read | 354 | 46 | 46 / 46 / 47 |
| Open and validate | 11,693 | 836 | 837 / 836 / 833 |
| Prepare search | 9,824 | 682 | 682 / 680 / 682 |
| **READY** | **21,517** | **1,516** | **1,519 / 1,516 / 1,515** |
| Blank browse | 1,367 | 113 | 113 / 113 / 113 |
| Starts with Lotus | 19 | 1 | 1 / 1 / 1 |
| Contains Lotus | 5,375 | 356 | 355 / 356 / 356 |
| Exact Lotus | 19 | 1 | 1 / 1 / 1 |

### Startup profile in milliseconds

Median phase ticks multiplied by 1,000 and divided by 709,379. These are
selected parts of open and preparation, already included in READY.

| Operation | A500+ | A600 |
|---|---:|---:|
| Count alias exceptions | 4,316.5 | 293.6 |
| Populate alias exceptions | 4,325.9 | 297.1 |
| Validate extensions | 4,504.3 | 308.6 |
| Titles and owners | 2,628.9 | 174.1 |
| Variants and archives | 2,365.7 | 151.9 |
| Prefix exceptions | 1,178.2 | 88.6 |
| Section seeks and reads | 547.4 | 93.2 |

### A600 storage and CRC32 in milliseconds

These separate trials end at open, before search preparation. The index
column estimates read plus resident CRC plus a partial index prototype.
It omits required checks and does not represent a working replacement loader.

| Medium | Read | Read + CRC | With index (estimate) | Streaming CRC | Two passes | Current open |
|---|---:|---:|---:|---:|---:|---:|
| RAM | 48 | 450 | 491 | 466 | 517 | 834 |
| Workbench | 260 | 662 | 704 | 730 | 991 | 1,343 |
| Gotek FFS | 17,926 | 18,327 | 18,369 | 18,411 | 36,184 | 21,639 |

Workbench open plus median preparation suggests about **2.03 s** to READY.
This combines separate measurements. On floppy, a second read alone costs
more than any prospective validation saving.

All CRC implementations matched and the corruption test passed. Bitwise,
4-bit and 8-bit CRC took 1,355 / 589 / 402 ms on the A600 versus
42,986 / 14,762 / 9,686 ms on the A500+. The estimated RAM saving with the
partial index is 343 ms (41%) on the A600 and 852 ms (7%) on the A500+.
A matching CRC cannot establish authenticity or structural safety.

### Revised optimisation priorities

1. **Prepare exceptions once.** Compare one-pass collection with generating
   alias and prefix exceptions in the PC writer. Counting and filling aliases
   cost 8.64 s and 0.59 s respectively on the A500+ and A600. Replaying four
   known IDs took 2.82 ms and 0.47 ms, but also bypassed prefix discovery.
   Validate generated data and time the entire READY path, including any
   work moved into open.
2. **Profile extension validation.** Together with the two alias passes it
   accounts for about 61% and 59% of READY respectively. Isolate definition
   lookups before deciding whether a temporary lookup table is worthwhile.
3. **Split title/owner and variant/archive timings.** Look for duplicate work
   while retaining malformed-file rejection and bounded memory use.
4. **Improve Contains and blank browse.** A600 Contains took 337–354 ms
   across additional queries returning zero to 170 matches. Test compact
   alias scanning and direct paging. Leave Starts-with and Exact unchanged.
5. **Trial byte-table CRC where verification already needs it.** Keep full
   structural checks on ordinary open. Compare complete safe loaders before
   considering a format change. Avoid a second media pass.
6. **Measure storage changes separately.** Repeat Lab 2.1 on the 020 and 030
   with the same catalogue. Retain separate logs and check ordered results,
   memory and the [regression criteria](A500_PERFORMANCE.md#recommended-experiment-order).

For Lab 2.1, boot a writable FFS copy, wait for PASS and the Verified message,
then archive `AmiTest:Results/Rnnnn-CPU.txt` under a machine-specific directory.
Use the CPU, run and machine notes for identification because the disk clock
can be unset. The procedure below reproduces the earlier WHDBench reference.

## Default procedure on a real Amiga

1. Use a writable copy of the bootable WHDBench ADF on the Gotek in DF0:.
   Preserve the previous Last.txt before booting. The standalone disk uses
   S/Startup-Sequence, C/Copy, Bench/WHDBench, Bench/Games.cat and Results/.
2. Boot directly from the disk without Workbench desktop, Roadshow, PaulaNet
   or Amigent. The startup script sets a 32,768-byte stack and copies the
   executable and catalogue to RAM: before running the following command.

   ```text
   RAM:WHDTestRun RAM:WHDTest.cat DF0:Results/Last.txt
   ```

3. Leave the disk inserted. Let all three passes finish without interaction.
   Each pass does the raw read, opens the catalogue, prepares one automatic
   search session with a 2,904-entry candidate budget (11,616 bytes), then
   runs Starts with, Contains and Exact for Lotus followed by blank browse.
   Expected counts are 3, 3, 1 and 2,904. The driver closes the session and
   catalogue between passes. The display lists blank browse first.
4. Check PASS and photograph the screen. Wait for the save to finish before
   removing the drive. Archive Last.txt with the revision, driver and catalogue
   identities, machine details and any deviations. A photograph is the fallback
   if saving fails. Record all three samples and compare per-stage medians.
   Flag failed checks or a changed workload before comparing speeds.

Reference SHA-256 values for the standalone disk payload:

- Games.cat: `651750f088a51a1db2d8433d04cb91fa8aa331430035dd8d546657d822d1b98f`
- WHDBench (30,624 bytes): `e339aed26ea97c35f464eedaba810e5ee217b8e929b9d5f63f6076f031e9e028`

The ADF and standalone driver are local test assets. The repository's
`make search-benchmark` builds the separate general-purpose search_bench.

## Automated connected WinUAE comparisons

Use [BENCHMARK_OPTIMISATION.md](BENCHMARK_OPTIMISATION.md) for isolated
baseline/candidate builds, native EClock runs and stored-result comparison.
The controller explicitly targets `WinUAE6804`, does not reset the emulator,
preserves incomplete runs and keeps release timing separate from memory-profile
builds. Connected accelerated WinUAE results remain distinct from standalone
Lab measurements, physical hardware references and host smoke timings.
