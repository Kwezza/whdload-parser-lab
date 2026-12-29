# Catalogue Version 2 — Stage 2 host model

## Decision

**Recommend Balanced for Stage 3.** It is the first comparable configuration
that combines the useful representation changes with direct title and display
access without giving Games a file or resident-memory regression against v1.

Balanced is 343,684 bytes for Games, 11.7% smaller than v1, and its calculated
required resident payload is 343,682 bytes before search session state. It meets
the stated investigation targets of under 350,000 catalogue bytes and under
380,000 required resident bytes. Its largest section is the unchanged 94,242-byte
archive section. Compact is 23,232 bytes smaller on disk and requires 11,616
fewer resident bytes, but pays for that by reconstructing title offsets and
walking up to 2,161 display records for an arbitrary display lookup. Balanced
stores those two directories, making first, middle and last title/display
access one step.

Performance is not recommended for Stage 3. The normalized stream and
character masks add 68,292 Games bytes and produce a 411,976-byte image. The
masks avoid many exact byte scans, but no host operation count can establish
that their scan, code and indirection costs improve a 7 MHz 68000. Keep both
features independently switchable and benchmark them later.

This is evidence and a recommendation only. It does not freeze a production
layout, revise the v1 format, alter production C, or begin Stage 3.

## Provenance and repeat command

- Stage 1 worktree: `9944fd9`, on `rewrite/whdfetch`.
- Production v1 baseline represented by Stage 1: `2e0649a`.
- The current worktree remains on `rewrite/whdfetch`; the pre-existing
  untracked `scripts/` directory is untouched.
- The five baseline images, DAT and definition identities, SHA-256 values and
  independent v1 oracle come from
  `build/catalogue-analysis/stage1/`.
- The catalogue CRC is still the reflected CRC32 convention with bytes 60–63
  zeroed. Archive DAT CRC state is separate.

Run the complete model from the repository root:

```bat
python tools\model_catalogue_v2.py
```

Focused tests:

```bat
python -m unittest tests.test_model_catalogue_v2 -v
```

One image and one pack:

```bat
python tools\model_catalogue_v2.py --pack Games --design compact
```

Independent decoding from bytes alone:

```bat
python tools\model_catalogue_v2.py --decode-only build\catalogue-analysis\stage2\images\Games-balanced.research.cat
```

The default generated evidence is the ignored
`build/catalogue-analysis/stage2/` directory. A second complete run in
`stage2-second/` was byte-compared. All 32 comparable files matched and all 15
research images decoded in 15 fresh Python processes.

## All-pack result

| Pack/design | V1 bytes | Model bytes | Change | Calculated required resident | Full cache |
|---|---:|---:|---:|---:|---:|
| Games Compact | 389,260 | 320,452 | -17.68% | 332,066 | 345,286 |
| Games Balanced | 389,260 | 343,684 | -11.71% | 343,682 | 356,902 |
| Games Performance | 389,260 | 411,976 | +5.84% | 343,682 | 425,194 |
| Demos Compact | 99,620 | 78,760 | -20.94% | 81,948 | 86,740 |
| Demos Balanced | 99,620 | 85,136 | -14.54% | 85,136 | 89,928 |
| Demos Performance | 99,620 | 102,792 | +3.18% | 85,136 | 107,584 |
| Magazines Compact | 11,540 | 8,344 | -27.69% | 8,756 | 10,772 |
| Magazines Balanced | 11,540 | 9,168 | -20.55% | 9,168 | 11,184 |
| Magazines Performance | 11,540 | 11,308 | -2.01% | 9,168 | 13,324 |
| GamesBeta Compact | 13,396 | 10,192 | -23.92% | 10,620 | 12,652 |
| GamesBeta Balanced | 13,396 | 11,048 | -17.53% | 11,048 | 13,080 |
| GamesBeta Performance | 13,396 | 13,516 | +0.90% | 11,048 | 15,548 |
| DemosBeta Compact | 1,740 | 1,548 | -11.03% | 1,592 | 3,240 |
| DemosBeta Balanced | 1,740 | 1,636 | -5.97% | 1,636 | 3,284 |
| DemosBeta Performance | 1,740 | 1,900 | +9.20% | 1,636 | 3,548 |

The fixed experimental header and 14-entry directory are 176 bytes. Compact
requires an 11,616-byte Games title-offset array at open. Balanced moves that
array into the image and also stores the 11,616-byte display-offset directory.
The 4-byte direct extension offsets replace, rather than supplement, the
variant extension word and reserved word.

### Games section comparison

| Section | V1 | Compact | Balanced | Performance |
|---|---:|---:|---:|---:|
| Header/directory | 128 | 176 | 176 | 176 |
| Prefix | 1,620 | 1,620 | 1,620 | 1,620 |
| Titles | 60,872 | 60,872 | 60,872 | 60,872 |
| Display | 51,212 | 22,936 | 22,936 | 22,936 |
| Title offsets | 0 | runtime 11,616 | 11,616 | 11,616 |
| Display offsets | 0 | 0 | 11,616 | 11,616 |
| Variants | 47,676 | 47,676 | 47,676 | 47,676 |
| Archives | 94,244 | 94,242 | 94,242 | 94,242 |
| Definitions | 2,588 | 2,588 | 2,588 | 2,588 |
| Definition offsets | 0 | 444 | 444 | 444 |
| Dictionaries | 1,264 | 1,264 | 1,264 | 1,264 |
| Extensions | 129,656 | 88,580 | 88,580 | 88,580 |
| Search exceptions | 0 | 52 | 52 | 52 |
| Normalized keys | 0 | 0 | 0 | 56,676 |
| Character masks | 0 | 0 | 0 | 11,616 |

The two archive bytes disappear only because the final v1 section had two tail
bytes while the model canonically pads whole sections to four-byte boundaries.
No archive encoding or title-stripping behaviour changed.

## Experimental byte layout

Every multi-byte value is big-endian. Section offsets are file-relative and
4-byte aligned. Offsets within variable sections are section-relative.
Optional sections use zero offset and length when absent. The decoder rejects
unknown required feature bits, malformed counts, overlap, misalignment,
non-zero padding, stale directories, missing references, orphan extension
blocks and interior extension references.

### Header

The 176-byte header is provisional:

| Offset | Width | Meaning |
|---:|---:|---|
| 0 | 8 | non-production research magic `WHDRX2\0\0` |
| 8 | 2 | format version, 2 |
| 10 | 2 | header size, 176 |
| 12 | 2 | reserved/zero |
| 14 | 2 | search-rule version, 1 |
| 16 | 4 | pack ID |
| 20 | 2 | title count |
| 22 | 2 | variant count |
| 24 | 2 | archive count |
| 26 | 2 | section count, 14 |
| 28 | 4 | required feature bits |
| 32 | 4 | optional sections present |
| 36 | 4 | total size |
| 40 | 20 | release, source, definition, build and prefix identities |
| 60 | 4 | whole-image CRC32 |
| 64 | 112 | fourteen `(offset,length)` pairs |

The title, variant and archive widths are 16-bit only in this experiment.
Stage 3 must either prove the production compatibility limit or replace them
with a checked wider field. No observed fixture maximum is a production limit.

### Core sections

The prefix section retains v1's 2-byte folded keys and 4-byte title-section
boundaries. Title records retain `first_variant(4), key_length(2),
variant_count(2), key, even padding`, followed by whole-section 4-byte
padding.

Variant records remain exactly 12 bytes:

| Offset | Width | Meaning |
|---:|---:|---|
| 0 | 4 | archive section byte offset |
| 4 | 2 | language mask |
| 6 | 2 | version dictionary index or `0xffff` |
| 8 | 4 | extension payload byte offset or `0xffffffff` |

Definition records are sorted by the canonical stable key `(field,id)`. The
2-byte count is followed by `field(1), arcade(1), external_id(2),
description_length(2), base_length(2), strings, even padding`. A 4-byte
offset directory contains one record offset per definition. Queries use
binary search, while complete retrieval uses the same stable record.

Extensions are complete v1 payload bytes, but each byte-distinct payload is
stored once in deterministic first-use order. Variants address the shared
block directly. Equality is on all six header bits? No: equality is on every
raw payload byte, including platform values and all ordered fact fields.
Alignment padding is not part of identity. A reader traverses the payload
stream once during structural validation, proves every reference is a start,
rejects an orphan and then permits one-step access.

Archive and dictionary bytes remain v1-compatible in semantics. Every exact
archive name, unsigned size and CRC state is reconstructed independently.

### Displays

The selected representation is a sorted sparse display section:

| Field | Width |
|---|---:|
| record count | 4 |
| title index | 4 |
| kind | 1 |
| reserved | 1 |
| payload length | 2 |
| insertion positions or literal bytes | variable |
| record padding | 0–1 |

Raw-identical titles have no display record. Kind 1 stores every inserted
ASCII space position as one byte and reconstructs by merging those positions
with the raw title. The current maximum output is 57 bytes, but the production
escape must be wider or reject position values above 255. Kind 2 is an exact
literal fallback for all other bytes and always preserves the complete
display spelling.

Games has 2,151 insertion records and 10 exact literals. Insertion-position
records cost 22,932 model bytes compared with 22,811 for an inline spacing
bitmap and 21,535 for a separate payload directory before counting a
title-to-payload lookup. The bitmap is 121 bytes smaller, but requires a
display-length/source-length scan for every visible row. The selected
position list is proportional to changed positions, preserves direct random
access and avoids reading irrelevant bits. This 121-byte decision is not
security- or correctness-sensitive, but should be revisited if a future
corpus has long, mostly-spaced names.

Balanced adds a 4-byte record offset per title, with `0xffffffff` for raw
fallback. It therefore reduces arbitrary display lookup to one step and
retains no extra decoded display copy.

### Search preparation

Search exceptions are a sorted stream of 12-byte records:

`reference(4), kind(1), reserved(1), folded_prefix(2), title_index(4)`.

Kind 1 is a raw-title prefix exception and kind 2 references a sparse display
record. The writer computes the complete list. The reader validates that the
stream exactly equals the data-derived result; a CRC alone is not used as
trust. Games stores four genuine aliases and no raw-prefix exceptions, so its
section is 52 bytes including the count. Demos stores a four-byte zero count.

This removes ordinary search-session traversal of 2,904 Games titles and 2,161
displays. Full verification still recomputes all search coverage and is
reported separately.

### Optional Performance sections

The normalized stream stores every raw normalized title plus genuine
normalization-distinct display spellings:

`count(4)` then `length(2), title_index(4), bytes, zero terminator`.

Games uses 56,676 bytes, not the 39,136-byte raw-only estimate. The difference
is directory-like per-entry metadata, terminators, four-byte title identities
and genuine aliases; the complete stream is necessary to avoid silent
coverage gaps.

A 32-bit character-presence mask is one word per title group and covers all
searchable spellings for that group. Normalized byte `b` maps to bit
`b mod 32`. A true match necessarily has every query bit present, including
punctuation and non-ASCII values. Collisions only admit false positives; the
survivor is always confirmed by exact matching.

Games Results:

| Contains workload | Matches | Candidates after mask | Rejected | False positives |
|---|---:|---:|---:|---:|
| Lotus | 3 | 148 | 2,756 | 145 |
| Worms | 3 | 43 | 2,861 | 40 |
| Mario | 1 | 226 | 2,678 | 225 |
| Verified miss | 0 | 0 | 2,904 | 0 |

The corpus had no mask false negatives. Starts-with, Exact and blank browse do
not use the mask in the current model. The optional section can be absent or
skipped because the resident Balanced path remains exact. Skipping uses the
section directory and seeks past the bytes; it does not require a later file
read.

## Reused behaviour and removed work

### Extensions

| Pack | V1/no-sharing bytes | Shared bytes | Net payload saving |
|---|---:|---:|---:|
| Games | 129,654 | 88,580 | 41,074 |
| Demos | 28,826 | 13,042 | 15,784 |
| Magazines | 3,330 | 802 | 2,528 |
| GamesBeta | 3,410 | 1,078 | 2,332 |
| DemosBeta | 386 | 226 | 160 |

Across all packs the saving is 61,878 aligned extension bytes, matching Stage
1. The no-sharing control excludes terminal zero tail bytes in some v1
sections, which explains its 2-byte Games difference from the v1 section
length without changing the deduplication result.

Every extension reference is 32-bit direct. First, middle and last variant
access is one record step in every design. Ordinary open still traverses each
unique payload once; this is not described as a startup saving. The benefit is
smaller resident data and removal of per-query sequential walks.

### Definitions

Sorted canonical definitions and a validated offset directory change
definition lookup from linear to bounded binary search:

| Pack | V1 references | V1 records visited | Unique-payload probes | Bounded upper comparisons | V1/new duplicate checks |
|---|---:|---:|---:|---:|---:|
| Games | 2,123 | 29,761 | 1,102 | 7,714 | 6,105 / 110 |
| Demos | 882 | 109,929 | 434 | 3,906 | 63,546 / 356 |

Demos is deliberately called out: its 357 definitions made membership and
duplicate validation far more expensive than the record count might suggest.
The catalogued external field/ID semantics remain unchanged. ID zero remains
valid only where v1 permits it; contributor qualifiers still require
Modification; Memory qualifiers remain pool tags 1/2/3; source and resolved
platforms are checked independently.

The directory is still traversed and its canonical ordering checked at open.
Complete record retrieval can then use the same one directory entry.

### Paging and lookup

Balanced and Performance store direct title and display offsets. First, middle
and last known-directory-page lookup is one array access plus the record.
Compact constructs a 4-byte title-offset array but has no display offset:
middle/last arbitrary display access is modeled at 1,081/2,161 display records.
This is the key whole-experience trade that offsets Compact's 23,232-byte Games
file saving.

The model does not credit an implementation with bytes saved by deleting the
variant-owner array because that array is no longer part of the experimental
reader. Correct variant ownership is derived from consecutive title ranges.
No array is counted twice.

## Work and memory accounting

The reported numbers are:

- measured: experimental image bytes and section sizes;
- observed host model operations: decoder records, comparisons and query
  survivors;
- calculated: 4-byte 68000 offsets, 176-byte modeled catalogue object,
  1,604-byte search session and 4-byte candidate entries;
- not measured: 68000 time, executable size, OS fragmentation, stack peak,
  allocator metadata outside the existing project API and 2 MiB application
  qualification.

Ordinary open reads the header and required sections, validates each section
once, checks every extension reference, checks the definition directory and
rejects stale direct/search metadata. Search setup consumes no title or display
normalization traversal. Full verification separately recomputes integrity,
search coverage and all 5,121 archive names.

Games temporary capacities are 4,096 bytes for verification and 1,024 bytes
for decoder scratch. Display reconstruction needs 57 bytes of caller/output
scratch. The largest Games required contiguous section allocation is 94,242
bytes, below the approximately 100 KiB investigation target.

Zero-cache and full-cache totals are reported in `summary.csv`. The complete
candidate cache is optional. No resident query opens the file, allocates heap
or consults writer-side offsets.

Python wall-clock results are intentionally omitted.

## Native creation feasibility

The Python experiment is not proof of native feasibility. A bounded 68000
builder can use these phases:

1. **Parse and sort.** The existing one-prefix-at-a-time DAT strategy remains.
   One 1,024-item cap plus existing parser/definition state bounds the range.
2. **Write identity sections.** Stream prefix/title/archive/variant bytes and a
   temporary extension run.
3. **Deduplicate extensions.** Use bounded external sorted runs keyed by a
   stable 32-bit or 64-bit fingerprint. Equal-fingerprint candidates require a
   byte-for-byte comparison before coalescing. A slow fallback may use
   batches on disk; no unbounded hash table is permitted.
4. **Remap references.** Sort the selected `(old_offset, new_offset)` mapping
   by old offset and rewrite the 4-byte variant field in bounded chunks.
5. **Canonicalize definitions.** Collect at most the existing bounded used
   definition set, sort by `(field,id)`, reject duplicates and write its
   offset directory.
6. **Build search and display data.** Emit sparse display records, then the
   complete exception stream from the same canonical order. A verification
   count/checksum must not replace semantic validation.
7. **Assemble and verify.** Stream sections, integrity, exact-name expansion
   and semantic counts. Install only a fully verified candidate alongside a
   retained last-valid image.

The largest new native workspace remains unproven. Sorting/interning must
overlap with, rather than duplicate, the current title range and parser state.
Temporary disk space includes the final candidate, one replacement mapping,
bounded extension runs and a last-valid backup. Cancellation deletes only
named candidate/temporary files, releases the current range and never removes
the active valid image. Rebuild does not require a network.

The key 2 MiB risk is the sum of executable, one catalogue section set,
temporary sort/runs, stack and OS allocations during creation. Opening is
likely better bounded than v1 because the largest Games section falls from
129,656 to 94,242 bytes, but the model does not qualify an actual 2 MiB-only
68000 system.

## Validation and trust matrix

| Stage | Bounds/order | Semantics | Integrity | Notes |
|---|---|---|---|---|
| Native creation | all arithmetic and buffers checked | DAT and definitions are parsed | candidate generated | cancellation preserves active image |
| Installation/full verify | every section and directory | all identities, references, archives and search entries | complete CRC | required before activation |
| Ordinary open | all offsets, padding, ordering and domains | local records and reference starts | no whole-image CRC pass | rejects stale direct/search structures |
| Resident query | page/count continuation state | exact matching | none | no I/O or heap |

Writer-derived directories cannot be trusted merely because generation was
correct. Ordinary open validates offsets and local consistency. It deliberately
does not prove a missing search exception until full recomputation because no
local record alone proves global completeness. The trade is explicit: require
full verification for installation, or retain a verified-image trust marker
with filesystem/authenticity assumptions. A CRC is useful damage detection
but does not prove authenticity or safe offsets.

The focused tests cover leading/repeated/trailing spaces, literals,
punctuation, non-ASCII bytes, duplicate extension payloads, near-identical
payloads, definition duplicates, stale offsets, repaired-CRC bad features,
truncation and references into extension interiors. The complete five-pack run
checks all 5,121 archive round trips, all title/variant relationships and all
distinct raw prefixes, including 22,243 for Games. Exact/Contains/Starts
workloads include Lotus, Worms, Mario, The, punctuation, a verified miss and
deterministically sampled interior substrings.

Ordinary open and full verification still need separate mutation classes in
production: truncated optional sections, overlapping offsets with valid CRC,
wrong domains, qualifier sentinels, count overflow and damaged optional data
that is first skipped and later loaded. The host decoder exercises the
equivalent structural checks, but not C reader error codes.

## Stage 3 decision list

### Supported by this model

1. Use one format family, not three downloads.
2. Compact display overrides as sparse insertion positions with literal
   fallback.
3. Intern complete byte-identical extension payloads and use direct offsets.
4. Sort definitions canonically and retain a bounded offset directory.
5. Emit and validate sparse search exceptions.
6. Retain existing archive stripping and dictionary semantics.
7. Prefer Balanced direct title/display directories over Compact's sequential
   display walk.
8. Do not include the Performance sections in the default design.

### Requires 7 MHz 68000 measurement

1. Whether Balanced's 23,232 Games bytes buy a visible paging benefit.
2. The direct title-offset versus reconstruct-on-open CPU/memory trade.
3. The display representation's visible-row reconstruction cost.
4. Native external-sort batch sizing and peak fragmentation during build.
5. Definition binary search versus a local small table on the measured 68000.
6. Whether mask rejection offsets a 2,904-word mask scan.
7. Whether a packed normalized stream speeds Contains enough to justify 56,676
   Games bytes.
8. Actual 2 MiB qualification, stack and executable costs.

Compare the eventual implementation with the single-pass v1 baseline on Games
and Demos for Ready, blank browse, Starts-with, Exact, Contains, paging and
first/middle/last extension access. Keep connected WinUAE and physical 7 MHz
68000 campaigns as separate evidence classes.

## Deliverables and completion boundary

- `tools/model_catalogue_v2.py`: switchable common writer, independent decoder,
  three main configurations, feature toggles, counters and fresh-process
  decode mode.
- `tests/test_model_catalogue_v2.py`: focused codec, mutation, alias, mask and
  integrity tests.
- `build/catalogue-analysis/stage2/`: 15 research images, per-design JSON,
  `summary.json`, `summary.csv`, run metadata and determinism hashes.
- `docs/CATALOGUE_V2_STAGE2.md`: this recommendation and evidence.

The work stops at Stage 2. No production format or C implementation is frozen,
and no Stage 3 implementation, WinUAE run or Amigent/hardware activity was
performed.
