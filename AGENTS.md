# WHDFetch agent instructions

Read docs/STATUS.md and the relevant sections of the current specification
in docs/SPECIFICATION.md.
Consult docs/DECISIONS.md before revisiting a recorded design choice.

Work independently within the requested task. Refactor modules, tests and
build rules as needed. Prefer simple, measured solutions. Explain material
changes and preserve user work. The legacy TLV implementation in Git history is a reference.

Keep the portable C engine compatible with vbcc and the original 68000.
Support a 2 MB offline Amiga. Respect alignment, byte order, stack limits
and fragmented memory. Keep the validated catalogue resident and close
its file before queries. Keep UI work out of the engine.

Route project-owned heap allocations through the unified memory API.
Document ownership and clean up on cancellation, failure and normal exit.
Test relevant paths with tracking enabled. Release builds must omit tracking.

Write descriptive file headers, document public and non-trivial functions
and explain algorithm stages in traditional C block comments. When changing
behaviour, preserve the reason in a nearby comment. Correct stale comments.
Review readability and ownership alongside correctness.

Run focused host tests during development and cross-compile regularly.
Add regression cases for defects. Use WinUAE for routine Amiga development and regression checks.
For real hardware timing, follow docs/BENCHMARKS.md. Boot the standalone
Gotek disk and run from RAM: with networking and Amigent inactive. Distinguish host, emulator and hardware results. Report skipped
checks and continue independent work when hardware is unavailable.

Keep generated files out of Git. Update STATUS.md after meaningful work
and record significant choices and their reasoning in DECISIONS.md.

## Current implementation boundary

The user authorised the parser, editable definitions, the versioned catalogue
format, bounded writer/import path, resident reader through verification, and
Milestone 6 title search/browsing.
Stop at build/load/verify, structural inspection, title/variant/archive
iteration, exact name recovery and resident Starts-with/Contains/Exact title
search with ordered pages/continuation. Do not start profiles, ranking,
selection, network/publishing, Workbench UI or later engine modules. Read
docs/STATUS.md for implemented commands and remaining hardware checks. Create
source and test directories only as modules appear. Retrieve legacy examples
from Git history rather than restoring old project clutter.

Use C:/Amiga/Programming/whdload-catalogue for this rewrite worktree. Preserve the
original checkout and the separate C:/Amiga/Programming/WHDFetch project.
Commit locally; remote publication requires user authorisation.
