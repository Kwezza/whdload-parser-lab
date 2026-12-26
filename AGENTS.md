# WHDFetch agent instructions

Read docs/STATUS.md and the relevant sections of the current specification
in docs/WHDLoad_Database_Rewrite_Project_Specification_v1.5.md.
Consult docs/DECISIONS.md before revisiting a recorded design choice.

Work independently within the requested task. Refactor modules, tests and
build rules as needed. Prefer simple, measured solutions. Explain material
changes and preserve user work. The legacy TLV implementation is a reference.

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
Add regression cases for defects. Use Amigent for hardware checks when
available. Distinguish host, emulator and hardware results. Report skipped
checks and continue independent work when hardware is unavailable.

Keep generated files out of Git. Update STATUS.md after meaningful work
and record significant choices and their reasoning in DECISIONS.md.

## Current preparation boundary

The current user-authorised session covers repository and documentation preparation
only. Do not start C implementation, a new build system or test executables until
the user requests implementation. Existing source, Makefile and scripts remain
legacy references; proposed commands in BUILD_PLAN.md are not implemented targets.
Use C:/Amiga/Programming/WHDFetch-database for this rewrite worktree. The separate
C:/Amiga/Programming/WHDFetch folder is an existing project and must be preserved.
