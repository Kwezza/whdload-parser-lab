#!/usr/bin/env python3
"""Generate and independently accept all production catalogue v2 images."""
from __future__ import annotations

from pathlib import Path
import argparse
import hashlib
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import catalogue_v2_reference as reference  # noqa: E402
import catalogue_v2_verify as verify  # noqa: E402


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--writer",
        type=Path,
        default=ROOT / "build/host/release/catalogue_build_v2.exe",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=ROOT / "build/catalogue-v2/acceptance",
    )
    parser.add_argument(
        "--manifest",
        type=Path,
        default=ROOT / "tests/fixtures/catalogue_v2_reference.json",
    )
    parser.add_argument(
        "--workspace",
        type=int,
        default=None,
        help="optional writer workspace limit in bytes",
    )
    args = parser.parse_args()
    expected = json.loads(args.manifest.read_text(encoding="utf-8"))
    writer = args.writer.resolve()
    if not writer.is_file():
        raise RuntimeError(f"missing production writer: {writer}")
    output = args.output_dir.resolve()
    output.mkdir(parents=True, exist_ok=True)
    rows = {}
    for run in ("run-1", "run-2"):
        run_dir = output / run
        run_dir.mkdir(parents=True, exist_ok=True)
        for pack, filename in reference.v1.PACK_FILES.items():
            candidate = run_dir / f"{pack}.v2.cat"
            subprocess.run(
                [
                    str(writer), str(ROOT / "assets/defs"), pack,
                    str(ROOT / "assets/dats" / filename), str(candidate),
                    *([str(args.workspace)] if args.workspace is not None else []),
                ],
                cwd=ROOT, check=True,
            )
            decoded = verify.decode_image(
                candidate.read_bytes(), candidate.name, collect_search=True
            )
            row = expected["packs"][pack]
            actual_hash = sha256(candidate)
            if actual_hash != row["sha256"]:
                raise RuntimeError(
                    f"{pack}: {actual_hash} differs from pinned {row['sha256']}"
                )
            if len(candidate.read_bytes()) != row["file_bytes"]:
                raise RuntimeError(f"{pack}: file size differs from manifest")
            if decoded["proof"] != row["proof"]:
                raise RuntimeError(f"{pack}: independent proof counters differ")
            rows.setdefault(pack, {})[run] = {
                "bytes": candidate.stat().st_size,
                "crc32": decoded["header"]["crc32"],
                "sha256": actual_hash,
            }
    for pack, runs in rows.items():
        if runs["run-1"] != runs["run-2"]:
            raise RuntimeError(f"{pack}: non-deterministic production output")
    evidence = {
        "writer": str(writer),
        "workspace": args.workspace,
        "manifest_sha256": sha256(args.manifest),
        "deterministic": True,
        "packs": rows,
    }
    evidence_path = output / "acceptance.json"
    evidence_path.write_text(
        json.dumps(evidence, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    print(json.dumps(evidence, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
