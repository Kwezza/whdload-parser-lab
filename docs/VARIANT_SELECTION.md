# WHDFetch variant selection and memory requirements

Research note and selection policy, 1 January 2027. Baseline 9bceb0e on
rewrite/whdfetch. This records the community conventions and agreed
selection policy. See the [V2 selection contract](SPECIFICATION.md#compatibility-and-ranking). Production behaviour is unchanged.

**Select one appropriate archive per catalogue title by default.** Keep
unknown requirements eligible, explain known conflicts and let users inspect
alternatives. A successful selection cannot guarantee that a game will run.

## What the Games catalogue tells us

The community naming scheme grew from an individual collection. The project
owner describes two conventions. Missing language means English and missing
video standard means PAL. Memory has no equivalent default.

The [Stage 5E.1F experiment](CATALOGUE_V2_STAGE5E1F.md) covers 3,973 Games
archives in 2,904 title groups. Of these, 669 groups contain alternatives.
There are 3,258 absent language masks and 3,723 absent video tags. All 250
explicit video tags are NTSC. Of the groups, 144 contain both video cases.
Applying only English (including multilingual matches) and PAL under these
conventions leaves 3,012 archives across 2,553 groups.

**All 149 archives carrying memory information belong to groups with
alternatives.** They span 87 titles. None is the sole archive for its title.
The alternatives can also differ by language, platform or other features.

| Recognised designation | Archives |
|---|---:|
| 512K | 50 |
| 1MB | 29 |
| 2MB | 5 |
| 8MB | 1 |
| 12MB | 1 |
| 15MB | 1 |
| 1MB Chip | 1 |
| Fast | 34 |
| Chip | 8 |
| Slow | 3 |
| LowMem | 16 |
| **Total** | **149** |

Only 88 archives across 53 titles have numeric memory tags. The current
definitions establish just one required minimum, 1,024 KiB Chip for
SoccerKid_v2.1_1MbChip_1129.lha. No required Fast minimum survives.
A machine with 512 KiB Chip cannot satisfy that allocation regardless of
Fast RAM. Other Soccer Kid variants remain candidates.

All 16 LowMem archives have an exact counterpart in the same group after
removing the _LowMem token. Flashback has six pairs, Super Skidmarks three,
Settlers two, and Max Rally, Siedler, Super Silly Skidmarks, Super Skidmarks+
and Super Skidmarks Farm Yard Edition one each. Recheck future packs before
assuming this pattern. Settlers and Siedler have separate catalogue groups,
so cross-title translations would need an independently verified mapping.

### What a numeric ceiling achieves

This simulation excludes every numeric label strictly above the ceiling,
including uncertain size-only labels. It precedes language, platform, CPU,
chipset and memory pool checks. It measures the effect of a naming rule.

| Ceiling | Archives excluded | Titles affected | Titles losing all variants |
|---|---:|---:|---:|
| 1 MiB | 8 | 6 | 0 |
| 2 MiB | 3 | 2 | 0 |
| 4 MiB | 3 | 2 | 0 |

The six titles are Galactic The Xmas Edition, Intact, Slam Tilt, Uridium 2,
Worms and Worms Directors Cut. Only Intact and Worms Directors Cut remain
affected at 2 and 4 MiB. A remaining variant may still need more memory.
Other filters can remove it too.

To reproduce, use the archive records in build/e1f/Games.v2.jsonl, excluding
profile summaries. The names including multiplicities matched the ROM names
in [the Games DAT](../assets/dats/Game%282026-04-17%29.dat). Group by ordinal.
Count evidence field 8 (Memory) or field 6 with ID 10 (LowMem). Compare the
fourth element of each Memory tuple in KiB with 1024, 2048 or 4096. Count
a lost title only when every archive in its group is excluded. These are
snapshot measurements for Games alone.

## What the installers reveal

The figures below come from published WHDLoad slave information. Matching
version numbers alone cannot verify which slave an archive launches.

| Installer | Variant | Chip KiB | Expansion KiB | Sum KiB |
|---|---|---:|---:|---:|
| [Flashback 3.5](https://www.whdload.de/games/Flashback.html) | Standard | 424 | 668 | 1,092 |
| Flashback | LowMem | 512 | 540 | 1,052 |
| [Max Rally](https://www.whdload.de/games/MaxRally.html) | AGA | 1,492 | 1,056 | 2,548 |
| Max Rally | ECS | 1,264 | 1,056 | 2,320 |
| Max Rally | ECS LowMem | 1,024 | 1,024 | 2,048 |
| [Slam Tilt 3.6](https://www.whdload.de/games/SlamTilt.html) | Standard | 1,532 | 772 | 2,304 |
| Slam Tilt | 2MB | 1,688 | 4 | 1,692 |

- Flashback LowMem saves 40 KiB overall while using 88 KiB more Chip RAM.
  It loses zoom and still exceeds 1 MiB in combined allocations.
- Max Rally ECS LowMem loses music. Its allocations alone consume 2 MiB.
- SlamTilt_v3.6_AGA_2MB_1151.lha illustrates a reduced-memory option for
  an unexpanded A1200 or CD32. The untagged counterpart can be more demanding.
- Intact v1.1 has 512k, 1MB and 15MB archive labels. The [installer](https://www.whdload.de/games/Intact.html)
  describes three much smaller configurations. A missing decimal point
  (1.5MB) is a hypothesis. Preserve 15MB and flag it for review.

Expansion memory does not automatically imply a Fast-only requirement.
System overhead, fragmentation, free memory and preload options also affect
launch. Compressed download size is a poor guide to RAM demand.

## Agreed selection rules

1. **Interpret tags without changing the source.** Assume English only for
   absent language and PAL only for absent video. Explicit values take
   precedence. Preserve conflicts for review. Match multilingual releases
   once at their first preferred language. Under PAL,Any the assumed PAL
   release should outrank NTSC when earlier preferences tie. Stage 5E.1F
   currently gives both the same fallback rank.
2. **Check each archive independently.** Apply verified CPU, chipset, Chip,
   Fast and total limits even to singletons. Reject AGA on ECS and confirmed
   060 requirements on a 000. Keep CPU hints and ambiguous pool tags separate
   from confirmed requirements. Allow unknowns. Strict confidence yielded
   zero Games titles in 5E.1F and is best kept as a diagnostic.
3. **Apply collection restrictions.** Support English only, PAL only,
   excluded languages, editions and platforms such as CD32 or CDTV. Allow
   unrelated languages only with an explicit fallback. If nothing survives,
   explain the omission. Never combine evidence from different archives.
4. **Rank survivors in user order.** Default to language, video, chipset,
   memory, edition and version. Allow reordering. The first difference decides.
   Compare memory within equivalent versions, languages, platforms, media
   and editions. Prefer the standard edition unless requested otherwise.
   Resolve ties by newest numeric version, smaller download, exact filename
   and stable identity as in the [planned specification](SPECIFICATION.md).
5. **Preview one winner per group.** Show alternatives and support manual
   overrides. Deduplicate identical archives across optional multiple choices.

### Memory controls

Record CPU, chipset, Chip, Fast and other RAM separately from preferences.
Offer an independent option to exclude numeric labels above total RAM.
Enable it initially and explain these exclusions as label-based decisions.
Never infer a specific pool from a bare number or treat equality as proof
of fit. Verified requirements take priority over filename guesses.

| Preference | Behaviour among eligible alternatives |
|---|---|
| Automatic | On 1 MiB or 2 MiB without Fast RAM favour reduced builds. On expanded machines favour regular or suitable full-featured builds. |
| Prefer Low Memory | Favour LowMem or the smaller of comparable numeric alternatives. |
| Prefer Standard | Favour the ordinary installation when available. |
| Prefer Expanded | Favour a known enhanced build when suitable. Greater demand alone earns no bonus. |
| Ignore | Skip memory preferences and optional filename exclusions. Retain verified hardware checks. |

An untagged sibling has unknown demand. Use a verified exception for cases
like Slam Tilt once the archive mapping is established. Do not infer a
universal ordering between an untagged archive and a numeric label.

### Examples and checks for a future prototype

- **Flashback** has six languages and twelve archives. For English with a
  low-memory preference show Flashback_v3.5_LowMem_1163.lha, assumed English
  and PAL, minimum unknown from catalogue, and 11 other archives. French
  selects the Fr counterpart. Expanded German selects the regular De build.
  Verified exclusions must override these preferences.
- **Worms** has 1MB and 2MB pairs for ordinary and CD32 releases plus AVI
  CD32. With ordinary releases selected, try 1MB on a limited A600 and
  2MB on an expanded A1200. With CD32 and low memory requested, try CD32
  1MB. Keep AVI separate.
- **Tennis Cup** pairs 512Kb and 1Mb for both assumed English and explicit
  French. Changing the memory preference should preserve the language.

Explain uncertainty once in the collection preview and expose reasons on
demand. Measure both changes of winner and complete title losses. Test
missing siblings, conflicting tags and combinations with no single match.

## Improving evidence later

A separate requirements database is a possible later-version feature.
V2 uses only resident catalogue evidence and embedded definitions. It
does not fetch, generate, read or require supplementary data.

A later version could use published WHDLoad website information. Start
with the 87 affected groups. On the PC, match archive name and CRC
to the exact slave and version launched. Record Chip and expansion requests,
hardware flags, source and exceptions in reviewed supplementary metadata.
Keep unmatched cases unknown. Distinguish installer evidence from successful
launch tests on named configurations. This can improve selection incrementally
while keeping the offline Amiga independent of live lookups.
