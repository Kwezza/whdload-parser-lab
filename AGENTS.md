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
search with ordered pages/continuation, plus the explicitly authorised
Workbench 3 test GUI described below. Do not start production profiles,
ranking, selection, network/publishing, the final WHDFetch UI or later engine
modules. Read docs/STATUS.md for implemented commands and remaining hardware
checks. Create source and test directories only as modules appear. Retrieve
legacy examples from Git history rather than restoring old project clutter.

## Authorised Workbench 3 test GUI

The user authorises a basic, standalone Workbench 3.0-compatible GUI client
in a new gui_demo/ directory in the rewrite worktree. Its purpose is to use
the existing database engine interactively on real Amigas, especially the
stock-speed 68000 A500+ and accelerated 68040 A600, and to identify genuine
usability issues before further optimisation. Keep GUI code separate from
the engine and reuse the public V2 catalogue/search APIs and the existing
catalogue_browse CLI as an integration reference. Add a dedicated Amiga
build target to the existing Makefile and retain the memory build modes.

Minimum scope: open/switch/unload catalogue packs, search titles using the
existing Contains/Starts-with/Exact modes, browse blank queries, display
matching titles, inspect selected titles and available variants, and show
clear errors and status. Use standard Intuition/GadTools where practical.
Provide a maximum displayed results cycle gadget with 20, 40, 80, 160, 360,
720, 1440 and All; default to 80. Keep the complete match count separate
from displayed rows. Show search and list population times separately if
practical, using simple existing timing facilities rather than new benchmark
infrastructure. Own decoded display strings and release all GUI resources
correctly, including on catalogue switches and insufficient memory.

Prioritise a working end-to-end GUI over incremental performance gains. A
normal title search taking around one second on a stock-speed 68000 is
satisfactory; assess actual usability on hardware before recommending
further optimisations. Do not treat this as authority to change the catalogue
format, redesign the engine, extend the project specification, implement
production compatibility filtering/ranking, or add speculative optimisations
or benchmark suites. Fix only defects or integration issues needed for this
GUI milestone. Record non-essential opportunities for later review. Stop when
the GUI is usable, cross-compiled and ready for user testing; report remaining
limitations and hardware checks rather than expanding the scope. Formal
hardware benchmarks still follow docs/BENCHMARKS.md; ordinary Workbench GUI
usability testing is distinct from those controlled benchmarks.

Use C:/Amiga/Programming/whdload-catalogue for this rewrite worktree. Preserve the
original checkout and the separate C:/Amiga/Programming/WHDFetch project.
Commit locally; remote publication requires user authorisation.
