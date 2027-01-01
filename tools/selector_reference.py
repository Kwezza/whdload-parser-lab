"""Independent typed evidence, explanations and family selection for 5E.1F.1."""

import json
from pathlib import Path
import re
import sys

if __package__:
    from . import preference_reference as old
    from .selector_profiles import profiles, main
else:
    import preference_reference as old
    from selector_profiles import profiles, main

levels = {
    "Original Chip Set": 1,
    "Enhanced Chip Set": 2,
    "Advanced Graphics Architecture": 3,
}
flags = dict(
    chipset=1,
    cpu=2,
    chip=4,
    fast=4,
    other=4,
    expansion=4,
    total=4,
    video=8,
    language=16,
    uncertain=32,
    label=64,
    platform=128,
    edition=256,
)


def inventory(path):
    d, groups = old.inventory(path)
    extensions = {e["offset"]: e["payload"] for e in d["extensions"]["rows"]}
    languages = {
        1 << (x["id"] - 1): x["description"].decode("latin1")
        for x in d["definitions"]
        if x["field"] == 0 and 1 <= x["id"] <= 16
    }
    for group in groups:
        for r in group:
            a = d["archives"][r["id"]]
            facts = r["evidence"]
            payload = extensions.get(d["variants"][r["id"]]["extension_offset"], b"")
            # The earlier trace omits occurrence counts. Keep them in the
            # multiset so coalesced repetitions remain distinguishable.
            counts = [old.u16(payload, i + 11) for i in range(6, len(payload), 13)]
            conflicts = {x[0] for x in facts if x[5]}
            clean = [x for x in facts if not x[5]]
            if len({x[1] for x in clean if x[0] == 9}) > 1:
                conflicts.add(9)
            minima = {}
            for field, _, pool, n, strength, _, name in clean:
                if strength != 2:
                    continue
                if field == 8 and pool <= 3:
                    key = ("total", "chip", "fast", "other")[pool]
                elif field == 7:
                    key = "cpu"
                elif field == 1 and name in levels:
                    key, n = "chipset", levels[name]
                else:
                    continue
                minima[key] = max(n, minima.get(key, 0))
            labels = {x[3] for x in clean if x[0] == 8 and x[3]}
            video = next((x[-1] for x in clean if x[0] == 9), None)
            platform = next((x[-1] for x in clean if x[0] == 2), None)
            low = "Designed for low memory systems"
            languages_here = [
                name for bit, name in languages.items() if bit & r["mask"]
            ]
            r.update(
                pack=d["header"]["pack_id"],
                conflicts=sorted(conflicts),
                crc=a["crc"],
                present=a["crc_present"],
                valid=a["crc_valid"],
                minima=minima,
                languages=languages_here,
                platform=platform,
                assumed_english=not r["mask"] and 0 not in conflicts,
                assumed_pal=video is None and 9 not in conflicts,
                pal=video in (None, "PAL", "Synthetic PAL") and 9 not in conflicts,
                label=(
                    next(iter(labels))
                    if len(labels) == 1 and 8 not in conflicts
                    else None
                ),
                low=any(x[0] == 6 and x[-1] == low for x in clean),
                uncertain=bool(
                    conflicts
                    or video not in ("NTSC 60Hz", "PAL", "Synthetic PAL")
                    or not {"cpu", "chipset", "chip", "fast"} <= minima.keys()
                ),
                family=(
                    r["version"],
                    r["mask"],
                    tuple(
                        sorted(
                            (*x, count)
                            for x, count in zip(facts, counts, strict=True)
                            if x[0] not in (8, 23)
                            and not (x[0] == 6 and x[-1] == low)
                        )
                    ),
                ),
            )
    return d, groups


def evaluate(r, p):
    limits = dict(
        chipset=p.level,
        chip=p.chip,
        fast=p.fast,
        other=p.other,
        cpu=p.cpu,
        expansion=p.fast + p.other,
        total=p.chip + p.fast + p.other,
    )
    req = r["minima"]
    errors = [k for k, v in req.items() if v > limits[k]]
    if (
        p.mode != 4
        and p.ceiling
        and (r["label"] or 0) > limits["total"]
        and not req.keys() & {"total", "chip", "fast", "other"}
    ):
        errors.append("label")
    if p.strict and r["uncertain"]:
        errors.append("uncertain")
    if p.pal and not r["pal"]:
        errors.append("video")
    if (p.platform == 1 and r["platform"]) or (
        p.platform == 2 and r["platform"] != "Commodore CD32"
    ):
        errors.append("platform")
    if p.edition == 1 and r["edition"]:
        errors.append("edition")
    options = set(r["languages"])
    if r["assumed_english"]:
        options.add("English")
    if p.exclude_de:
        options.discard("German")
    names = dict(Fr="French", De="German", En="English")
    for lang, token in enumerate(p.languages.split(",")):
        if (token == "Any" and (options or not r["mask"])) or names.get(
            token
        ) in options:
            break
    else:
        errors.append("language")
    numbers = [int(x) for x in re.findall("[0-9]+", r["version"])]
    while numbers and not numbers[-1]:
        numbers.pop()
    ranks = dict(
        L=lang,
        V=int(not r["pal"]),
        C={3: 0, 2: 1}.get(req.get("chipset"), 2),
        E=r["edition"] ^ (p.edition == 2),
        R=tuple(-x for x in numbers) + (1,),
    )
    key = (
        r["uncertain"],
        *(ranks[c] for c in p.order if c != "M"),
        r["size"],
        r["name"],
        not r["present"],
        r["crc"],
    )
    return errors, ranks, key


def select(groups, p, log=None, manual=None):
    """Manual overrides use exact identity within a title of this open pack."""
    winners = {}
    reduced = p.mode == 1 or (p.mode == 0 and not p.fast and p.chip + p.other <= 2048)
    for i, group in enumerate(groups):
        families = {}
        eligible = {}
        for r in group:
            errors, ranks, key = evaluate(r, p)
            if log is not None:
                log.append(
                    dict(
                        id=r["id"],
                        name=r["name"],
                        rejected=errors,
                        ranks=ranks,
                        uncertain=r["uncertain"],
                        fallback=bool(ranks["L"] or ranks["V"] or ranks["C"]),
                        assumed_english=r["assumed_english"],
                        assumed_pal=r["assumed_pal"],
                        review=r["label"] == 15360,
                    )
                )
            if not errors:
                families.setdefault((r["family"], r["uncertain"]), []).append((key, r))
                eligible[(r["name"], r["size"], r["present"], r["crc"])] = r["id"]
        if manual and i in manual:
            winners[i] = eligible[manual[i]]
            continue
        finalists = []
        for choices in families.values():
            if p.mode != 4:
                preferred = [x for x in choices if x[1]["low"] == reduced]
                choices = preferred or choices
                if reduced:
                    minimum = min(
                        (r["label"] for _, r in choices if r["label"]), default=None
                    )
                    choices = [x for x in choices if x[1]["label"] in (None, minimum)]
            finalists.append(min(choices, key=lambda x: x[0]))
        if finalists:
            winners[i] = min(finalists, key=lambda x: x[0])[1]["id"]
    return winners


def report(path):
    _, groups = inventory(path)
    rows = sum(groups, [])
    baseline = old.select(groups, old.main)
    pal = old.select(
        [[dict(r, video=r["video"] or 1) for r in g] for g in groups], old.main
    )
    capped = old.select(
        [[r for r in g if (r["label"] or 0) <= 4096] for g in groups], old.main
    )

    def compare(name, previous, current, stream):
        delta = dict(changed=[], lost=[], gained=[])
        for i in sorted(previous.keys() | current.keys()):
            a, b = previous.get(i), current.get(i)
            if a != b:
                kind = "lost" if b is None else "gained" if a is None else "changed"
                delta[kind].append(
                    [rows[j]["name"] if j is not None else None for j in (a, b)]
                )
        print(
            name,
            len(current),
            sum(rows[j]["video"] == 2 for j in current.values()),
            *(len(v) for v in delta.values())
        )
        print(json.dumps(dict(name=name, **delta)), file=stream)

    with path.with_suffix(".changes.jsonl").open("w") as out, path.with_suffix(
        ".trace.jsonl"
    ).open("w") as trace:
        for r in rows:
            print(json.dumps(r), file=trace)
        compare("historical", baseline, baseline, out)
        compare("pal_only_change", baseline, pal, out)
        compare("label_only_change", baseline, capped, out)
        reference = select(groups, main)
        for name, p in profiles.items():
            log = []
            w = select(groups, p, log)
            assert w == select([g[::-1] for g in groups], p)
            compare(name, baseline if name == "main" else reference, w, out)
            print(
                json.dumps(dict(profile=name, winners=w, explanations=log)), file=trace
            )


if __name__ == "__main__":
    report(Path(sys.argv[1]))
