# Catalogue Version 2 — Stage 3A architecture experiments

## Executive recommendation

**Adopt an inline-title core for Stage 3B, retain direct title offsets and
catalogue-local definition references, reserve character masks as an optional
feature, and reject the normalised stream for the default core.**

The recommended Games download with optional masks is 336,684 bytes, compared
with 343,684 bytes for Stage 2 Balanced and 389,260 bytes for v1. It requires
325,074 bytes of core resident data, a modelled 330,194-byte open peak,
349,910 bytes with the full session candidate cache, and has a 94,242-byte
largest section. These are binary measurements and 68000-width calculations,
not native timings or a 2 MiB qualification.

The inline core alone is 325,068 bytes. It removes both the sparse display
section and display-offset directory, while reconstructing every display
spelling. It adds four descriptor bytes to every title; the Games saving over
Balanced is therefore 18,616 bytes, not the display-section saving counted
twice.

Character masks are correct in the model and retain an exact resident fallback.
Their 11,616 Games bytes and 2,904 word tests per nonempty Contains query need
a measured native benefit. The 56,676-byte normalised stream is rejected from
the default core: it adds substantially more than the masks and a
variable-length stream still requires delimiter work after a mask rejection.

**Verdict: the architecture is ready to inform Stage 3B, but the product is not
yet ready to freeze the specification or start production implementation.**
The smallest closing experiment is a portable 68000-sized creation/open
prototype for the inline descriptor, exception validation, local references,
and one bounded external-sort budget, including a native masks comparison.

## Scope and provenance

This is host-only research. It does not alter production C, headers, format
magic, the benchmark controller, emulator behaviour or hardware profiles.

Controls:

| Evidence | Identity/result |
|---|---|
| Stage 2 revision | `c2eaec375fbfe468ecc9d58f0d08a797b9af89ea` |
| Stage 1 revision | `9944fd9` |
| v1 production baseline | `2e0649a` |
| Stage 2 Games Compact/Balanced/Performance | 320,452 / 343,684 / 411,976 bytes |
| Stage 2 controls | all 15 image hashes and sizes match the archived manifests |
| Stage 3A images | 20: four Contains/storage configurations for each of five packs |
| Logical archives | all 5,121 exact name/size/CRC-state round trips |
| Determinism | 44 comparable files identical across two complete runs |

The Stage 3A magic is `WHDRX3A\0`, remains non-production, and is used only by
ignored evidence. The current 16-bit experimental count fields are not a
production growth decision.

Run the complete campaign:

```bat
python tools\model_catalogue_v2_stage3a.py
```

Run one pack and feature:

```bat
python tools\model_catalogue_v2_stage3a.py --pack Games --feature masks
```

Run focused tests:

```bat
python -m unittest discover -s tests -p test_model_catalogue_v2_stage3a.py -v
```

Evidence is generated below ignored `build/catalogue-analysis/stage3a/`.
Commands, input identities, SHA-256 values, binary images, JSON/CSV reports,
fresh-process decodes and mismatch controls are retained there.

## Corrected search methodology

The Stage 2 `query_work()` path was not an independent reader test: expected
and actual results both called `search_expected()` over writer-side title and
display lists. Stage 3A separates the three responsibilities:

1. **Oracle:** `search_verify.expected()` exhaustively scans the decoded v1
   logical reference.
2. **Candidate:** `ImageReader` receives only the decoded Stage 3A image and
   performs prefix range selection, exception merging and the selected
   core/mask/stream path.
3. **Comparator:** complete ordered identity lists, page concatenation,
   continuation/more state and end state are compared.

`ImageReader` has no writer-side title table, alias table, hidden display map or
expected result. The normalised stream is consulted only on a stream-enabled
path. The mask-only path reconstructs titles from the core and does not use a
predecoded normalised stream.

Blank browse, every workload and page sizes 1, 16 and greater than the result
count concatenate to the complete oracle result. Starts-with and Exact use the
actual two-byte directory and merge in sorted exceptions by title-directory
identity. Distinct case-only pairs remain distinct groups. Every Games raw
prefix is checked: 22,243 ordered identity comparisons pass.

Counters are taken where the work occurs:

- directory reads;
- title records traversed;
- 32-bit mask words tested;
- resident strings inspected;
- normalised characters examined;
- variable-stream bytes skipped.

Input title lengths are not relabelled as observed byte comparisons.

Negative controls:

- uncorrected CRC damage is rejected;
- a genuine-alias descriptor omission is rejected;
- a disturbed exception is rejected;
- a cleared required mask is rejected;
- an isolated `full=False` decode bypass detects a real result mismatch;
- normal validation is not weakened to accommodate those controls.

The loaded-both, stream-skipped, masks-skipped and both-skipped paths all
produce the same complete results in every pack.

## Inline display experiment

The provisional inline descriptor is appended to each title record:

| Field | Width | Meaning |
|---|---:|---|
| first variant | 32 | unchanged |
| raw key length | 16 | unchanged |
| variant count | 16 | unchanged |
| display kind | 8 | raw, inserted spaces, equivalent literal, distinct literal |
| reserved | 8 | zero |
| payload length | 16 | insertion list or literal length |
| raw bytes | variable | exact original title |
| display payload | variable | position list or exact literal |
| record pad | 0–1 | canonical even padding |

Insertion positions are output-byte positions, ascending and unique. Repeated
spaces are repeated positions. A raw spelling is never deleted, replaced or
reordered. If a position cannot fit one byte, the writer uses an exact literal
fallback. Raw display returns the original bytes without payload; equivalent
literals and distinct literals preserve exact literals and differ only in
search classification.

Games classification:

| Type | Titles |
|---|---:|
| Raw | 743 |
| Inserted spaces | 2,151 |
| Equivalent literal | 6 |
| Distinct literal | 4 |

There are 4,049 inserted-space positions. The exact spelling is reconstructed
for all 2,904 titles. Demos has 576 insertion records, Magazines 89 and both
Beta packs are derived independently in the per-pack reports.

Games storage:

| Component | Bytes |
|---|---:|
| Stage 2 sparse display section | 22,936 |
| Stage 2 display-offset directory | 11,616 |
| Inline per-title descriptors | 11,616 |
| Inline moved payload | 4,247 |
| Net display/access change | -18,616 |

The moved 4,247-byte payload appears on both sides of the comparison and is
not credited twice. Prefix boundaries are regenerated from the new variable
record boundaries. A page row requires one title-offset read and one title
record decode. A raw scan can skip the payload using the checked descriptor
length without reconstructing output.

Malformed descriptors, duplicate positions, past-end positions, overlong
literals, noncanonical padding and wrong equivalent/distinct classifications
are rejected. Focused tests cover leading, trailing, repeated and internal
spaces, raw names containing spaces, punctuation, non-ASCII bytes and a
position beyond 255.

**Decision: adopt for Stage 3B.** The file and resident saving is material, the
representation is bounded, and it simplifies display lookup. The principal
drawback is descriptor work in the visible-row path, which needs native
measurement for final confirmation.

## Search coverage and ordinary open

The modelled ordinary-open path performs one title traversal:

1. validate the raw title and derive only the required normalised prefix;
2. structurally validate insertion positions;
3. for the 10 literal overrides, independently normalise raw and display bytes;
4. consume the sorted exception stream in parallel;
5. verify exception kind, identity, prefix, ordering and multiplicity;
6. reject missing, duplicate, extra and leftover records.

Games work is 2,904 raw-prefix comparisons, 2,151 structural insertion checks,
4,049 positions checked, 20 literal normalisations, and four exception records.
There is no second title/display pass and no hidden exhaustive prefix rebuild.
The classification `insert-only ignored ASCII spaces` cannot change raw order
or normalised spelling.

The exception representation supports raw-prefix exceptions and genuine
display aliases, including both kinds for one title. Its reference is the
inline title index, and records sort by folded prefix, identity and kind.
Queries use a binary prefix range and one merge/deduplication step in
title-directory order.

Optional masks and the normalised stream are separate:

- validation at open compares every mask to core data;
- RAM generation is bounded but does work before a usable session;
- an installation trust marker cannot alone prove semantics after damage or a
  rule-version change;
- a valid CRC detects damage but cannot prove complete semantic search
  coverage.

If optional validation or allocation fails, the image remains usable through a
complete resident scan. Unsafe required-core corruption is rejected.

| Stage | Required bounds | Search semantics | Integrity | Intended damaged-data outcome |
|---|---|---|---|---|
| Build | checked counts, offsets and arithmetic | derive all classes and exceptions | candidate CRC | reject and retain active image |
| Installation/full verify | every section and directory | exhaustive archive/search proof | full CRC | reject candidate |
| Ordinary open | all local records and references | one-pass bounded exception proof | no full CRC pass | reject unsafe core; skip invalid optional accelerator where safe |
| Query | continuation and page bounds | exact resident matching | none | exhaustive fallback |

Repaired-CRC truncation, missing aliases, stale exceptions and stale masks are
separate tests. The matrix deliberately does not treat repaired CRC as trust.

## Definition references

Definitions remain canonical `(field, external ID)` records with their direct
offset directory. Complete external-ID lookup and stable meanings are
therefore unchanged. Extension payloads instead carry a checked 16-bit
catalogue-local reference:

| Value | Meaning |
|---|---|
| 0 | absent/existing zero semantics |
| 1–`N` | canonical definition row index plus one |

There are 111 Games definitions and 357 Demos definitions. Source and resolved
platforms, fact IDs and Contributor qualifiers encode the same width but are
checked against the expected domain. A local value for the wrong field is a
format error. Memory qualifiers remain pool tags 1/2/3, not local definition
references. The model checks missing, duplicate, out-of-range and wrong-domain
cases.

The representation does not save extension bytes at these corpus widths;
its benefit is removing runtime stable-key lookup from extension validation
and retrieval. The canonical external directory remains 444 bytes for Games
and 1,428 bytes for Demos.

| Pack | Definitions | Local probes | v1 records visited | Direct-reference upper comparisons |
|---|---:|---:|---:|---:|
| Games | 111 | 1,102 | 29,761 | 0 for local field access |
| Demos | 357 | 434 | 109,929 | 0 for local field access |

External-ID lookup retains the Stage 2 binary-search bound (7,714 comparisons
upper bound for Games unique-payload probes; 3,906 for Demos). Local reference
domain checks are one indexed definition access plus a field comparison per
reference. Host comparison counts are not converted into Amiga timing.

**Decision: adopt for Stage 3B**, with mandatory domain checks and the canonical
directory retained.

## Contains acceleration

All four images were generated on the same inline/local-reference core:

| Configuration | Normalised stream | Character masks | Games file bytes |
|---|---|---|---:|
| Core | no | no | 325,068 |
| Masks only | no | yes | 336,684 |
| Stream only | yes | no | 381,744 |
| Both | yes | yes | 393,360 |

One 32-bit mask is stored per title group and includes all searchable
spellings. Normalised byte `b` sets bit `b mod 32`. A true substring match
necessarily has all query bits set; collisions can only create false
positives, which are confirmed by exact text matching.

Masks-only is a real path: every rejected title is not normalised or fetched
from a stream. A surviving title reconstructs its raw/inline display spelling
from the core. The model exercises short/common/miss and punctuation queries.
Loaded, skipped and failed-optional-allocation paths return identical complete
results.

The Stage 2 indexed stream is 56,676 Games bytes. A compact experiment stores
one packed catalogue-order raw key per title plus 4 genuine aliases:

| Stream representation | Games bytes |
|---|---:|
| Stage 2 length/index/terminator | 56,676 |
| packed raw keys plus aliases | 42,151 |

The packed form is 14,525 bytes smaller but has no constant-time title skip.
After a mask rejection, a reader still advances through at least each packed
length boundary unless it adds offsets or checkpoints, which recreate part of
the saved cost.

Masks are **reserve as optional pending native benchmarks**. The stream is
**reject from the default core** because its measured storage is high and no
host operation count demonstrates a 7 MHz benefit.

## Games comparison and all-pack results

| Configuration | File bytes | Required resident | Peak open | Full session | Largest block | Startup work | Contains work |
|---|---:|---:|---:|---:|---:|---|---|
| V1 single-pass | 389,260 | 425,440 | 438,692 | 438,692 | 129,656 | normalise exceptions at setup | exhaustive/optional cache |
| Stage 2 Compact | 320,452 | 332,066 | modelled 332,066 | 345,286 | 94,242 | one validation pass | core scan |
| Stage 2 Balanced | 343,684 | 343,682 | modelled 343,682 | 356,902 | 94,242 | one validation pass | core scan |
| Stage 2 Performance | 411,976 | 343,682 | modelled 411,976 | 425,194 | 94,242 | optional validation added | masks plus stream |
| Inline core | 325,068 | 325,074 | 330,194 | 338,294 | 94,242 | bounded one-pass search proof | core scan |
| Selected masks only | 336,684 | 325,074 | 330,194 | 349,910 | 94,242 | core proof plus mask validation | mask scan plus survivors |
| Recommended combined | 336,684 | 325,074 | 330,194 | 349,910 | 94,242 | same as masks only | same as masks only |

All four smaller packs:

| Pack | Core bytes | Masks-only bytes | Required resident | Largest block |
|---|---:|---:|---:|---:|
| Demos | 80,124 | 83,312 | 80,132 | 24,332 |
| Magazines | 8,404 | 8,816 | 8,412 | 2,596 |
| GamesBeta | 10,376 | 10,804 | 10,384 | 2,936 |
| DemosBeta | 1,560 | 1,604 | 1,568 | 360 |

The comparison targets remain met for Games: file below 350,000 bytes,
required resident below 380,000 bytes and largest allocation around 100 KiB.
The target values are comparison points, not 2 MiB qualification.

## Native creation and reader budget

The following numbers use 68000-width records, not Python object sizes.

### Creation phases

| Phase | Count/size | Simultaneous modelled live data | Disk/result implication |
|---|---:|---:|---|
| Parse and prefix sort | 1,024 × 68 bytes | 69,632 bytes | existing one-prefix strategy |
| Display/search classification | Games 2,904 × 12 bytes | 34,848 bytes | one title at a time can reduce actual storage |
| Extension remap | 3,973 mappings × 8 bytes | 65,536-byte bounded chunk | mapping run on disk beyond chunk |
| Section assembly | 1 × 4,096 bytes | 4,096 bytes | candidate stream |
| Full verification | 1 × 4,096 bytes | 4,096 bytes | source image reread |
| Active/backup state | file/candidate handles and directory state | unknown | retain verified active/backup policy |

Games concrete external deduplication budgets:

| Batch | Run records | Live heap model | Temp disk high-water | Disk passes |
|---|---:|---:|---:|---:|
| 32 | 32 × 68 bytes | 38,056 bytes | 400,286 bytes | 4 |
| 128 | 128 × 68 bytes | 44,584 bytes | 400,286 bytes | 2 |

Both budgets use a bounded run keyed by a stable 32/64-bit fingerprint, compare
equal-fingerprint payloads byte-for-byte, map old to canonical offsets, and
sort mapping records by old offset before bounded variant rewriting. Canonical
payload order remains first-use order by retaining run source identity in every
mapping. Collisions do not coalesce records. Cancellation closes the current
run, deletes only named candidate/work files and releases parser/range state.

Reader temporary/live allowances:

| Purpose | Games value |
|---|---:|
| Required core sections | 324,890 bytes |
| catalogue object | 184 modelled bytes |
| direct title offsets | 11,616 bytes (already within resident accounting) |
| display reconstruction scratch | 57 bytes |
| exception validation workspace | stream in parallel; no title-sized copy |
| zero/full candidate cache | 0 / 11,616 bytes |
| search session | 1,604 bytes |
| temporary structural/read buffer | 5,120 bytes |
| optional mask failure | exact complete-resident scan |

The previous v1 variant-owner array is recovered from contiguous title variant
ranges and is zero bytes in this model. Orphan/reference checks still need
bounded bit/range tracking; the final C implementation must prove temporary
storage against the real extension stream.

Unknowns are executable size, stack high-water, runtime and DOS buffers,
allocator metadata, fragmented free-space and total OS/application allowances.
No machine with 2 MiB installed is assumed to have 2 MiB free.

**Qualification:** not measured.

## Provisional growth choices

The model records the intended production direction without freezing bytes:

- restore 32-bit global title, variant and archive counts;
- retain 16-bit format and search-rule versions;
- use checked 32-bit count/offset arithmetic;
- retain 4-byte direct extension offsets;
- retain explicit big-endian values, even record alignment and independent
  section allocation;
- distinguish unknown required features (reject) from optional sections
  (skip/fallback only when resident semantics remain complete).

The provisional wider header adds 8 bytes; final field locations remain for
Stage 3B. Checked synthetic boundaries include 255, 65,535, 65,536 and
`0xffffffff`. Any retained 16-bit internal index must have an explicit
sentinel and checked fallback, and must not inherit a corpus maximum as a
format limit.

## Decision register

| Decision | Status | Strongest evidence | Principal drawback |
|---|---|---|---|
| Inline display formatting | **adopt for Stage 3B** | 18,616-byte Games saving; every display reconstructs | four bytes per title and descriptor branch |
| Direct local definition references | **adopt for Stage 3B** | removes stable-key probe for local extension access | mandatory wrong-domain validation |
| Bounded ordinary-open exception proof | **adopt for Stage 3B** | one title traversal; negative stale/missing controls | literals still require full normalisation |
| Character masks | **reserve as optional pending native benchmarks** | exact masks-only path and correct skip/fallback | 2,904 mask words per Games Contains |
| Normalised stream | **reject** | 56,676-byte cost and residual variable skip | no measured 68000 benefit |
| Direct title offsets | **adopt for Stage 3B** | predictable first/middle/last access | 11,616 Games bytes |
| Canonical external definition directory | **adopt for Stage 3B** | stable external-ID lookup preserved | 444/1,428 directory bytes |
| 32-bit global counts | **adopt for Stage 3B** | checked growth model and no effective narrow limit | +8 provisional header bytes |
| 2 MiB native claim | **unresolved** | numeric budgets complete | executable/stack/fragmentation unmeasured |

No unresolved format item in the table rules out beginning a Stage 3B
prototype, but the native qualification items prevent freezing the production
specification or claiming 2 MiB readiness.

## Verification record

- Stage 1 host analyser/test controls remain independent and unchanged.
- Existing Stage 2 focused tests: 9 pass.
- New Stage 3A focused tests: all runnable tests pass.
- Complete Stage 3A: 20 images, 5,121 archive identities per logical core
  comparison, all 22,243 Games raw prefixes and all 25 Games workloads.
- All 20 selected images decode independently in fresh Python processes.
- Two complete evidence directories contain 44 byte-identical comparable
  files.
- Old Stage 2 research images and production source are unchanged.
- Python timing is intentionally absent. No WinUAE, Amigent, physical hardware,
  network, GUI, ranking or selection work was performed.

## Deliverables

- `tools/model_catalogue_v2_stage3a.py`: reusable campaign and image-only reader;
- `tests/test_model_catalogue_v2_stage3a.py`: focused codec, oracle, paging,
  mask, definition and exception tests;
- `build/catalogue-analysis/stage3a/`: ignored images, manifests, summaries,
  fresh decodes and deterministic comparison;
- this report.

Stage 3A stops here. No final byte contract, production writer/reader, native
build, profile, release or publication is created.
