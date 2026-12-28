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
and search session. The driver writes directly to the campaign's PC: evidence
path, including a success marker, raw ticks and converted timings. Amigent is
quiet inside measured intervals; the controller watches the result file instead
of polling the guest.

Compare stored reports without rerunning:

```bat
python tools\benchmark_optimisation.py compare alias-20261228
```

Comparison JSON and Markdown are written to the campaign's `comparisons`
directory. Failed or incomplete reports are retained and never counted as valid.
The native workspace is campaign-specific beneath `SYS:WHDBench/`; inspect and
preserve it if verification or cleanup cannot be proved.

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

## Future experiments

Keep the same driver and change the baseline ref or copy an experiment source
tree without altering the production engine. Add a new measured operation to
the driver and parser together, then verify the baseline and candidate from
fresh isolated source snapshots. This framework can also measure catalogue
validation, Contains, browsing or a writer-generated exception-table
experiment without becoming an Amiga production dependency.
