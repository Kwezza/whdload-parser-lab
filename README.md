# WHDFetch database rewrite

A portable C engine for a classic Amiga to build, search and use a WHDLoad
catalogue offline. The baseline is an original 68000 at approximately 7 MHz
with 2 MB installed RAM. The reader loads and validates a catalogue,
closes its file and answers title queries entirely from RAM.

Use WinUAE for routine development. The [physical A500+ benchmark](docs/BENCHMARKS.md)
records **21.42 s from open to search-ready** on a 7 MHz 68000 with 8 MiB Fast
RAM. Qualification with only 2 MB installed remains open.

**Implemented:** Windows/68000 builds, the unified heap manager, structured logging
and cooperative jobs; editable CSV definitions, filename classification, a
streaming DAT audit CLI, and a versioned self-contained catalogue with bounded
writer, resident-only reader, and title search/browsing. T01–T34, all-pack
catalogue round trips, and resident Starts-with/Contains/Exact searches pass on
the host in all three memory modes. Profiles, ranking and selection have not
started.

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
make parser-test
make parser-audit
make catalogue-test
make search-test
make search-benchmark
build\host\release\search_bench.exe build\Games.cat 1
python tools\catalogue_verify.py release
python tools\search_verify.py build/host/release/search_test.exe build/host/release/catalogue_search.exe build/host/release/catalogue_build.exe release
build\host\release\parser_audit.exe assets/defs Games "assets/dats/Game(2026-04-17).dat" build/Games --quiet
build\host\release\catalogue_search.exe build\Games.cat "Lotus*"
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
- [Parser, definitions, audit reports and limitations](docs/PARSER.md)
- [Catalogue format, resident reader and recovery](docs/CATALOGUE.md)
- [Resident title search, browsing and CLI](docs/SEARCH.md)
- [Optional local Contains index](docs/SEARCH.md#precompute-on-the-windows-host)
- [Decisions and legacy retrieval](docs/DECISIONS.md)
- [Agent instructions](AGENTS.md)
- [Reference fixture hashes](docs/REFERENCE_FIXTURES.json)

The five unchanged DATs live in `assets/dats/`. Legacy code and documentation
remain in Git history. Worktree: `C:/Amiga/Programming/whdload-catalogue`, branch
`rewrite/whdfetch`, sharing the Kwezza/whdload-parser-lab repository. The original
checkout and separate WHDFetch project are untouched. Changes remain local.
