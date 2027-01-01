# WHDFetch handover | After Stage 5C.4

**Next step proposed — Stage 5D.1–5D.3, opt-in application integration.** No integration has started. The usual workflow is for ChatGPT to review the local checkout and prepare Markdown assignments for the Visual Studio agent, which implements and tests them.

## Starting point

- Use only C:\Amiga\Programming\whdload-catalogue on rewrite/whdfetch. Reviewed HEAD 9fecd73, 21 commits ahead of origin. Check git status and history for newer work. Preserve untracked prompts and scripts.
- Read docs/STATUS.md, docs/CATALOGUE_V2_STAGE5C.md and docs/SEARCH.md. See docs/CATALOGUE_V2_SPECIFICATION.md for format details.
- Keep v2 format stable and v1 as the default and comparison baseline. Both PC and Amiga must generate identical databases so Amiga users can rebuild offline if the website disappears.

## Verified position

Stages 5C.1–5C.4 completed. All five packs passed native search checks (535 comparisons). Independent review verified all 62 campaign file hashes and reran 17 benchmark tests. Evidence is in build/catalogue-v2/qualification/native-a600-s5c-final-20261231-1200/. Use reports/*-original-c0.jsonl and *-final3-c0.jsonl for the comparison.

Physical A600, 68040/FPU, Workbench, no optional cache. Six-sample medians in **milliseconds**. Original v2 was a separate baseline run.

| Operation | V1 | Original V2 | Optimised V2 |
|---|---:|---:|---:|
| Games READY | 1562 | 1360 | 1265 |
| Games first usable blank page | 1677 | 1423 | 1266 |
| Demos READY | 1599 | 345 | 322 |
| Games blank query | 111.679 | 60.718 | 0.070 |
| Games Contains Lotus count | 384 | 268 | 296 |

READY includes open and search setup. First page includes display decoding but excludes UI rendering. Earlier reports understated query times by 1000×. Games peak project memory fell from 427,076 to 330,879 bytes.

## Recommended next assignment

1. **5D.1** Separate cache policy from byte budget. Trial one page (80 B for 20 indices) as the interactive preference. It beat the 5,808 B packed list on the measured LOTUS typing sequence (19.8 vs 22.1 ms accumulated processing). Retain zero and packed options. Compare prefix lookup cost with narrowing, fix sparse bitmap cancellation and use exclusive temporary test storage.
2. **5D.2** Inspect existing application entry points. Integrate v2 behind an explicit flag, reuse resident catalogue and search sessions, handle pack switching, cancellation, errors and cleanup. Keep defaults unchanged.
3. **5D.3** Compare launch, first displayed page, typing, clearing, paging, Contains, variant inspection and pack switching against v1. Measure rendering separately where available. Contains counting still costs ~271 ms with 80 B, though first index page retrieval falls to 0.076 ms.
4. **Later 5E** Qualify original-speed 68000, 2 MiB operation, fragmentation and safe minimum stack before release.

For authorised native work, retain the relaxed physical A600 Amigent rules in section 2 of WHDFetch_Stage_5C1_to_5C4.md. Use isolated workspaces, verify readbacks and release the turn. Prior campaign had zero restarts. A600 results cannot establish stock 68000 performance.