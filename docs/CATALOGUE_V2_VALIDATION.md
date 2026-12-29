# WHDFetch Catalogue Version 2 reader and validation contract

This document defines lifecycle behaviour. The single byte authority remains
[CATALOGUE_V2_SPECIFICATION.md](CATALOGUE_V2_SPECIFICATION.md). Do not duplicate
or infer different field layouts here.

## Lifecycle matrix

| Check | Host build | Installation/full verification | Ordinary open | Resident query |
|---|---|---|---|---|
| Checked input/output arithmetic | required | required | required | continuation/page only |
| Header/directory/section bounds | required | required | required before section allocation | no I/O |
| Whole-image CRC | required | required | required | none |
| Canonical core records and references | required | required | required | assumed validated |
| Search exception completeness | required | required | bounded one-title pass | merge only |
| Recompute exact archive names | required | required | optional full verify only | never from file |
| Compare source DAT and definitions | required on source build | required for candidate provenance | not possible from image | not possible |
| Verify shared dedup/first-use equality | required | required | structural + reference proof | direct access |
| Activate candidate | no | only after all required checks succeed | no | no |
| Open file during query | no | closed before activation | closed before use | forbidden |
| Per-query heap allocation | irrelevant | irrelevant | no | forbidden |

“Ordinary open” establishes safe resident structure and complete query
semantics using encoded evidence. It cannot prove that a semantically valid
substitution agrees with an external DAT or that an external release identity
was authentic. A repaired CRC changes none of these limitations.

## Header-first reading and ownership

1. Read 72 bytes only. Reject short data, magic, version, rule version,
   unsupported feature combinations and reserved bytes.
2. Derive `header_size = 72 + 12 * entry_count`, check multiplication and
   addition, then reject if that is larger than the file or native seek type.
3. Read the complete derived header/directory. Check total file size, CRC,
   duplicate IDs, section flags and all extents before allocating a core
   section.
4. Build a sorted extent list solely for validation. Do not assign semantic
   authority to unknown optional sections. Canonical directory order and
   file-offset order are both checked.
5. Read sections in file order into independent allocations. Bound each
   allocation and retain ownership in the catalogue object. A failure releases
   only objects owned by this open attempt.
6. Validate all sections, cross-references and the one-pass search-exception
   proof. Close the source file before publishing a resident catalogue.
7. On cancellation, close the file and release all candidate-only buffers.
   Never replace a previous valid catalogue until activation succeeds.

The reader must not allocate a single whole-image duplicate merely to
calculate core bounds. A 68000 reader's largest separate allocation should be
the largest required section, currently 94,242 bytes in Games.

## Bounded ordinary-open proof

The title/exception proof is one traversal in directory order. The traversal
must:

1. validate each title's direct offset, raw length, variant range, descriptor,
   canonical padding and catalogue ordering;
2. derive only the two significant raw-prefix bytes, looking farther only to
   skip leading ignored bytes;
3. for kind 1, check ascending unique output positions and prove insert-only
   reconstruction without reconstructing or normalising the full display;
4. for kind 0, perform no full normalisation;
5. for kinds 2 and 3 only, compare bounded normalised raw/display streams and
   reject the wrong equivalent/distinct classification;
6. consume expected exception records at the current title, raw-prefix before
   alias;
7. reject omitted, duplicate, stale, extra, wrong-kind, wrong-prefix and
   misordered records, including leftovers at traversal end.

Empty, one-significant-character and entirely ignored titles use zero padding
for the absent bytes. Counters are incremented at the operation site:

- title visits;
- raw bytes inspected for prefix discovery;
- insertion records and positions;
- complete spelling equivalence comparisons;
- actual normalisation calls;
- consumed exception records;
- validation workspace and heap allocations.

Sorting checks are separate from prefix discovery. Success booleans and counts
derived from declared records are not operation counters.

The pinned Games ordinary proof is:

| Counter | Value |
|---|---:|
| Title visits | 2,904 |
| Prefix bytes read | 5,817 |
| Insert-only records | 2,151 |
| Insert positions | 4,049 |
| Full spelling comparisons | 10 |
| Normalisation calls | 20 |
| Exception visits | 4 |
| Title-sized expected list/workspace | 0 |
| Proof allocations | 0 |

No complete raw/display normalisation occurs for 2,894 Games titles. The
reference's Python counters represent algorithm operations; they are not
native timings.

## Query merge

### Starts-with and Exact

1. Normalise the query.
2. A blank query browses every title in directory order.
3. For a one-byte query, select the directory high-byte range. For two or more
   bytes, select the exact first two-byte directory key.
4. If there is no ordinary range, continue to the exception stream.
5. Scan the ordered exception stream and add matching titles to the ordinary
   identity set.
6. Deduplicate by title index and output in title-directory order.
7. Confirm each survivor by exact bounded matching.

There is no full candidate list and no sort. The algorithm may represent the
pending ordinary range and exception cursor with fixed state. Alias and
raw-prefix exceptions for one title merge without duplicate output.

### Contains

Contains examines raw spelling for every title and only kind 3 genuinely
distinct aliases. Kinds 1 and 2 cannot add a new relaxed match. It emits a
title at most once. Incremental edits, page changes and continuation use the
same encoded identities.

## Continuations and paging

A continuation identifies mode, normalised query identity, catalogue identity
and next title-directory position. It must be rejected if the mode, query or
catalogue identity changes. Zero-cache paging recomputes a bounded prefix
merge from the continuation and needs no title-sized cache. A complete-result
cache is optional; failure to allocate it must not change correctness.

Partial pages are emitted in directory order. “More” is true only when a
subsequent checked candidate exists. Reaching the terminal position is the
only end state. Cancellation abandons page state without modifying resident
data. Allocation during a resident query is forbidden.

## Direct extension validation

Each extension reference must point to a record start. A first-use-only
check is insufficient because a backward offset could still land inside an
already-seen record. Ordinary open must therefore traverse the extension
stream once, retaining the exact start identity of the previous/current
record, and verify:

- the declared count and raw extent;
- every reference is in the bounded start set;
- every start is referenced;
- equal padded payloads do not appear twice;
- newly first-seen variant references follow unique record order.

The preferred ordinary-open strategy is a bit for every possible even
section-relative byte position. It indexes only after rejecting an odd or
out-of-bounds reference and costs `((section_length + 1) / 2 + 7) / 8` bytes.
For Games this is 5,537 bytes for the 88,584-byte section, not the 297-byte
count-ordinal bitmap previously suggested. The count-ordinal approach remains
invalid because a byte offset cannot be mapped to it without additional state.
The first valid payload starts at offset four after the section count; offset
zero never means “present record”.

Two implementation strategies are permitted:

| Strategy | Temporary state for `n` unique records | Main property |
|---|---:|---|
| Even-byte start bitmap | `((s + 1) / 2 + 7) / 8` bytes plus one record cursor | exact byte-offset start proof |
| First-use order | no title-sized bitmap; one next-record index and a membership test | compact, but pointer-to-start is still mandatory |

The reference decoder traverses with an even-byte bitmap. A production 68000
reader must allocate that bounded state or fail ordinary open. The peak overlap
is the 5,537-byte Games bitmap, one 68000 reader stack frame and the separately
owned extension section; no payload copy is required. Cancellation and every
success/error exit release the bitmap exactly once. Full verification compares
the complete unpadded payload for every newly seen record to enforce
canonical deduplication; the boundary bitmap alone is not a uniqueness proof.

## Archive-to-title lookup

v2 removes the v1 variant-owner array. To recover title ownership for archive
`a`, find the one title whose checked consecutive half-open variant range
`[first_variant, first_variant + variant_count)` contains `a`. A full
verification that iterates both title and archive records may advance through
the ranges once and use bounded consecutive cursors. Arbitrary random lookup
uses a binary or bounded range search over title offsets/ranges. It must not
hide an unbounded linear title scan in normal record access.

## Required versus installation-only checks

Ordinary open checks all offsets, bounds, flags, exact payload structure,
canonical padding, title sort, ranges, local definition domains, archive
reconstruction length/tokens, direct extension starts, orphan/reference
completeness and exception completeness.

Installation/full verification additionally:

- reads and recomputes complete image integrity;
- reconstructs every exact archive name and complete definition/metadata
  tuple;
- compares local inputs and source identities;
- verifies canonical deduplication by complete byte equality;
- runs independent Starts-with/Exact/Contains oracles over all required test
  query classes;
- preserves a rollback candidate until activation.

Ordinary open cannot detect a validly formed semantic substitution (for
example, an internally consistent different archive CRC or a different exact
literal with matching classification) without trusted source comparison. It
must not advertise that capability.

## Optional and failure semantics

| State | Outcome |
|---|---|
| genuine absence | use defined core semantics |
| deliberate skip of a known optional section | use validated core |
| genuine optional allocation failure | use separately validated core |
| unsafe optional extent/flags | reject candidate or, only after image isolation, skip known optional extent without authority |
| semantically stale accelerator | disable it and use core |
| unsafe required core | hard failure; no incomplete search fallback |

A fallback may never be less complete than the mandatory core. The initial v2
format has no optional payload, so the reference golden images exercise no
mask or normalised-stream fallback.

## Resident memory and lifetimes

Calculated Games required payload is 325,072 bytes including the 192-byte
header. Required resident sections are all image payloads after the fixed
header; they are loaded separately and no image-sized copy is required. The
largest measured required section is the 94,242-byte archives section.

Additional known 68000-width project state:

| Item | Peak bytes | Lifetime |
|---|---:|---|
| extension seen bitmap | 297 | ordinary-open extension pass |
| catalogue object/section ownership model | implementation-defined, initially budgeted at 192 | resident |
| zero-cache search session | 1,604 existing project contract | search session |
| display scratch | 57 maximum observed Games display | visible row |
| complete candidate cache (optional) | 11,616 | session, fallback capable |
| header-first raw directory buffer | 192 | before section loading |

Peak required resident payload does not claim that these are additive with
executable, stack, OS/allocator metadata, DOS buffers or fragmentation. With
the 1,604-byte session and 11,616-byte full cache, known measured/calculated
project data is 338,292 bytes before executable/OS/stack and any overlapping
validation state. The extension bitmap is not simultaneously live with the
search session. Native 2 MiB qualification remains outstanding.

## Installation and recovery

A candidate is built into an isolated ignored or staging path. Full
verification completes, and the file is closed, before replacing an active
image. The installer retains the previous valid catalogue until the candidate
has been renamed/activated successfully. Failure or cancellation preserves
the previous catalogue and removes only the candidate the installer owns.
Recovery and backup policy may be implementation-specific but must never
delete the only known-good image before replacement succeeds.

## Reference commands

Generate and verify all five images twice:

```bat
python tools\catalogue_v2_reference.py --second-run build\catalogue-analysis\stage3b2\reference-second
```

Routine pinned verification:

```bat
python tools\catalogue_v2_reference.py --expect-manifest tests\fixtures\catalogue_v2_reference.json
```

Generate fresh logical v1 inputs from tracked DATs and definitions:

```bat
make TARGET=host catalogue-test
python tools\analyse_catalogue_v1.py --output-dir build\catalogue-analysis\stage3b2\v1
python tools\catalogue_v2_reference.py --v1-dir build\catalogue-analysis\stage3b2\v1
```

Independent decode-only process:

```bat
python tools\catalogue_v2_verify.py build\catalogue-analysis\stage3b2\reference\images\Games.v2.reference.cat
```

The routine test command:

```bat
python -m unittest tests.test_catalogue_v2_reference -v
```
