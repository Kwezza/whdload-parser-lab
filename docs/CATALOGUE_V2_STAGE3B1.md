# Catalogue Version 2 — Stage 3B.1 decision checkpoint

## Executive verdict

**Recommended architecture:** retain the Stage 3A inline-title core, order
search exceptions by title-directory identity and then canonical exception
kind, keep direct catalogue-local definition references, retain the
four-byte inline display descriptor, and create shared extension payloads by
bounded pairwise run merging followed by first-use-order remapping. Omit
character masks from the required core and reserve an optional independent
section; native evidence is still required before enabling them by default.

**Readiness:** the title display, exception ordering and shared-extension byte
representation are ready to inform Stage 3B.2. The complete format is **not**
ready to freeze because WinUAE did not provide valid native timing evidence in
this campaign, and mask crossover, exact native page cost and temporary-disk
cost remain unmeasured.

This is a disposable, non-production research prototype. It changes no
production C, catalogue magic, header, reader or writer contract.

## Provenance and controls

The research starts at `c2eaec375fbfe468ecc9d58f0d08a797b9af89ea` on
`rewrite/whdfetch`. The v1 comparison baseline is
`2e0649add8090fb4027fd617a3dfdc85d312f41b` (single-pass alias preparation).
The five Stage 3A user-work files remained unchanged until this campaign's
separate report and research sources were added:

| Stage 3A input | SHA-256 |
|---|---|
| `docs/DECISIONS.md` | `8951794965B6FF2E33958D980BADAE124CFDABE80BDAF1407FA7EB365E805365` |
| `docs/STATUS.md` | `0F142197FAF20B60FA85D5667086A505F4877C2FD6FAF488A1B8212097836FF4` |
| `docs/CATALOGUE_V2_STAGE3A.md` | `04C92B78D9C8F02BE2EE27E0913750FE8587DD2E665C6A36D21F1902EE001DE0` |
| `tools/model_catalogue_v2_stage3a.py` | `F93B06F82836939FC81F3959B367F4C4EAEBDF3AC9F55C7237F2C7D3738333F6` |
| `tests/test_model_catalogue_v2_stage3a.py` | `B470C07B5022E84F5C7DF713E04F6753754E4EB5F3B1C22E5E67F65EDB543D87` |

The complete independent control suite passes:

```bat
python -m unittest tests.test_analyse_catalogue_v1 tests.test_model_catalogue_v2 tests.test_model_catalogue_v2_stage3a tests.test_stage3b1_campaign -v
```

It verifies the five packs and all 5,121 archive identities through the
existing v1 logical oracle. The Stage 3B.1 C prototype receives only
controller-generated research fixtures, not oracle results.

Final evidence is under ignored
`build/optimisation/stage3b1/final-host5/`. The source and executable used for
the 68000 cross-build were:

```text
stage3b1.c SHA-256  8244ee5c9d25981bfb0fa5eb302c51e158eb3b3d96d482b58045791983291a14
stage3b1 executable 22,328 bytes
stage3b1 executable SHA-256
2C5F87B51C36F9842F9E26C686B6C8CA38B3A0CE419CDDB0D4C427CAC200275A
```

Build command:

```bat
vc +aos68k -c99 -O2 -cpu=68000 -DAMIGA benchmarks\stage3b1\stage3b1.c -o <output> -lamiga -lauto
```

## Priority 1 — ordinary-open validation and exception order

The selected order is **title-directory identity, then canonical kind order**
(`raw-prefix` before `alias`). The exception stream is consumed during the
same title traversal that validates offsets, descriptors and display
classification. A prefix-sorted stream requires either a second title pass,
a title-sized workspace, or non-local query preparation; the bounded
title-ordered stream avoids all three.

The portable C counters confirm that the ordered variant performs exactly one
title visit while the two-pass baseline component performs two:

| Pack | Variant | title visits | prefix bytes | insertion positions | literals | exception visits |
|---|---:|---:|---:|---:|---:|---:|
| Games | baseline slice | 5,808 | 72,464 | 8,098 | 0 | 8 |
| Games | title-ordered | 2,904 | 36,232 | 4,049 | 20 | 4 |
| Demos | baseline slice | 1,594 | 17,770 | 1,884 | 0 | 0 |
| Demos | title-ordered | 797 | 8,885 | 942 | 0 | 0 |

These are deliberately component measurements, not full READY subtraction
from historical v1. Host Windows wall time is too short and noisy to claim a
speedup; the operation reduction is the decision evidence.

The stream proves completeness because every expected raw-prefix and
display-alias exception is compared at its title, every supplied record is
consumed exactly once, and any leftover record fails. Duplicate, stale, wrong
kind, wrong identity, wrong prefix and out-of-order records cannot pass. A
query still performs an ordinary directory range plus a small ordered
exception merge, including an absent raw range.

Synthetic/scaling coverage is present in the fixture/controller tests at
zero, four and current-corpus sizes. The campaign does not add a complete
256-record native implementation.

**Decision: adopt for Stage 3B.2.** Canonical title order remains the
production raw-title comparator: folded raw bytes, raw length, then exact raw
bytes. Relaxed search spelling is never a catalogue sort key.

## Priority 2 — inline display representation and paging

The four-byte descriptor values are retained: kind, reserved byte and
two-byte payload length after the existing title fields. Every display from
all five packs reconstructs exactly on the host. The C driver checks:

- raw titles;
- inserted leading, trailing and repeated spaces;
- equivalent and distinct literals;
- malformed kind, duplicate/past-end position and too-small output cases;
- no file access or allocation during resident display/query loops;
- page sizes 1, 16 and greater than the result set;
- empty, first, middle and last-page end states.

Games reconstruction produces 40,315 bytes for one complete pass and Demos
produces the corresponding exact complete pass. A display row is reconstructed
directly from its caller page buffer; the prototype retains no complete result
list and opens no catalogue file after loading.

**Decision: adopt for Stage 3B.2.** There is no demonstrated byte-layout
problem. Native page timing remains an implementation measurement because
the WinUAE timing run was blocked.

## Priority 3 — character masks

All four resident paths were checked against complete independent ordered
identities:

| Mode | Preparation | Games `Lotus` text bytes | Games `Lotus` survivors | Full result |
|---|---|---:|---:|---|
| core only | none | 76,547 | 2,904 | 3, checksum `af5925d6` |
| stored | validate every word | 6,630 | 148 | 3, same checksum |
| built at open | generate every word | 6,630 | 148 | 3, same checksum |
| deferred | explicit pre-first-query | 6,630 | 148 | 3, same checksum |

The same zero-false-negative comparison passes every listed workload and all
five packs. A mask survivor still performs exact normalised substring
comparison. Stored masks do not replace the core fallback; corruption can
disable the accelerator only when the required core independently validated.
An unsafe core remains a hard open failure.

There is no trustworthy crossover on this host: Windows clocks frequently
resolve a whole query to zero or one tick. The target-side failure also
prevented EClock samples for 0, 1, 3, 5 and 10 sessions. Therefore a claim of
more or fewer masks/searches is not evidence-based.

**Decision:** omit masks from the required/default core for Stage 3B.2.
Reserve one independently loadable optional section/feature bit. Stored, RAM
built and deferred generation are **optional pending further evidence**;
stored invalid masks must disable only the accelerator. Do not reserve a
resident mask allocation in the default reader.

## Priority 4 — bounded shared extension creation

The extracted-record prototype reads every per-variant extension payload,
sorts bounded batches, pairwise-merges deterministic temporary runs, verifies
complete payload bytes on hash collisions, preserves each group's first-use
index, and emits a canonical shared stream in first-use order.

Both budgets reproduce the independent byte stream exactly:

| Pack | inputs | unique | budget | runs | project scratch request | host time |
|---|---:|---:|---:|---:|---:|---:|
| Games | 3,973 | 2,376 | 32 | 125 | 122,116 bytes | 226 ms |
| Games | 3,973 | 2,376 | 128 | 32 | 221,572 bytes | 77 ms |
| Demos | 904 | 387 | 32 | 29 | 52,780 bytes | 58 ms |
| Demos | 904 | 387 | 128 | 8 | 152,236 bytes | 23 ms |

The maximum observed payload is 84 bytes, and a 1,024-byte variable record
slot accommodates the experiment's documented `>68` requirement. The
deterministic key is fingerprint, payload length, complete payload bytes,
then original index solely as a stable run tiebreak. Equality never depends
on the fingerprint.

Cancellation/failure injection at run creation, merge and remap returns
failure, leaves the unrelated sentinel intact and removes an incomplete
output. The implementation uses at most three simultaneously open run handles
during pairwise merge plus its source/final/output boundary. The controller
compares both the shared stream and every original-variant mapping entry to
the host oracle.

**Decision: adopt the representation and bounded pairwise-merge strategy for
Stage 3B.2 research.** The prototype proves extracted records, not a complete
DAT-to-catalogue build. Actual native temporary-disk bytes/passes and
fragmentation remain integration risk.

## Decision register

| Item | Status | Stage 3B.2 effect | Strongest evidence | Main drawback |
|---|---|---|---|---|
| Exception stream title-order + kind | adopt | format-affecting | one bounded visit; 4/4 exact Games exceptions | extra order contract differs from prefix directory |
| Prefix-sorted exceptions | reject | no | requires lookup/second pass under bounded proof | poor validation locality |
| Inline four-byte display descriptor | adopt | format-affecting | exact all-pack display reconstruction and bounded page decode | 4 bytes/title and descriptor branch |
| Raw title ordering/comparator | adopt | format-affecting | 22,243-prefix independent controls retained | more comparisons than relaxed sort |
| Direct local definition references | adopt | format-affecting | Stage 3A complete domain checks retained | wrong-domain is mandatory open check |
| Shared extension payload stream | adopt | format-affecting | Games 2,376, Demos 387 exact at both budgets | native I/O integration not measured |
| Pairwise merge, 32-record default budget | optional pending native evidence | implementation tuning | 122,116-byte Games request including remap | 125 runs and more host disk traffic |
| Character masks | optional pending native evidence | optional section/feature bit only | large survivor reduction, no false negatives | scan, storage and preparation cost unresolved |
| Normalised key stream | reject | no | materially larger without a bounded benefit | variable stream remains after filtering |
| 2 MiB readiness | unresolved | blocks product qualification | 68000 code cross-build | executable+OS+stack+fragmentation not measured |

## WinUAE blocker and memory boundary

The selected target was explicitly `WinUAE6804` at `127.0.0.4`. At preflight it
reported AmigaOS 3.1, Kickstart 40.63, Workbench 40.42, **68020, no FPU**,
1,063,936 bytes Chip total, 8,388,608 bytes Fast total, 985,576 bytes free Chip,
6,474,528 bytes free Fast and 6,445,680 bytes largest Fast block. The code was
still compiled for the original 68000 with no later-processor instructions.

An initial deployment/report attempt produced an empty report and was rejected
by the hardened controller rather than counted as a pass. Subsequent native
operations stopped when AmigaDOS no longer resolved `C:`, `SYS:`,
`T:`/`RAM:`, `Workbench:` or `programming:` in command contexts. AmiGent
reported `device (or volume) is not mounted`; no reset, assignment, keyboard,
DF0 or emulator setting was changed. The smallest missing evidence is one
valid native session after the owner restores the target's normal DOS
assignments, followed by the existing `amiga` controller command. Even then,
timings apply to the reported 68020 configuration, not an original 68000
physical machine.

The observed 325,074-byte Stage 3A core plus optional 11,616-byte mask section
means a stored-mask READY has at least 336,690 bytes resident before
validation scratch. The Stage 3B.1 process also accounts for executable,
32,768-byte stack, allocator/OS buffers, source fixture, title/index scratch
and optional dedup runs separately; it does not claim that unrelated peaks
can be added or that the emulator's expanded RAM proves 2 MiB qualification.

## Reproduction

One host end-to-end command:

```bat
python tools\stage3b1_campaign.py all --campaign stage3b1-local
```

Host-only:

```bat
python tools\stage3b1_campaign.py host --campaign stage3b1-host
```

Focused smoke:

```bat
python tools\stage3b1_campaign.py host --campaign stage3b1-smoke --pack DemosBeta --smoke
```

Native runs require the installed Amigent pipx interpreter. The controller
selects it automatically when the normal interpreter cannot import
`amigent`:

```bat
python tools\stage3b1_campaign.py amiga --campaign stage3b1-native --pack Games
```

It preflights `WinUAE6804`, acquires a turn, stages a uniquely owned
`SYS:WHDBench/stage3b1-<id>/`, uses a 32,768-byte stack, retrieves and validates
reports, and deletes only that workspace after successful marker verification.

## Limits

- Windows host work is correctness and operation-count evidence, not native
  timing evidence.
- WinUAE correctness smoke and EClock timing are skipped due to the recorded
  DOS-assignment blocker; physical hardware was not requested and remains
  untested.
- The external-sort prototype receives extracted extension records. It
  excludes DAT parsing, XML state, definition compilation and final
  catalogue-section assembly.
- No production specification, magic, parser, reader or UI is changed.
- Global 16-bit count fields, sentinels, header ownership and optional-section
  failure policy remain Stage 3B.2 decisions.
