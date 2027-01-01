# Resident title search

Milestone 6A adds resident title search and ordered browsing after a catalogue
has been structurally validated and closed. It does not add profiles,
compatibility filtering, ranking, selection, download plans, networking or UI.

## Public C contract

`include/search.h` accepts an explicit mode and length-delimited bytes. Starts
with is represented by `WHDF_SEARCH_STARTS_WITH`, Contains by
`WHDF_SEARCH_CONTAINS` and Exact by `WHDF_SEARCH_EXACT`. The C API does not
interpret wildcard or equals syntax.

A session borrows its catalogue and owns its bounded query and optional
search-preparation storage. The caller must close the session before the
catalogue. Query and page operations perform no file I/O and no heap
allocation. Returned rows contain title indexes only; raw and display text
returned by catalogue accessors remain borrowed until catalogue close.

`cache_budget == 0` disables optional candidate preparation. Allocation
failure for optional state also leaves correct exhaustive search available.
Essential session allocation failure is reported as `WHDF_CAT_MEMORY`.

Blank input is an ordered full browse. V2 gets its total from the resident
title count and maps requested page positions directly to title ordinals; it
does not fill or traverse an all-title candidate list. A raw input longer
than 256 bytes or
containing NUL is invalid. A nonblank input that contains only ignored
separators is invalid rather than becoming an accidental full browse.

## Normalisation

Raw titles and alternate display spellings use one length-delimited
normalisation policy:

1. Fold ASCII case only.
2. Ignore ASCII space, hyphen and apostrophe.
3. Preserve digits, plus, ampersand and every other byte.
4. Preserve separate groups even when their folded spellings compare equally.

Search semantics never change parser recognition, raw group identity, display
identity, version facts or exact archive names. `IK+` remains distinct from
`IK`, and `StripPoker2` remains distinct where exact matching matters.

The version 1 resident aliases/display-overrides section supplies at most one
alternate searchable spelling for a group. Existing reviewed examples include
`4th and Inches` for `4th&Inches`. Multiple personal aliases are future work.

## Modes and CLI grammar

`catalogue_search` is a reader-only command:

```bat
catalogue_search Games.cat Lotus
catalogue_search Games.cat "Lotus*"
catalogue_search Games.cat "*Lotus*"
catalogue_search Games.cat "=Lotus"
catalogue_search --mode contains Games.cat "Maniac Mansion"
catalogue_search --mode starts Games.cat ""
```

Plain text and one trailing unescaped `*` select Starts with. An unescaped
surrounding pair `*...*` selects Contains, and a leading unescaped `=`
selects Exact. Quote spaces and shell-significant characters.

Use a backslash to make a syntactic `*` or `=` literal. For example,
`\=Lotus` starts with the literal first byte `=`, while `Lotus\*` starts
with a literal trailing star. An explicit `--mode` treats the query as
literal text and is preferred for scripted or unusual input. Invalid mixed
syntax, a trailing escape and separators-only input return an argument error.

## Ordered paging and continuation

Results follow title-directory order. Each group is returned once even if raw
and alternate spellings both match. A continuation stores the next complete
result position plus a query generation; stale, fabricated or overrun state is
rejected.

Incremental append queries reuse a candidate set only when it is complete and
the new Starts-with or Contains query can only remove hits. Exact extensions
and mode changes recompute. V1 recomputes on backspace. V2 AUTO can recover
from a saved complete prefix as described below. Without optional storage,
resident rescanning remains available for every operation.

The exhaustive search remains selectable as `WHDF_SEARCH_EXHAUSTIVE`. It is
both the fallback for incomplete optional preparation and the test oracle for
accelerated prefix searches.

## Search preparation and cache costs

Search setup derives two resident lists before the first query:

- raw title-prefix exceptions, where ignored leading separators make the
  normalised first two bytes differ from the v1 directory key;
- display records whose normalised spelling genuinely differs from the raw
  title.

Spaces in ordinary display formatting do not create duplicate search work.
If either optional list cannot be allocated, `AUTO` falls back to a complete
resident scan. In v2, optional result storage is selected from the exact caller
budget: a partial 32-bit prefix window can retain the first page (80 bytes
holds 20 indices), a complete bitmap uses one bit per title, and a
representable complete list uses 16-bit indices (5,808 bytes for Games).
Truncated prefix coverage is never a narrowing source. Zero keeps uncached
operation.

For the current Games catalogue there are 2,904 groups and 2,161 display
records, but zero raw-prefix exceptions and only four search-relevant aliases.
The actual distinct nonempty raw-prefix set contains 22,243 entries; the
historical 22,098 was an earlier model, not an acceptance constant.

## Verification

`make TARGET=host search-test` builds all five reference packs, runs the C
regression/differential suite and independently decodes expected ordered
identities in Python. It checks 22,243 Games prefixes, all three modes, page
boundaries, stale continuations, missing
and final queries, allocation failures, zero cache budget, cancellation, file
removal after open and 10,000 uncached searches. A synthetic catalogue covers
the `3DGame` / `The 3D Game` alias outside its raw range and deduplicates a
Contains match.

`make verify` repeats this in release, profile and debug plus original-68000
cross-builds. Search executables remain reader-only and link no parser, DAT,
CSV, job or GUI object.

`make search-benchmark` builds `search_bench`. It reports `DateStamp` wall-time
ticks on Amiga, complete operation checksums and Chip/Fast free/largest memory
before load, after load/session setup and after cleanup. The earlier A500+ run used one operation per case and the
68040 used 100-operation query batches. For routine development use WinUAE.
For physical timing use the [standalone Games benchmark](BENCHMARKS.md).
Its three passes each open one search session. The general-purpose
`search_bench` opens two and measures a different workload.

## Requirements traceability

| Requirement | Implementation | Verification | Status |
|---|---|---|---|
| Resident Starts/Contains/Exact | `src/catalogue/search.c` | Independent all-pack oracle and C differential suite | Pass |
| Ordered browse, pages, continuation | `WHDF_SearchRow`, page generation checks | one-row pages, stale/fabricated state, all-page comparison | Pass |
| Normalisation and significant punctuation | one matcher and KMP Contains table | hard-coded Lotus/IK/punctuation/case-only fixtures | Pass |
| Alias and prefix-exception coverage | resident alias/raw exception merge | synthetic cross-prefix alias and full Games prefix sweep | Pass |
| Accelerated equals exhaustive | `WHDF_SEARCH_AUTO` and `WHDF_SEARCH_EXHAUSTIVE` | 22,243 raw prefixes and all independent expected examples | Pass |
| Correct incremental narrowing | complete candidate-only append filter | fresh-vs-incremental typing and backspace/mode/Exact invalidation | Pass |
| Zero query I/O/allocation | preallocated session, resident access only | file removed after open; 10,000 searches with debug snapshot and persistent allocator failure | Pass |
| Zero budget and optional failure | exhaustive/uncached fallback | C allocation sweep, zero cache and optional-cache miss | Pass |
| Reader-only CLI | `src/cli/catalogue_search.c` | link set and syntax/escape/limit process checks | Pass |
| Original-68000 build | portable C/vbcc Make targets | release/profile/debug HUNK cross-build | Pass |
| Original-speed native performance | `search_bench` | 7 MHz A500+ Games plus all four smaller packs | Pass |
| Native minimum machine | isolated Amiga test path | 10 MB A500+ available; 2 MB memory configuration unavailable | Unverified |

The A500+ release benchmark is an original-speed 68000 performance result, not
a 2 MB memory-qualification result.

## Format-v2 resident search

Stage 5C provides the opt-in `include/search_v2.h` API and
`catalogue_search_v2` CLI. They use the same `WHDF_SearchMode`,
`WHDF_SearchOptions`, continuation and title-row types as v1 but borrow a
`WHDF_CatalogueV2`. A v2 session is closed before its catalogue.

The v2 AUTO path uses the prepared prefix byte ranges and section-10 sparse
exceptions already resident in the validated v2 image. Prefix byte offsets
are converted to title ordinals with checked binary searches; raw and alias
exception candidates are merged in directory order and verified against actual
normalised bytes.

For fresh Contains and uncached page recovery, AUTO walks validated title
records in ordinal order. The reader checks for ignored raw separators while
checking for NUL at open. If any exist, raw matching uses streaming KMP
throughout the pack. Otherwise one and two significant bytes use direct
comparison and three through 32 use ASCII-folded Horspool. Longer queries,
raw records over 1,024 bytes and alternate spellings use KMP. A distinct
alias is checked only after a raw miss. KMP carries its state across
1,024-byte cancellation boundaries within each spelling.

The full-view exhaustive oracle remains selectable. See the
[5E.1A–C measurements](CATALOGUE_V2_STAGE5E1ABC.md) for trial builds.

### V2 AUTO edits and forward pages

The CLI submits complete commands. Each accepted query returns an exact
total and invalidates old continuations. Reissuing the same normalised query
in the same mode reuses the count and any stored rows. A zero-hit result is
complete even without storage. A longer Starts-with or Contains spelling
cannot create its first hit. Exact extensions always search again.

A second significant Starts-with byte selects a fresh two-byte group.
Longer prefixes can filter complete results. Contains prefers a fresh scan
when the previous total exceeds one eighth of the pack. Otherwise a complete
set can narrow by checking validated title records directly. An incomplete
page can never narrow. Raw and alias spellings are checked independently.

PAGE and PACKED save complete results backwards from the end of the existing
array when enough slots remain to restore them at the front. A saved key is
a prefix of the current normalised query within the same session and mode.
Backspace or branching discards incompatible saved keys. An exact saved key
restores the list. A longer key filters the nearest saved ancestor. Without
a suitable ancestor the engine searches afresh. Bitmap storage uses all its
bits for the current result and holds no history.

A successful page remembers one result position and the following title
ordinal. A compatible next page resumes there. Starts-with and Exact merge
the bounded raw range and sparse exception stream above that ordinal. A
copied or restarted token can always replay from the beginning. Cancellation
does not advance the token or publish a partial page hint. These optimisations
add no query allocations or I/O. See [5E.1D](CATALOGUE_V2_STAGE5E1D.md).

Query and page operations retain the v1 allocation/I/O/cancellation and
continuation contracts. Genuine alternate spellings are kind-3 literal
displays. Blank browse, ASCII folding, ignored separators, high bytes,
pagination and invalid syntax are identical. The reader-only executable links
no parser, writer, XML, CSV, network or GUI modules.

Commands:

```bat
make TARGET=host search-v2-test
make TARGET=host search-compare-benchmark
make TARGET=amiga amiga-search-v2
make TARGET=amiga amiga-search-compare-benchmark
python tools/search_v2_verify.py --help
python tools/summarize_search_benchmark.py --help
```

The host verifier compares v1 exhaustive, v1 AUTO, v2 exhaustive, v2 AUTO and
the independent decoder across all five packs. It reports the first mismatch
with exact query bytes. The paired native benchmark records direct READY,
first-result, raw-read, open, prepare, per-query, page, display, browse, close,
resident/post-close memory and raw EClock ticks.

See [CATALOGUE_V2_STAGE5C.md](CATALOGUE_V2_STAGE5C.md) for the Stage 5C
contract/results and [CATALOGUE_V2_STAGE5B1.md](CATALOGUE_V2_STAGE5B1.md)
for A600 timing and diagnosis.

## Stage 5D resident client

Build with `make TARGET=host browse-test` or `make TARGET=amiga browse-test`.
The existing one-shot commands are unchanged. Start a client from the directory
containing the executable, using the appropriate path to the pack.

```text
catalogue_browse Games.v1.cat
catalogue_browse --v2 --cache-policy page --cache 80 Games.v2.cat
catalogue_browse --v2 Games.v2.cat < tests/fixtures/catalogue_browse_replay.txt
```

The first page is a blank browse. Use `--page-size 1..20` (default 20).
Each input line is one command. For example, enter these lines in order.

```text
query Lotus
mode contains
mode exact
inspect 1
clear
next
restart
pack Demos
pack Games
quit
```

Queries are literal bytes. The first space separates the command, so any
additional spaces are part of the query. Use `mode starts` to return to
Starts-with. Clear preserves the mode. Restart returns to the first page.
Inspect takes a one-based row on the displayed page. ROW and VAR records
include zero-based catalogue indices. Short pack names replace the current
pack name in its filename. Explicit paths also work. Keep the same format
throughout a session. An open failure during a switch leaves no pack loaded.
Use pack again or quit. Errors in individual commands are reported on stdout.
EOF and quit exit with 0, Ctrl-C normally exits with 10, fatal input/open
errors with 20 and detected output failures with 20 or 22.

V1 is the default. Both backends start with zero optional result bytes.
In v2 `--cache` sets the ceiling and `--cache-policy` accepts auto (default),
disabled, page, packed or bitmap. Choose page explicitly for a bounded
window of up to 20 indices even when the whole pack could fit in a bitmap.
Packed requires two bytes per title and at most 65,536 titles. If packed
or bitmap cannot fit, try a page within budget. Optional allocation failure
disables result storage. An incomplete window cannot narrow a query.
The public whdf_search_v2_open_policy takes the ceiling from its policy,
overriding options.cache_budget. Call whdf_search_v2_storage_info to inspect
the selected strategy, capacity, payload and fallback. Use a fresh private
path for `--timing-file`. See [Stage 5D](CATALOGUE_V2_STAGE5D.md).

## Optional resident Contains indexes

V2 AUTO accepts a separate index ceiling. For example, on Games try

    catalogue_browse --v2 --cache-policy page --cache 80 --index chars --index-budget 16384 Games.v2.cat

Use both switches together. Without them the browser skips preparation.
The additional allocation lasts until close or a pack switch. Opening a
new pack prepares its own index or loads its companion. Preparation blocks READY and can take
seconds. The timing file records index_prepare and an index record with
requested and selected enum values, ceiling, allocated bytes and fallback.
A fallback leaves the result cache intact and uses normal search.

| Switch value | Enum value | What the session stores |
|---|---:|---|
| chars | 1 | One title bitmap per observed folded character |
| pairs | 2 | A list or bitmap per adjacent pair. Single characters use the normal scan |
| text | 3 | Length-prefixed folded spellings, each at most 255 source bytes |
| both | 4 | Character and pair postings with a shared alphabet |
| file | 4 | Load the same combined postings from a verified local WIX2 file |

Call whdf_search_v2_prepare_index after opening an AUTO session and
before its first query. Check the return code and info.selected. Zero
means no index. Inspect info.fallback for unsupported sizes or allocation
failure. Cancellation discards the partial build and allows a retry.
The byte ceiling includes index metadata, directories, alignment and
payload allocated through the project API. Allocator overhead, the
session itself and the result cache are separate. See the
[5E.1E measurements](CATALOGUE_V2_STAGE5E1E.md).

### Precompute on the Windows host

After building and verifying the final v2 catalogue, run these commands
from the checkout. Replace the example path with the active catalogue.

~~~powershell
make index-check build/host/release/catalogue_browse.exe
python tools/install_index.py build/Games.v2.cat
build/host/release/catalogue_browse.exe --v2 --index file --index-budget 81920 build/Games.v2.cat
~~~

The installer appends .wix to the complete filename and replaces that
companion only after an independent check. Supply multiple catalogue
paths to install one companion per pack. Regenerate after replacing a
catalogue or changing search rules. Keep the files together, including
when copying to Amiga storage. Only load trusted local output. The CRC
detects accidental damage and does not authenticate third-party files.

On the Amiga use the same browser arguments. An index costs extra
startup time and RAM compared with scanning. It helps repeated Contains
queries. Omit both index switches for normal scanning. The browser
reports file and runtime combined indexes as kind 4. Check selected,
bytes and fallback in a fresh --timing-file. A missing, stale, corrupt
or over-budget file leaves resident scanning available. The browser
never rebuilds a rejected file automatically.

For API clients call whdf_search_v2_load_index with the full companion
path and separate byte ceiling after AUTO open and before any query.
A cancellation returns WHDF_CAT_CANCELLED. Other optional load failures
return WHDF_CAT_OK with info.selected zero and a reason in info.fallback.
Close the session before its borrowed catalogue. See
[format, verification and measurements](CATALOGUE_V2_STAGE5E1I.md).
