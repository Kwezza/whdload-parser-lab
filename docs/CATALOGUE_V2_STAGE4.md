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

## 29 December 2026 completion checkpoint

The standalone C verifier now checks the complete closed candidate:
directory and integrity, title offsets/order/ranges, display canonicality,
exceptions, prefix boundaries, dictionaries, definitions, extension domains
and exact deduplication, variants and reconstructed archive tokens. Malformed
data, unsupported data, memory, cancellation and I/O failures remain distinct.

Extension processing uses bounded hash buckets and collision chains. Complete
payload equality remains mandatory; comparison seek/read failures abort. The
old Games writer counted 4,771,594 prior candidate positions and the old
verifier counted 2,821,500. Indexed Games processing performs 2,445 writer
probes and 1,597 complete comparisons, plus 278 verifier probes and zero
equality comparisons. Demos performs 547/517 writer probes/comparisons and 13
verifier probes.

The optional final writer CLI argument is a workspace limit. The default is
1,048,576 bytes and the tested constrained mode is 786,432 bytes; smaller limits
fail as memory errors before activation. Host profile Games peaks at
1,030,888 requested bytes at 1 MiB and 1,018,408 bytes at 768 KiB, with a
798,720/786,240-byte largest request, 320-byte peak bookkeeping and no live
blocks. Demos peaks at 1,030,888 bytes. Sampled Games/Demos owned disk
high-water is 943,566/235,024 bytes. These exclude runtime heap, stack,
executable, DOS and OS overhead and do not establish 2 MiB qualification.

| Pack | Bytes | CRC32 | SHA-256 | Windows | WinUAE |
|---|---:|---|---|---|---|
| Games | 325,072 | `22e6b6ed` | `3b89d0e41196f9e878bd4029ff6a1a4faa35bd820edf5c14992530f8899ce301` | release/profile/debug, 1 MiB/768 KiB | pending |
| Demos | 80,144 | `500a9442` | `85e4003fb483c17066d9261e9e35df27fcd9a1ef8ec27e78016dc0edfef3e9e4` | release/profile/debug, 1 MiB/768 KiB | pending |
| Magazines | 8,424 | `2f26c1e0` | `d44fde2c6fdfffeeab767eaa0231239f5c3050920a36079c062a0699cc5327b3` | release/profile/debug, 1 MiB/768 KiB | pending |
| GamesBeta | 10,396 | `eaae0e09` | `fc8264c8d819e87cd9bfdffb90a2ec49363f3f5d33b831083ddb073446d68d29` | release/profile/debug, 1 MiB/768 KiB | pending |
| DemosBeta | 1,580 | `e51b768b` | `8b2c23bb5c2e366c68eeedef8a5dd733d1fc759f542f76eb57c661747c012411` | release/profile/debug, 1 MiB/768 KiB | pending |

Each mode and budget generated all packs twice in separate directories with
the pinned manifest hash unchanged. The independent decoder checked the full
logical image. The C fault suite covers repaired-CRC title offsets, aliases,
fact domains and archive tokens; forced complete hash collisions; early/late
cancellation; low workspace; individual/persistent allocation failure;
partial reads and failed writes, seeks, flushes and closes; promotion failure;
and failed rollback. `make verify` passes in release, profile and debug with
all 5,121 v1 identities, 22,243 Games raw prefixes and 47 Python controls.

| 68000 mode | Bytes | SHA-256 |
|---|---:|---|
| release | 100,132 | `D425B313F1C085699878225967F53E65E08A16A19F3521E43C92A7CADF3C5DFF` |
| profile | 100,820 | `F1DB983F5CF20BDC15EC6A04E50989EA3512F04C3926CB53D8CA0427B95E6860` |
| debug | 103,468 | `6D32249B156CAA0B2704C1DE4AEC2463D8A960B8232AA440F571640D27D90EB6` |

Three Windows release samples took 0.119–0.122 s for Games and 0.046–0.048 s
for Demos. These are engineering context, not native timing.

## Repeatable completion commands

```bat
make verify
python tools\catalogue_v2_acceptance.py --writer build\host\profile\catalogue_build_v2.exe --output-dir build\catalogue-v2\completion\host-profile --workspace 786432
```

Native resume starts with an explicit-only target preflight:

```text
amiga_machines
amiga_status machine=WinUAE6804
```

Continue only after the response identifies the intended 68000/no-FPU target
and `C:`, `SYS:`, `T:`, `RAM:` and the host share are mounted in the same job
context. Use a new `SYS:WHDBench/` child, 32,768-byte stack and DemosBeta,
Magazines, GamesBeta, Demos, Games order. Retrieve and independently verify
every output before cleanup.

On 29 December, `WinUAE6804` resolved to `127.0.0.4`, but `amiga_status` failed
with “device (or volume) is not mounted”. No deployment, reset, assignment
change, fallback machine or physical-machine operation occurred. The exact
resume point is the explicit status/assignment preflight above.

## 30 December 2026 native compatibility checkpoint

The local target was restored at `192.168.56.1` and identified itself as
AmigaOS 3.1 on 68020/no FPU, so native evidence is labelled compatibility
rather than original-68000 timing. A campaign-owned child of `SYS:WHDBench/`
was created after refusing an existing directory. Its ownership token,
executable, ten definition files and DAT transfers were read back and
byte-checked. Release DemosBeta, Magazines, GamesBeta and Demos completed with
return code zero at 1 MiB and matched the independent reference byte-for-byte.

The Games run caused WinUAE to become unavailable before producing an output.
The explicitly authorised physical A600 was then used only as a separate
expanded-machine compatibility target (AmigaOS 3.2, 68040 with FPU and 64 MiB
Fast RAM). This exposed a native-only filename defect: chained temporary names
could exceed the 30-character Amiga component limit, and vbcc's zero-precision
string formatting did not behave like the host's runtime for a relative path.
The writer now derives 21-character hashed sibling scratch names. Release Games
subsequently completed on the A600 at both 1 MiB and 768 KiB, and both native
outputs matched the pinned 325,072-byte image.

| Pack | Native target | Workspace | Bytes | CRC32 | SHA-256 result |
|---|---|---:|---:|---|---|
| DemosBeta | WinUAE6804 68020/no FPU | 1 MiB | 1,580 | `e51b768b` | pinned match |
| Magazines | WinUAE6804 68020/no FPU | 1 MiB | 8,424 | `2f26c1e0` | pinned match |
| GamesBeta | WinUAE6804 68020/no FPU | 1 MiB | 10,396 | `eaae0e09` | pinned match |
| Demos | WinUAE6804 68020/no FPU | 1 MiB | 80,144 | `500a9442` | pinned match |
| Games | physical A600 68040/FPU | 1 MiB and 768 KiB | 325,072 | `22e6b6ed` | pinned match in both runs |

This adds native creation/correctness evidence but not original-68000 timing,
minimum-memory qualification or fragmentation evidence. The fixed release
executable is still built for `+aos68k -cpu=68000`; expanded CPU results must
not be converted into 68000 performance claims.

## 30 December 2026 Stage 4F A600 campaign

A fresh physical A600 campaign used final release writer
`0FB47E2C0AF5C66D7C70A78DD029112FA21B8A570316F838824B68DFCD6B2E97`,
verified by readback. DemosBeta, Magazines, GamesBeta, Demos and Games all
returned zero at 1 MiB workspace. Every complete output matched the pinned
reference SHA-256. The campaign had no restart, and is bounded to the expanded
68040/FPU AmigaOS 3.2 target.

The earlier 32 KiB Demos failure followed by success in this campaign is
consistent with a stack/headroom incident. The new launch used an explicit
131,072-byte request; the writer implementation was not changed to mask the
hypothesis. A600 reader instrumentation measured a 65,536-byte process stack
and the unmodified 32 KiB reader path was adequate, so the measured evidence is
not sufficient to prove the old writer crash was exclusively stack exhaustion.
The conservative recommendation is 128 KiB for production writer launches and
32 KiB for the final reader. Host and expanded-A600 correctness are complete;
original 68000, 2 MiB and fragmentation qualification remain separate.

## 30 December 2026 final reliability and A600 follow-up

The writer now reserves a short, exclusive campaign directory for its
candidate and scratch files. It never removes a pre-existing candidate-path
name. A separate short activation lock serialises writers for one output, and
valid or damaged active data is renamed into a new same-volume recovery
directory rather than being used as a destructive fixed-name destination.
Legacy `.backup` names are inspected but left untouched by the v2 route.
Formatting failures, output component limits, nested/relative/root paths and
collisions are checked before use. Focused tests preserve foreign sentinels,
force an existing activation lock and exercise a 30-character output leaf.

The fixed-capacity `BuildItem` was replaced by compact sortable offsets into
packed, geometrically grown name/key/version/fact payload. Games' writer profile
is now 510,864 requested bytes peak and 94,242 bytes largest request, down from
1,018,408 and 786,240 bytes at 768 KiB. Games, Demos and the three small packs
all complete twice with byte-identical pinned output at 286,720 bytes (280 KiB).
The 270 KiB probe fails explicitly as a memory error. The 280 KiB value is
the tested minimum; the 256 KiB engineering target is therefore unresolved.
Games still performs 2,445 writer probes, 1,597 exact payload comparisons,
278 verifier probes and retains 2,376 unique extension records.

Physical A600 preflight identified 68040/FPU, AmigaOS 3.2, 64 MiB Fast RAM and
Workbench storage. The final A600 attempt used release writer
`A0D1B4EDD5FE25CBD9DA77E272DF9557399CF7927427C2A90028BF495FB38796`
with a verified identical readback and 32,768-byte stack. DemosBeta, Magazines
and GamesBeta completed at 1 MiB and independently matched the pinned SHA-256
values. The subsequent Demos run caused an Amiga restart with no guru retained.
Per the stop-on-instability guardrail, Demos/Games and further native stress
were not retried. Two owned, empty abandoned candidate directories remain in:

```text
Workbench:WHDBench/s4s5a-20261230-1540
```

The A600 outputs and transfer round trips are preserved under
`build/catalogue-v2/qualification/native-a600-s4s5a-20261230/`. The current
source-level final 68000 release writer is
`0FB47E2C0AF5C66D7C70A78DD029112FA21B8A570316F838824B68DFCD6B2E97`;
it differs from the deployed `A0D1...` image because a post-campaign v1
allocation-failure regression fix changed the linked binary. Therefore Stage 4
is **host complete, partial A600 compatibility evidence, final-binary/native
five-pack campaign pending**.
