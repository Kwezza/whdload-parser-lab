# Catalogue Version 2 — Stage 5B resident access

## Gate

Stage 5A.1 passed on 30 December 2026. Host release/profile/debug reader tests
accepted all five pinned images, corruption and injected-failure cases. The
physical A600 opened all five images with the final 68000 release reader,
completed the full resident regression, and completed 25 open/info/close
cycles for Games and Demos with zero live project blocks. No restart occurred
in the new campaign.

The final five-pack writer campaign at 1 MiB workspace also completed on the
physical A600 and every output matched the pinned independent SHA-256.

## API design

Stage 5B retains the opaque `WHDF_CatalogueV2` handle and the existing
`WHDF_CatalogueCode` values. Public indices are zero-based. On-disk extension
offsets, local definition references and absent sentinels remain explicitly
separate from public ordinals.

| Accessor family | Specification source | Cost | Ownership |
|---|---|---|---|
| title, cursor, display | sections 2 and 3 | O(1) direct title; O(output) display | borrowed spans; caller owns output |
| variant and archive name | sections 4, 5 and 8 | O(1) plus encoded-name length | borrowed records; caller owns output |
| definitions | sections 6 and 7 | O(1) local ID, sequential semantic lookup | borrowed strings |
| extension and facts | section 9 | O(extension records) boundary validation, O(fact) access | borrowed records |
| prefix, exception, dictionary | sections 1, 10 and 8 | O(1) direct entry | borrowed bytes |

`WHDF_CatalogueV2Cursor` is caller-owned mutable traversal state. It avoids
rescanning from the start by retaining the next title index and title-section
byte offset. It is invalid after close or when used with another handle.
Strings returned as spans are not assumed to be NUL terminated. Archive-name
and inline-display reconstruction always report bytes written excluding the
terminating zero; capacity must include that terminator. A short buffer is
reported as `WHDF_CAT_MEMORY` and `written` is reset to zero.

Borrowed data expires on `whdf_catalogue_v2_close`; callers never receive
mutable catalogue storage. No accessor performs I/O, allocates, uses global
scratch, exposes packed native structures or creates a second catalogue copy.
Interleaved independent handles are supported.

`0xffff` is the absent v2 version index, `0xffffffff` is an absent extension
offset, and zero is an absent local definition reference. Definition IDs in
the public view remain semantic field/external-ID pairs; local references are
reported separately where resolution is required. Prefix ranges are
title-section byte boundaries, not title ordinals.

An extension byte offset is walked against canonical record boundaries before
it is accepted. This prevents an interior byte pattern from being interpreted
as a record; the cost is sequential and no eager extension index is retained.

## Verification

The reader regression now traverses every public API on all five pinned images,
with first/last/out-of-range checks, exact-fit and one-byte-short buffers,
guard bytes, interleaved handles, source removal and shared extension reuse.
The paired comparator validates v1/v2 title, display, variant, archive name,
platform, fact, definition reference and ordering semantics for Games and
Demos.

Native A600 semantic digests:

| Pack | Digest | Result |
|---|---:|---|
| Demos | `3860445617` | identical to host |
| Games | `3432978734` | identical to host |

Six measured ordinary-open pairs used alternating v1/v2 order:

| Pack | v1 median | v2 median | v1/v2 |
|---|---:|---:|---:|
| Demos | 1.444 s | 0.345 s | 4.186 |
| Games | 1.166 s | 1.354 s | 0.862 |

The v2 traversal benchmark separately records title cursor traversal, display
decoding, variant access, archive reconstruction and close. The measured
profile peak was 330,879 bytes, largest request 94,242 bytes and zero live
blocks after close. Resident section totals remain 324,880 Games and 79,952
Demos; the profile peak includes transient open state and the small A600
driver variation.

The reader executable timer reported 709,379 EClock ticks/second and a
65,536-byte sampled process stack on this A600. This is expanded 68040/FPU
evidence, not stock 68000, 2 MiB, fragmentation or minimum-memory evidence.

## Scope boundary

No prefix query engine, alias reconstruction index, ranking, result masks,
profile/selection, UI or Stage 5C search surface was added. Stage 5B is ready
for host and expanded-A600 continuation; original-68000 hardware qualification
remains separate.
