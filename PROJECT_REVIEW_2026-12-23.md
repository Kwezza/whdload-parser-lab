# WHDLoad Parser Lab review and development plan

23 December 2026 · [Reviewed revision 285c62d](https://github.com/Kwezza/whdload-parser-lab/tree/285c62da54e172b3d4821f76a36f323728ef191e)

**Keep the parser, TLV database and profile system. Fix selection accuracy before optimising the Amiga implementation.** The existing PAL AGA 4 MB profile cuts the estimated download by 43.1%, but it picks an 8 MB slave and gives identical results when the preferred language changes from English to French.

This document records a review of the linked revision. The proposed fixes, benchmarks to run on hardware and memory targets are future work. The profile experiments used temporary copies.

## 1. Results on the supplied games catalogue

Input files were [Game(2026-04-17).dat](assets_raw/Dats/Game%282026-04-17%29.dat), [pack_types.ini](assets_raw/prefs/pack_types.ini), [CSV definitions](assets_raw/defs) and [pal_aga_4mb.profile](assets_raw/profiles/pal_aga_4mb.profile).

| Measure | Result |
|---|---:|
| Archives processed successfully | 3,973 of 3,973 |
| Title groups | 2,904 |
| Groups with multiple variants | 669 |
| Largest group | 12 variants |
| Generated TLV | 261,591 bytes (255.5 KiB) |
| Selected archives | 2,904 |
| Downloads avoided | 1,069 |
| Full download | 4,963,998,725 bytes |
| Selected download | 2,824,091,104 bytes |
| Estimated saving | 2,139,907,621 bytes (43.1%) |

Sizes come from DAT archive metadata. No game downloads or play tests were performed. Successful parsing means a record was produced. Compatibility, correct grouping and correct token interpretation require separate checks.

### Host performance

Windows, MinGW GCC 15.1.0, optimised host build. A temporary benchmark called `whdtlv_filter_to_list()` and freed its output 50 times per batch, using a high-resolution timer. Each iteration included database loading, filtering and list construction. Results are rounded batch means.

| Operation | Host time |
|---|---:|
| Games DAT to TLV build, excluding save | 18 ms in the full conversion run |
| Single selection, full catalogue | 8.3 and 9.7 ms in two batches |
| Search for Worms, three results | 9.3 ms |
| Four selection lanes | 10.3 ms |

The search still pays for loading, expanding and grouping the entire catalogue. The measurements do not establish a small timing difference between searches and full scans.

All **279 assertions** passed across seven suites after generating fixtures. The Windows loader reported an illegal system DLL relocation when starting VBCC and its m68k compiler. No native 68K timing, peak RAM or runtime stability result was obtained. Host endian tests cannot establish those results.

### Reproducing the checks

From the repository root in a Windows command prompt with GCC and MinGW Make available, use a clean working copy. The report tests expect an extensionless fixture at `assets_raw/TLV/Game`. Use a freshly generated copy in the test workspace and preserve any existing fixture.

```bat
mingw32-make build/host/dat_to_tlv.exe filter report
if not exist output mkdir output
build\host\dat_to_tlv.exe
if not exist assets_raw\TLV mkdir assets_raw\TLV
copy /-Y "output\Game(2026-04-17).tlv" assets_raw\TLV\Game
mingw32-make test-filter test-amiga-endian test-report test-language test-csv-alias test-effective test-profile
set "DB=output\Game(2026-04-17).tlv"
set "PROFILE=assets_raw\profiles\pal_aga_4mb.profile"
build\host\whdtlv_report.exe --tlv "%DB%" --include-effective --out output\wide.csv
build\host\whdtlv_report.exe --tlv "%DB%" --mode profile --profile "%PROFILE%" --out output\selection.csv
build\host\filter_harness.exe "%DB%" assets_raw/defs "%PROFILE%" "" output\winners.txt output\summary.txt
```

Compare the wide report with the profile trace and actual winners. Match variants by archive identity, including CRC where display names collide. Trace rows may be reordered by rejection or repeated across lanes. The temporary timing harness is not part of the repository.

## 2. Current design

```mermaid
flowchart TD
    A[DAT filenames] --> B[Parse tokens]
    C[CSV definitions] --> B
    B --> D[TLV with field and group maps]
    D --> E[Build variant views and groups]
    F[Bind profile] --> G[Apply exclusions]
    E --> G
    G --> H[Score eligible variants per lane]
    H --> I[Return selected names]
```

The dynamic field registry, numeric tokens, compact TLV, configurable CSV aliases and host reporting tools are worth retaining. The [Makefile](Makefile) builds filtering and reporting paths beyond the scope described in [README.md](README.md) and [AGENTS.md](AGENTS.md). Update both documents, including build commands, source locations and the status of historical Amiga issues.

### Scoring and multiple selections

For each field the selector takes the best matching contribution, using `(include_count - zero_based_rank) * weight`. An explicit exclusion rejects a variant. An unlisted value normally scores zero and remains eligible. A missing field can receive its CSV default. The selector adds the interior field count to the sum.

| Field | Ordered preferences and nominal points | Weight |
|---|---|---:|
| Chipset | AGA 450, ECS 300, OCS 150 | 150 |
| Language | EN 240, DE 120 | 120 |
| Memory | FAST8M 400, FAST4M 300, FAST2M 200, FAST1M 100 | 100 |

These are intended contributions. Some configured tokens do not resolve and language decoding fails during selection.

Comma-separated options express preferences within one lane. A slash requests a separate winner for each bucket. For example, `include=AGA/ECS,OCS` requests one AGA version and one ECS or OCS version. Adding `include=En/De` for language produces four combinations. Duplicate suppression prevents one archive winning twice. Keep this feature for shared collections, with one lane as the common case.

## 3. Findings and regression cases

### Language preferences are ignored

Changing only `include=EN,DE` to `include=FR,EN` produced byte-for-byte equivalent lists of 2,904 selected names. The wide report identified 715 explicitly tagged archives. In 163 groups a non-English winner had a same-chipset alternative whose effective language included English. Effective English can be the CSV default, so this count is an audit list rather than proof of 163 translation errors.

| Another World v2.8 variant | Score | Outcome |
|---|---:|---|
| Standard 0425 | 393 | Lost |
| French 2377 | 394 | Won |
| Italian | 393 | Lost |

[The parser](src/whdtlv/core/filename_processor.c#L1170-L1195) writes a two-byte big-endian language mask with bit `id - 1` set for each language. [Bucket matching](src/whdtlv/filtering/tlv_select.c#L124-L149), [lane scoring](src/whdtlv/filtering/tlv_select.c#L260-L278), [global scoring](src/whdtlv/filtering/tlv_select.c#L436-L470) and [profile reporting](src/whdtlv/reporting/whdtlv_report_profile.c#L346) skip values shorter than four bytes. English is then applied as a default.

**Fix** each path through a shared typed field decoder. Read the mask once, test membership for each supported language and award the best permitted rank. Preserve the distinction between absent, invalid and explicit values. Define how exclusion applies to multilingual builds. Test the real parser through to the final list, including English, French, German, multilingual, untagged and malformed records.

### Memory requirements can lose to a preference

| Game | Winning variant | Available alternative | Cause |
|---|---|---|---|
| Worms Director's Cut | 8 MB | Standard | FAST8M earns 400 points |
| Intact | 15 MB | 1 MB or 512 KB | All score 393, first wins |
| Breathless | 68060 | Standard AGA | Extra field earns one point |
| OutRun Amiga Edition | 68040 | Standard AGA | Extra field earns one point |

Worms scored 694 for standard, 695 for 12 MB and 1,095 for 8 MB. The [official Worms slave details](https://whdload.de/games/WormsDC.html) list 1,984 KiB Chip RAM and respectively 2,048, 12,288 and 8,192 KiB expansion RAM. Check both pools independently and allow for available memory. A standard build still has requirements.

[Memory.csv](assets_raw/defs/Memory.csv) lacks FAST4M, FAST2M, FAST1M and SLOW256K used by the profile. PALNTSC is also absent from the chipset table. [Profile binding](src/whdtlv/filtering/profile_binder.c#L301-L310) substitutes an eight-bit hash for unresolved tokens. Ranking also indexes by the low byte of an ID. Warn with the field and offending token, reject unresolved hardware constraints and check full IDs where collisions are possible. Keep ambiguous size-only tags separate from confirmed requirements.

### CPU tokens become SPS identifiers

The wide report shows 68060 and 68040 in the SPS column. Recognise known CPU patterns before [numeric SPS parsing](src/whdtlv/core/filename_processor.c#L1197-L1230), add a CPU definition table and register the field for games. Distinguish minimum requirements from optimised builds. A processor suffix alone does not prove incompatibility. Test ordinary SPS numbers and combined SPS identifiers too.

### PAL preference is absent

The PAL profile has no video rule. It selects 181 NTSC archives, including 88 groups with a PAL-effective alternative. Examples include Agony, Turrican and After Burner. Untagged video defaults to PAL in [Video.csv](assets_raw/defs/Video.csv).

In a temporary profile, replace the memory section, add the video section and merge these weights into the existing scoring section. Retain chipset and language settings.

```ini
[Filter.memory]
include=
exclude=FAST8M,FAST12M,FAST15M

[Filter.video]
include=PAL,NTSC
exclude=

[Scoring]
weight.chipset=150
weight.language=120
weight.memory=0
weight.video=40
```

| Measure | Original | Trial |
|---|---:|---:|
| Winners | 2,904 | 2,904 |
| NTSC winners | 181 | 94 |
| NTSC winners with a PAL-effective alternative | 88 | 1 |
| Worms Director's Cut | 8 MB | Standard |
| Intact | 15 MB | 1 MB |

This is a limited configuration experiment. It leaves the language and CPU defects intact. A hard-coded exclusion list also requires maintenance whenever new memory sizes appear.

### Metadata bonuses and unstable ties

[The field-count bonus](src/whdtlv/filtering/tlv_select.c#L474-L478) rewards extra tags regardless of meaning, including NTSC, trainer, language, low-memory or censored editions. Remove it from both scoring paths. In 235 of 669 multi-variant groups the winning score was tied. [Strict greater-than comparison](src/whdtlv/filtering/tlv_select.c#L710-L714) keeps the first candidate. Shuffle input order in regression tests.

### Archive identity and maintenance

- 107 selected names retained literal `&amp;` text. Decode XML attribute entities once and escape separately when constructing download URLs.
- Preserve the exact archive name and extension independently of its display label. EmeraldMines_v1.0_CD exists as both LHA and LZX.
- Share decoding, rejection and ranking logic between ordinary selection, lane selection and reporting. Keep verbose traces in host builds.
- Align build documentation with the current source tree and separate verified results from historical crash reports.

## 4. Proposed selection policy

### Establish compatibility before ranking

| Status | Evidence | Action |
|---|---|---|
| Compatible | Known requirements satisfied | Rank normally |
| Uncertain | Missing or ambiguous requirements | Retain as a labelled fallback |
| Incompatible | Confirmed requirement exceeds capabilities | Exclude before scoring |

Apply the checks even to groups containing one archive. Return a reason when all variants fail. Allow the user to decide whether uncertain fallbacks should download automatically.

On an ECS A600 with an A640, allow OCS/ECS and appropriate 68020 or 68040 builds. Reject verified AGA or 68060 requirements. RTG does not confer AGA compatibility. Check Chip RAM and expansion RAM separately. Treat CD32, CDTV and CPU optimisation tags as clues until the requirements are established.

### Rank desirable features

Give each field a fixed maximum so that adding a fallback language cannot change its importance relative to chipset. Suggested starting values are configurable.

| Preference | Maximum points |
|---|---:|
| Language | 100 |
| Chipset | 80 |
| Video standard | 40 |
| Edition | 30 |
| Memory suitability | 20 |
| Media | 10 |

For example, language ranks could earn 100, 75, 50, 25 and zero for unlisted languages. Precompute integer scores at profile load. Avoid rewarding higher RAM requirements automatically.

For equal scores prefer confirmed compatibility, then the standard edition unless otherwise requested, then the newest applicable slave version, smaller download and finally the exact archive name in a stable alphabetical order. Compare version components numerically so v1.10 follows v1.9. Use a separate policy for uncertain candidates if confirmed compatibility must always take priority.

## 5. Improve metadata off the Amiga

```mermaid
flowchart TD
    A[Updated DAT] --> D[Host database builder]
    B[Available slave metadata] --> D
    C[Reviewed corrections] --> D
    D --> E[Versioned compact catalogue]
    E --> F[Amiga selector]
    G[Machine and user preferences] --> F
    F --> H[Download selected archives]
```

Run enrichment on a PC or scheduled server such as Proxmox. Cache results by archive identity, using the existing CRC32 with size and a stronger DAT digest where available. Record provenance and distinguish multiple slaves inside one archive. Retain filename parsing when metadata is unavailable. The Amiga can choose locally without downloading every game for inspection.

| Slave information | Use |
|---|---|
| ws_BaseMemSize | Base memory requirement |
| ws_ExpMem | Expansion memory, preserving optional semantics |
| WHDLF_ReqAGA | Verified AGA requirement |
| WHDLF_Req68020 | Verified 68020 minimum |
| ws_Version | Slave interface version, distinct from game release |
| Release information and required loader version | Compare applicable releases and check loader compatibility where known |

References include the [WHDLoad autodoc](https://www.whdload.de/docs/autodoc.html), [WHDInfo examples](https://www.whdload.de/docs/en/whdinfo.html) and [WHDLoad options](https://www.whdload.de/docs/en/opt.html). Do not infer exact 040 or 060 requirements solely from a 020 flag.

## 6. Amiga memory and speed

Estimated using typical 32-bit pointers and 68K alignment. Verify actual structure sizes under the target compiler.

| Allocation | Approximate KiB |
|---|---:|
| TLV buffer | 255 |
| 4,096 variant slots | 1,112 |
| Selection entries | 403 |
| Copied filenames and base names | 143 |
| Group descriptors and sort indexes | 55 |
| **Subtotal** | **1,968 (1.92 MiB)** |

The subtotal excludes returned strings, allocator overhead, stack, libraries and transient growth allocations. Peak use may be higher.

- [Variant views](src/whdtlv/filtering/tlv_variant.h) reserve 32 descriptors apiece. The games data averages about three interior fields per archive after structural fields are excluded.
- [Selection entries](src/whdtlv/filtering/tlv_select.h) reserve 32 lane indexes per group. Those indexes alone cost 363 KiB for 2,904 groups, even in single-lane mode.
- [Variant construction](src/whdtlv/filtering/tlv_variant.c#L151-L176) makes 7,946 small string allocations. Use offsets and lengths into the buffer and copy only selected names.
- [Grouping](src/whdtlv/filtering/tlv_group.c#L123-L136) sorts indexes on every run. All 2,904 groups were contiguous in this DAT. Have the builder guarantee and mark that property before skipping sorting. Validate or fall back for older or unordered files.

### Process one group at a time

```mermaid
flowchart TD
    A[Read group] --> B[Read candidate]
    B --> C{Eligible?}
    C -->|Yes| D[Update best choice]
    C -->|No| E{More candidates?}
    D --> E
    E -->|Yes| B
    E -->|No| F[Emit group results]
    F --> G{More groups?}
    G -->|Yes| A
    G -->|No| H[Finish]
```

Start with the TLV in Fast RAM. Decode each group once, combine rejection and scoring for a single lane and emit the winner immediately. For multiple lanes retain enough candidates to resolve duplicates within that group. The largest observed group of 12 is a measurement, not a safe format limit.

| Implementation | Engineering target |
|---|---:|
| Current expanded representation | About 2 MiB estimated |
| Compact selector with TLV resident | 300–450 KiB |
| Buffered disk stream with immediate output | 32–64 KiB |
| Disk stream retaining download list | 100–200 KiB |

Measure these targets separately with list and file output. Precompute score tables, index field lookups, load each needed CSV once and use 16-bit indexes only with checked bounds. Keep reporting on the host. Defer assembler work until profiling identifies a remaining bottleneck.

## 7. Delivery plan and acceptance tests

| Milestone | Work | Evidence of completion |
|---|---|---|
| 1. Correct decoding | Language mask, CPU, profile validation, XML and archive identity | Real DAT-to-winner tests, explicit warnings and exact downloadable names |
| 2. Improve decisions | Compatibility checks, fixed weights, deterministic ties | No known-incompatible winners, stable shuffled results, explanations for skipped groups |
| 3. Reduce memory | Contiguous groups, compact views, single-lane fast path, optional streaming | Identical outcomes to corrected reference logic, measured peak RAM and elapsed time |
| 4. Enrich catalogue | Slave metadata, caching, overrides and provenance | Verified requirements, optional memory handled, safe fallback for unknown archives |

Keep Another World, Worms Director's Cut, Intact, Breathless, OutRun Amiga Edition, Agony, Turrican and Emerald Mines as permanent regression cases. Test singletons, all-rejected groups, multilingual variants, multiple lanes, duplicate suppression, invalid profile tokens and input order changes.

### Hardware validation matrix

| Machine | Main checks |
|---|---|
| A500+ with 68000 and expanded Fast RAM | Baseline CPU, chipset exclusions and elapsed time |
| Gaming room A600 with Furia | ECS profile, accelerator support and practical installation |
| Main A600 with A640 | 68040 choices, ECS restrictions despite RTG |
| A1200 with PiStorm | Expanded AGA profile and multi-lane selection |
| Stock A1200 | Low-memory operation, Chip RAM pressure and verified expansion requirements |

Record actual CPU, chipset, free Chip and Fast RAM, largest free blocks, OS, compiler flags, stack, storage, catalogue checksum and profile before testing. Measure cold and warm runs, peak allocations, time to first result, full scan, narrow search and repeated runs. Compare winner lists against the corrected host implementation and launch representative games.

## Overall assessment

These subjective ratings summarise the review. They are not measured compatibility percentages.

| Area | Rating out of 10 |
|---|---:|
| Concept | 9 |
| Filename parsing architecture | 8 |
| Compact database format | 9 |
| Profile flexibility | 8 |
| Current selection accuracy | 4 |
| Estimated Amiga memory efficiency | 5 |
| Potential after improvements | 9 |

The first release criterion should be a trustworthy choice for each machine. Once the host tests demonstrate that behaviour, the compact Amiga implementation can use those same results as its reference.
