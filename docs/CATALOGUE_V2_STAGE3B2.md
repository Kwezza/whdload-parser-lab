# Catalogue Version 2 — Stage 3B.2 specification and golden reference

## Verdict

**Further format work required.** The exact selected byte contract is coherent,
documented and round-trips through an independent decoder, but it is presented
for user approval only. Native 68000 writer/reader measurements, 2 MiB
qualification and physical timing remain outstanding Stage 4 work. No
production writer, reader, format magic, build default or installed catalogue
was changed.

The byte contract has no known unresolved contradiction. The remaining
approval blocker is evidence, not an ambiguous field: an actual 68000
reader/writer must demonstrate memory, fragmentation, byte identity and paging
behaviour without changing this layout.

## Selected decisions

| Topic | Decision |
|---|---|
| Distribution | one self-contained image per pack |
| Header | 72-byte fixed header plus 12-byte directory entries; 192-byte initial total |
| Counts | 32-bit global title/variant/archive/prefix counts |
| Directory | canonical core IDs 1–10, required flag, four-byte section alignment |
| Titles | direct `u32` offsets and 12-byte inline descriptor header |
| Display | raw, insertion-only, equivalent literal and distinct literal kinds |
| Exceptions | eight bytes, title-directory order, raw-prefix before alias |
| Variants | 12 bytes, direct archive and shared-extension offsets |
| Definitions | canonical `(field, external_id)` records; one-based local `u16` references |
| Extensions | byte-exact shared payloads in variant first-use order |
| Optional acceleration | reserved only; no payload, mask or normalized stream |
| Integrity | reflected CRC-32 with header field bytes 64–67 zeroed |

Unknown required sections fail. Unknown optional sections have no authority
over the core. The format version and search-rules version remain independent.

## Provenance and preservation

The live branch at task start was `rewrite/whdfetch`, HEAD
`f245a16c25808e439125eedf9157a97dfd344c81`, with the sole worktree entry
`scripts/RestartWINUAE.ps1` (SHA-256
`72d0d35de1d2409267845ddcb518b8ed53c8e763786a42476be7de31a356ac6b`).
It remained untouched. Stage 3A is committed in `f245a16`; Stage 3B.1 is the
parent `487fa0f`; Stage 2 is `c2eaec3`; Stage 1 is `9944fd9`; and the
production v1 baseline identity is `2e0649a`.

The reference writer reuses the independently verified v1 logical decode. It
does not reuse Stage 3A images or write into an installed catalogue. The
tracked-input route is:

```bat
make TARGET=host catalogue-test
python tools\analyse_catalogue_v1.py --output-dir build\catalogue-analysis\stage3b2\v1
python tools\catalogue_v2_reference.py --v1-dir build\catalogue-analysis\stage3b2\v1
```

This builds from repository DATs and editable definitions with the existing
host production writer, decodes through the independent v1 oracle, and then
encodes v2. The writer-side logical objects are never exposed to the
independent v2 decoder.

## Golden five-pack result

| Pack | Archives | Titles | Stage 3A core | v2 reference | Change | CRC32 |
|---|---:|---:|---:|---:|---:|---:|
| Games | 3,973 | 2,904 | 325,068 | 325,072 | +4 | `62faaef8` |
| Demos | 904 | 797 | 80,124 | 80,144 | +20 | `e06fc335` |
| Magazines | 104 | 103 | 8,404 | 8,424 | +20 | `69d0b7bc` |
| GamesBeta | 128 | 107 | 10,376 | 10,396 | +20 | `2ff21b0d` |
| DemosBeta | 12 | 11 | 1,560 | 1,580 | +20 | `c0c0a476` |

The 20-byte common increase is:

- +16 bytes from the extensible 192-byte header versus the 176-byte research
  header;
- +4 bytes for the shared-extension record count.

Games also saves 16 bytes because four 8-byte exception records replace four
12-byte records; its net change is therefore +4. The unselected display and
mask sections remain absent.

The pinned SHA-256 values, input identities, directory offsets and section
lengths are in
`tests/fixtures/catalogue_v2_reference.json`. Full images are ignored under
`build/catalogue-analysis/stage3b2/reference/images/`.

## Gate A — bounded exception proof

Games observations exactly match the required controls:

| Observation | Value |
|---|---:|
| title visits | 2,904 |
| raw display | 743 |
| inserted-space display | 2,151 |
| insertion positions | 4,049 |
| equivalent literals | 6 |
| distinct literals | 4 |
| alias exceptions | 4 |
| full spelling comparisons | 10 |
| raw/display normalisation calls | 20 |
| prefix discovery bytes | 5,817 |
| expected-list/title workspace | 0 |
| proof allocations | 0 |

The executable byte-only verifier traverses titles and the exception stream in
parallel. It derives coverage; it does not trust a writer-side expected list.
Synthetic tests cover zero, four, 32 and 256 exception records. Repaired-CRC
controls reject missing, extra, reversed and wrong-kind exceptions.

Starts-with and Exact use actual directory ranges plus a small exception
merge, including an absent ordinary range. Contains examines raw spellings
and only genuinely distinct aliases. No resident query reconstructs
spacing-only displays for a search classification.

## Determinism and semantic coverage

Two complete all-pack runs produced identical bytes for all five images.
Fresh-process `catalogue_v2_verify.py` decodes passed for every image.

Semantic controls:

| Result | Count |
|---|---:|
| exact archive name/size/CRC-state identities | 5,121 |
| Games distinct raw-prefix queries | 22,243 |
| Games display-only prefix queries | 18,319 |
| all Games prefix identities | 40,562 |
| Games Exact/Contains/Starts workload and paging controls | 20 |
| title identity/display/variant/metadata round trips | all packs |

The prefix oracle is constructed independently from decoded source spelling
sets. Candidate results use only encoded ranges, title offsets and exception
records. A full writer/reviewer result mismatch fails generation.

## Reader and memory accounting

Games required image bytes are 325,072. The largest required section is the
94,242-byte archive section. The extension validation bitmap is exactly
297 bytes for 2,376 unique records. The ordinary exception proof is
allocation-free and title-sized-workspace-free.

Known optional/session state:

| Item | Games bytes |
|---|---:|
| zero/full candidate-independent reference image | 325,072 |
| zero-cache session | 1,604 |
| complete candidate cache | 11,616 |
| display scratch maximum | 57 |
| extension seen bitmap (open only) | 297 |
| modelled catalogue ownership object | 192 |

A 325,072 + 1,604 + 11,616 = 338,292-byte project-data budget excludes
executable, stack, allocator/OS, file buffers and fragmentation. The
extension open bitmap does not overlap the resident search session. These are
68000-width calculations and measured section bytes, not a 2 MiB
qualification.

## Negative acceptance matrix

Focused tests reject:

- bad magic, format/rules version, header size and reserved bytes;
- unknown required feature/section flag, duplicate and overlapping sections;
- misalignment, truncation and CRC damage;
- stale direct offsets and title/variant range gaps;
- invalid display kind, noncanonical padding and exception classification;
- missing, extra, reversed, stale or wrong-kind exceptions;
- stale prefix terminal boundary and absent ranges;
- interior extension pointers, orphan/dedup/first-use failures;
- bad version dictionary references, duplicate definition identity and wrong
  local domain;
- malformed archive lengths/tokens and extension counts.

Safe optional absence is specified, but initial v2 golden images intentionally
contain no optional payload. Full semantic substitution remains detectable
only through source/DAT comparison, not by structure plus repaired CRC.

## Outstanding native benchmark register

| Item | Bytes on disk affected? | Smallest closing evidence |
|---|---|---|
| valid native 68000/volume preflight | no | actual CPU and assignments inside one complete job |
| campaign complete-result/ownership/pack handling | no | one complete nonempty paired campaign with mapping validation |
| equivalent v1 versus v2 READY work | no | same workloads, actual native/WinUAE/host separation |
| Contains native crossover, including masks if revisited | only if a future optional section is enabled | loading, validation, first use and repeated query samples |
| bounded creation memory/disk collision handling | no | native run, mapped temporary files, deterministic remap |
| 2 MiB fragmentation, paging and cancellation | no | physical 68000 or explicitly controlled equivalent with allocator evidence |

No item is allowed to change this core by implementation choice alone. If a
counterexample appears, the smallest specific layout evidence must be
recorded and the normative specification rerun before user approval.

## Reproduction and Stage 4 acceptance

```bat
python tools\catalogue_v2_reference.py --second-run build\catalogue-analysis\stage3b2\reference-second
python tools\catalogue_v2_reference.py --expect-manifest tests\fixtures\catalogue_v2_reference.json
python -m unittest tests.test_catalogue_v2_reference -v
python -m unittest tests.test_analyse_catalogue_v1 tests.test_model_catalogue_v2 tests.test_model_catalogue_v2_stage3a tests.test_stage3b1_campaign -v
```

Stage 4 must compare Windows and native Amiga writers to every golden byte,
then repeat fresh native decode, full source comparison and resident query
workloads. The proposed acceptance sequence is:

```bat
catalogue_build <defs> <Pack> <dat> native-v2.cat
catalogue_v2_verify native-v2.cat
compare native-v2.cat with <Pack>.v2.reference.cat byte-for-byte
catalogue_read/verify and the Stage 4 search oracle on native-v2.cat
```

Native writer equivalence, 68000 timings and 2 MiB qualification are not
claimed in Stage 3B.2. Authorisation remains with the user after reviewing
[CATALOGUE_V2_SPECIFICATION.md](CATALOGUE_V2_SPECIFICATION.md) and
[CATALOGUE_V2_VALIDATION.md](CATALOGUE_V2_VALIDATION.md).
