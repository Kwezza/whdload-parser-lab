# Catalogue format and resident reader

The version 1 catalogue is a self-contained, per-pack binary. The writer reads
the existing bounded DAT/parser inputs, sorts each populated folded prefix
range, emits independent aligned streams and verifies the sibling candidate
before activation. The resident reader is a separate linkable module: it needs
`memory.o`, `io.o`, `format.o` and `reader.o`, and no importer/XML/CSV/job/GUI
object.

## Version 1 byte contract

All integers are unsigned big-endian values. Offsets are relative to the start
of the file, record lengths exclude the following alignment bytes, and section
lengths include their canonical four-byte tail padding. There are no native
structures, pointers, ABI enums or host-sized values in the image.

The 128-byte header is:

| Offset | Width | Value |
|---:|---:|---|
| 0 | 8 | magic `57 48 44 46 43 41 54 00` (`WHDFCAT\0`) |
| 8 | 2 | format version, currently 1 |
| 10 | 2 | header size, 128 |
| 12 | 4 | feature bits, zero for version 1 |
| 16 | 4 | pack ID |
| 20 | 4 | total file size |
| 24 | 4 | release identity: pack plus DAT revision |
| 28 | 2 | section count, 8 |
| 30 | 2 | reserved zero |
| 32 | 4 | source identity over revision, exact names, sizes and CRC states |
| 36 | 4 | CRC32 of the embedded definition section |
| 40 | 4 | implementation/build revision |
| 44 | 4 | title count |
| 48 | 4 | variant count |
| 52 | 4 | archive count |
| 56 | 4 | populated-prefix count |
| 60 | 4 | whole-image CRC32 |
| 64 | 64 | eight `(offset, length)` 32-bit section pairs |

The CRC32 uses the standard reflected `0xEDB88320` polynomial. The four bytes at
60 are treated as zero while calculating it. This catalogue integrity value is
independent of each archive's DAT CRC.

## Sections and records

Sections occur in this order, are four-byte aligned and are separately
allocated so a fragmented Amiga does not need one catalogue-sized block:

0. **Prefix**: sorted unique folded 16-bit keys, zero padding to four bytes,
   then N+1 title-directory byte boundaries. The last boundary is the padded
   title-section length.
1. **Titles**: each record has a 32-bit first-variant index, 16-bit key length,
   16-bit variant count and raw key bytes. Every record is padded to an even
   address. Empty keys and zero counts are rejected. This is the simpler tested
   eight-byte header; the reference directories need no 65,536-byte escape and
   the six-byte alternative did not justify extra branches.
2. **Aliases/display exceptions**: sorted title-index records containing the
   reviewed or automatically formatted display spelling. A reader with no CSV
   directory returns the same display title as the importer. Search treats a
   display spelling as an alternate spelling only when its normalised bytes
   differ from the raw title; this preserves v1 without a format change.
3. **Variants**: fixed 12-byte records containing archive section offset,
   language mask, a reserved-zero word, exact-version dictionary index and
   extension-block index. `0xFFFF` means absent. CPU/chipset facts remain typed
   extension records; their numeric namespaces are never overlaid in one bit
   field.
4. **Archives**: 14-byte header (`size`, CRC32, flags, encoded suffix length,
   full recovered-name length), encoded bytes and one canonical pad byte if
   required. Flags distinguish CRC absent, valid zero, and byte-exact title
   stripping.
5. **Definitions**: stable use-set of `(field, ID)` meanings, descriptions and
   platform base/arcade facts. The use-set includes fact IDs, referenced
   qualifier IDs and both source/resolved platform IDs, making corrected
   variants readable without CSVs. Contributor qualifiers reference
   Modification definitions; Memory qualifiers are pool tags 1 (Chip),
   2 (Fast) or 3 (Slow), not references to Memory values. Other fact fields
   prohibit qualifiers.
6. **Dictionaries**: up to 32 suffix strings and exact version spellings, each
   reached by a 32-bit payload offset and 16-bit length. Literal `0x80..0x9F`
   tokens refer to suffix entries. `0xFE xx` is a literal escaped byte. Other
   values through `0x7F` are literal; raw bytes `0xA0..0xFF` are rejected.
   Expansion is one pass and cannot recurse.
7. **Extensions**: dense even-length blocks. Each begins with fact count,
   source-platform ID and resolved-platform ID, followed by 13-byte facts:
   field, ID, qualifier, number, strength, conflict and occurrence count.
   Field 0 is `Language`, through field 23 `SPS`; strength is 0..2 and conflict
   is 0..1. IDs must resolve in the embedded definition section, except
   numeric-only Version/SPS facts, whose ID may be zero.
   A Contributor qualifier resolves as a Modification definition, while a
   Memory qualifier is a canonical pool tag 0..3 and needs no definition.
   Extension records have one zero padding byte after an odd raw length.

Archive records retain exact unsigned 32-bit sizes and CRC values. CRC absent
is different from a valid all-zero CRC. A title is removed from an archive name
only when the exact key bytes match the start of the archive. Otherwise the full
name is encoded literally, so unknown suffixes and both EmeraldMines CD
extensions remain recoverable.

ASCII A-Z folding is used only by prefix ordering and comparison. Other bytes
are preserved as unsigned values. Keys are ordered by folded bytes, exact raw
bytes, exact archive name and identity. Folding never merges case-only Games
pairs.

## Small fixture

The independent tests include this minimal logical arrangement (offsets shown
before section assembly):

```text
title  : 00 00 00 00 00 01 00 01  41 00
           first variant 0, key length 1, count 1, "A", zero pad
variant: 00 00 00 00 00 00 00 00  ff ff ff ff
           archive offset 0, language/hardware zero, absent version/extension
archive: 00 00 00 07 12 34 56 78  00 07 00 01 00 05  80 00
           size 7, CRC 0x12345678, present+valid+stripped,
           one encoded token 0x80, recovered name length 5, even padding.
```

The actual reference images are decoded byte-for-byte by
`tools/catalogue_verify.py`; it does not call the C decoder.

## Version 2 evidence tooling

The host-only v1 analyser is not part of either the native writer or reader:

```bat
python tools\analyse_catalogue_v1.py
python tools\analyse_catalogue_v1.py --pack Games
```

It builds fresh release images, verifies them, independently decodes all
sections and writes deterministic per-pack JSON plus summary CSV/JSON below
ignored `build/catalogue-analysis/stage1/`. See
[CATALOGUE_V2_STAGE1.md](CATALOGUE_V2_STAGE1.md) for the Stage 1 findings and
decision boundary. Generated output and desktop Python are not runtime
dependencies.

## Reader contract and trust

`whdf_catalogue_open` validates the fixed header, section bounds, counts,
alignment, padding, references, records, escapes, extensions and dictionary
indices before exposing data. It additionally checks embedded NUL, actual
prefix-range membership and full coverage, title/variant order, archive encoded
lengths before byte access, checked 32-bit count arithmetic, typed fact domains,
platform/qualifier definition references, aliases and canonical padding. Required
sections are allocated largest-first, read in physical file order and closed on
every success and failure. Resident title, variant and alias offset arrays make
title access, display lookup and name verification linear rather than
repeatedly rescanning variable-length directories.
The output handle is published only after a successful close.
File length is established with a seek/tell before reading the fixed header.
Confirmed short files are format errors; seek/tell failures or an unexpected
short read from a confirmed full-length file are I/O errors. This distinction
is independent of runtime `ferror`/`feof` behaviour.

Controlled open/verification accept a cancellation hook. Full verification is
streamed in blocks and name recovery is one archive at a time. The normal open
deliberately does not recompute the whole-file CRC: structural validation
protects access but cannot detect every byte change in an arbitrary image.

`whdf_catalogue_verify` is the full trust path for a new or untrusted candidate.
It performs ordinary open, streams the source through CRC32 with the stored
integrity field zeroed, reconstructs every exact archive name and closes all
resources before returning. The catalogue remains usable after the source file
is removed. Accessors and iterators perform no I/O or heap allocation.

Borrowed title/fact/archive views remain valid only until
`whdf_catalogue_close`. Reconstructed names are copied into caller storage and
survive closure. Bad indexes or undersized buffers return failure without
reading beyond a section.

## Build, activation and recovery

`whdf_catalogue_build` is a synchronous convenience wrapper. The cooperative
job API builds a sibling
`<output>.candidate` on the destination volume. The existing DAT/parser path is
used in a bounded inspect pass and a second range-writing pass. Each Step
processes one archive, one 4 KiB compose/checksum block, one extension block,
one bounded dictionary/prefix chunk, one section boundary or one name
verification. Controlled candidate, active and backup loading reads sections in
4 KiB chunks and polls cancellation between semantic records. DAT and
definition inner loops receive the same cancellation hook. Full verification
and pre-promotion load still complete inside their respective worker call, but
poll external cancellation; the rename activation barrier itself performs no
verification. Prefix decreases and changed second-pass source identities are
rejected explicitly; no invalid image is silently emitted. The CLI installs the
existing Ctrl-C adapter around this state machine.

The candidate is closed and fully reopened and verified before promotion.
Before replacement, the active catalogue and any retained backup are fully
verified outside the activation barrier. If the active image is valid, it
becomes `.backup`; a prior backup is replaced only by that verified old active
file. If the active image is corrupt but `.backup` is valid, the corrupt active
is moved to `.previous` and the verified backup is left untouched while the
candidate is installed. Invalid retained data is discarded only when it is not
the sole verified fallback. A failed candidate rename restores the old active
where one was moved; if that restore itself fails, the verified `.backup`
remains recoverable by ordinary open. The stale `.previous` path may remain
after successful replacement and is never used as the sole fallback.

Ordinary open repairs an interrupted missing or structurally invalid active
name by verifying `.backup`, moving the damaged active name to `.previous` and
restoring the backup. Invalid backups are never promoted.

Cancellation removes candidate/work files and leaves the active catalogue
unchanged. Fallible stream closes transfer ownership before the call, so failed
close paths cannot close the same FILE again during cleanup. Normal errors
close all owned files and release all project-owned heap. No backup or temporary
file is required by a loaded catalogue.

## Commands and evidence

```bat
make TARGET=host catalogue-test
build\host\release\catalogue_build.exe assets\defs Games "assets\dats\Game(2026-04-17).dat" build\Games.cat
build\host\release\catalogue_read.exe --full build\Games.cat
python tools\catalogue_verify.py release
make verify
```

The reader-only executable demonstrates link separation from XML, CSV, parser,
job and GUI objects. Host release/profile/debug builds and original-68000
cross-builds are covered by verification. Hardware runs are reported separately.

For Games, v1 currently occupies 389,260 bytes: prefix 1,620; titles 60,872;
display records 51,212; variants 47,676; archives 94,244; definitions 2,588;
dictionaries 1,264; and extensions 129,656 bytes. Display and definition data
are deliberately self-contained; the extension section prioritises complete
typed facts over the provisional compact-file estimate.
