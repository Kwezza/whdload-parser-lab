"""Generate and atomically install a verified local v2 Contains companion."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

from catalogue_v2_verify import decode_image, normalise

CHECK = Path(__file__).resolve().parents[1] / "build/host/release/index_check.exe"


def encode(image, label):
    """Index final title ordinals, never archive order or profile choices."""
    decoded = decode_image(image, label)
    titles = decoded["titles"]
    count = len(titles)
    if not 0 < count <= 65535:
        raise ValueError("unsupported title count")
    codes = bytearray(256)
    alphabet = 0
    postings = {}
    for ordinal, title in enumerate(titles):
        for spelling in (title["raw"], title["display"]):
            previous = 0
            for byte in normalise(spelling):
                if not codes[byte]:
                    alphabet += 1
                    codes[byte] = alphabet
                key = codes[byte]
                postings.setdefault((0, key), set()).add(ordinal)
                if previous:
                    postings.setdefault((previous, key), set()).add(ordinal)
                previous = key
    if not alphabet:
        raise ValueError("empty search alphabet")
    directory = bytearray()
    data = bytearray()
    stride = (count + 7) // 8
    for first in range(alphabet + 1):
        for second in range(1, alphabet + 1):
            rows = postings.get((first, second), ())
            offset = len(data) if not first else len(data) // 2
            if not rows:
                offset = 0
            if offset > 65535:
                raise ValueError("posting offset exceeds WIX2 range")
            directory.extend(struct.pack(">HHH", len(rows), offset, 0))
            if not first or len(rows) * 2 >= stride:
                bitmap = bytearray(stride)
                for row in rows:
                    bitmap[row // 8] |= 1 << (row % 8)
                data.extend(bitmap)
            else:
                for row in sorted(rows):
                    data.extend(struct.pack(">H", row))
            if (first or second == alphabet) and len(data) % 2:
                data.append(0)
    section = decoded["sections"]["titles"]
    start = section["offset"]
    header = struct.pack(">4s5I", b"WIX\x02", decoded["header"]["search_rules_version"],
                         int(decoded["header"]["crc32"], 16), count, len(data),
                         zlib.crc32(image[start:start + section["length"]]))
    body = codes + directory + data
    return header + struct.pack(">I", zlib.crc32(body, zlib.crc32(header))) + body


def install(path, checker=CHECK):
    """Never publish partial or unverified data. Stage on the same volume."""
    image = path.read_bytes()
    payload = encode(image, str(path))
    target = path.with_name(path.name + ".wix")
    stream = tempfile.NamedTemporaryFile(dir=path.parent, delete=False)
    staged = Path(stream.name)
    try:
        with stream:
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        subprocess.run([checker, path, staged], check=True, capture_output=True)
        if path.read_bytes() != image or staged.read_bytes() != payload:
            raise ValueError("input changed during installation")
        os.replace(staged, target)
    finally:
        staged.unlink(missing_ok=True)
    return target, len(payload)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalogue", type=Path, nargs="+")
    args = parser.parse_args()
    try:
        for catalogue in args.catalogue:
            print(*install(catalogue))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Index installation failed: {error}\n")
