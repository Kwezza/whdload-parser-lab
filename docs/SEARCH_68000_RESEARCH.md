# WHDFetch v2 — Character search on the original 68000

31 December 2026 · Research baseline `rewrite/whdfetch` at `9ade8a3` · Games

**Trial a sequential reader over the existing title records first.** Compare a
portable C matcher with a small optional 68000 routine. Keep the normalised
stream optional. The strongest case for it is repeated short queries, where
skip algorithms have little room to skip. Keep the v2 format frozen.

This report records standalone experiments and proposes work for a future
implementation. [Search behaviour](SEARCH.md), the [v2 format](CATALOGUE_V2_SPECIFICATION.md)
and [recorded decisions](DECISIONS.md) remain in force.

## Decision in numbers

Measured median milliseconds for a fresh Contains `LOTUS` on Fast data.
All four lab variants counted three titles and collected their indices in order.

| Count and first 20 indices | WinUAE 68000 | Physical A600 68040 |
|---|---:|---:|
| C Horspool over raw records | 536.95 | 32.24 |
| C Sunday over raw records | 589.96 | 31.65 |
| Assembly Horspool over raw records | **223.57** | **14.69** |
| Assembly rare anchor over prepared text | **180.63** | **12.79** |

The C trials shared a small assembly verifier for four aliases. The assembly
trials used C for orchestration. These are complete lab counts from a prepared
query, excluding display and catalogue open. The fastest **scan only** took
130.88 ms on WinUAE. The corresponding count took 180.63 ms. Neither measures
time to screen. The emulator's nominal PAL speed has yet to be confirmed on a
physical 68000.

The raw assembly route cleared the 500 ms ambition on `LOTUS` without a folded
copy of the main title text. It took **524.97 ms** on `L`. The prepared count
took **187.93 ms** on `L`. No repeated 68000 count median reached 100 ms.
The 50 ms targets for individual edits, Starts-with, clear and paging require
separate interactive measurements.

## Where the production time goes

The [Stage 5E.1 baseline](CATALOGUE_V2_STAGE5E1.md) measured a 4,280.221 ms
production count with the 80-byte page cache, 0.729 ms to return indices,
18.915 ms for redirected row output and 4,303.209 ms through flush. Without
storage the through-flush interval reached 7,451.670 ms. The earlier diagnostic
measured 4,181.827 ms for an uncached count, 1,345.658 ms to decode all views
and 2,883.663 ms to match previously decoded views. Those separate passes
include their own overhead. The old folded scan took 667.325 ms after about
4,595 ms of decoding and copying. It also changed the matcher and layout.

The new raw and prepared counts are roughly 19 and 24 times shorter than
the earlier 4,280 ms count. **Treat these ratios as motivation for a paired
integration test.** The harness, timing boundaries and runs differ. See
[Stage 5C](CATALOGUE_V2_STAGE5C.md), [Stage 5D](CATALOGUE_V2_STAGE5D.md)
and [Stage 5E](CATALOGUE_V2_STAGE5E.md) for earlier qualification.

### From query to displayed title

1. The [resident reader](../src/catalogue/reader_v2.c) loads core sections,
   checks the structure and closes the file. Ordinary open validates title
   order, descriptors, offsets, prefix boundaries and exceptions. Full image
   CRC and source verification are distinct operations.
2. [whdf_search_v2_query](../src/catalogue/search_v2.c) validates up to 256
   input bytes, removes ASCII space, hyphen-minus and apostrophe, and folds
   only ASCII a–z. Preserve digits, punctuation including `+` and `&`, and
   bytes 0x80–0xFF. Empty input browses all. Embedded NUL and nonempty input
   reduced to nothing are invalid. The current code builds a KMP fallback
   table even for modes that do not use it.
3. A same-mode extension of nonblank Starts-with or Contains may filter a
   complete retained set. Otherwise AUTO searches prefix ranges for Starts-with
   and Exact, or scans every title for fresh Contains. Blank browse uses the
   title count and constructs page ordinals directly.
4. The exhaustive loop checks cancellation every 64 titles and requests a full
   title view each time. The reader clears it, bounds-checks the index and
   offset, decodes big-endian fields via [byte helpers](../src/catalogue/format.c),
   calculates both pointers and derives display length. Contains runs
   streaming KMP on raw bytes, then checks a kind-3 literal if raw failed.
   It increments the count and optionally stores the matching ordinal.
5. The [page API](../include/search_v2.h) verifies generation, position and
   guard. A cached first page avoids another scan. Outside retained coverage,
   scanning can restart at the beginning and skip previous hits. Without a
   cache the third Lotus hit is at ordinal 1522. The
   [browser](../src/cli/catalogue_browse.c) reconstructs only visible displays.
   Archive identity stays attached to the original title and variant records.

### Actual record layout

Games has 2,904 titles and 3,973 archives in 325,072 bytes. The prefix directory
occupies 1,620 bytes, titles 76,808, title offsets 11,616 and exceptions 36.
Variants, archive records, dictionaries, definitions and extensions need no
search-time decoding. Previously observed project peak was 330,879 bytes with
a largest request of 94,242 bytes.

```text
Section 3 entry at 1521 × 4 -> 40822 relative to section 2
Section 2 at 40822             Lotus2
+00  00 00 08 4C               first variant 2124
+04  00 06                     raw length 6
+06  00 02                     variant count 2
+08  01 00                     insert spaces, reserved zero
+10  00 01                     payload length 1
+12  4C 6F 74 75 73 32         Lotus2
+18  05 00                     insert at output position 5, then pad
Next record at 40842           Lotus3
```

For sequential traversal, retain the ordinal and advance by
`align_even(12 + raw_length + payload_length)`. Read the two lengths and
identify aliases. Skip variant fields, view clearing, display sizing and
per-title random lookup. The existing `whdf_catalogue_v2_title_next` checks
the directory and calls the full decoder, so switching APIs alone cannot
deliver this saving. Keep the full reader for public random access and output.

Display kinds 0/1/2/3 occur 743/2,151/6/4 times respectively. Kind 1 inserts
spaces, kind 2 is an equivalent literal, and kind 3 is a separate searchable
spelling. All four section-10 entries are display exceptions in this image.

| Ordinal | Raw | Searchable display |
|---:|---|---|
| 17 | 4DSportsDriving&MasterTracks | 4D Sports Driving and Master Tracks |
| 18 | 4th&Inches | 4th and Inches |
| 182 | ATrain&ConstructionSet | A-Train and Construction Set |
| 500 | ChristophKolombus | Christoph Kolumbus |

The raw spellings occupy 36,232 bytes, aliases 95. Eleven spaces and one
hyphen occur exclusively in aliases. Removing them gives 36,315 bytes across
2,908 spellings. A single length or terminator per spelling gives 39,223
bytes. This is a measured property of the pinned fixture, never a v2 rule.

### Why the inner loop matters

In the archived release browser and [diagnostic](../benchmarks/search_cost.c)
the matcher machine code makes actual calls to the separator and folding
helpers. A source-level trace of `LOTUS` gives 36,325 visited bytes, 36,313
folds and 72,638 combined helper calls, excluding query preparation. At a
nominal 34 clocks per BSR/RTS pair this alone represents about 348 ms at
7.09 MHz before stack arguments or helper bodies. This is a calculation.
Of 36,313 significant bytes, 34,436 arrived with zero characters matched.
The fallback table for LOTUS is all zero. Repetitive patterns such as ABABA
exercise different behaviour.

At 7.09 MHz a full traversal has about 98 clocks per significant byte for
500 ms, 19.5 for 100 ms and 9.8 for 50 ms, including record handling. ASCII
bytes are already numeric. Recoding L from 76 to a smaller number saves no
comparison by itself. Packing only helps if reduced traffic or skipped work
outweighs extraction, alignment and boundary handling. No packed alphabet
was timed.

## Interpreting the measured results (milliseconds)

1. The 2,904 raw titles are already free of ignored separators. All 12 ignored bytes occur in four genuinely distinct aliases. Compute that property during validation, never assume it from a prefix directory. A separator in the middle of a future title would defeat such an assumption. Match aliases separately, merge by ordinal and keep archive identity untouched.
2. On the nominal 68000, the raw sequential KMP kernel with helper calls took 3,036 for LOTUS. Inline checks took 1,748 and a mapping table took 1,496. The helper baseline is a lab reconstruction, not a replay of the complete production reader. It provides strong evidence for moving calls out of the byte loop. The table maps a–z to A–Z, the three separators to zero and all other nonzero bytes to themselves. A zero mapping must be skipped in the general path. Never clear ASCII bit 5 indiscriminately, which changes digits, punctuation and high bytes.
3. On separator-free raw text, trying every legal start with inline case folding took 905, table folding took 813 and a direct upper-or-lower first-byte test took 706. The last test compares with the same byte twice for nonletters in this prototype. A one-byte literal path can specialise further. The C rare-position loop took 866. Avoiding tests matters only if it offsets extra indexing.
4. On the folded stream, KMP took 971 and plain first-byte search took 500. A two-byte gate took 503. NUL plus strlen took 649. That is a comparison with a length pass, not a test of every possible sentinel algorithm. A length byte allows immediate short-title rejection, a bounded start count and direct advancement after an early hit. Define an escape or use the raw path for oversized records. Neither separators nor record boundaries may be crossed by a match.
5. The 68000 C word and longword variants took 655 and 658. Inspect lab.asm to see compiler-generated byte copies. With native aligned instructions and byte fallback on odd starts the corresponding totals were 160 and 151 versus 150 for the comparable byte assembly. Only the verification stage changes. There is little work left to accelerate after the first byte rejects a position. Unaligned native word loads would be invalid. These results do not exclude other vector-like algorithms.
6. With LOTUS, a rare-position search checks U at offset 3 and verifies the entire window on a hit. The 24,710 actual probes include 742 U hits versus 1,282 L hits. The legal maximum before stopping early is 24,712. IK+ is a particularly clear example, with six plus hits versus 2,125 I hits. For LO the selected anchor is already L. Compare the same executable and comparable loop shapes. Rare C took 652 versus 500 for plain, while rare assembly took 131 versus 150. The second executable's rare control measured about 146. A fixed query position never changes match semantics if every legal start remains covered.
7. Horspool aligns the last byte and derives the next shift from that position. For LOTUS the shifts for L, O, T and U are 4, 3, 2 and 1. Other bytes shift 5. Sunday uses the byte after a failed window and defaults to 6, with an explicit final-window guard. The Games fixture required 6,675 and 6,099 probes respectively. Fewer probes did not guarantee a faster kernel. Prepared C took 356 and 363. Repeated letters can force unit shifts and repeated partial verification. Keep KMP for adversarial long patterns or where streaming over separators makes random access unattractive.
8. Direct assembly on raw records used the two aligned length fields to advance. Its table-folded anchor took 255 versus 160 for raw Horspool. The latter lost badly for L and E. Start comparisons with a one-byte or two-byte anchor and try Horspool from three characters. This is a proposed crossover for testing, not a universal threshold.
9. WinUAE Chip placement changed prepared rare assembly from 131 to 135 and raw Horspool from 160 to 171. On the A600, prepared rare changed from 10.98 to 27.94 and raw Horspool from 12.79 to 20.74. Bus traffic and the cache configuration make target-specific measurements essential. The A600 data cache was disabled. No cache on/off experiment was done.

## Memory and lifecycle

All trials add zero database bytes and require no new offline generation step. The prepared stream needs 39,223 bytes for 2,908 lengths and 36,315 characters. The diagnostic stores the four aliases contiguously at the end and associates them with known ordinals. The equivalent raw path can use 87 bytes of folded alias strings and four ordinals for this pack. A 256-byte folding table can be constant. A 256-byte shift table is sufficient for these queries. At the full 256-byte contract, a Sunday default shift can reach 257, so widen entries, saturate safely or dispatch to a different routine. The rare selection can use a 256-byte rank table derived once or fixed heuristics. Ties change speed only.

In the two repeated Fast runs, preparation from resident records cost 668–745 on WinUAE and 36–37 on the A600. These single setup observations include folding and writing the stream. They exclude catalogue opening. A 39 KB contiguous allocation may fail even with sufficient total memory. Keep it optional, support shorter blocks, and admit the cache only when use justifies preparation. Generating a persistent optional stream would add at least 39,223 file bytes plus descriptors, validation and potential alignment. It is unnecessary for a first trial. A runtime stream leaves identical offline PC and Amiga builds unchanged.

## Evidence quality

See Appendix C for exact timing boundaries. Three repeats reveal large stalls. One native word LOTUS sample lasted about 1,035 ms and the other two about 145 and 160. No outliers were deleted. Rankings separated by a few milliseconds are unresolved. The benchmark provides no direct evidence for screen latency, an unexpanded machine or a physical A500+. The appropriate next test is alternating full-engine queries with no host polling during each batch, identical result policy, and an independent physical 68000 run.

## Count and first page

Appendix A contains the full count comparison. With Fast data, query tables where needed, chunk cancellation reads, alias merge, total and up to 20 ordered indices, the 68000 LOTUS medians were 180.63 prepared assembly, 223.57 direct raw assembly, 536.95 direct raw C Horspool and 589.96 direct raw C Sunday. The A600 measured 12.79, 14.69, 32.24 and 31.65 respectively. Raw C here uses the shared assembly verifier for four aliases. Page rendering and the production API remain outside timing.

For repeated LOTUS scans alone, the observed 42.94 ms saving per prepared count would repay 668–840 ms of setup after roughly 16–20 scans. L saved 337.04 ms against raw Horspool, suggesting 2–3 scans, though a simple raw anchor would make a stronger comparison for short keys. These are calculated scenarios. Incremental narrowing will change them. Loading the extra stream at every launch is hard to justify on this evidence.

None of the repeated 68000 count medians reached 100 ms. With a 50 ms key budget, use stored results or index lookup to reduce the work rather than running another full scan. A 363-byte Games result bitmap and a 14,157-byte set of 39 unpadded per-character bitmaps are useful next experiments. A single-character bitmap can give exact membership. Multi-character intersections need spelling verification. Retain a previous result only if complete. A saved page cannot stand in for a complete set.

## Recommended implementation sequence

### 1. Establish a production comparison before changing AUTO

Keep the [existing API](../include/search_v2.h), caller-owned page buffers,
normalisation and exhaustive implementation as the oracle. Add a test-only
way to select each candidate independently. Replay the same queries in both
directions and compare complete ordered title ordinals, page boundaries,
totals and inspected archive identities. A matching count alone can hide
a lost alias and an extra false positive. Measure open, lazy setup, first
count, first indices, first output and repeat queries independently.

### 2. Remove redundant reader work in portable C

Give the search code a private read-only traversal of validated records.
Keep section ownership in the reader. Use checked wide arithmetic for
record progress and final bounds. During existing validation, establish
whether any raw title contains ignored separators. Start with a catalogue
flag and fall back to the existing streaming matcher on unsafe packs.
Later consider per-record exceptions if measurements warrant it. A
prefix-only test cannot detect a separator in the middle of a title.

Compare kind-3 payloads at their ordinal only if the raw spelling missed.
Never concatenate spellings, globally substitute AND for &, or merge two
different ordinals with equal folded text. Avoid copying aliases unless
measurements favour it. Emit directly into existing result handling or use
bounded batches. This removes the lab's full flag sweep. Keep the session
allocation-free during queries and pages. Use the project memory API for
optional session or catalogue allocations and release on failure, close
and pack switch. A zero budget must still give the correct result.

### 3. Select the matcher by work it can skip

* Keep blank, Starts-with and Exact on their current semantics. Avoid building
  unused KMP tables. For fresh Contains, try a single-byte anchor for one or
  two significant query bytes and case-aware Horspool from three. This
  crossover is provisional. Use the appendix tables to choose
  regression cases. Check the last legal start and overlapping matches.
* Treat table indices as unsigned. Only fold ASCII letters. For general
  streaming comparison skip zero table outputs. For direct fixed windows
  require contiguous searchable bytes. Ignored separators invalidate the
  fixed-offset assumption. Keep KMP available for these and for long or
  repetitive inputs. Compare O(n + m) streaming work with O(nm) worst-case
  repeated window verification. Never allow a zero shift.
* Compare the resulting C against an optional assembly routine with the same
  input bounds and output contract. Keep cancellation, errors, alias handling
  and storage policy in C. Check register preservation, stack use, odd
  addresses, zero counters, signed 16-bit displacements, long records and
  tail bounds. Fall back to portable C outside proven limits. Inspect vbcc
  output for helper calls, spills, byte copies and expensive arithmetic.
  Preserve the portable reader's safe byte decoding on other hosts.
* Do not require assembly for a correct build. Advance it only if a paired
  end-to-end gain justifies maintaining a second implementation.

### 4. Improve interaction independently of the matcher

| Typed text | Starts-with titles | Contains titles |
|---|---:|---:|
| L | 113 | 1,332 |
| LO | 24 | 144 |
| LOT | 5 | 10 |
| LOTU | 3 | 3 |
| LOTUS | 3 | 3 |

An 80-byte page retains 20 Amiga ordinals. For this sequence the first three
Contains queries need fresh searches before LOT can supply a complete set.
A full packed list would visit 2,904, 1,332, 144, 10 and 3 candidates. A
bitmap still has traversal overhead. Choose between a fresh prefix lookup
and filtering a large previous set by measuring both. Retain the current
page default until an integrated comparison supports changing it.

* Starts-with and Exact use 269 folded raw prefix groups. LO is group 142,
  section-2 bytes [40228, 40862), ordinals [1499, 1523). Two lower-bound
  lookups currently decode 12 views each to locate 24 candidates. Compare
  section-3 offsets directly, then traverse the bounded range. Preserve
  section-10 merging even when the ordinary range is empty.
* Reuse an unchanged normalised query when mode and catalogue also agree,
  respecting generation and continuation semantics. Never narrow Exact on
  append or filter from a truncated page. For backspace restore a complete
  saved state keyed by catalogue, mode and normalised query, or search again.
  A 363-byte bitmap covers Games. Four histories require 1,452 payload bytes.
* Consider a session cursor for uncached forward pages. Preserve ordering,
  exception progress and guards on restart or cancellation. Check the
  callback at bounded intervals and within exceptionally long records.
  Do not publish partial results as a valid complete set.
* The current query API promises a total. Showing a first page while counting
  needs an explicit pending/complete contract. Coalesce superseded keystrokes
  in the client and keep UI out of the engine. Three-hit LOTUS cannot fill
  a 20-row page early. Measure sparse hits, misses and broad queries separately.
  Stage 5E.1 clear took 99.25 ms through flush despite a sub-millisecond
  blank count. Profile output separately before optimising blank search.

### 5. Measure optional storage against whole sessions

A proposed small payload is 256 bytes of folding data, 256 of shifts, 87
for the four folded aliases including lengths, eight for four packed ordinals
and 80 for a page, totalling **687 bytes**. This estimate excludes existing
session state, allocator overhead, alignment and any additional scratch.
It assumes short shifts and pack-sized ordinals. It is not a measured peak.
A fixed constant table also costs resident executable space.

| Additional budget | Candidate to compare | Reason |
|---|---|---|
| 0 | Sequential C with existing query scratch and general fallback | Establish the minimum-memory floor |
| 256 B | One folding table or one short shift table | Isolate the benefit of each |
| 1 KiB | Small raw path above, or bitmap and folding table | Compare query cost with reuse |
| 4 KiB | Several complete bitmap histories | Restore broader queries on backspace |
| 8 KiB | 5,808-byte packed list plus small tables | Cheap sparse iteration and paging |
| 16 KiB | Per-character bitmaps | Exact single-character membership |
| 32 KiB | Character maps plus selected pairs or history | Target common edits within a fixed ceiling |
| 64 KiB | Lazy folded stream or hybrid pair postings | Compare scanning against filtering |
| 128 KiB | Trigram postings and directory | Verify very few candidates on longer queries |
| Larger | Combined indexes only after measuring reuse | Avoid needless launch and fragmentation costs |

Calculated Games index sizes below exclude directories, working sets and
allocation overhead. None of these indexes was timed in CharLab31.

* 39 observed characters, 26,047 distinct character/title associations.
  39 × 363 = 14,157 bytes of bitmaps, or 14,196 with 364-byte rows.
  Intersecting L, O, T, U and S leaves 1,332, 856, 486, 192 and 146
  candidates respectively. Verify order, adjacency, repeated characters and
  spelling boundaries on every survivor of a multi-byte query.
* 847 distinct pairs and 32,313 pair/title associations give 64,626 bytes
  of 16-bit postings. Choosing the smaller of a list and a 364-byte bitmap
  per pair gives 56,022 bytes before the directory. LO, OT, TU and US have
  144, 99, 87 and 112 titles. TU alone leaves 87 to verify. All four intersect
  to three on this fixture, with no guarantee for another query.
* 4,984 distinct triples and 30,277 triple/title associations give 60,554
  posting bytes before a larger directory. LOT, OTU and TUS have 10, 5 and
  6 titles. OTU also occurs in two Teenage Mutant Hero Turtles titles across
  the Hero/Turtles boundary. Always verify the complete query.
* Build optional structures at runtime first. Count and fill postings in
  bounded passes if later generated offline. Price the extra passes, file
  reads, validation and largest block on both PC and Amiga. A future section
  must be independently skippable, deterministic and incapable of changing
  results when absent. Keep building offline from local inputs.

### 6. Acceptance criteria before adoption

1. Run host differential tests across all five packs, synthetic alias-only
   hits, raw and alias double hits, alternate prefixes, case-only identities,
   internal separators, punctuation, high bytes, overlaps, misses, last-byte
   hits and odd addresses. Include 255/256-byte queries, long legal records,
   rejected input, empty catalogues and repeated query edits.
2. Exercise disabled, page, bitmap and packed policies, forced failures,
   insufficient and fragmented memory, cancellation and retry, stale
   continuations, interleaved sessions, switch and close. Check tracked
   builds for leaks, largest request, peak and stack. Time release builds
   without tracking. Verify no query-time I/O, no archive changes and
   byte-identical v2 output from both builders.
3. Alternate baseline and candidate order, cold and repeated sessions,
   recording sample ranges and medians. Confirm CPU, cache, allocation
   placement and executable hashes. Include actual Chip-only 2 MiB and
   Fast configurations, with no host polling during timed batches.
   Qualify physical 68000 timing separately under [BENCHMARKS.md](BENCHMARKS.md)
   using the standalone Gotek boot, RAM disk, networking and Amigent inactive.
4. Evaluate the 500 ms count ambition over a query distribution. Record
   worst cases, first visible output, 100 ms stretch target and 50 ms edits,
   Starts-with, clear and paging separately. Prefer the smallest reliable
   improvement after search latency and opening cost are measured. Keep
   existing defaults until correctness and memory evidence are complete.

## Appendix A — Count and first-page results

Times in ms. n is the number of passes per method. Only n=3 rows are medians.

|Machine|Query|Hits|n|C raw Horspool|C raw Sunday|ASM prepared anchor|ASM raw Horspool|
|---|---|---:|---:|---:|---:|---:|---:|
|WinUAE6804|LOTUS|3|3|536.95|589.96|180.63|223.57|
|WinUAE6804|L|1332|3|996.26|944.83|187.93|524.97|
|WinUAE6804|LO|144|3|809.43|892.61|219.43|425.84|
|WinUAE6804|LOT|10|1|675.58|1885.91|229.06|294.51|
|WinUAE6804|LOTU|3|1|589.18|634.68|197.87|267.06|
|WinUAE6804|E|2052|3|871.12|899.40|175.13|436.36|
|WinUAE6804|ER|779|1|789.05|906.02|385.19|391.78|
|WinUAE6804|THE|170|1|666.87|768.54|196.43|298.08|
|WinUAE6804|MANSION|1|1|503.10|522.04|179.71|178.57|
|WinUAE6804|ZZZZZZ|0|3|479.31|523.75|163.37|181.95|
|WinUAE6804|IK+|1|1|776.70|732.20|190.53|286.53|
|WinUAE6804|4THANDINCHES|1|1|397.30|391.48|113.57|138.11|
|WinUAE6804|&|104|1|1220.45|1119.83|203.56|680.61|
|WinUAE6804|KOLUMBUS|1|1|444.50|478.50|152.22|164.19|
|WinUAE6804|ABABA|0|1|536.97|618.63|347.09|220.31|
|A600|LOTUS|3|3|32.24|31.65|12.79|14.69|
|A600|L|1332|3|56.26|48.28|12.71|40.74|
|A600|LO|144|3|46.97|45.85|17.03|31.82|
|A600|LOT|10|1|37.58|40.89|16.23|22.23|
|A600|LOTU|3|1|34.38|34.37|13.24|17.80|
|A600|E|2052|3|48.95|43.50|11.98|32.60|
|A600|ER|779|1|44.72|45.49|16.45|29.58|
|A600|THE|170|1|38.21|39.46|14.32|22.28|
|A600|MANSION|1|1|28.43|28.80|11.52|12.75|
|A600|ZZZZZZ|0|3|28.35|27.73|11.18|11.66|
|A600|IK+|1|1|36.29|38.95|14.22|20.61|
|A600|4THANDINCHES|1|1|23.76|24.20|6.61|7.62|
|A600|&|104|1|67.16|57.49|15.07|54.16|
|A600|KOLUMBUS|1|1|26.34|26.16|9.46|10.93|
|A600|ABABA|0|1|31.03|31.16|12.20|14.49|

## Appendix B — Character scans and calculated probes

helpers uses separate separator and uppercase functions with KMP. inlineK performs the same checks inline. tableK uses a 256-byte table with zero marking a separator. All three traverse raw records directly. inlineS and tableS try legal starting positions on separator-free raw strings. dual tests the first byte against upper and lower ASCII, then table-folds subsequent bytes. rareRaw anchors at a low-frequency position and table-folds. Raw paths use already folded aliases. The portable header reader assembles big-endian lengths from bytes.

plainK, plain and rare are KMP, first-byte scan and fixed rare-position scan on a length-prefixed folded stream. pair compares the first two bytes explicitly. word and long use guarded memcpy to local scalars and let vbcc select instructions. nul uses strlen followed by the plain matcher. bmh checks the end of the candidate and shifts by the Horspool table. sunday shifts by the character just beyond the window when one exists. Shift tables are outside kernel timing.

asm and asmRare use CMP.B with postincrement and DBEQ over legal first or rare anchors. On a hit CMPM.B and DBNE verify the full spelling window. nativeW and nativeL retain the first-byte scan and use an actual CMP.W or CMP.L only on even candidate addresses, with byte verification on odd addresses and for any tail. rawAsm uses a table-folded anchor directly on title records. rawBMH uses native aligned header reads, a case-aware shift table and direct folded comparison. rawC_H and rawC_Q are the portable C Horspool and Sunday raw kernels in the count trial, with a shared assembly routine for four aliases. packCount and rawCount are the chunked assembly anchor and raw Horspool trials.

The original MC68000 has a 16-bit bus. A longword takes two data transfers. Even alignment is mandatory for native word and longword memory operands. A nominal common miss for CMP.B (An)+,Dn and DBEQ costs about 8 + 10 clocks before contention. See the [Motorola user's manual, chapter 8](https://www.silicon-ark.co.uk/datasheets/M68000-user-manual-9th-edition-motorola.pdf#page=123) and the [Amiga hardware manual on memory sharing](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node0005.html).

All times are guest EClock milliseconds. Each table cell gives a median of three complete spelling scans. A dash means the combination was skipped. The asmRare rows use the first executable. The second executable repeats this control in timings.csv.

### LOTUS

|Method|68000 Fast|68000 Chip|040 Fast|040 Chip|
|---|---:|---:|---:|---:|
|helpers|3036.41|—|160.07|—|
|inlineK|1747.71|—|82.39|—|
|tableK|1496.42|—|70.38|—|
|inlineS|905.17|—|48.81|—|
|tableS|812.89|—|42.55|—|
|dual|706.21|704.25|39.63|61.79|
|rareRaw|866.27|—|41.90|—|
|plainK|971.31|—|47.67|—|
|plain|500.38|518.50|30.18|47.73|
|rare|651.70|—|28.47|—|
|pair|503.18|—|30.20|—|
|word|654.65|—|47.81|—|
|long|658.41|—|47.24|—|
|bmh|355.56|369.38|23.17|29.46|
|sunday|363.38|365.46|22.98|32.60|
|nul|649.13|—|39.40|—|
|asm|150.00|148.26|11.98|30.13|
|asmRare|130.88|135.47|10.98|27.94|
|rawAsm|254.53|253.11|21.79|39.28|
|rawBMH|160.44|171.26|12.79|20.74|
|nativeW|159.94|148.61|12.09|29.77|
|nativeL|151.30|152.64|11.94|30.03|

### WinUAE6804 Fast RAM

|Query|dual|plain|bmh|sunday|asm|asmRare|rawAsm|rawBMH|nativeW|nativeL|
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
|LOTUS|706.21|500.38|355.56|363.38|150.00|130.88|254.53|160.44|159.94|151.30|
|L|687.73|492.93|765.22|627.73|126.91|126.64|235.19|458.48|—|—|
|LO|816.99|605.75|595.70|605.58|184.03|176.23|336.43|368.08|180.69|—|
|LOT|939.47|568.35|464.08|487.09|174.00|176.78|473.93|258.70|163.95|—|
|LOTU|750.30|540.81|389.71|467.77|161.32|140.99|266.17|207.83|170.74|158.77|
|E|625.59|425.11|647.85|548.24|105.07|108.40|207.07|360.23|—|—|
|ER|795.94|588.33|573.06|585.67|192.37|177.61|303.83|343.78|190.77|—|
|THE|777.17|571.78|506.54|499.76|168.99|147.58|285.64|275.27|188.54|—|
|ZZZZZZ|637.92|438.36|306.76|306.02|117.63|116.33|220.29|131.62|115.91|116.09|

### A600 Fast RAM

|Query|dual|plain|bmh|sunday|asm|asmRare|rawAsm|rawBMH|nativeW|nativeL|
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
|LOTUS|39.63|30.18|23.17|22.98|11.98|10.98|21.79|12.79|12.09|11.94|
|L|38.96|28.83|42.17|36.95|10.58|10.59|22.03|37.91|—|—|
|LO|45.03|33.89|34.98|34.77|15.12|15.53|30.35|29.37|14.88|—|
|LOT|43.53|32.88|28.28|29.99|14.34|14.55|28.41|20.03|13.85|—|
|LOTU|41.89|31.25|24.81|24.83|13.98|11.84|24.11|15.25|13.26|13.00|
|E|35.29|26.35|36.89|32.73|9.08|9.19|17.40|29.48|—|—|
|ER|44.54|33.66|33.95|34.02|16.93|14.42|27.67|27.87|15.29|—|
|THE|44.03|32.13|28.05|29.49|14.67|12.40|25.91|19.65|14.08|—|
|ZZZZZZ|36.09|27.16|21.34|19.09|9.29|8.89|19.29|10.39|9.10|9.32|

### Preparation and checks

Each run prepared one length-prefixed stream. Preparation includes copying four aliases into separate scratch and appending them. Each scan was compared against 2,908 expected decisions outside timing.

|Target|Run|Preparation ms|Scans checked|
|---|---|---:|---:|
|WinUAE6804|fast|744.72|198|
|WinUAE6804|extra|668.22|111|
|WinUAE6804|chip|1389.58|36|
|WinUAE6804|extraChip|680.48|39|
|WinUAE6804|verify2|840.83|64|
|A600|fast|35.96|198|
|A600|extra|37.15|111|
|A600|chip|92.05|36|
|A600|extraChip|92.06|39|
|A600|validation|34.76|270|
|A600|verify2|35.39|64|

### Probe counts

Calculated from the pinned searchable spellings. A probe checks a candidate start, or the anchor at its fixed offset. Only legal windows count. Stop at the first full match per spelling.

|Query|Rare byte|Windows tested|First-byte hits|Rare-byte hits|Horspool windows|Sunday windows|
|---|---|---:|---:|---:|---:|---:|
|LOTUS|U|24710|1282|742|6675|6099|
|L|L|26008|1333|1333|26008|14374|
|LO|L|32528|1691|1691|17482|12557|
|LOT|L|30419|1528|1528|11809|9550|
|LOTU|U|27588|1426|748|8783|7328|
|E|E|20287|2055|2055|20287|11976|
|ER|R|28925|3043|2451|16294|11803|
|THE|H|29012|1947|792|11057|9410|
|MANSION|M|19194|682|682|4840|4489|
|ZZZZZZ|Z|21900|69|69|4855|4364|
|IK+|+|30499|2125|6|11482|8949|
|4THANDINCHES|4|8623|9|9|1962|2017|
|&|&|35127|104|104|35127|18324|
|KOLUMBUS|K|16644|211|211|3587|3548|
|ABABA|B|24712|2230|535|6520|5756|

## Appendix C — Evidence and reproduction

The separate research archive `WHDFetch-CharLab31.zip` contains the CharLab31
sources, binaries, fixture, raw EClock logs, analysis scripts and a checksum
manifest. It is outside this checkout. The commands below assume its extracted
working directory. The project alone does not contain these lab tools.

| Artifact | SHA-256 |
|---|---|
| WHDFetch-CharLab31.zip | `bfb34fe665f34606c7e11f5d34429082ef56b803c0633003e451e772603bd364` |
| build/s5e-fast1/Games.v2.cat | `3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301` |

The 13 raw logs contain 1,366 successful timed passes including 200 count
trials. Each pass checks 2,908 decisions outside timing. The count trials
check merged title flags plus alias flags, total and ordered indices.
The 22 scan variants and four count variants cover different subsets of
the 15 queries. The A600 ran the broad first-program validation sweep.
Both machines ran the wider count suite. There were no live cancellation
tests in this laboratory run.

### Controls and limits

* Amigent reported WinUAE6804, OS 3.1, 68000, 2 MiB Chip and 8 MiB Fast. CPU reported no instruction cache. Nominal PAL 7.09 MHz is the supplied configuration. The running emulator clock, cycle accuracy and JIT setting were not independently measured. The A600 reported OS 3.2, 68040 with instruction cache and burst enabled and data cache and data burst disabled. No CPU settings were changed. Both timers returned 709379 Hz. Neither run qualifies a physical 68000.
* Results use ReadEClock around whole passes. File reads, output, validation and memory allocation are outside the measured scan. Results include normal guest scheduling noise. The emulator and A600 were connected via Amigent. Some job or directory checks occurred between or during passes. Three samples are exploratory, especially for small differences.
* TypeOfMem confirmed requested placement for the raw and prepared buffers in each run. The 156000-byte test allocation holds raw records, both streams and alias scratch. Code, stack and auxiliary globals were not forced into the same memory class. Chip trials measure data placement on expanded machines. They do not simulate a Chip-only system. The full diagnostic allocation is unnecessary in a shipping reader.
* The fixture contains section 2 verbatim plus independent oracle decisions from Python bytes.upper and removal of only ASCII space, hyphen and apostrophe. The 2904 raw titles contain none of those separators. The four distinct aliases are normalised separately. The fixture tests bounds up to 49 spelling bytes and queries up to 12 bytes. Assembly uses short counters. General v2 requires guards for longer strings, longer queries, raw separators, other alias counts, high bytes and empty cases. Do not silently truncate.
* The first two programs time a decision byte for each of 2908 spellings. Neither merges aliases, counts hits nor pages within its kernel timing. The third times skip construction where needed, 64-title chunks, a volatile cancellation flag read per chunk, exact matching, alias merge, counting and writing up to 20 ordered title indices. It verifies all merged flags, total and visible indices afterwards. It uses 2908 flag bytes and two 46-pointer directories (184 bytes each on 68k), plus four alias indices and an 80-byte page. A real implementation could process local chunks with far fewer flags and one directory. No fallback, live cancellation, continuation, display, decoding of archives, query input normalisation or interactive editing is timed. The rare byte position is calculated by the fixture generator. Streams, chunk pointers and aliases are ready before counting. Raw trials never need the prepared main stream for matching.
* Full repeated count rows use three rotated orders for LOTUS, L, LO, E and ZZZZZZ. The other count queries are single correctness and timing observations. Scan-only measurements use forward, reverse and rotated order. The two executable layouts each include an assembly anchor control. No subtraction of unrelated medians was used to isolate tiny effects.

### Reproduction

Use these commands from a separate research folder with Python 3, vbcc and vasm for AmigaOS. extract.py pins the source image by SHA-256. Adjust the path to your own copy. It writes a test fixture into run. Use only the pinned database. The executables trust the fixture and deliberately have no general file parser. Never feed arbitrary data into them.

    python -B extract.py
    vasmm68k_mot -m68000 -Fhunk -o quick.o quick.asm
    vasmm68k_mot -m68000 -Fhunk -o extra.o extra.asm
    vc +aos68k -cpu=68000 -c99 -O2 lab.c quick.o -lamiga -lauto -o run/charlab
    vc +aos68k -cpu=68000 -c99 -O2 more.c quick.o extra.o -lamiga -lauto -o more
    vc +aos68k -cpu=68000 -c99 -O2 count.c quick.o extra.o -lamiga -lauto -o count

The included more.c and extra.asm were generated by extend.py. count.py generated count.c. Source files already include those outputs. Warnings about statements having no effect come from intentional void casts in the test macros. Each executable ran in a private RAM disk directory, with sample and a 65536-byte stack. Use fresh output names on reruns. The machine-prefixed local logs are copies of the redirected files.

    charlab >validation v
    charlab >fast
    charlab >chip c
    more >verify2 v
    more >extra
    more >extraChip c
    RAM:wfchar31/count >counts

The first validation command was only run on the A600. The other commands were used on both machines. After copying logs back under their machine-prefixed names, run report.py and totals.py. probes.py regenerates the fixture and computes probe counts.
