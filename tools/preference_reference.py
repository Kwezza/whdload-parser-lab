"""Independent 5E.1F inventory and single-lane selection oracle."""

import json
import re
import sys
from collections import Counter
from pathlib import Path
from typing import NamedTuple

if __package__:
    from .catalogue_v2_verify import decode_image, u16, u32
else:
    from catalogue_v2_verify import decode_image, u16, u32


class Profile(NamedTuple):
    chipset: int = 3
    chip: int = 2048
    fast: int = 2048
    languages: str = "FDE"
    cpu: int = 68020
    reverse: int = 0
    strict: int = 0
    pal: int = 0


main = Profile()
profiles = dict(
    main=main,
    language=main._replace(languages="E"),
    priority=main._replace(reverse=1),
    ecs=main._replace(chipset=2),
    split=main._replace(chip=512, fast=3584),
    pal=main._replace(pal=1),
    strict=main._replace(strict=1),
    any=main._replace(languages="FDE*"),
    A500=Profile(1, 512, 512, "E", 68000),
    Plus=Profile(2, 2048, 0, "E", 68000),
    BigPlus=Profile(2, 2048, 2048, "FDE", 68000),
    A600=Profile(2, 2048, 6144, "DE", 68000),
    A1200=Profile(3, 2048, 0, "E"),
    Big1200=Profile(3, 2048, 6144),
    control=Profile(99, 2**32 - 1, 2**32 - 1, "*", 99999),
    off=main._replace(chipset=99),
)
bits = dict(F=32, D=64, E=8, **{"*": 65535})


def inventory(path):
    d = decode_image(path.read_bytes(), path.name, True)
    extensions = {e["offset"]: e["payload"] for e in d["extensions"]["rows"]}
    versions = d["dictionaries"]["versions"]
    groups = [[] for _ in d["titles"]]
    for v, a in zip(d["variants"], d["archives"]):
        i = a["title_index"]
        t = d["titles"][i]
        vi = v["version_index"]
        r = dict(
            title=t["display"].decode("latin1"),
            ordinal=i,
            name=a["name"].decode("latin1"),
            size=a["size"],
            id=v["index"],
            version="" if vi == 65535 else versions[vi]["text"].decode("latin1"),
            mask=v["language_mask"],
            chipset=0,
            cpu=0,
            video=0,
            edition=0,
            chip=0,
            fast=0,
            total=0,
            evidence=[],
        )
        p = extensions.get(v["extension_offset"], b"")
        for j in range(6, len(p), 13):
            field, ref, pool, number = p[j], u16(p, j + 1), u16(p, j + 3), u32(p, j + 5)
            definition = d["definitions"][ref - 1] if ref else {}
            value = definition.get("id", 0)
            strength, conflict = p[j + 9 : j + 11]
            r["evidence"].append(
                [
                    field,
                    value,
                    pool,
                    number,
                    strength,
                    conflict,
                    definition.get("description", b"").decode("latin1"),
                ]
            )
            if conflict:
                continue
            if field == 21:
                r["edition"] = 1
            if field == 9:
                r["video"] = value
            if strength != 2:
                continue
            if field == 1:
                r["chipset"] = max(value, r["chipset"])
            if field == 7:
                r["cpu"] = max(number, r["cpu"])
            if field == 8 and pool < 3:
                key = ("total", "chip", "fast")[pool]
                r[key] = max(number, r[key])
        r["total"] = max(r["total"], r["chip"] + r["fast"])
        r["uncertain"] = not all(
            r[k] for k in ("chipset", "cpu", "chip", "fast", "video")
        )
        groups[i].append(r)
    return d, groups


def evaluate(r, p):
    lang = next(
        (i for i, token in enumerate(p.languages) if bits[token] & (r["mask"] or 8)), 9
    )
    failures = [k for k in ("chipset", "cpu", "chip", "fast") if r[k] > getattr(p, k)]
    if r["total"] > p.chip + p.fast:
        failures.append("total")
    if p.pal and r["video"] == 2:
        failures.append("NTSC")
    if lang == 9:
        failures.append("language")
    if p.strict and r["uncertain"]:
        failures.append("uncertain")
    chip = {3: 0, 2: 1}.get(r["chipset"], 2)
    ranks = (lang, chip) if p.reverse else (chip, lang)
    version = [int(x) for x in re.findall("[0-9]+", r["version"])]
    while version and not version[-1]:
        version.pop()
    key = (
        r["uncertain"],
        *ranks,
        int(r["video"] != 1),
        r["edition"],
        tuple(-x for x in version) + (1,),
        r["size"],
        r["name"],
        r["id"],
    )
    return failures, key


def select(groups, p, log=None):
    winners = {}
    for i, group in enumerate(groups):
        choices = []
        for r in group:
            errors, key = evaluate(r, p)
            if log is not None:
                log.append(
                    dict(
                        id=r["id"],
                        rejected=errors,
                        rank=key,
                        assumed_english=not r["mask"],
                    )
                )
            if not errors:
                choices.append(key)
        if choices:
            winners[i] = min(choices)[-1]
    return winners


def report(path):
    d, groups = inventory(path)
    rows = sum(groups, [])
    print(path.name, len(groups), len(rows), sum(len(g) > 1 for g in groups))
    print(
        {
            k: Counter(r[k] for r in rows)
            for k in ("chipset", "cpu", "chip", "fast", "total", "video", "uncertain")
        }
    )
    baseline = select(groups, main)
    with path.with_suffix(".jsonl").open("w") as f:
        for r in rows:
            print(json.dumps(r), file=f)
        for name, p in profiles.items():
            log = []
            w = select(groups, p, log)
            assert w == select([g[::-1] for g in groups], p)
            print(json.dumps(dict(profile=name, winners=w, explanations=log)), file=f)
            changed = [i for i in baseline.keys() & w.keys() if baseline[i] != w[i]]
            print(
                name,
                len(w),
                sum(not x["rejected"] for x in log),
                len(baseline.keys() ^ w.keys()),
                len(changed),
                sum(not rows[j]["mask"] for j in w.values()),
                [rows[w[i]]["name"] for i in sorted(changed)[:1]],
            )
    for name, test in dict(
        trio=lambda g: {32, 64, 8} <= {r["mask"] for r in g},
        assumed=lambda g: {32, 64, 0} <= {r["mask"] for r in g},
        multi=lambda g: any(r["mask"].bit_count() > 1 for r in g),
        chipset=lambda g: len({r["chipset"] for r in g}) > 1,
        video=lambda g: len({r["video"] for r in g}) > 1,
        ram=lambda g: len({r["total"] for r in g}) > 1,
        tie=lambda g: len({r["version"] for r in g}) < len(g),
        excluded=lambda g: g[0]["ordinal"] not in baseline,
    ).items():
        matches = [g for g in groups if test(g)]
        print(
            name,
            len(matches),
            [(r["name"], r["mask"]) for r in next(iter(matches), [])],
        )


if __name__ == "__main__":
    for filename in sys.argv[1:]:
        report(Path(filename))
