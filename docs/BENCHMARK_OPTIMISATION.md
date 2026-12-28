# Automated optimisation benchmarks

`tools/benchmark_optimisation.py` isolates a baseline Git revision and the
current candidate source tree under `build/optimisation/alias-single-pass/`.
It instruments disposable copies of `search.c`; production release builds do
not contain benchmark callbacks.

The first experiment compares:

- baseline: `731b232`, the two-pass alias-preparation implementation;
- candidate: the current worktree, with single-pass alias collection.

Both variants use the same `-O2`, original-68000/vbcc flags, Games catalogue,
driver and EClock implementation. Reports, compiler logs, manifests, source
snapshots and hashes remain ignored. A campaign identifier must be a short
ASCII name; an existing campaign is never overwritten without `--force`.

## Prerequisites

- Windows host GCC and `make`;
- vbcc `vc` configured for `+aos68k`;
- Python 3;
- the `amigent` Python package used by the installed Amigent client for native
  execution;
- explicit registered target `WinUAE6804` at `127.0.0.4`.

The controller never resets, restarts or reconfigures WinUAE. An unavailable
target is an error. It does not contact a physical Amiga or another registered
target.

## Build and verify

Build both host smoke binaries and 68000 release binaries:

```bat
python tools\benchmark_optimisation.py build alias-20261228
make TARGET=host verify
```

For project-memory measurements build a separate profile campaign. Do not mix
tracking reports with release timings:

```bat
python tools\benchmark_optimisation.py build alias-profile-20261228 --profile
```

The release controller supports `--platform host` or `--platform amiga` when
only one target is required. Host results are functional smoke checks and are
not native performance evidence.

## Run native measurements

With WinUAE6804 already running:

```bat
python tools\benchmark_optimisation.py run alias-20261228
```

The run performs one warm-up per variant, then five measured baseline/candidate
passes in a balanced order. Each measured invocation opens a fresh catalogue
and search session. The driver writes a report to the campaign-owned SYS:
workspace, including a success marker, raw ticks and converted timings. After
the native job returns, Amigent retrieves it to the local campaign path and
checks the marker. There is no transfer or polling inside the measured interval.

Compare stored reports without rerunning:

```bat
python tools\benchmark_optimisation.py compare alias-20261228
```

Comparison JSON and Markdown are written to the campaign's `comparisons`
directory. Failed or incomplete reports are retained and never counted as valid.
Baseline and candidate result checksums must be internally consistent and equal
before comparison output is written.
The native workspace is campaign-specific beneath `SYS:WHDBench/`; inspect and
preserve it if verification or cleanup cannot be proved. After every required
report has a checked marker and has been retrieved, the controller deletes only
that exact campaign child and waits for AmigaDOS to confirm it is gone. Before
deletion it also requires a freshly generated ownership marker which must match
the campaign name and unique token recorded for this run. A pre-existing or
unverified directory is never deleted.

## Measurement boundaries

The native driver records:

- raw catalogue read, excluded from READY;
- catalogue open and structural validation;
- prefix-exception preparation;
- alias preparation;
- candidate-cache preparation;
- total search preparation;
- continuous open-through-ready interval;
- blank browse;
- batched Starts-with and Exact;
- Contains;
- first and second result pages;
- project memory in profile builds and system Chip/Fast snapshots.

READY starts before catalogue open and ends after a complete automatic search
session exists. Each report validates Games counts, ordered-result checksums,
catalogue identity and zero live profile allocations after close.

## 28 December 2026 result

Campaign `alias-20261228-final` used immutable baseline `731b232` and the
single-pass candidate. The live target was WinUAE6804 at `127.0.0.4`: 68000,
no FPU, AmigaOS 3.1 / Kickstart 40.63 / Workbench 40.42, 1,047,552 bytes Chip,
8,388,608 bytes Fast and 709,379 EClock ticks/s. Five warm-OS, fresh-process
passes per variant ran in a balanced A/B order without an emulator reset.

| Operation | Baseline median | Candidate median | Difference | Improvement |
|---|---:|---:|---:|---:|
| Open and validate | 3,683 ms | 3,680 ms | -3 ms | 0.1% |
| Prefix preparation | 353 ms | 355 ms | +2 ms | -0.6% |
| Alias preparation | 2,573 ms | 1,297 ms | -1,276 ms | 49.6% |
| Total preparation | 2,927 ms | 1,653 ms | -1,274 ms | 43.5% |
| READY | 6,610 ms | 5,351 ms | -1,259 ms | 19.0% |
| Blank browse | 482 ms | 485 ms | +3 ms | -0.6% |
| Starts-with Lotus, 100 | 2,134 ms | 2,140 ms | +6 ms | -0.3% |
| Contains Lotus | 1,603 ms | 1,614 ms | +11 ms | -0.7% |
| Exact Lotus, 100 | 592 ms | 593 ms | +1 ms | -0.2% |

Alias ranges were 2,513–2,652 ms and 1,263–1,329 ms. READY ranges were
6,443–6,789 ms and 5,195–5,479 ms; the 964 ms separation is much larger than
either range. Paired READY savings were stable at 1,248–1,333 ms. A formal
baseline-versus-baseline noise campaign was not run, so these are observed
ranges rather than a calibrated noise-floor claim.

The separate one-pass profile campaign measured:

| Measurement | Baseline | Candidate | Difference |
|---|---:|---:|---:|
| Peak project memory | 438,676 bytes | 438,692 bytes | +16 bytes |
| Largest allocation | 129,656 bytes | 129,656 bytes | 0 |
| Bookkeeping | 120 bytes | 120 bytes | 0 |
| Setup allocations | 15 | 15 | 0 |
| Live after close | 0 | 0 | 0 |
| Release benchmark executable | 33,624 bytes | 33,560 bytes | -64 bytes |

The 49.6% alias reduction projects approximately 4.29 seconds less preparation
on the documented A500+ (21.517 s to about 17.23 s READY) and 0.293 seconds on
the A600 68040 (1.516 s to about 1.22 s). These are phase-scaled estimates, not
physical measurements. Both PC and Amiga catalogue generation remain unchanged,
all five packs and all 5,121 archives passed, and the one-pass layout uses no
format, ranking, network or UI changes. Retain the prototype; confirm the
projected physical effect when hardware is available.

Evidence is retained under ignored
`build/optimisation/alias-single-pass/alias-20261228-final/` and
`alias-20261228-profile/`. The verified campaign-owned SYS: workspace was
purged after retrieval. The final local campaign contains both original native
reports and host JSON/Markdown comparisons. Generated binaries and reports are
not tracked.

## Future experiments

The next useful step is to collect exceptional alias IDs while the existing
reader validation is already decoding the alias section. That would remove even
the single remaining discovery traversal, but validation must retain malformed
catalogue rejection and expose exactly the same resident result. Writer-generated
optional exception data is also feasible in both the shared PC writer and
native Amiga writer, because both consume the same records; however, it would
change the v1 layout or add a compatibility version and therefore needs a
separate format decision. If no format change is accepted, profile extension
validation next. The same isolated EClock controller can compare all three
alternatives without weakening full verification.

Keep the same driver and change the baseline ref or copy an experiment source
tree without altering the production engine. Add a new measured operation to
the driver and parser together, then verify the baseline and candidate from
fresh isolated source snapshots. This framework can also measure catalogue
validation, Contains, browsing or a writer-generated exception-table
experiment without becoming an Amiga production dependency.
