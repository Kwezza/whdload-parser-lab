#!/usr/bin/env python3
"""Stage a paired native benchmark, catalogues and reusable Amiga run script."""

import argparse
from pathlib import Path
import shutil


def main(argv=None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", required=True, type=Path)
    parser.add_argument("--v1", required=True, type=Path)
    parser.add_argument("--v2", required=True, type=Path)
    parser.add_argument("--corpus", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--algorithm", choices=("auto", "exhaustive"),
                        default="auto")
    parser.add_argument("--cache", type=int, default=0)
    parser.add_argument("--read-buffer", type=int, choices=(16384, 32768),
                        default=16384)
    parser.add_argument("--pairs", type=int, default=6)
    args = parser.parse_args(argv)
    if args.pairs < 6 or args.cache < 0:
        parser.error("--pairs must be at least 6 and --cache nonnegative")
    if args.output.exists():
        parser.error(f"output must not already exist: {args.output}")
    for source in (args.executable, args.v1, args.v2, args.corpus):
        if not source.is_file():
            parser.error(f"missing input: {source}")
    names = [source.name for source in (
        args.executable, args.v1, args.v2, args.corpus)]
    if len(set(names)) != len(names):
        parser.error("input basenames must be distinct")
    args.output.mkdir(parents=True)
    try:
        for source in (args.executable, args.v1, args.v2, args.corpus):
            shutil.copy2(source, args.output / source.name)
    except OSError:
        for child in args.output.iterdir():
            child.unlink()
        args.output.rmdir()
        raise
    executable = args.executable.name
    command = (
        f"{executable} --v1 {args.v1.name} --v2 {args.v2.name} "
        f"--corpus {args.corpus.name} --pairs {args.pairs} "
        f"--warmup 1 --iterations 1 --page-size 20 "
        f"--algorithm {args.algorithm} --cache {args.cache} "
        f"--read-buffer {args.read_buffer} "
        f"--output benchmark.jsonl\n"
    )
    (args.output / "run-benchmark").write_text(command, encoding="ascii")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
