"""Reject mislabeled index samples and unsafe staging paths."""
import json
from pathlib import Path
import tempfile
import unittest

from tools.search_indexes import sample, stage


class IndexReporting(unittest.TestCase):
    def test_scripts(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "e"
            with self.assertRaises(ValueError):
                stage(root, "PC:run\nquit")
            stage(root, "PC:run")
            with self.assertRaises(FileExistsError):
                stage(root, "PC:run")
            lines = (root / "runrepeat").read_bytes().splitlines()
            self.assertEqual([line.split()[0] for line in lines if b"<repeat" in line],
                             [b"before", b"br", b"br", b"before"])
            self.assertIn(b"--index pairs --index-budget 65536",
                          (root / "runbroad").read_bytes())

    def test_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "otest").write_bytes(b"results")
            index = dict(type="index", requested=4, selected=4, fallback=0,
                         ceiling=81920, bytes=79816)
            rows = [dict(type="header", stack_lower=0, stack_upper=65536,
                         page_size=20, frequency=1000, format="v2"), index,
                    dict(type="storage", requested=2, selected=2, fallback=0,
                         payload=80, ceiling=80)]
            for i, name in enumerate(("index_prepare", "ready", "page_indices", "close"), 1):
                rows.append(dict(type="operation", sequence=i, name=name,
                                 ticks_hi=0, ticks_lo=i, operations=1, frequency=1000))

            def read():
                (root / "ttest").write_text("\n".join(map(json.dumps, rows)))
                return sample(root, "test", "both", ["quit"], b"results")

            self.assertEqual(read()["open"], 2)
            index["bytes"] = 81921
            with self.assertRaises(ValueError):
                read()
            index.update(bytes=0, selected=0, fallback=1)
            with self.assertRaises(ValueError):
                read()
