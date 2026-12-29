# WHDFetch Catalogue Version 2 specification

## Status and scope

This document is the authoritative byte contract for the host reference
catalogue and the future portable C writer and 68000 reader. It is ready for
**specification review**, not format approval or Stage 4 implementation.
Normative statements use **must** or **must not**. Rationale is explicitly
labelled.

The format is one self-contained big-endian catalogue per pack. It is not
compatible with v1 at the byte level. The v1 reader and independent v1 logical
oracle remain controls. A v2 decoder must never reinterpret unknown bytes by
using v1 rules.

The reference writer is `tools/catalogue_v2_reference.py`; the independent
byte-only decoder is `tools/catalogue_v2_verify.py`. Neither is production C.

## Fundamental types and arithmetic

All multi-byte integers are unsigned, big-endian, and stored without padding.
Unless a table says otherwise, bytes are 8-bit values interpreted as exact
bytes, not characters. A byte value of `0` in a title, definition string or
literal name is invalid.

| Name | Width | Range |
|---|---:|---:|
| `u8` | 1 | 0–255 |
| `u16` | 2 | 0–65,535 |
| `u32` | 4 | 0–4,294,967,295 |

All additions, multiplications, alignments and conversions to file-seek,
allocation or native signed types must be checked before use. Round
`alignment(value, 4)` as `(value + 3) & ~3` only after proving that addition
does not overflow the calculation width. A requested allocation larger than
the native `ULONG`/`size_t` equivalent, file type, address space or available
memory is a documented capacity failure, not wraparound.

## Fixed header

The fixed fields occupy 72 bytes. Ten 12-byte directory entries follow, making
the canonical initial header and directory **192 bytes**. A future directory
can have more entries; every reader must derive the exact header extent from
the declared entry count.

| Offset | Width | Type | Meaning and legal value |
|---:|---:|---|---|
| 0 | 8 | bytes | Magic `57 48 44 46 56 32 00 00` (`WHDFV2\0\0`) |
| 8 | 2 | `u16` | Format version, 2 |
| 10 | 2 | `u16` | Search-rules version, 1 |
| 12 | 2 | `u16` | Total header plus directory size |
| 14 | 2 | `u16` | Number of directory entries |
| 16 | 4 | `u32` | Total image size, including header |
| 20 | 4 | `u32` | Pack identity |
| 24 | 4 | `u32` | Release identity |
| 28 | 4 | `u32` | Source identity |
| 32 | 4 | `u32` | Definition-set identity |
| 36 | 4 | `u32` | Builder identity/provenance discriminator |
| 40 | 4 | `u32` | Global title count |
| 44 | 4 | `u32` | Global variant count |
| 48 | 4 | `u32` | Global archive count |
| 52 | 4 | `u32` | Prefix-directory entry count |
| 56 | 4 | `u32` | Required feature bits; currently `0x00000001` |
| 60 | 4 | `u32` | Optional feature summary; currently zero |
| 64 | 4 | `u32` | Whole-image CRC32 |
| 68 | 4 | `u32` | Reserved; must be zero |

Format version, search-rules version and identities are deliberately separate.
Changing the byte meanings changes the format version. Changing only folding,
ignored bytes, matching or exception identity changes the search-rules
version. Rebuilding the same logical source with another valid implementation
must not change the bytes.

The release/source/definition/builder identities are reproducible CRC-32 values
derived from the exact inputs below. They do not depend on a v1 binary, a
pre-existing manifest, timestamps, absolute paths, compiler identifiers, Git
state, process IDs, host names or elapsed time. The reference and production
writer use the same byte inputs:

| Identity | CRC-32 input |
|---|---|
| pack | ASCII `WHDFPACK-v2\0`, then the exact canonical pack name |
| release | exact UTF-8 bytes of the DAT header `<version>` text, or zero bytes when absent |
| source | for each archive in variant order: name length `u32`, size `u32`, CRC-present `u8`, CRC-valid `u8`, exact XML-decoded name bytes, CRC `u32` |
| definition set | complete v2 section 6 followed by section 7, including canonical records, offsets and zero padding |
| builder | the ten ASCII bytes `WHDFCAT-v2`, with no terminator |

Unknown DAT revision state hashes the empty byte sequence. Identity fields
describe logical source/content inputs, not emitted image bytes. Definition
identity therefore tracks the sorted local definition numbering. Builder
identity describes the stable builder rules tag and changes only when an
incompatible deterministic generation rule is changed independently of the
format version. The whole-image CRC at bytes 64–67 remains a separate integrity
value and is never an identity input.

## Section directory

Every directory entry is 12 bytes:

| Offset in entry | Width | Meaning |
|---:|---:|---|
| 0 | 2 | Section ID |
| 2 | 2 | Section flags |
| 4 | 4 | File-relative byte offset |
| 8 | 4 | Payload length, excluding inter-section padding |

Canonical initial v2 directory order is section ID ascending:

| ID | Name | Initial presence |
|---:|---|---|
| `0x0001` | Prefix directory | Required |
| `0x0002` | Titles | Required |
| `0x0003` | Title offsets | Required |
| `0x0004` | Variants | Required |
| `0x0005` | Archives | Required |
| `0x0006` | Definitions | Required |
| `0x0007` | Definition offsets | Required |
| `0x0008` | Dictionaries | Required |
| `0x0009` | Shared extensions | Required |
| `0x000A` | Search exceptions | Required |

Section flags currently use only bit 0 (`0x0001`, required by the core). Other
bits must be zero. A future known optional section is allowed to have flags
zero. For an unknown section, flags zero means the entire payload is
independently skippable and cannot alter core results; a set required bit must
cause an unsupported-required-section outcome. Unknown optional entries are
represented solely by directory entries; optional summary bits are reserved and
must be zero. An unknown optional section may never define title identity,
matching, archive recovery, definitions or any other core semantic.

Section IDs must be nonzero and unique. Present payloads and zero-length
mandatory arrays must be in file-offset order without gaps except 0–3 zero
bytes that align the next **offset** to four bytes. For a zero-length array,
its offset is still the current canonical cursor and may equal the next
section's offset. Every nonzero payload must be exactly covered by its
directory length. The file must end at the final payload's end; there are no
trailing bytes. Directory lengths do not include alignment padding.

Offset `0` is not an absent marker. Presence is represented by the directory
entry itself. Section-relative offsets never cross section boundaries.

## Integrity

Catalogue integrity is the reflected CRC-32 polynomial `0xEDB88320`, initial
value `0xFFFFFFFF`, no per-octet reflection after processing, and final XOR
`0xFFFFFFFF`. This is the same bitwise result as ISO HDLC/PKZIP CRC-32.

The calculation covers every image byte from offset zero through the final
byte, but bytes 64–67 are zero for calculation. The stored field is written
after calculation. Header, directory, alignment bytes and all payload bytes
are covered. The worked ASCII vector `123456789` has CRC-32 `0xCBF43926`.
The reference images pin exact catalogue CRC values.

CRC establishes image integrity only. It does not establish authenticity,
semantic completeness, source freshness, correct search exceptions, safe
layout, or agreement with a DAT. Required structural and semantic validation
still runs after CRC repair.

Release, source, definition and build identities must be compared
independently. The catalogue CRC must not be reused as an input identity.

## Search spelling and order

ASCII folding only maps `0x61`–`0x7A` to `0x41`–`0x5A`. It is
locale-independent. Search normalisation removes exactly ASCII space
(`0x20`), hyphen-minus (`0x2D`) and apostrophe (`0x27`), while retaining
digits, plus, ampersand, punctuation, NUL (which is otherwise invalid in title
data) and all bytes at or above `0x80`.

Catalogue title order is the tuple:

1. complete raw key after ASCII folding, bytewise;
2. original raw byte length;
3. complete exact raw bytes.

Relaxed-search spelling is never an identity or sort key. Consecutive
case-only records remain distinct title identities even if their normalised
spelling is equal.

## Prefix directory, section 1

The header supplies `prefix_count`. The section is:

1. `prefix_count` consecutive two-byte folded raw prefixes;
2. zero padding to a four-byte boundary;
3. `prefix_count + 1` four-byte title-section byte boundaries.

The key for a title is ASCII-fold(first raw byte, second raw byte), with an
absent second byte represented by zero. A range boundary is a **section-relative
byte offset into the title section**, not an index. The first boundary is zero
and the terminal boundary is the complete title-section length.

Keys must be unique and ascending. Each title belongs to exactly one range.
Both one-character and non-ASCII prefixes use the same rule. Empty prefix
directories are legal only with zero titles: then the section is one
terminal `u32` zero.

The directory supports raw folded-prefix ranges. Exceptions cover titles whose
relaxed spelling has a different first two significant bytes and genuinely
distinct display spellings outside the ordinary raw range.

## Titles and inline displays, sections 2 and 3

Title records are stored in directory order and start on an even byte offset.

| Relative offset | Width | Meaning |
|---:|---:|---|
| 0 | 4 | First variant index |
| 4 | 2 | Raw-key length, 1–65,535 |
| 6 | 2 | Variant count, 1–65,535 per title |
| 8 | 1 | Display descriptor kind |
| 9 | 1 | Reserved, zero |
| 10 | 2 | Display payload length |
| 12 | variable | Exact raw-key bytes |
| 12 + raw length | variable | Display payload |
| record end | 0–1 | Zero padding to even length |

Title ranges are consecutive and cover every global variant exactly once.
Raw keys may contain high bytes and spaces but no NUL. The first variant range
is checked without a signed conversion.

Display kinds are:

| Kind | Meaning | Payload |
|---:|---|---|
| 0 | Raw | No payload |
| 1 | Insert-only | Ascending unique insertion positions |
| 2 | Equivalent literal | Complete exact display |
| 3 | Distinct literal | Complete exact display |

Kind 1 is canonical only when the display can be produced solely by inserting
ASCII space bytes and every zero-based **output byte position** fits in `u8`.
Positions must be strictly ascending and unique. Leading, trailing, repeated
and internal insertions are legal. Raw spaces are consumed as raw bytes; the
canonical writer greedily consumes a matching raw byte before classifying an
equal output byte as an insertion. This resolves ambiguous choices
deterministically.

Insertion decoding must prove that raw input is neither deleted, replaced nor
reordered, all positions are inside `raw_length + insertion_count`, and all raw
bytes are consumed. Output capacity is exactly `raw_length + payload_length`.

If insertion coordinates exceed 255, the canonical writer uses a literal.
Kinds 2 and 3 preserve every literal byte, including high bytes, and require
nonempty payloads up to 65,535 bytes. Kind 2 is canonical exactly when raw and
display have equal relaxed-search spellings. Kind 3 is canonical exactly when
they differ. A cheaper descriptor has priority: raw, then insert-only, then the
correct literal kind.

The title section ends with 0–3 zero bytes to four-byte alignment. Section 3
contains exactly `title_count` section-relative `u32` offsets into section 2.
Each offset must identify a record start and match the actual traversal.

## Search exceptions, section 10

The section starts with a `u32` record count. Each subsequent 8-byte record is:

| Relative offset | Width | Meaning |
|---:|---:|---|
| 0 | 1 | Kind, `1` raw-prefix or `2` alias |
| 1 | 1 | Reserved zero |
| 2 | 2 | Two-byte relaxed folded prefix, zero-padded |
| 4 | 4 | Title-directory index |

The section ends with zero bytes to four-byte alignment.

For a title, emit at most two records:

1. kind 1 when folded raw first two bytes differ from the first two
   significant normalised bytes;
2. kind 2 when the display's complete normalised spelling differs from the
   raw title's complete normalised spelling.

Records are ordered by title-directory index, then raw-prefix before alias.
The reference/title tuple is therefore the complete identity; no redundant
display offset is stored. Prefixes fold ASCII and pad after exhaustion. A
title that normalises to an empty string has prefix `0000`. Kinds 1 and 2 do
not imply a record exists for every raw title or every literal descriptor:
insertion-only and equivalent literals do not create alias exceptions.

## Variants and archives, sections 4 and 5

There is exactly one 12-byte variant per archive:

| Offset | Width | Meaning |
|---:|---:|---|
| 0 | 4 | Archive-section byte offset |
| 4 | 2 | Language mask |
| 6 | 2 | Version dictionary index, or `0xffff` absent |
| 8 | 4 | Shared-extension section offset, or `0xffffffff` absent |

Variant indices are implicit. The version value `0xffff` is the only absent
sentinel; all smaller values must index the version dictionary. Language mask
zero is legal. Archive offsets must be consecutive starting at zero.

An archive record is:

| Offset | Width | Meaning |
|---:|---:|---|
| 0 | 4 | Unsigned file size |
| 4 | 4 | DAT CRC word, or zero when unavailable |
| 8 | 2 | Flags |
| 10 | 2 | Encoded-name length |
| 12 | 2 | Exact expanded-name length |
| 14 | variable | Encoded name |
| end | 0–1 | Zero padding to even |

Flags currently allow:

| Bit | Meaning |
|---:|---|
| 0 | CRC was present in DAT |
| 1 | CRC is syntactically valid |
| 2 | Reuse the owning raw title before encoded bytes |

Bit 1 must not be set without bit 0. Flag bits 3–15 are invalid. A valid CRC
word of zero is distinct from absent or malformed availability. When CRC is
unavailable the stored word is zero; no reader may infer it from the catalogue
CRC or from the file size.

Encoded names consume exact literal bytes `0x00`–`0x7F`, suffix dictionary
tokens `0x80`–`0x9F`, escape `0xFE` followed by one literal byte, and reserve
`0xA0`–`0xFD` plus `0xFF`. Title stripping must happen only when flag 2 is
set. Decoding must produce exactly the expanded length and preserve arbitrary
high bytes introduced through an escape. Dictionary, record and output bounds
must be checked before write.

## Definitions, sections 6 and 7

The definition section begins with a `u16` count. A reader may represent
65,535 definitions because every local record is numbered from 1 and zero is
the absent reference. `0xffff` is therefore a **valid local reference** for
record 65,535. The on-disk count is 65,535, not 65,536.

Each record is:

| Offset | Width | Meaning |
|---:|---:|---|
| 0 | 1 | Field ID, 0–23 |
| 1 | 1 | Arcade flag |
| 2 | 2 | Stable external definition ID, nonzero |
| 4 | 2 | Description byte length |
| 6 | 2 | Base byte length |
| 8 | variable | Description bytes |
| following | variable | Base bytes |
| end | 0–1 | Zero padding |

The strings contain no NUL. Records are sorted by the stable tuple
`(field, external_id)` with no duplicates. Section 7 contains one
section-relative `u32` offset for every definition and must match the actual
traversal. The local numbering is one-based in this canonical order.

Local references encode record index plus one. They preserve the external
field/ID and meaning through the canonical section. A zero local reference
means absent. Field/domain checks are mandatory; a platform reference must
point to field 2, and a fact reference must point to the fact's field.

## Dictionaries, section 8

The dictionary section starts with:

| Offset | Width | Meaning |
|---:|---:|---|
| 0 | 2 | Suffix count |
| 2 | 2 | Version count |

Each entry contains `payload_offset:u32, length:u16`; suffixes precede
versions. Payload offsets are relative to the first byte after the complete
entry table, are contiguous starting at zero, and represent nonempty exact
byte strings. The payload ends with zero padding to four bytes. Suffix count
is at most 32 because tokens are `0x80`–`0x9F`; every version remains
indexable by its `u16` reference.

## Shared extensions, section 9

The section starts with a `u32` unique-record count. Each payload is stored
in canonical first-use order:

| Relative offset | Width | Meaning |
|---:|---:|---|
| 0 | 2 | Fact count |
| 2 | 2 | Source platform local definition reference, zero absent |
| 4 | 2 | Resolved platform local definition reference, zero absent |
| 6 | 13 × count | Ordered fact records |
| end | 0–1 | Zero padding |

Each fact is:

| Relative offset | Width | Meaning |
|---:|---:|---|
| 0 | 1 | Field ID |
| 1 | 2 | Local definition reference or zero |
| 3 | 2 | Qualifier |
| 5 | 4 | Numeric value; zero is a valid value |
| 9 | 1 | Strength, 0–2 |
| 10 | 1 | Conflict/provenance byte, byte exact |
| 11 | 2 | Occurrence count |

A Contributor fact (field 4) qualifier is a local field-5 Modification
reference. A Memory fact (field 8) qualifier is pool tag 1, 2 or 3 and is not a
definition reference. No other field may carry a qualifier. Fact order is
significant and is the existing stable definition order from the v1 logical
writer.

Deduplication compares the complete unpadded payload byte-for-byte, including
platforms, qualifier, number, strength, conflict, occurrence and all ordered
facts. A fingerprint is only a hint and must be followed by complete equality.
Padding is never part of identity.

Variants identify the exact start offset of one shared payload or
`0xffffffff`. Offset zero is not an absent marker: section 9 starts with a
four-byte count and the first legal payload starts at offset four. The writer
assigns a unique record the first time its payload is seen in variant order and
emits it at the next canonical boundary. Every later reference may reuse an
earlier exact start, including a backward reference in A, B, A order. A first
reference to unseen payload must select the next canonical record. Interior,
forward-skipping, odd, out-of-section, orphan, count-inconsistent and
misordered first-use references are invalid.

An executable bounded validator may allocate one bit per possible even
section-relative byte position. For length `n`, allocation is
`((n + 1) / 2 + 7) / 8`, computed with checked arithmetic; the 88,584-byte
Games section therefore needs 5,537 bytes. As the stream is parsed, every new
header, payload extent, padding byte and field domain is checked before its
start bit is marked. A reference is reusable only when its even-position bit
is already marked. At completion, record count, unique referenced-start count,
canonical final padding and orphan absence must agree. Failure to allocate
validation state is an allocation failure, not an unchecked fallback. The
bitmap proves boundaries, not payload uniqueness; full verification separately
compares each complete unpadded payload and enforces canonical deduplication.
Batch size, scratch storage, sort algorithm, hash choice and host iteration
order must not alter canonical bytes.

## Optional acceleration

The initial v2 contract defines **no optional payload**. The optional feature
summary and unknown-optional directory rule reserve extension capacity only.
An independently skippable character-mask section may be proposed in a later
revision after it has its own section ID, semantics, rules-version dependency
and corruption fallback. No mask allocation or normalized-key stream is part
of mandatory v2.

## Width and sentinel matrix

| Field | Maximum / sentinel | Checked zero case |
|---|---|---|
| global titles/variants/archives/prefixes | `0xffffffff` by field width; practical limit is memory/file failure | all zero is legal for an empty catalogue |
| title first variant/global variant index | `u32`, no sentinel | zero is legal |
| variants per title | 65,535 | zero invalid for a title |
| title raw/display length | 65,535 | raw zero invalid; display raw kind length zero |
| insertion coordinate | 255 | zero legal |
| version index | 65,534 normal index; `0xffff` absent | zero legal index |
| archive/extension section offset | `0xfffffffe` normal; extension `0xffffffff` absent | zero legal archive/payload start |
| definition count | 65,535 | zero legal |
| definition external ID | `0xffff` normal; zero invalid | none |
| local definition reference | `0xffff` normal record; zero absent | zero semantic absence |
| suffix count | 32 | zero legal |
| fact count | bounded by 65,535 and `count*13+6` arithmetic | zero legal |

Boundary tests around 255/256, 65,534/65,535/65,536 and `0xffffffff` must use
checked arithmetic and bounded counters; tests must not allocate images that
large merely to test widths. Practical limits can reject earlier for memory,
filesystem or Amiga address-space reasons, but must not wrap and continue.

## Failure and compatibility outcomes

| Condition | Required outcome |
|---|---|
| newer format version | reject as unsupported; update WHDFetch or rebuild |
| unknown search-rules version | reject as unsupported search semantics |
| unknown required section/feature | reject; do not ignore it |
| unknown optional section/feature | safely skip only after directory bounds and core validation |
| malformed core | reject catalogue; never return incomplete search |
| insufficient required memory | close and release; retain previous valid image |
| optional allocation failure | continue using separately validated safe core |
| truncation/CRC mismatch | reject candidate |
| incompatible definitions | reject and rebuild locally or update WHDFetch |
| unsupported capacity | fail without mutation; do not silently narrow counts |

## Worked annotated fixture

Raw `3DGame` with first variant 1, one variant and display `The 3D Game`
encodes as one 32-byte aligned title-section fixture:

```text
00000001  first variant
0006      raw length
0001      variant count
03        distinct-literal kind
00        reserved
000b      display length
334447616d65                  3DGame
5468652033442047616d65        The 3D Game
000000    one record pad + two section-tail pads

00000001000600010300000b334447616d655468652033442047616d65000000
```

Because the display normalisation differs, its exception section is:

```text
00000001    record count
02          alias kind
00          reserved
5448        prefix TH
00000000    title index

000000010200544800000000
```

For complete image offsets, CRCs and section lengths, consult the pinned
five-pack manifest at `tests/fixtures/catalogue_v2_reference.json`.

See [CATALOGUE_V2_VALIDATION.md](CATALOGUE_V2_VALIDATION.md) for the reader,
open-time, installation and full-verification contracts.
