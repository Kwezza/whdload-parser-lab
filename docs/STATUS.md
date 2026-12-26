# Status

Repository cleanup and worktree rename complete. **C implementation has not started.**

## Current tree

The root contains README.md, AGENTS.md, Git metadata and ignore/attribute rules.
`assets/dats/` contains five unchanged reference DATs. `docs/` contains only the
current SPECIFICATION.md (draft 1.5), STATUS.md, DECISIONS.md and fixture manifest.
Legacy code, tests, scripts, preferences, definitions, documentation, reports and
catalogue snapshots were removed from this worktree. No source or test skeleton
has been created. All legacy material is recoverable from pre-cleanup commit
`afe20e0`; see [DECISIONS.md](DECISIONS.md) for retrieval commands.

Worktree: `C:/Amiga/Programming/whdload-catalogue`, branch `rewrite/whdfetch`.
Original checkout: `C:/Amiga/Programming/whdload-parser-lab`, branch `main` at
`8806a06`. The occupied `C:/Amiga/Programming/WHDFetch` project is untouched.
Cleanup and earlier rewrite preparation remain local. No rewrite push or merge
has been performed; only the original v1.4 backup was pushed to main.

## Preparation verification

- Five DATs match their recorded hashes and the original checkout byte for byte.
- AGENTS.md retains all handover-proposed guidance, with updated paths and scope.
- The specification retains Appendix A T01–T34 and its requirements; current
  folder references now describe the pruned tree. Draft version remains 1.5.
- Exact file inventory, current local documentation links and Git whitespace
  checks pass. No legacy files or empty legacy directories remain.
- Original checkout remains clean on main. No compiler, runtime, emulator or
  hardware tests were run because no C implementation was authorised.

Repeat relevant checks from this worktree in PowerShell:

```powershell
git status --short --branch
git ls-files
git diff --check afe20e0..HEAD
$fixtures = Get-Content docs/REFERENCE_FIXTURES.json -Raw | ConvertFrom-Json
$fixtures.fixtures | ForEach-Object {
    if ((Get-FileHash -LiteralPath $_.path).Hash -ne $_.sha256) {
        throw "Fixture changed: $($_.path)"
    }
}
git -C C:/Amiga/Programming/whdload-parser-lab status --short --branch
```

## Future build plan — not implemented

Wait for the user to request implementation. Establish a minimal host and original
68000 build, then implement the unified memory API and positive, negative,
profiling, release-elision and allocation-failure tests before the parser.
Introduce logging, job lifecycle, observer, progress and cancellation interfaces
before long operations. Follow the milestones in [SPECIFICATION.md](SPECIFICATION.md).

Create directories when their modules appear: `include/` for public interfaces;
`src/core/` for memory and shared infrastructure; `src/parser/` and `src/import/`
for classification and bounded builds; `src/catalogue/`, `src/search/` and
`src/selection/` for resident runtime; `src/platform/` for OS adapters and
`src/cli/` for presentation. Add `tests/`, `benchmarks/` and `tools/` as needed.
New editable definitions may live in `assets/defs/`. Build outputs belong under
ignored `build/<platform>/<mode>/` directories.

Proposed commands, to implement and verify later:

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

`verify` must work without hardware. Reject simultaneous memory flags and isolate
mode-specific objects. Verify compiler availability before use: the handover
reported GCC at `C:/msys64/mingw64/bin/gcc.exe`, vbcc at `C:/VBCC/bin/vc.exe`, and
Amiga flags `+aos68k -cpu=68000`. These were not build-tested in preparation.
Check Amigent system information before hardware use. Report host, emulator and
real-hardware results separately, and leave unmeasured format choices provisional.
