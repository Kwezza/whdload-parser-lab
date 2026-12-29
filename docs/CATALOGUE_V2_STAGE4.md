# Catalogue Version 2 — Stage 4 production writer evidence

## Scope and status

Stage 4A is pinned by commit `74270cf`; the release-identity spelling correction
is recorded in `b620f6e`. The opt-in production path is independent of the
Python reference at run time:

```text
DAT + editable definitions
  -> streaming parser and classification
  -> bounded current-prefix sort
  -> canonical v2 section streams
  -> closed candidate
  -> native candidate verification
  -> v2-aware backup/activation barrier
```

The existing `catalogue_build` v1 command and default catalogue remain
unchanged. The v2 writer is deliberately separate:

```bat
catalogue_build_v2 assets\defs Games assets\dats\Game(2026-04-17).dat build\candidate\Games.v2.cat
```

An existing v1-magic output is refused. A valid existing v2 image is retained
through the existing backup/rollback path. Cooperative cancellation polls
parsing and bounded v2 transformation phases; candidates are owned and removed
on failure while a previously valid output is untouched.

## Writer implementation

`src/catalogue/builder.c` reuses the v1 parser, exact archive model, definition
catalogue, current-prefix sort and section scratch files. Format-specific v2
composition:

- emits inline title descriptors and direct title offsets;
- remaps prefix boundaries from v1 scratch title records to v2 title records;
- sorts local definition identities by `(field, external_id)` and resolves
  extension platform/fact/qualifier references;
- fingerprints complete remapped extension payloads, then confirms complete
  byte equality before reuse;
- writes shared extension offsets in canonical variant first-use order;
- derives reproducible pack/release/source/definition/builder identities; and
- writes checked big-endian fields, canonical padding and whole-image CRC.

`src/catalogue/v2_verify.c` performs header/directory, gap, extent, integrity,
variant-length, extension-boundary, orphan, first-use-reference and complete
deduplication checks on a closed candidate. It does not allocate a whole-image
copy. The independent Python decoder remains the acceptance oracle.

## Windows acceptance

```bat
make TARGET=host catalogue-v2-test
python tools\catalogue_v2_acceptance.py
```

The acceptance route builds each pack twice from tracked DATs and definitions,
decodes every result in the independent verifier, and requires equality with
the pinned manifest. Release, profile and debug outputs were equal.

| Pack | Archives | Titles | File bytes | CRC32 | Byte identity | Two runs |
|---|---:|---:|---:|---|---|---|
| Games | 3,973 | 2,904 | 325,072 | `22e6b6ed` | pinned match | identical |
| Demos | 904 | 797 | 80,144 | `500a9442` | pinned match | identical |
| Magazines | 104 | 103 | 8,424 | `2f26c1e0` | pinned match | identical |
| GamesBeta | 128 | 107 | 10,396 | `eaae0e09` | pinned match | identical |
| DemosBeta | 12 | 11 | 1,580 | `e51b768b` | pinned match | identical |

The pinned manifest SHA-256 is
`9259b24ef61f9af6e61745ef3a79b28141259b31410fa51e345fff699a94b1fa`.
Stage 4 correction changes only independently defined identity fields and the
CRC field; all section lengths, counts and logical payloads remain unchanged.

## 68000 cross-build

```bat
make TARGET=amiga build/amiga/release/catalogue_build_v2
make TARGET=amiga MEMPROFILE=1 build/amiga/profile/catalogue_build_v2
make TARGET=amiga MEMDEBUG=1 build/amiga/debug/catalogue_build_v2
```

| Mode | Bytes | SHA-256 |
|---|---:|---|
| release | 88,788 | `c600d8be076a48b61af1c4283b80f8c2480f36b2dcd10c455085468345c3a070` |
| profile | 89,300 | `b78dde37ca2dd41d177d6b55f5745bbb698c562c560867025990b40a2897d240` |
| debug | 92,280 | `77decec62de7f786d7ed338d97babb58e53bab25dd474c693d1a06665cd1891d` |

These are vbcc `+aos68k -cpu=68000` builds with no FPU dependency. They prove
build compatibility only. Native Stage 4E execution was not attempted.

## Regression, resource and fault notes

- The 47 focused Python v1/v2 controls pass.
- `make TARGET=host catalogue-test` passes all 5,121 v1 exact names, sizes and
  CRC states, protecting the existing workflow.
- `catalogue_v2_test.exe` proves immediate cooperative cancellation preserves an
  unrelated valid sentinel and removes the owned candidate.
- All project heap requests use the unified memory API. Profile/debug Windows
  builds emit byte-identical output and terminate with no reported write or
  close failure.
- Games validates 2,376 unique extension records from 3,973 references. The
  maximum native verification overlap is the extension section, its two
  5,537-byte bitmap states, compact per-record descriptors, and the 4-byte
  variant mapping arrays; the writer also retains only its current prefix range
  and bounded scratch records. Stack, executable, allocator, DOS-buffer,
  fragmentation and temporary-file high-water values remain unmeasured.
- The full `make verify` route reaches the repository source guard and reports
  the pre-existing research-only raw `malloc` in
  `benchmarks/stage3b1/stage3b1.c`; the production writer has no such bypass.

This checkpoint does not claim native execution, 2 MiB qualification or timing.

## Stage 4E handover

Use the release, profile and debug 68000 executables above with the tracked
`assets/defs/` directory and the five tracked DATs. Keep candidate output in an
isolated scratch directory. Run in this order:

1. DemosBeta
2. Magazines
3. GamesBeta
4. Demos
5. Games

For each run, require a return code of zero, retrieve the complete candidate,
run `python tools\catalogue_v2_verify.py <candidate>`, then compare SHA-256
with the row in `tests/fixtures/catalogue_v2_reference.json`. Use a 32 KiB
stack initially. Confirm CPU, AmigaDOS assignments, output ownership and full
report retrieval before cleanup. Do not install as a default catalogue and do
not run WinUAE, Amigent, networking or publication as part of this Windows
checkpoint.
