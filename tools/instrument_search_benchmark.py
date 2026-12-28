#!/usr/bin/env python3
"""Instrument a disposable search.c with phase boundary callbacks."""
from __future__ import annotations

from pathlib import Path
import sys


CALLBACK = "extern void whdf_benchmark_phase(unsigned long);"


def replace_once(text: str, old: str, new: str) -> str:
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"expected one benchmark anchor, found {count}: {old!r}")
    return text.replace(old, new, 1)


def instrument(source: Path, destination: Path) -> None:
    text = source.read_text(encoding="utf-8")
    text = CALLBACK + "\n" + text
    text = replace_once(
        text,
        "    if (search->accelerated) {\n"
        "        code = prepare_exceptions(search);",
        "    if (search->accelerated) {\n"
        "        whdf_benchmark_phase(0);\n"
        "        code = prepare_exceptions(search);",
    )
    text = replace_once(
        text,
        "        code = prepare_alias_exceptions(search);",
        "        whdf_benchmark_phase(1);\n"
        "        code = prepare_alias_exceptions(search);",
    )
    text = replace_once(
        text,
        "    title_count = whdf_catalogue_title_count(catalogue);",
        "    whdf_benchmark_phase(2);\n"
        "    title_count = whdf_catalogue_title_count(catalogue);",
    )
    text = replace_once(
        text,
        "    search->generation = 1;\n"
        "    *out = search;",
        "    whdf_benchmark_phase(3);\n"
        "    search->generation = 1;\n"
        "    *out = search;",
    )
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(text, encoding="utf-8")


def main() -> int:
    if len(sys.argv) != 3:
        print(
            "usage: instrument_search_benchmark.py source.c destination.c",
            file=sys.stderr,
        )
        return 20
    instrument(Path(sys.argv[1]), Path(sys.argv[2]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
