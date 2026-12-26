# WHDFetch database rewrite

A clean starting point for a portable C engine that lets a classic Amiga build,
search and use a WHDLoad catalogue offline. The baseline is an original 68000
at approximately 7 MHz with 2 MB installed RAM. The reader loads and validates
the selected catalogue, closes its file and answers queries entirely from RAM.

**Preparation only: C implementation, build rules and tests have not started.**

- [Current specification (draft 1.5)](docs/SPECIFICATION.md)
- [Status, future build plan and next step](docs/STATUS.md)
- [Decisions and legacy retrieval](docs/DECISIONS.md)
- [Agent instructions](AGENTS.md)
- [Reference fixture hashes](docs/REFERENCE_FIXTURES.json)

The five unchanged reference DATs live in `assets/dats/`. Create source, test
and build directories only as implementation begins. Legacy code, definitions,
profiles, tests and documentation remain available in Git history.

Worktree: `C:/Amiga/Programming/whdload-catalogue`, branch `rewrite/whdfetch`.
The original `whdload-parser-lab` checkout remains on `main`; the separate
`C:/Amiga/Programming/WHDFetch` project is untouched. Preparation is committed
locally. No rewrite changes have been published.
