# A500+ performance investigation and optimisation options

**Start with search preparation.** The physical A500+ reached search-ready in
21.517 seconds. Two passes over display records took 8.642 seconds to identify
four alternate spellings. Scanning for prefix exceptions took another 1.178
seconds and found none. This is the strongest lead for cutting startup time
without weakening validation.

**Keep structural validation on ordinary open.** Even the fastest measured
CRC32 took 9.686 seconds. Combining it with a raw read and a partial index
builder saved only 0.852 seconds in the RAM: storage trial, before accounting
for missing safety checks. The faster CRC is valuable where verification
already requires it.

**For interactive use, prioritise Contains and blank browse.** A fresh Contains
query takes about 5.4 seconds. Starts-with and Exact are already near 20 ms.
These are different user experiences and need separate benchmarks.

## Evidence and limits

This is the first physical WHDFetch Lab 2.0 report, `R0001-68000.txt`.
The [original 21.42 s reference and default procedure](BENCHMARKS.md) remain
in force. Use this instrumented run to locate costs. Keep WinUAE for everyday
development and check meaningful changes with the same physical setup.

| Item | Recorded conditions |
|---|---|
| Machine | Physical A500+, approximately 7 MHz 68000, no FPU, 50 Hz |
| Memory | 2,096,128 bytes Chip and 8,388,608 bytes Fast |
| System | Exec 40.10, DOS 40.3, standalone Gotek boot |
| Engine | Release 68000 code based on `f410144` with diagnostic instrumentation |
| Games | 389,260 bytes, 3,973 archives, 2,904 groups, CRC32 `F321A941` |
| Clock | 709,379 EClock ticks/s. Divide ticks by 709,379 for seconds. |
| Outcome | PASS for completed checks. RAM: and DF0: mounted. No Workbench: volume, so IDE/CF was skipped. |

The disk staged the driver and catalogue in RAM: before timing. Each reference
pass opened a fresh catalogue and one search session with an 11,616-byte
candidate budget. READY excludes floppy staging, the independent raw read,
searches and output. The run used no remote polling. The machine's calendar
was unreliable, so identify the result by CPU, run number and payload.

Only this A500+ has supplied physical Lab 2.0 data so far. Do not extrapolate
ratios to 020/030/040 machines, stock 2 MiB systems or mechanical floppies.
The previous connected 44.14 s result involved different storage, software
and session settings. The difference cannot be assigned to networking alone.

## Reference results

Seconds. Each median is taken from the three raw observations for that row.
Stage medians can differ slightly from the directly measured total when added.

| Operation | Pass 1 | Pass 2 | Pass 3 | Median | Original reference |
|---|---:|---:|---:|---:|---:|
| Raw RAM: read | 0.354 | 0.354 | 0.354 | 0.354 | 0.36 |
| Open and validate | 11.683 | 11.693 | 11.696 | 11.693 | 11.58 |
| Search preparation | 9.824 | 9.824 | 9.824 | 9.824 | 9.84 |
| **READY** | **21.507** | **21.517** | **21.520** | **21.517** | **21.42** |
| Blank browse | 1.367 | 1.372 | 1.367 | 1.367 | 1.38 |
| Starts with Lotus | 0.019 | 0.020 | 0.019 | 0.019 | 0.02 |
| Contains Lotus | 5.376 | 5.375 | 5.373 | 5.375 | 5.38 |
| Exact Lotus | 0.019 | 0.019 | 0.019 | 0.019 | 0.02 |

READY varied by 13 ms across the three passes. Its median is 97 ms (0.45%)
above the original reference. This is reassuring agreement, though it cannot
isolate instrumentation overhead. The original 50 Hz timer resolved only
20 ms. Use EClock ticks for short comparisons.

## Where startup time goes

The following table is generated from the three physical RAM passes. Shares
use median READY as the denominator. The opening and preparation stages occur
in sequence. The raw transfer control and query times are outside this budget.

| Stage | Driver label | Median ms | Share of READY |
|---|---|---:|---:|
| Header and file setup | `header` | 30.39 | 0.14% |
| Section allocation and sorting | `segment_alloc_sort` | 4.24 | 0.02% |
| Section seeks and reads | `section_seek_read` | 547.42 | 2.54% |
| Offset allocations | `offset_alloc` | 0.65 | 0.00% |
| Count display records and allocate offsets | `count_display_alloc` | 305.56 | 1.42% |
| Prefix directory | `prefix` | 65.66 | 0.31% |
| Titles and variant ownership | `titles_and_owners` | 2,628.90 | 12.22% |
| Display records | `display` | 790.16 | 3.67% |
| Variants and archives | `variants_archives` | 2,365.73 | 10.99% |
| Dictionary | `dictionary` | 11.59 | 0.05% |
| Definitions | `definitions` | 432.73 | 2.01% |
| Extensions | `extensions` | 4,504.29 | 20.93% |
| Close and finish open | `close` | 2.53 | 0.01% |
| Session allocation and initialisation | `session` | 2.26 | 0.01% |
| Prefix exceptions | `prefix_exceptions` | 1,178.16 | 5.48% |
| Count distinct aliases | `alias_count` | 4,316.49 | 20.06% |
| Populate alias list | `alias_fill` | 4,325.89 | 20.10% |
| Candidate allocation | `cache_alloc` | 0.46 | 0.00% |
| Finish setup | `setup_finish` | 0.34 | 0.00% |

The five largest rows account for about 84% of READY. Reading the sections
takes 0.547 s, or 2.5%. Improving storage alone has little leverage on this
RAM-based result. The floppy measurements below tell a different story.

### 1. Avoid rediscovering the same search information

In [search.c](../src/catalogue/search.c), `prepare_exceptions()` examines
2,904 titles. Then `prepare_alias_exceptions()` examines 2,161 display records
twice, counting and then filling the list. Each pass fetches the raw title
and compares normalised spellings. This means 7,226 record visits before the
first query, excluding the associated lookups.

| Setup experiment | Elapsed | What it tests |
|---|---:|---|
| Normal automatic setup | 9.824 s | Median of three reference passes |
| Zero candidate budget | 9.820 s | Single additional run. Scans still happen. |
| Reuse four alias IDs | 2.818 ms | Single additional run, 1,999 ticks. Both discovery scans bypassed. |

The replay copied four IDs learned by a previous setup of this exact catalogue.
It relied on knowing there were zero raw-prefix exceptions. It did not read,
authenticate or validate a new on-disk index. The first run still had to pay
for discovery. Substituting the replay time gives a **best-case illustration
of 11.696 s READY** if open stays unchanged. This is not a production result.

**First experiment:** retain v1 and collect distinct aliases in one pass,
using a small bounded growable list at setup with a complete-scan fallback.
Removing one alias pass has a gross opportunity of about 4.3 s. Measure the
net saving including allocation and copying. Alternatively collect during
reader validation, but count the time spent there in READY.

**Higher ceiling:** generate ordered prefix exceptions and alias IDs in the
writer. Four 32-bit IDs occupy 16 bytes here, before counts, policy version,
offsets and alignment. Other packs may need more. Use an explicit format
revision or a defined optional feature. Keep v1 behaviour for existing images.
Check ranges, order and policy compatibility before using a list. Verify
completeness against exhaustive results at build/install time. If coverage
cannot be established, retain the safe discovery or exhaustive path.
Never hardcode this pack's four aliases or assume zero exceptions globally.

### 2. Profile definition lookup inside extension validation

At 4.504 s, extension validation is the largest single reader phase, about
38.5% of open. This covers more than definition lookup. It also checks block
lengths, references, padding, fact fields and qualifiers. The 129,656-byte
section is a third of the file. Size alone does not explain CPU cost.

A read-only traversal of the benchmark Games.cat found 3,973 extension blocks,
8,014 facts and 111 definition records. Following the successful lookup
branches of [reader.c](../src/catalogue/reader.c) gives **2,123 calls** to
`find_definition()` for 111 distinct field/ID pairs. Each starts at the first
definition. Summing the one-based position of each match gives **29,761
record visits**. These are derived counts for this file, not measured times.

To reproduce, walk the definitions in file order and map each (field, ID)
to its position. Count nonzero platform IDs in both block header slots,
nonzero fact IDs and nonzero person qualifiers resolved as modifications.
Count repeated references each time. Other qualifier checks do not all use
the dictionary.

Measure the lookup share with diagnostic counters and a paired comparison.
Prototype a small temporary index keyed by both field and ID during open.
Compare a bounded last-hit cache with sorted lookup if needed. Include index
construction in open time and report extra peak RAM. Keep the linear fallback
and rejection of invalid references. Do not budget the full 4.504 s as savings.

### 3. Separate necessary work from repeated validation

Titles and variant ownership take 2.629 s. Variants and archives together take
2.366 s. The timers combine several operations, so assigning all five seconds
to validation would be misleading. The reader builds offsets and ownership
tables that later accessors depend on.

Measure title ordering, prefix range checks, ownership writes, archive suffix
checks and extension-reference consistency separately. Look for repeated
decoding of big-endian lengths and repeated traversal before changing storage.
The earlier rewrite already eliminated a per-variant rescan of the extension
stream. Preserve the consecutive-reference and final-count checks that
replaced it. See the [decision history](DECISIONS.md).

## Search performance after startup

| Workload | Physical result | Interpretation |
|---|---:|---|
| Blank browse | 1.367 s | 2,904 groups, median of three |
| Contains Lotus | 5.375 s | 3 groups, median of three |
| Contains Worms | 5.337 s | 3 groups |
| Contains Mario | 5.365 s | 1 group |
| Contains The | 5.087 s | 170 groups |
| Missing title | 5.335 s | 0 groups |
| Starts with Lotus | 20.33 ms/query | 13 uncached operations |
| Exact Lotus | 19.72 ms/query | 13 uncached operations |
| Identical Contains Lotus repeat | 2.89 ms/query | 87 operations with a primed cache |
| L → Lo → Lot → Lotu → Lotus | 149.92 ms total | 29.98 ms/query without candidate cache |
| Same typing sequence | 357.13 ms total | 71.43 ms/query with candidate cache |

The additional distinct Contains examples were each run once. All include
matching and counting, not GUI redraw. Similar costs for a miss and a broad
match suggest traversal and comparison dominate. The experiment did not time
each character operation separately.

- **Blank browse:** return the known group count and page directly by title
  index. Test partial pages, end-of-list, stale continuations and the next
  typed query. A virtual full range must never become a partial candidate set.
- **Contains:** compare the existing exhaustive path with raw-title scanning
  plus the compact distinct alias list. Then try a contiguous pre-normalised
  key buffer if needed. Measure setup cost, resident bytes and first versus
  later queries. Preserve the exhaustive implementation as the oracle.
- **Starts with:** the cached sequence took 2.38 times as long as direct
  prefix lookup in this sample. Test bypassing candidate filtering when the
  prefix directory gives a smaller range. The cached run also used replayed
  alias IDs. Repeat both with identical setup before changing defaults.
- **Exact and repeats:** leave the working lookup path alone for now.
  Repeating identical text is very different from typing a new substring.
  Include edits, deletions, mode changes and previously invisible results.

## CRC32 and media experiments

All three implementations returned `F321A941`. The stored checksum occupies
bytes 60–63 and is treated as zero during calculation. A deliberate in-memory
bit flip was detected by the byte-table check and restoring it restored the
expected checksum. No catalogue on disk was altered.

| CRC32 over 389,260 resident bytes | Table | Elapsed | Finding |
|---|---:|---:|---|
| Bitwise | 0 B | 42.986 s | Current algorithm is expensive where explicitly used |
| Four-bit lookup | 64 B | 14.762 s | Smaller table, slower than a full normal open |
| Eight-bit lookup | 1,024 B | 9.686 s | 4.44× the bitwise throughput |

Use the byte-table approach first in a verification/build prototype. The
observed saving of **33.30 s per equivalent full CRC pass** is a computation
comparison. It does not include surrounding file operations or imply a
33-second saving at startup. Ordinary open does not compute this CRC today.
Test one-shot and incremental updates against existing files, empty input,
split checksum fields, short reads and damaged images. Retain the same format.

### Storage strategies, seconds

These are single trials from the separate media suite. Compare within each
row. The RAM full-open control here was 11.613 s, distinct from the 11.693 s
three-pass median above.

| Medium | Raw read | Read + resident CRC | + prototype indexes | Streaming CRC | Two reads + CRC | Current open |
|---|---:|---:|---:|---:|---:|---:|
| RAM: | 0.354 | 10.039 | 10.761 | 10.073 | 10.426 | 11.613 |
| Gotek DF0: | 23.342 | 33.377 | 34.100 | 38.426 | 60.675 | 38.061 |
| Workbench: | — | — | — | — | — | — |

The index column adds three separate measurements. The prototype allocates
scratch space, checks selected lengths and IDs, builds title, owner and
display offsets, logs the last entries and frees the arrays. It assumes the
Games counts and does not return a usable reader. It omits substantial
structural checks and all search setup. Neither streaming nor the two-read
measurement includes index construction. No fully equivalent CRC-based
reader was tested.

### Ideas to set aside and why

| Idea | Evidence and decision |
|---|---|
| Trust a matching embedded CRC and skip structural checks | The partial estimate leads by only 0.852 s on RAM: or 3.961 s on DF0:. Missing safety checks could consume this margin. CRC cannot prove safe structure or authenticate deliberate edits. Keep ordinary structural validation. |
| Add a second disk pass at startup | 60.675 s on Gotek versus 38.061 s for current open. Reserve full verification for creation, replacement or explicit checks. |
| Always interleave CRC and reads | On Gotek, streaming took 5.049 s longer than reading first and then checking. Different chunk sizes and device behaviour could contribute. Do not generalise this to CF. |
| Replace stdio with native I/O everywhere | Native Read took 350 ms versus 354 ms for a single fread on RAM:. That 4 ms difference is too small to justify a rewrite here. |
| Force a single contiguous allocation | Section seeking and reading cost about 547 ms on RAM:. Trading away tolerance of fragmented memory for a possible fraction of a second is unattractive. Revisit on measured slow storage. |
| Disable all caches | Removing candidate storage left setup at 9.820 s. Discovery dominates. Repeated Contains benefits from caching. Test policy by mode. |
| Change CPU-specific code first | No instruction-level evidence yet. Remove redundant passes in portable C before spending effort on assembly or separate builds. |

On RAM:, the 4/16/32/64 KiB fread controls took 488/389/369/360 ms.
On Gotek, one fread took 23.342 s, 4 KiB reads took 22.980 s and native
Read took 23.196 s. A small difference in one trial is not a ranking of
drivers. The no-hard-drive boot leaves installed-storage performance open.

## Recommended experiment order

The [two-machine priorities](BENCHMARKS.md#revised-optimisation-priorities)
supersede the initial A500+ ordering below. The regression criteria still apply.

1. Change one variable at a time. Start with one-pass alias preparation and
   compare it with writer-generated exceptions. Measure the whole READY
   interval so work moved into open is still counted.
2. Add direct blank browsing and measure the first and last page. Separately
   prototype the compact alias path for Contains. Compare cold queries,
   repeats and incremental prefixes with and without candidate caching.
3. Count and isolate definition lookups, then measure a temporary index.
   Split combined title/owner and variant/archive stages only as needed.
4. Benchmark byte-table CRC in the explicit verifier and writer. Keep this
   change independent of the normal reader and measure end-to-end verification.
5. Repeat the same disk on other CPUs and a mounted IDE/CF volume when
   available. Preserve separate logs by CPU, run, build and storage. Never
   pool emulator and hardware results.

For each change require identical ordered group identities, counts, aliases,
pagination and all 5,121 archive round trips across the five packs. Retain
T01–T34, malformed-file rejection, cancellation, zero-budget and allocation
failure tests. Compare three fresh passes, record the range as well as the
median, and report code size, peak memory and largest allocation. Keep
query loops resident and allocation-free. Confirm gains on physical hardware
before changing the reference. No algorithm or format change is approved by
this report.

### Additional memory observation

Chip free stayed at 2,028,376 bytes. Fast free fell from 7,750,720 to
7,684,512 bytes (66,208 bytes), and the largest Fast block fell by 449,464
bytes. These system snapshots bracket the entire diagnostic suite including
log and filesystem activity, not an isolated reader lifetime. Check repeated
runs and allocator counters before calling this a leak. Do not use this
expanded machine to claim 2 MiB qualification.

## Original evidence

The following is the complete ASCII report read from the physical test disk.
The calendar is not used for identification. The diagnostic executable and
ADF remain local assets. The benchmark-only code came from `build/gotek/v2/`
and is separate from the production build.

- Lab executable SHA-256: `b5206130a5020caa81dbdc524e6c6b8750eb8121706815b55f151142572e4451`
- Report SHA-256 (4,078 bytes, LF): `5cb16470d60b0022360b0de9ee1744683c1fae6f69fd7ab6ca72a2f79a0b7278`

<details>
<summary>Expand the physical 68000 run, including raw EClock ticks</summary>

```text
[WHDFetch]
Lab=2.0
Engine=f410144
Run=1
CPU=68000
AttnFlags=0
FPU_flags=0
Exec=40.10
DOS=40.3
VBlank_Hz=50
EClock_Hz=709379
DateStamp=107,79,732
Games_bytes=389260
CRC32=f321a941
Archives=3973
Titles=2904
Units=EClock_ticks
Chip_total=2096128
Fast_total=8388608
Start_chip=2028376
Start_fast=7750720
Start_largest_chip=2028352
Start_largest_fast=7733800
Volume_0=Ram Disk
Volume_1=AmiTest
Device_2=RAM
Device_3=CON
Device_4=RAW
Device_5=SER
Device_6=PAR
Device_7=PRT
Device_8=DF0

[RAM_pass_1]
header=21713
segment_alloc_sort=3009
section_seek_read=423725
offset_alloc=872
count_display_alloc=173158
prefix=72978
titles_and_owners=1841796
display=560050
variants_archives=1678200
dictionary=8831
definitions=307775
extensions=3192964
close=2439
session=1591
prefix_exceptions=835762
alias_count=3063962
alias_fill=3066809
cache_alloc=524
setup_finish=244
Raw read=250931
Open+validate=8287401
Prepare=6969016
READY=15256417
Blank=969968
Starts Lotus=13794
Contains Lotus=3813839
Exact Lotus=13676

[RAM_pass_2]
header=21560
segment_alloc_sort=3001
section_seek_read=386705
offset_alloc=464
count_display_alloc=218573
prefix=46577
titles_and_owners=1864883
display=563560
variants_archives=1677135
dictionary=8225
definitions=304892
extensions=3197385
close=1795
session=1602
prefix_exceptions=835907
alias_count=3062029
alias_fill=3068699
cache_alloc=324
setup_finish=244
Raw read=250947
Open+validate=8294646
Prepare=6968929
READY=15263575
Blank=973033
Starts Lotus=13966
Contains Lotus=3812792
Exact Lotus=13693

[RAM_pass_3]
header=21126
segment_alloc_sort=3591
section_seek_read=388328
offset_alloc=464
count_display_alloc=216758
prefix=45970
titles_and_owners=1869112
display=560526
variants_archives=1678574
dictionary=8225
definitions=306968
extensions=3195252
close=1794
session=1602
prefix_exceptions=835747
alias_count=3061876
alias_fill=3069077
cache_alloc=325
setup_finish=243
Raw read=250800
Open+validate=8296579
Prepare=6968994
READY=15265573
Blank=970069
Starts Lotus=13227
Contains Lotus=3811834
Exact Lotus=13831

[More_search]
zero_cache_setup=6966070
starts_ticks=187517 count=13 hits=3
exact_ticks=181891 count=13 hits=1
Worms_ticks=3786129 count=1 hits=3
Mario_ticks=3805502 count=1 hits=1
The_ticks=3608926 count=1 hits=170
miss_ticks=3784610 count=1 hits=0
incremental_uncached=106353 queries=5
reuse_4_alias_ids_setup=1999
repeat_ticks=178614 count=87 hits=3
incremental_cached=253337 queries=5

[CRC32]
crc_bitwise=30493360 result=f321a941
crc_table4=10472059 result=f321a941
crc_table8=6870720 result=f321a941
flip_restore=PASS

[RAM]
File=RAM:WHDLab.cat
read_389260=251134
index_last=60858,2903,51200
resident_crc=6869977
index_prototype=512630
read_crc_index_est=7633741
read_4096=346136
read_16384=275629
read_32768=261791
read_65536=255250
read_0=248502
stream_crc=7145229
two_reads_crc=7395915
full_open=8237870

[Floppy]
File=AmiTest:Bench/Games.cat
read_389260=16558596
index_last=60858,2903,51200
resident_crc=7118454
index_prototype=512799
read_crc_index_est=24189849
read_4096=16301501
read_0=16454650
stream_crc=27258595
two_reads_crc=43041368
full_open=26999504
Workbench=SKIP unavailable or cannot stage

[End]
End_chip=2028376
End_fast=7684512
End_largest_chip=2028352
End_largest_fast=7284336

WHDFetch Lab 2.0   CPU 68000   Run 0001   milliseconds
RAM benchmark           1       2       3  Median
Raw read              354     354     354     354
Open+validate       11683   11693   11696   11693
Prepare              9824    9824    9824    9824
READY               21507   21517   21520   21517
Blank                1367    1372    1367    1367
Starts Lotus           19      20      19      19
Contains Lotus       5376    5375    5373    5375
Exact Lotus            19      19      19      19
CRC32  bitwise 42986   4-bit 14762   8-bit 9686
Medium           Read    +CRC +Index*  Stream  2-pass    Open
RAM               354   10039   10761   10073   10426   11613
Floppy          23342   33377   34100   38426   60675   38061
Workbench     --
* Read+CRC+index estimate only. 0 = below 0.5 ms.
PASS - all completed checks matched
```

</details>
