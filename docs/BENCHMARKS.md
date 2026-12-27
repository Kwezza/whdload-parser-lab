# Games benchmark on the physical Amiga 500+

**Baseline: 21.42 seconds from catalogue open to search-ready.** Use this
7 MHz 68000 as the project's slowest intended CPU reference when storage is
not limiting. The machine has 2 MiB Chip RAM and 8 MiB Fast RAM. These
results do not establish a worst case for every memory configuration or
qualify a 2 MiB-only machine.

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
