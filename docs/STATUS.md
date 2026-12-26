# Status

Updated: 26 December 2026. **Repository and documentation preparation only.**
No rewrite C code, build system, executable tests or hardware checks were run.

## Saved state

- Original checkout: `C:/Amiga/Programming/whdload-parser-lab`, branch `main`.
- Reviewed implementation: `ffe6ed5`; pending v1.4 committed as `8806a06` and
  pushed to `origin/main`. The original checkout is clean.
- Preservation refs, local: `pre-whdfetch-rewrite` and `legacy/tlv` at `8806a06`.
- Rewrite checkout: `C:/Amiga/Programming/WHDFetch-database`, branch
  `rewrite/whdfetch`. The proposed WHDFetch path was occupied by another project.
- Rewrite preparation and preservation refs remain local; no rewrite publication
  or merge has been performed. The abandoned branch was left intact.

## Completed

- Read handover and local v1.4; fetched GitHub and checked branches/worktrees.
- Preserved v1.4 unchanged, including source bytes, in both checkouts.
- Classified 179 generated paths in LEGACY_ARTIFACTS.md. Retained historical
  reports and catalogue snapshots separately; removed generated objects and
  executable artifacts from the rewrite branch and expanded ignore rules.
- Preserved five DATs byte for byte and recorded SHA-256 in
  REFERENCE_FIXTURES.json. Kept definitions, profiles, source and tests intact.
- Prepared draft 1.5, root AGENTS.md, current README, DECISIONS.md and BUILD_PLAN.md.
  Preserved the old README and handover as reference documentation.
- Draft 1.5 includes unified release/profiling/debug memory requirements,
  ownership/failure diagnostics, source commenting rules, acceptance evidence
  and memory-first milestones. Appendix A retains the v1.4 text; one inherited trailing space was removed.

## Verification and reproducible commands

From the rewrite worktree (PowerShell):

```powershell
git status --short --branch
git worktree list
git diff --check 8806a06..HEAD
git diff --name-only 8806a06..HEAD -- src include tests Makefile assets_raw
Get-FileHash docs/WHDLoad_Database_Rewrite_Project_Specification_v1.4.md
$fixtures = Get-Content docs/REFERENCE_FIXTURES.json -Raw | ConvertFrom-Json
$fixtures.fixtures | ForEach-Object {
    if ((Get-FileHash -LiteralPath $_.path).Hash -ne $_.sha256) {
        throw "Fixture changed: $($_.path)"
    }
}
git -C C:/Amiga/Programming/whdload-parser-lab status --short --branch
git -C C:/Amiga/Programming/whdload-parser-lab ls-remote origin refs/heads/main
```

Preparation checks: both v1.4 copies match SHA-256
`7bc9e2cfa48613c3e15fa25da70033fac16fb6d8e721e130f42c6de20590f761`;
five DAT hashes match; all preserved generated snapshots match their inventory;
Appendix A including T01–T34 is unchanged apart from trailing whitespace; current guidance Markdown file links resolve;
no source, public header, legacy test, Makefile or canonical asset changes;
Git whitespace check passes. Main's pushed SHA is `8806a06`.

These checks establish document and fixture preservation, not implementation
correctness. The old Makefile remains a legacy reference, and the proposed
commands in BUILD_PLAN.md have not been implemented or build-tested.

## Pending and next step

Wait for the user to request implementation. Then recheck this status, the current
specification, decisions and working trees. Establish minimal host and original
68000 builds, implement the unified memory API, and run positive, negative,
profiling, release-elision and allocation-failure tests before starting the parser.
Compiler and Amigent availability must be checked at that time. Host, emulator
and real-hardware results must be reported separately. Format experiments and
performance targets remain provisional. No unresolved preparation failure is known.
