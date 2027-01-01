"""Summarise verified WinUAE launches. Times in milliseconds unless marked."""

import json
from pathlib import Path
from statistics import median, quantiles
import sys


def report(root):
    data = json.loads((root / "results.json").read_text())
    pairs = "p30" in data
    if pairs:
        for method in ((3, 5) if "p50" in data else (2, 3)):
            trials = [data[f"p{method}{i}"] for i in range(6)]
            print({2: "eager", 3: "lazy", 5: "maps + lazy"}[method])
            keys = ["open", "filter", "prepare", "ready", "fresh"]
            keys += [f"switch{i}.profile" for i in range(16 if "p50" in data else 6)]
            for i in (0, 21, 22, 23, 30, 31):
                keys.extend(
                    f"q{i}.{k}"
                    for k in ("count", "page", "winners", "flush", "inspect")
                )
            for key in keys:
                describe(key, [r[key] for r in trials])
            describe(
                "fresh counts", [r[f"q{i}.count"] for r in trials for i in range(16)]
            )
            describe(
                "flush only",
                [
                    r["q0.flush"]
                    - sum(r["q0." + k] for k in ("count", "page", "winners"))
                    for r in trials
                ],
            )
    for name, r in data.items():
        if name.startswith(("p", "warm")):
            continue
        if name.startswith("mem"):
            print(name, *(r[k] for k in ("live", "alloc", "largest", "finalpeak")))
            continue
        print(
            name,
            "filter ready first repeat",
            *(round(r[k], 2) for k in ("filter", "ready", "q0.winners", "q31.winners")),
        )
        describe("fresh counts", [r[f"q{i}.count"] for i in range(16)])
        print("changes", *(round(v, 2) for k, v in r.items() if k.endswith(".profile")))


def describe(label, values):
    q1, _, q3 = quantiles(values, n=4, method="inclusive")
    margin = 1.5 * (q3 - q1)
    outliers = [
        (i, round(x, 3))
        for i, x in enumerate(values)
        if not q1 - margin <= x <= q3 + margin
    ]
    print(
        label, len(values), *(round(f(values), 3) for f in (median, min, max)), outliers
    )


if __name__ == "__main__":
    report(Path(sys.argv[1]))
