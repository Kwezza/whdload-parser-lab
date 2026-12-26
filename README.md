# WHDFetch database rewrite

WHDFetch will let a classic Amiga build, search and use a WHDLoad catalogue
offline. The baseline is an original 68000 at approximately 7 MHz with 2 MB
installed RAM. The reader must load and validate the selected catalogue, close
its file, and answer queries entirely from RAM. Hosted catalogues are optional.

Repository and documentation preparation is complete. **The rewrite C code,
build system and tests have not started.** Existing source, headers, Makefile
and scripts are legacy TLV references. They do not implement the new contract.

- [Current specification: draft 1.5](docs/WHDLoad_Database_Rewrite_Project_Specification_v1.5.md)
- [Status and next step](docs/STATUS.md)
- [Decisions and rationale](docs/DECISIONS.md)
- [Agent instructions](AGENTS.md)
- [Build and folder plan](docs/BUILD_PLAN.md)
- [Original draft 1.4](docs/WHDLoad_Database_Rewrite_Project_Specification_v1.4.md)
- [Development handover](docs/WHDFetch_Codex_Handover.md)
- [Legacy artifact inventory](docs/LEGACY_ARTIFACTS.md)
- [Legacy usage documentation](docs/LEGACY_README.md)

The original checkout remains at `C:\Amiga\Programming\whdload-parser-lab`
on `main`. The rewrite worktree is `C:\Amiga\Programming\WHDFetch-database`
on `rewrite/whdfetch`. The proposed `WHDFetch` path already belongs to another
project. `legacy/tlv` and `pre-whdfetch-rewrite` identify the saved baseline.

Keep the five original DATs under `assets_raw/Dats/` unchanged. Definitions,
profiles, tests and benchmark reports are references; known legacy defects must
not become rewrite expectations. Historical generated snapshots live separately
under `docs/legacy-evidence/`. Fresh build and output directories are ignored.
