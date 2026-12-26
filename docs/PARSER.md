# Parser and editable definitions

This stage produces classifications and CSV audit reports. It does not define or
write a binary catalogue, resident reader, search index or variant selector.
Public contracts are in `include/parser.h`, `include/csv.h` and `include/dat.h`.

## Ownership and processing

Definitions own vectors and a shared string arena. Loading is atomic: a failed
candidate is destroyed and no partial set escapes. Arena offsets survive growth.
Keep definitions alive until their parsers and bound audits are destroyed.
A parser owns reusable workspace; its result is borrowed until the next parse
or destruction. Copy anything needed later. Cancellation returns no partial
classification. Every project heap allocation uses the unified memory manager.

The first configured title components are protected. Phrase recognition runs
across enabled fields, longest phrase first, then priority and leftmost position.
Spans always reference original tokens; consuming a phrase never joins remaining
tokens. Equal-rank ambiguity is rejected by the definition compiler and blocked
defensively at runtime. Single-token rules, version/SPS forms and compound
languages follow. Known CPU tags take precedence over SPS numbers. Facts retain
source spans, rule IDs and occurrences; contributor and modification qualifiers
remain linked. Conflicting single-value facts are retained for review and withheld
from the simple value accessor. Ignore rules run last and cannot conceal conflicts.

The exact archive name and raw grouping key are preserved. Display formatting
uses explicit overrides before bounded fallback spacing. Fallback results are
review candidates, not a claim that every title has been manually approved.
Platform corrections preserve both source and resolved values, apply once against
the original platform and infer no CPU, RAM, chipset or media requirement.
The hardware helper checks explicit typed constraints only; it is not ranking.
Versions preserve original spelling and numeric major; full ordering is future work.

## CSV schemas

Headers and field names are strict. Files are UTF-8-compatible ASCII vocabulary;
CSV supports quoted commas, doubled quotes and quoted multiline fields. IDs remain
stable when rows move. Pack scopes use `|`; `*` enables all fields/scopes where
applicable. Canonical IDs and recognition rules are separate.

| File | Columns |
|---|---|
| Packs.csv | ID,Pack,Fields,TitleComponents |
| Chipset.csv, Language.csv, Media.csv | ID,Token,Description |
| Platform.csv | ID,Token,Description,BaseHardware,Arcade |
| Values.csv | Field,ID,Token,Description,Number,Qualifier,Strength |
| Rules.csv | ID,Pack,Priority,Field,Value,Qualifier,Token |
| metadata_overrides.csv | Pack,GroupKey,MatchPlatform,SetPlatform,ArchiveName,Reason,Source |
| ignore_tokens.csv | Pack,Token,Reason |
| name_overrides.csv | RawKey,Replacement |

Strength is `unknown`, `hint` or `required`; RAM quantities use KiB. No default
hardware is inferred. Packs can be added by data (custom ID 6 is tested), up to
32 explicit pack IDs. Use the definition-bound pack lookup for custom packs;
the convenience global lookup names only the initial five.

The loader rejects duplicate IDs/keys, invalid references, overlapping exact
rules at equal priority, overlapping platform corrections and malformed rows.
Errors include source file and line. File/message diagnostics have 192-byte
buffers. Auto dictionary rule IDs derive from field and value ID, not row order.
Missing `ignore_tokens.csv` and a header-only file are equivalent. Other open
failures remain errors; native builds check AmigaDOS's missing-object error
because vbcc does not reliably translate it into host `ENOENT`.

Vocabulary was reviewed from legacy commit `afe20e0`, without restoring its loader
or binary layout. [DEFINITION_MIGRATION.json](DEFINITION_MIGRATION.json) records
all 52 legacy title rows, one duplicate consolidation and vocabulary decisions.
Earok is contributor 12; contributor roles stay linked; Kernal_Version is a
variant. Ambiguous size-only memory aliases remain unknown. Production ignores
are header-only. Only the documented CandyPuzzle and UpScope platform corrections
are active, with reason and source URLs retained as provenance. Their sources are
copied documentation references, not newly verified external research.

## Bounds and cancellation

The current filename limits are 1,024 bytes including terminator, 64 tokens,
128 facts and 128 diagnostics. Definitions allow 2,048 values, 4,096 rules and a
262,144-byte string arena. CSV has a 4,096-byte row and 16 columns. Exceeding
supported classification/definition bounds fails explicitly.

The DAT reader streams a bounded Logiqx subset, using a 4,096-byte tag buffer and
65,536-byte inter-record bound. It decodes XML entities exactly once, validates
numeric Unicode scalars and retains size plus CRC presence/validity separately.
MD5/SHA attributes are ignored. It does not fetch DTDs or implement general XML
validation. FILE streams remain caller-owned. Cancellation is polled during
definition loading, classification, DAT reading and report writing, as well as
between job records. `whdf_job_cancel_requested` lets worker loops query the
existing client cancellation path without re-entering Step.

Audit objects bind a pack and revision. Stable zero-based archive ordinals make
repeat passes idempotent. The CLI allows 65,536 archive ordinals, 2,048 distinct
review keys and a 262,144-byte audit arena; exhaustion fails rather than truncates.
It retains distinct review keys and usage, not every archive or grouping key.
Allocations are preflighted before count updates. Unresolved, ignored, blocked,
empty and conflicting tokens remain distinct report states.

## CLI and verification

```
make parser-test
make parser-audit
build\host\release\parser_audit.exe assets/defs Games "assets/dats/Game(2026-04-17).dat" build/Games --quiet
make verify
```

`parser_audit defs-dir Pack input.dat output-prefix [--quiet] [--cancel-after=N]`
uses the cooperative job lifecycle, validates the input pack header and writes
`.records.csv`, `.unmatched.csv` and `.rules.csv`. Reports include exact source
data, classification/fact links, review occurrence/archive counts and rule usage,
including unused/shadowed/stale corrections. Output is flushed and closed before
success. Cancellation exits 10 and frees owned resources; partial text reports
may remain. These reports have no catalogue activation or recovery semantics.

`make verify` checks T01–T34, malformed CSV/XML, limits, definition errors,
allocation failures, cancellation, custom packs, shuffled rows and all five DATs.
Python's independent XML reader verifies all 5,121 names, sizes and CRCs.
T31 compares the complete parsed classification fingerprint for missing versus
empty ignore files; its catalogue-byte assertion is deferred until that format
exists. T27 checks platform metadata and explicit hardware constraints, not a
finished selector. Appendix A remains unchanged. See [STATUS.md](STATUS.md) for
separate host and native results and the outstanding minimum-machine validation.
