# Decisions

## Preserve history, keep the rewrite tree minimal

The user approved removing legacy source, headers, tests, tools, build scripts,
configuration, documentation and generated snapshots from the rewrite worktree.
Keep only current guidance and the five unchanged reference DATs. Do not retain
an archive directory or empty implementation skeleton. This replaces the earlier
choice to keep legacy code and evidence alongside the rewrite: that clutter made
the new project's scope unclear. Retrieve individual references when needed.

The complete pre-cleanup tree is commit
`afe20e00fa1985a5604000c4db3e10900a1eb323`. The original legacy baseline with v1.4
is `8806a06416e6d31ee0d06c90478ac5b5398504e6`, also named by local branch
`legacy/tlv` and tag `pre-whdfetch-rewrite`. The pending v1.4 backup was pushed
to main before preparation. Cleanup does not rewrite history or alter these refs.
The original checkout remains on main. The abandoned branch is untouched.

Use `git show <commit>:<path>` to read an old file. For example:

```powershell
git show afe20e0:docs/WHDFetch_Codex_Handover.md
git show afe20e0:docs/WHDLoad_Database_Rewrite_Project_Specification_v1.4.md
git show afe20e0:assets_raw/defs/contributors.csv
```

Old paths belong to that historical tree. Review any borrowed routines for
ownership, portability, licensing and correctness against the current spec.
Legacy expected outputs include known defects and are not acceptance criteria.
Revisit what is retained only for a concrete implementation or regression need.

## Keep current contracts and fixture identity

Rename draft 1.5 to `docs/SPECIFICATION.md` without changing its document version.
Retain its offline contract, memory and commenting requirements, T01–T34 and open
format decisions. Adapt current workspace references after pruning. Move the five
DATs to `assets/dats/`, preserve their working-copy bytes and update the hash
manifest paths. Define CRLF checkout for DATs and LF for documentation so Windows
worktrees reproduce these choices. The manifest records actual DAT SHA-256 values.

## Follow the handover's agent guidance

The previous AGENTS.md matched the handover's proposed guidance verbatim before
its preparation-boundary addition. Retain every proposed paragraph, updating the
current specification path and clarifying that legacy code is in Git history.
The instructions cover 68000/vbcc portability, 2 MB offline use, resident queries,
unified allocation and release-mode tracking removal, C block comments and
ownership, focused tests, cross-compilation, Amigent, separate hardware evidence,
and maintained status and decisions. Additional scope instructions defer C work
and remote publication until authorised.

## Preserve separate projects and publication scope

The proposed `C:/Amiga/Programming/WHDFetch` location already contains another
project. The rewrite uses `C:/Amiga/Programming/whdload-catalogue` on
`rewrite/whdfetch`. Do not touch the occupied project or original checkout.
The cleanup is committed locally. No rewrite push, merge, new C implementation,
build rules or executable tests are part of this preparation session.

## Use a neutral worktree folder name

The user chose `C:/Amiga/Programming/whdload-catalogue` to avoid tying the
working folder to a product name. Git worktree move updated the registered
location from the previous folder. This remains a worktree of the existing
Kwezza/whdload-parser-lab repository on `rewrite/whdfetch`; no new repository,
branch rename or product rename was requested. Current documentation paths were
updated. C implementation remains deferred and this change is committed locally.
