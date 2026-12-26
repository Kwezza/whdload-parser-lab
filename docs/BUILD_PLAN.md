# Build and folder plan

This is a plan, not an implemented build interface. No C implementation, new
Makefile, executable or test harness was created during preparation. The existing
Makefile and bundle scripts still refer to the legacy engine. Removed generated
outputs may be rebuilt there; they are no longer tracked on the rewrite branch.

## Planned module boundaries

| Location | Intended responsibility |
|---|---|
| `include/` | New public headers; existing headers remain legacy references until reviewed |
| `src/core/` | Unified memory API and shared infrastructure |
| `src/parser/`, `src/import/` | Definitions, classification and bounded native builder |
| `src/catalogue/`, `src/search/`, `src/selection/` | Validated resident reader, queries and compatible variant choice |
| `src/platform/` | OS adapters; adapt existing routines only after review |
| `src/cli/` | Arguments, rendering and exit codes, separate from engine |
| `assets/`, `tests/` | New fixtures and focused checks as modules appear |
| `benchmarks/`, `tools/` | Reproducible measurements and host utilities |
| `build/<platform>/<mode>/`, `output/` | Ignored generated artifacts |

Create new module directories when their implementation starts. Keep original
`assets_raw/` fixtures, definitions and profiles as references. Do not restore
`AGENTS.md.old` or the old `.github` instructions as current guidance.

## Proposed commands to implement later

```bat
make TARGET=host
make TARGET=host MEMDEBUG=1 test
make TARGET=host MEMPROFILE=1 benchmark
make regression
make TARGET=amiga
make TARGET=amiga MEMDEBUG=1 amiga-test
make TARGET=amiga MEMPROFILE=1
make bundle
make verify
```

`verify` must work without hardware. Reject simultaneous memory flags, isolate
mode-specific objects, and prove release tracking disappears. Verify compiler
availability and flags at implementation time: the handover found GCC at
`C:\msys64\mingw64\bin\gcc.exe`, vbcc at `C:\VBCC\bin\vc.exe`, and an
Amiga target of `+aos68k -cpu=68000`. These paths have not been build-tested in
this preparation session. Establish a minimal host/68000 build, then implement
the unified memory manager and its positive, negative and failure tests before
the parser. Hardware results must be reported separately from host checks.
