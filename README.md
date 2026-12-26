# WHDFetch database rewrite

A portable C engine for a classic Amiga to build, search and use a WHDLoad
catalogue offline. The baseline is an original 68000 at approximately 7 MHz
with 2 MB installed RAM. The future reader will load and validate a catalogue,
close its file and answer queries entirely from RAM.

**Implemented:** Windows/68000 builds, the unified heap manager, structured logging
and cooperative jobs with progress and cancellation. Release, profiling and debug
tests cover a synthetic worker and CLI; **the parser has not started.**

```bat
make TARGET=host
build\host\release\catalogue.exe --demo
build\host\release\catalogue.exe --demo --quiet --cancel-after 3
make TARGET=host MEMDEBUG=1 test
make TARGET=host MEMPROFILE=1 test
make TARGET=host benchmark
make TARGET=amiga
make TARGET=amiga MEMDEBUG=1 amiga-test
make verify
```

GNU Make, Python 3, GCC/binutils and vbcc/vlink must be available on PATH.
The Windows Makefile uses cmd.exe. `verify` runs host tests and cross-compiles
all three memory modes without requiring hardware. `amiga-test` builds the
binaries; it does not execute them remotely. Outputs are isolated under
`build/<platform>/<release|profile|debug>/` and ignored by Git.

- [Current specification (draft 1.5)](docs/SPECIFICATION.md)
- [Status, exact checks and remaining work](docs/STATUS.md)
- [Memory API and testing](docs/MEMORY.md)
- [Logging, jobs and the demonstration CLI](docs/JOBS.md)
- [Decisions and legacy retrieval](docs/DECISIONS.md)
- [Agent instructions](AGENTS.md)
- [Reference fixture hashes](docs/REFERENCE_FIXTURES.json)

The five unchanged DATs live in `assets/dats/`. Legacy code and documentation
remain in Git history. Worktree: `C:/Amiga/Programming/whdload-catalogue`, branch
`rewrite/whdfetch`, sharing the Kwezza/whdload-parser-lab repository. The original
checkout and separate WHDFetch project are untouched. Changes remain local.
