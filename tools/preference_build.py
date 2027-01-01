"""Generate a private filtered copy only. Fail closed on changed anchors."""

from pathlib import Path
from preference_reference import profiles
from search_indexes import TERMS

import sys

selector = sys.argv[1:] == ["selector"]
if selector:
    from selector_profiles import profiles
out = Path("build/e1f3" if selector else "build/e1f")
out.mkdir(exist_ok=True)
src = Path("src/catalogue")


def edit(name, target, replacements):
    s = (src / name).read_text()
    for anchor, replacement in replacements:
        if s.count(anchor) != 1:
            raise ValueError(anchor)
        s = s.replace(anchor, replacement)
    (out / target).write_text(s)


edit(
    "search_v2.c",
    "filtered.h",
    [
        ('"contains_index.h"', '"filtered_contains.h"'),
        (
            "unsigned long position = *matched;",
            """unsigned long position = *matched;
    if (!eligible(title_index)) return WHDF_CAT_OK;""",
        ),
        (
            "matched = whdf_catalogue_v2_title_count(search->catalogue);",
            "matched = blank_count();",
        ),
        (
            """for (i = 0; i < available; ++i)
        rows[i].title_index =
            continuation->next_index + (unsigned long)i;""",
            """for (i = 0; i < available; ++i)
        rows[i].title_index = blank_next(continuation->next_index + i);""",
        ),
    ],
)

# Compact postings use dense ranks. Translate before spelling verification.
edit(
    "contains_index.h",
    "filtered_contains.h",
    [
        ("unsigned long ordinal, bytes;", "unsigned long ordinal, original, bytes;"),
        (
            "for (ordinal = 0; ordinal < count; ++ordinal)",
            "for (original = 0; original < count; ++original)",
        ),
        ("if (!(ordinal & 63UL)", "if (!(original & 63UL)"),
        (
            "row += (13UL + raw + payload) & ~1UL;",
            """row += (13UL + raw + payload) & ~1UL;
        ordinal = original;
        if (mapping) {
            if (!eligible(original)) continue;
            ordinal = dense++;
        }""",
        ),
        (
            "unsigned long ordinal, original, bytes;",
            "unsigned long ordinal, original, bytes, dense = 0;",
        ),
        (
            "idx->stride = (count + 7) / 8;",
            "idx->stride = ((mapping ? members : count) + 7) / 8;",
        ),
        (
            "unsigned long limit = count, i, bytes;",
            "unsigned long limit = mapping ? members : count, i, bytes;",
        ),
        ("if (exact && store) {", "if (direct_index() && exact && store) {"),
        (
            "if (exact && store && s->candidate_count",
            "if (direct_index() && exact && store && s->candidate_count",
        ),
        (
            "if (!store && skip && skip == s->resume_rank && !text)",
            "if (!mapping && !store && skip && skip == s->resume_rank && !text)",
        ),
        ("if (list && exact)", "if (!filtering && list && exact)"),
        (
            "(!store && skip && skip == s->resume_rank &&",
            "(!mapping && !store && skip && skip == s->resume_rank &&",
        ),
        (
            "if (plain) {",
            """if (mapping) ordinal = mapping[ordinal];
            if (plain) {""",
        ),
        (
            "mask = maps[0][i >> 3];",
            """mask = maps[0][i >> 3];
                    if (bitmap && !mapping) mask &= bitmap[i >> 3];
                    if (exact && store && bitmap && !mapping &&
                        s->candidate_count == s->candidate_capacity) {
                        *matched += population[mask];
                        i += 7;
                        continue;
                    }""",
        ),
    ],
)

terms = TERMS + ["ISHAR3", "AMBERMOON", "SOCCERKID", "ACEBALL", "1869"]
with (out / "inputs.h").open("w") as f:
    if selector:
        from selector_profiles import main

        # Only single-predicate neighbours may share the five-map fast path.
        for name, delta in dict(
            main={},
            english=dict(languages="En"),
            priority=dict(order="CLVMER"),
            low=dict(mode=1),
            pal=dict(pal=1),
            ecs=dict(level=2),
            uncapped=dict(ceiling=0),
        ).items():
            if profiles[name] != main._replace(**delta):
                raise ValueError(f"Update selector map predicate for {name}")
            print(f"#define LANE_{name.upper()} {list(profiles).index(name)}", file=f)
    print("static Profile cases[] = {", file=f)
    for p in profiles.values():
        if selector:
            assert sorted(p.order) == sorted("LVCMER")
            tokens = p.languages.split(",")
            assert "Any" not in tokens[:-1]
            codes = {"Fr": "F", "De": "D", "En": "E", "Any": "*"}
            lang = "".join(codes[t] for t in tokens)
            print(
                '{%d,%dUL,%dUL,%dUL,%dUL,"%s","%s",%d,%d,%d,%d,%d,%d,%d},'
                % p._replace(languages=lang),
                file=f,
            )
            continue
        print('{%d,%dUL,%dUL,"%s",%dUL,%d,%d,%d},' % p, file=f)
    print("};\nstatic const char *terms[] = {", file=f)
    for t in terms:
        print('"' + t + '",', file=f)
    print("NULL};", file=f)
