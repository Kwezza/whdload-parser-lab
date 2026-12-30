# Catalogue Version 2 — Stage 5A resident loader

## Scope

`src/catalogue/reader_v2.c` adds an opt-in reader-only `WHDF_CatalogueV2`
lifecycle. Existing v1 open/iteration/search APIs and defaults are unchanged.
No Stage 5B iteration or Stage 5C search surface is exposed.

```text
whdf_catalogue_v2_open(_controlled)
whdf_catalogue_v2_info
whdf_catalogue_v2_close
```

The handle is opaque. `WHDF_CatalogueV2Info` is a copied typed value with
borrowed-lifetime-free scalar metadata. `stored_integrity` is the on-disk
value; `integrity_checked` is zero because ordinary open deliberately does not
claim a whole-image CRC check.

## Ordinary open

Open first reads the 72-byte fixed header and a bounded checked directory.
Required directory entries, unknown-feature flags, counts, aligned extents and
canonical zero gaps are established before section allocation. Ten required
sections are allocated independently, largest first, then read in physical
order in cancellable 4,096-byte chunks. The source file is closed before the
resident handle is published. Every failure and cancellation releases all
partial allocations and leaves the caller's pointer NULL.

Resident validation covers:

- title offsets, raw ordering, variant ownership and inline descriptors;
- title-prefix directory and one-pass raw/alias exception completeness;
- definition and dictionary records, local references and sentinels;
- exact direct extension starts, first-use order and orphan records;
- variant/archive offsets, tokens, lengths, qualifiers and section padding.

Ordinary open does not recalculate the complete image CRC, compare external
DAT/definition sources, or reconstruct every full archive name. A repaired CRC
with valid structure can therefore open while explicit full verification
rejects an altered integrity field. Installation and the separate
`catalogue_build_v2` verification path retain those stronger checks.

## Reader-only build

```bat
make TARGET=host catalogue-v2-reader-test
make TARGET=amiga amiga-catalogue-v2-reader
```

`catalogue_read_v2 [--quiet|--stats] image.cat` links only the memory, I/O,
format and v2 resident reader modules. It links no parser, writer, job, search,
XML, CSV, GUI or network code. The 68000 release/profile/debug executable sizes
are 23,292 / 23,960 / 25,956 bytes.

Host profile opens retain 324,880 Games and 79,952 Demos section bytes. Measured
process peak requested project memory is 330,919 / 81,272 bytes with
94,242 / 24,332-byte largest requests respectively. The Games temporary
extension start bitmap is bounded by the section, not by the title count.
Debug/profile runs finish with zero live project blocks.

## Reliability tests

Release, profile and debug regressions cover:

- all five pinned images, empty legal input and repeated/interleaved handles;
- resident metadata/digest access after deletion of the source path;
- whole-CRC alteration accepted ordinarily but rejected by full verification;
- header, directory, count, extent, title, exception, definition, extension,
  dictionary, variant and archive mutations;
- every required allocation failure, persistent exhaustion and bounded budgets;
- cooperative cancellation in header, read and validation loops;
- open/read/seek/close failure, cleanup and NULL/double close.

The independent manifest remains byte-identical:
`9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa`.
`make verify` passes in release/profile/debug, including 5,121 v1 identities,
all five v2 images and original-68000 cross-builds.

Final 68000 release/profile/debug reader hashes are:

```text
1E3422464D65C80B209F54C4875B6171C4983151DA218AC07872B83C7E54C98D
861CD7C16BFEF56FB56460AF78C226EECF61F6B07102D92E7346BE2D98088DA9
15A8F1941267703A4951CDADE6DC5DE68CA757EA7AEF4FAC6BFFFC259FE199AD
```

## Physical A600 handover

The physical A600 was not used to execute the reader. Its preceding Demos
writer run restarted the machine, so the stop-on-instability rule ended further
native stress. Reader deployment remains resumable from the final cross-builds
and the preserved, byte-verified A600 small-pack images. No native v1/v2 open
timing, native reader peak memory, 2 MiB qualification or original-68000 claim
is made.

Minimal resume path:

```text
Stack 32768
Workbench:WHDBench/s4s5a-20261230-1540/catalogue_read_v2 --stats image.cat
```

Stage 5A is **host implementation complete and 68000 cross-build complete;
physical qualification pending**. Proceeding to Stage 5B requires a stable
native rerun first, while no Stage 5B source or API is included here.

## 30 December 2026 native gate

The fresh physical A600 campaign passed the all-pack reader CLI, the full
resident regression and five-image access tests. Games and Demos each completed
25 ordinary open/info/close cycles without project allocation leaks or machine
instability. Profile memory remained 330,879 peak requested bytes and 94,242
largest request, with zero live blocks. The gate is therefore **PASS** for
Stage 5B on host plus expanded A600 evidence. It does not qualify an original
68000, 2 MiB memory or fragmented heap.

Six ordinary opens, alternating v1/v2 order, measured median 1.444 s/0.345 s
for Demos v1/v2 and 1.166 s/1.354 s for Games. EClock frequency was 709,379
ticks/second; the A600 reader process exposed 65,536 bytes of stack bounds.
