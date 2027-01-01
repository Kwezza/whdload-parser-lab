# WHDFetch handover | 5E.1F.1 selection rules and 5E.1F.2 validation

Prepared 1 January 2027 at db61127 on rewrite/whdfetch. The policy is agreed. The revised experiment has not started.

## Prompt for a new session

Paste the following with this document attached or available in the repository root.

> Read WHDFetch_HANDOVER_5E1F1.md in C:/Amiga/Programming/whdload-catalogue. I authorise the isolated 5E.1F.1 and 5E.1F.2 experiments described there. Review the updated architecture and research first, then implement the experimental selector, test, benchmark through Amigent on WinUAE6804 and document the findings. Work autonomously with focused local commits. Preserve production behaviour, the database format and the historical benchmarks. No physical Amigas, remote pushes, website lookups or supplementary requirements database.

## Scope and starting point

~~~powershell
Set-Location C:/Amiga/Programming/whdload-catalogue
git status -sb
git log -6 --oneline
~~~

Stay in this rewrite worktree. Preserve newer changes, untracked files and existing evidence. Read AGENTS.md and docs/STATUS.md first. The project boundary defers production profiles and selection. The prompt authorises private experimental code and tests only. Leave the shipping CLI, parser, writers, search engine, cache defaults, UI and networking alone. Keep startup redesign and final hardware qualification for later.

Read in this order:

1. docs/VARIANT_SELECTION.md for naming conventions, real examples and memory evidence.
2. docs/SPECIFICATION.md under Hardware requirements resolution, Compatibility and ranking, and Ordered preferences and resident filtering. Read docs/DECISIONS.md for the rationale. Commit db61127 supersedes earlier proposed selection policies.
3. docs/CATALOGUE_V2_STAGE5E1F.md for the original campaign, limitations and reproduction commands. Read docs/CATALOGUE_V2_STAGE5E1E.md and docs/SEARCH.md for search and cache contracts. The older WHDFetch_HANDOVER_5E1F.md describes a completed experiment.
4. Inspect benchmarks/preferences.c, preference_reader.c and preferences.mk under benchmarks, tools/preference_build.py, preference_reference.py, preference_fixtures.py, preference_guest.py, preference_verify.py and tests/test_preferences.py. Check the generated private reader/search hooks and actual typed v2 fields before editing. Never edit generated files as the source of truth.

## 5E.1F.1 | Implement the agreed policy in isolation

Keep the old campaign reproducible. Use a separate experimental target or explicit policy mode with a matching independent host oracle. Avoid maintaining two copies of the production search engine. Keep historical measurements labelled with their original policy.

### A. One resolver per archive

Extract catalogue facts into caller-owned scratch storage during normal evaluation. Use the resident validated v2 catalogue and embedded definitions. Preserve explicit zero versus unknown, strength, conflicts, Chip, Fast, general expansion, other and total RAM. Preserve access to pack, exact name, byte length and CRC presence/value. Never use an ordinal as a cross-image identity.

Keep target hardware, assumptions, filtering and ranking outside the resolver. No extra full pass for resolution, per-variant heap allocations, new catalogue fields, filename reparsing or query-time I/O. Bind readable preferences against embedded definitions once. The old experiment's hard-coded mask bits and numeric ID comparisons are fixture assumptions to audit.

A later version may use a separate database derived from WHDLoad website information. That is entirely outside this version. Do not fetch installer data, build a sidecar, add a loader or hard-code installer figures. Title or version alone cannot establish which slave a particular archive launches. Keep unmatched requirements unknown.

### B. Separate eligibility from preference

- Interpret absent language as assumed English and absent video as assumed PAL. Explicit values win. Keep assumptions distinguishable in explanations. Conflicts are not absence. Missing chipset and RAM carry no default.
- Check verified CPU, chipset and memory limits on each archive, even singletons. Fast cannot cover insufficient Chip. Expansion need not be Fast. Do not infer mandatory requirements from hints, archive size or platform. Allow uncertainty by default. Strict confidence is diagnostic.
- Apply collection restrictions for language, video, platform and edition. PAL-only accepts assumed PAL. PAL,Any prefers PAL over NTSC when earlier ranks tie. A multilingual match takes its first allowed preference once. Only explicit Any admits unrelated languages. Never combine facts from different archives.
- Enable the separate numeric label ceiling by default. Exclude unambiguous labels strictly above configured total RAM. Distinguish this reason from confirmed incompatibility. Equality does not guarantee fit. Never infer a pool from a bare size. Preserve Intact 15MB as supplied and flag it. Ignore disables this heuristic and memory preferences while retaining verified limits.
- Default to Language, Video, Chipset, Memory, Edition, Version. Support configurable category order within confidence tiers. Try Fr, De, En and AGA, ECS, Any as the main example. The first difference decides. Prefer standard edition unless otherwise requested. Compare versions numerically, then smaller download, exact filename and stable identity. Preserve deterministic results under reversed input.
- Resolve memory choices within equivalent sets sharing version, language options, platform, media, edition, chipset, video and other non-memory features. Compare representatives afterwards. Avoid a pairwise comparator whose ordering changes with input. Keep evidence-poor cases tied.

| Memory mode | Expected behaviour |
|---|---|
| Automatic | Favour reduced builds on 1 or 2 MiB without Fast. Favour regular or known suitable full-featured builds on expanded machines. |
| Prefer Low Memory | Prefer LowMem or smaller comparable numeric alternatives. |
| Prefer Standard | Prefer an identifiable ordinary installation. |
| Prefer Expanded | Prefer a known suitable enhanced build. Higher RAM demand alone gives no advantage. |
| Ignore | Skip optional label exclusions and memory ranking. Retain hard requirements. |

Return one preferred archive per title by default. Expose eligible alternatives, rejection and fallback reasons, assumptions and a test-only manual choice among eligible alternatives. Explain omissions. No production UI or download plan implementation.

### C. Establish reference cases before optimising

Reproduce the old Games results first. Then isolate each policy change, logging changed winners separately from lost or newly eligible titles. Keep exact archive names and explain unexpected differences.

| Case | Check |
|---|---|
| Flashback | Six language pairs. Preserve chosen language when changing LowMem preference. |
| Worms | Keep ordinary, CD32 and AVI alternatives distinct. Compare 1MB and 2MB within a family. |
| Worms Directors Cut | Old 4 MiB profile chose 12MB. Exclude 8MB and 12MB under the ceiling. Untagged demand remains unknown. |
| Tennis Cup | Compare 512Kb and 1Mb within English and French pairs. |
| Slam Tilt | No universal numeric versus untagged ordering. Do not import installer knowledge. |
| Soccer Kid | 512 KiB Chip fails the verified 1 MiB Chip requirement regardless of Fast. |
| Intact | Keep 15MB unchanged. Report a label exclusion separately. |
| Ambermoon, Ishar 3, After Burner | Language fallback, priority reversal and PAL preference. |

Games has 2,904 titles and 3,973 archives. The research counted 149 memory-designated archives across 87 titles, 88 numeric labels across 53 titles and one confirmed Chip minimum. On the original main profile, changing only absent video to PAL should change 48 winners, reducing NTSC winners from 142 to 94 while retaining 2,794 titles. The 4 MiB label rule alone before other filters removes three archives across two groups and loses no complete titles. These are isolated checks, not final combined-policy totals.

Use labelled synthetic cases for absent siblings, conflicts, explicit zero, unmet single pools, total memory, multilingual exclusions, identical ranks, version v1.10 versus v1.9, and groups with no single qualifying variant. Include a case where preference changes the winner without changing membership.

## 5E.1F.2 | Verify and measure

Start with the original 363-byte Games eligibility bitmap and shared combined index. Intersect eligibility before counting and paging. Compare on-demand winners, existing eager winners and lazy winner resolution on first display. A 16-bit winner array costs 5,808 bytes on Games. Account for validity markers, sentinel limits and bookkeeping. Compare selective refresh of changed predicates against full recomputation if beneficial. Keep optional caches budgeted.

Priority-only changes can retain membership when eligibility is unchanged. Invalidate affected winners and stale result state. Verify that cancelled builds preserve the previous usable generation. Test allocation failures, retry, zero budget, no new query allocations and no reads after open. Cached and uncached results, explanations and complete ordered pages must agree.

Start with these existing checks and add commands for the new mode. Build serially.

~~~powershell
python -m unittest tests.test_preferences tests.test_search_indexes tests.test_search_edits tests.test_search_pairs tests.test_search_benchmark_summary
make -f Makefile -f benchmarks/preferences.mk preference TARGET=host
make -f Makefile -f benchmarks/preferences.mk preference TARGET=host MEMDEBUG=1
make -f Makefile -f benchmarks/preferences.mk preference TARGET=amiga
make -f Makefile -f benchmarks/preferences.mk preference TARGET=amiga MEMPROFILE=1
make verify
~~~

Use the old report's fixture and verification commands with fresh paths under build/e1f1. Preserve build/e1f/g3 and its SHA256SUMS. Validate all five packs and synthetic fixtures in release and debug at page sizes 1, 10 and 20. Exercise blank, Starts, Contains, Exact, alias hits, next, restart, backspace, profile changes mid-page and stale continuations.

### Emulator campaign

Use Amigent with WinUAE6804 explicitly on every call. No default or physical machines. Confirm CPU and memory before timing. Prior expanded PAL setup reported 68000, OS 3.1, 2 MiB Chip and 8 MiB Fast. Record live evidence separately from saved configuration. A simulated profile does not change actual guest hardware.

Use fresh PC: staging under the project, LF scripts, Stack 65536, a turn released on completion and host-side done markers. Avoid guest polling while timing. Validate guest output against the host oracle. Record executable and pack hashes, raw EClock frequency and ticks. Use separate release and memory-profile launches. Discard a labelled warm-up and alternate six independent pairs for shortlisted comparisons. Report medians, ranges, outliers and sample counts.

Repeat the 5E.1F workload with 80-byte pages, combined index ceiling 81,920 bytes, identical terms and profile switches. Include the 4 MiB AGA and ECS profiles, 1 and 2 MiB without Fast, expanded systems and unrestricted control. Measure changes in language, video, chipset, priority, memory mode and numeric ceiling separately. Record initial evaluation, READY, first and repeated pages, winner resolution, count, output flush, inspection, peak memory and cleanup.

| Historical 5E.1F measurement | Baseline |
|---|---:|
| Bitmap profile preparation | 8.47 s |
| READY with combined index and bitmap | 52.42 s |
| Fresh count median / maximum in bitmap pairs | 37.79 / 244.57 ms |
| Priority reversal, bitmap / eager winners | 0.39 / 8,430 ms |
| Broad L page winner lookup, bitmap / eager winners | 47.94 / 1.30 ms |

Treat 2 s initial evaluation, 100 ms cached profile changes, 50 ms typical counts and 250 ms worst tested counts as goals. Distinguish selecting the already active profile from restoring an earlier one. Report first-use costs of lazy caching and any regressions honestly.

## Finish

Make focused local commits. Document the revised policy, exact cases, changed winners, title losses, benchmark methods, memory, limitations and recommended strategy in docs/CATALOGUE_V2_STAGE5E1F1.md. Update STATUS.md and record measured decisions in DECISIONS.md. Keep raw evidence ignored with a manifest. Report outstanding ambiguities and stop before production integration, startup redesign or supplementary database work. Do not push.
