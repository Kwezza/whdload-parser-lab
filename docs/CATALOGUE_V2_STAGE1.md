# Catalogue Version 2 — Stage 1 evidence

## Scope and provenance

This is a host-only analysis of the unreleased v1 format. It is an evidence
checkpoint, not a v2 layout or implementation.

- Baseline: `2e0649add8090fb4027fd617a3dfdc85d312f41b` on
  `rewrite/whdfetch`.
- Pre-existing untracked `scripts/RestartWINUAE.ps1` was preserved.
- Host release writer/readers were used. No production code, benchmark
  controller, emulator, physical hardware or external service was changed.
- Inputs are `assets/dats/` plus the complete `assets/defs/*.csv` set. Per-file
  hashes and the definition-manifest hash are in
  `build/catalogue-analysis/stage1/*.json`.
- The catalogue CRC zeroes bytes 60–63. DAT archive CRC states remain separate.

Generate the complete evidence from the repository root:

```bat
python tools\analyse_catalogue_v1.py
```

For one pack:

```bat
python tools\analyse_catalogue_v1.py --pack Games
```

Use `--no-build --pack Games --catalogue PATH` to decode an existing image
without rebuilding. The default output is the ignored directory
`build/catalogue-analysis/stage1/`. The command runs the host writer, full
reader verification, the new independent decoder and the existing independent
catalogue oracle. Desktop Python is analysis-only and is not a runtime or native
build dependency.

## All-pack result

| Pack | Archives | Titles | Bytes | Catalogue CRC | Display records | Search aliases |
|---|---:|---:|---:|---|---:|---:|
| Games | 3,973 | 2,904 | 389,260 | `f321a941` | 2,161 | 4 |
| Demos | 904 | 797 | 99,620 | `e7d1c78f` | 576 | 0 |
| Magazines | 104 | 103 | 11,540 | `85c2714f` | 89 | 0 |
| GamesBeta | 128 | 107 | 13,396 | `694c6c3d` | 77 | 0 |
| DemosBeta | 12 | 11 | 1,740 | `20bfdcb1` | 8 | 0 |

All 5,121 archive filename, unsigned-size and CRC-state records round-trip
against the source DATs. Each expected pack count and total size matched. The
per-pack JSON records the stored and recomputed integrity values; every pair
matches.

## Storage and resident memory

Games section reconciliation:

| Section | Bytes | Share |
|---|---:|---:|
| Prefix | 1,620 | 0.42% |
| Titles | 60,872 | 15.64% |
| Display/aliases | 51,212 | 13.16% |
| Variants | 47,676 | 12.25% |
| Archives | 94,244 | 24.21% |
| Definitions | 2,588 | 0.66% |
| Dictionaries | 1,264 | 0.32% |
| Extensions | 129,656 | 33.31% |
| Header | 128 | 0.03% |

The 64-byte section directory is part of the 128-byte header and is not counted
again. The sections plus header account for every byte, with no unexplained
tail or gap. Record-level count, min, median, p95 and maximum lengths are in
the per-pack JSON.

At open, the reader retains 389,132 section bytes plus these calculated
68000-width allocations:

| Allocation | Width | Games bytes | Purpose/lifetime |
|---|---:|---:|---|
| `WHDF_Catalogue` state | 4-byte native fields/pointers | 156 | catalogue lifetime |
| title offsets | 4 | 11,616 | title access for catalogue lifetime |
| variant owners | 4 | 15,892 | archive/title association for catalogue lifetime |
| alias offsets | 4 | 8,644 | display lookup for catalogue lifetime |

Required resident data is therefore 425,440 bytes before search setup. Search
adds a 1,604-byte session plus an 11,616-byte optional complete-candidate
array, no raw-prefix exception bytes and a 32-byte lazily allocated alias-index
capacity. The calculated Games open-plus-search setup peak is 438,692 bytes,
matching the measured single-pass Games project-memory peak in
`BENCHMARK_OPTIMISATION.md`. These figures exclude the executable, stack,
runtime heap overhead and unrelated system allocations; the existing evidence
still does **not** qualify a 2 MiB-only 68000 configuration.

Ordinary open uses bounded reads, not a second complete image. Full verify has
streaming 4 KiB work. Archive-name output is caller-owned under the existing
1,023-byte reader limit. Host pointer sizes are not used in any Amiga estimate.

## Titles, aliases and search

Games raw strings total 36,232 bytes. Their normalised form also totals 36,232
bytes: current raw keys need no changes beyond ASCII uppercasing. Packing one
terminator per key raises the total to 39,136 bytes. Storing a complete packed
normalised copy would therefore consume 39,136 bytes without deriving a new
search result from this input, and would leave case-only identity concerns.

The display section contains 2,161 records:

| Mutually exclusive class | Records |
|---|---:|
| Byte-identical raw/display | 0 |
| Reproducible by inserting ASCII spaces only | 2,151 |
| Other normalisation-equivalent change | 6 |
| Genuine normalisation-distinct alias | 4 |

Every spacing-only record was reconstructed byte-for-byte by matching raw
bytes and permitting only added `0x20` bytes at the remaining positions. The
distribution is 1/2/3/4/5/6/7/8 insertions for 1,070/606/274/114/41/39/6/1
records. Eight is the maximum. The six other normalisation-equivalent cases
are Aigle dOr, Amazing Spider-Man, A-Train, Attack Of The Green Smelly Aliens
From Planet 27b-6, Cap n Carnage and D-Day. The four genuine searchable
aliases are:

- `4DSportsDriving&MasterTracks` → `4D Sports Driving and Master Tracks`
- `4th&Inches` → `4th and Inches`
- `ATrain&ConstructionSet` → `A-Train and Construction Set`
- `ChristophKolombus` → `Christoph Kolumbus`

The earlier 2,151 space-removal diagnostic is reproduced. It equals the strict
insertion-only count for this Games image; this equality is an observed
fixture fact, not part of either algorithm. All non-identical classifications,
including the exact reconstruction positions for every spacing-only record,
are retained in `Games.json`.

Search folds ASCII a–z only and ignores space, hyphen and apostrophe. All other
bytes, including `+` and `&`, are preserved. Games has 22,243 distinct
nonempty raw prefixes, zero raw-prefix exceptions, four normalisation-distinct
aliases and no alias prefix absent from the ordinary directory. Four folded
collisions are case-only groups and remain four pairs of exact title identities.
No normalised duplicate group is merged.

## Definitions and metadata

All embedded definitions are used. Games embeds 111 records; Demos 357;
Magazines 24; GamesBeta 22; DemosBeta 4. The format's definition ordering is not
indexed by `(field,id)`.

Calculated extension-validation lookup work:

| Pack | Lookups | Definition records visited | Duplicate definition comparisons |
|---|---:|---:|---:|
| Games | 2,123 | 29,761 | 6,105 |
| Demos | 882 | 109,929 | 63,546 |
| Magazines | 104 | 1,145 | 276 |
| GamesBeta | 83 | 502 | 231 |
| DemosBeta | 12 | 21 | 6 |

The Games scan counts exactly reproduce 2,123/29,761 and the 6,105 pair
comparisons. The Demos duplicate-definition pass is comparatively expensive
because 357 records are retained. Source/resolved platform references, fact
IDs and Contributor qualifiers are counted independently; Memory qualifiers
are counted as pool tags 1/2/3, not definition references.

Definition validation needs membership, duplicate rejection and reference
domain checks. `whdf_catalogue_definition` additionally needs the complete
description/base/arcade record. Stable external field/ID pairs must remain
recoverable even if a future representation derives a shorter runtime lookup.

## Variants, extensions and archives

Every one of the 5,121 variants has an explicit extension block in v1. Games
has 3,973 extension records and 8,014 facts. Its fixed 129,656-byte extension
section contains 2,376 distinct byte payloads; 1,597 duplicates occupy 41,074
aligned bytes beyond their first occurrences. Across all packs, 61,878
aligned extension bytes are repeated payloads. The compatibility signatures
include source/resolved platforms and the complete ordered fact tuple
(field, ID, qualifier, number, strength, conflict and occurrences), so the
duplicate result does not discard qualifiers or provenance.

An individual extension accessor currently walks from the first record:
Games retrieval of first/middle/last requires 1/1,987/3,973 records visited and
crosses 0/64,744/129,634 bytes to the record. This is a possible future
query-time cost, not a claim that the normal open traverses the section that
way; measured startup performs one linear validation pass.

Archive records are 100% title-stripped. Games uses 55,622 archive-header
bytes, 36,321 encoded bytes and 2,299 per-record pad bytes. The 10 suffix
entries cost 700 dictionary-table bytes in Games because the combined suffix
and version table contains 116 entries. Ten suffix payload strings occupy 41
bytes, while 106 version strings occupy 523 bytes and receive 6,048 suffix
token references. Two Games suffix entries are unused by archive tokens.
Dictionary and stripping behaviour is useful and should not be removed merely
to reduce metadata.

## Numeric limits and access classification

Observed maxima fit these useful narrowest widths:

- aliases, title lengths, suffix lengths, archive encoded/expanded lengths,
  extension fact count and platform IDs: 8 bits;
- title/variant/archive counts, title indexes, definition/fact IDs and
  variant extension/version indexes: 16 bits;
- section offsets/lengths, file/archive byte offsets and archive sizes/CRCs:
  32 bits.

The maximum fact ID is 417; the maximum version dictionary index is 105;
maximum extension index is 3,972 plus the `0xffff` absent sentinel. Maximum
archive expanded name is 64 bytes. CRC32 naturally approaches 32 bits and is
not narrowable; the maximum archive size is 66,993,137 bytes. These are fixture
maxima, not format limits. Counts and IDs should not be narrowed solely from
this corpus without an explicit compatibility/growth policy.

Work is classified in the JSON:

- Build-time derivation: title ordering, ranges, dictionary selection and
  definition use-set.
- Mandatory safe-open validation: all bounds, section ordering, records,
  references, aliases, canonical padding and definition uniqueness.
- Full verification: catalogue CRC and every exact archive-name round trip.
- Query-time work: search exception preparation, prefix merge, alias merging,
  contains scan and sequential extension accessor lookup.

Skipping validation for writer-derived correctness would weaken malformed-file
rejection. Moving metadata to the writer must be paired with a bounded reader
validation proof, not with blind trust.

## Ranked Stage 2 experiments

1. **Writer-emitted search preparation metadata.** Games stores 2,161 display
   records but has only four searchable aliases and zero raw-prefix
   exceptions. Current preparation scans titles and display records to derive
   0 and 4 entries. Emit only the validated sparse result, retaining the full
   exhaustive fallback. Likely benefit: avoid session discovery and its 32-byte
   alias allocation. Native builder and memory cost are small but the reader
   must reject stale, duplicate or incomplete lists. Next experiment: one
   complete optional table against the full all-pack oracle and a READY timing
   experiment.

2. **Compact the two thousand reproducible display overrides.** The display
   section is 51,212 bytes, 13.16% of Games. The
   record text itself is 34,913 bytes and 2,157 of 2,161 records are
   normalisation-equivalent; 2,151 are strict space insertions. This has a
   real file/resident benefit case, but a bit for every position or another
   delta form needs a native-builder, malformed-input and 2 MiB experiment.
   Preserve the four genuine aliases and all punctuation exactly.

3. **Reuse and directly locate extension payloads.** Repeated aligned
   extension payloads total 61,878 bytes across packs (41,074 in Games), while
   5,121 extension records are all explicit. A shared-payload/index design may
   also remove middle/last sequential query walks. The native builder must
   intern deterministically and the reader must reject out-of-range/shared
   payloads; selection timing is hypothetical until measured. Next experiment:
   prototype interned size, index bytes, open validation and fact-access work.

4. **Make definition references directly searchable without weakening
   validation.** Across packs the reader performs 3,204 calls and 141,358
   record visits plus 70,164 duplicate comparisons. Writer ordering plus a
   bounded binary lookup or validated reference mapping is plausible. A mapping
   costs memory and IDs must remain stable; duplicate detection cannot simply
   disappear for untrusted files. Compare reader-only work and complete
   validation, separately from timings.

5. **Do not store packed normalised raw strings yet.** The all-pack evidence
   shows raw and normalised lengths are already equal for these fixtures, so a
   39,136-byte Games copy duplicates data. It can only be justified by a later
   measured search benefit, and case-only collisions argue against key
   coalescing. Keep this as an explicit negative evidence item.

6. **Retain archive stripping and suffix/version dictionaries.** Games
   expands all 3,973 exact names from stripped titles, receives 6,048 suffix
   tokens and stores 106 exact versions. The 1,264-byte section is small
   relative to 94,244 archive bytes, and current round trips are complete.
   Replacing it without a stronger size/access result would trade proven
   exactness for little potential gain.

## Verification and decision

- New focused Python tests pass: boundary reads, truncated sections, malformed
  alignment/padding, spacing reconstruction, punctuation, cross-prefix
  aliases, collisions, sentinel values and integer widths.
- Actual host commands were
  `python -m unittest tests.test_analyse_catalogue_v1 -v`,
  `make TARGET=host catalogue-test`,
  `make TARGET=host search-test` and
  `make TARGET=host source-check`.
- The complete analyser was run twice. The five per-pack comparable JSON
  files, `summary.json` and `summary.csv` are byte-identical between final
  runs. Their hashes are in `determinism-sha256.json`.
  `run-metadata.json` is intentionally separate.
- Physical A500+, physical A600 and connected WinUAE figures were read but
  no emulator/native/hardware run, timing or memory-qualification check was
  requested or performed; no seconds-saved inference is made.

Evidence is sufficient to begin Stage 2 **experiments only**. It does not yet
select a v2 layout, justify narrowing format limits, prove 2 MiB-only
operation or authorise moving validation into build-time trust.

Primary implementation references: `include/catalogue.h`,
`src/catalogue/builder.c`, `src/catalogue/reader.c`,
`src/catalogue/search.c`, `tools/catalogue_verify.py` and
`tools/search_verify.py`.
