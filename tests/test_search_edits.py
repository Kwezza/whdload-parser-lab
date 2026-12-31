"""Check timing alignment, stage isolation and rejected edit transcripts."""
import json
from pathlib import Path
import tempfile
import unittest

from tools.search_edits import events, schedule, stage


class EditReporting(unittest.TestCase):
    def test_order_and_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "run"
            with self.assertRaises(ValueError):
                stage(path, "PC:bad\nquit")
            stage(path, "PC:run")
            with self.assertRaises(FileExistsError):
                stage(path, "PC:run")
            self.assertNotIn(b"\r", (path / "runpaired").read_bytes())
            self.assertEqual([item[0] for item in schedule()],
                             ["before", "client", "client", "before"] * 3 +
                             ["before", "client"])

    def test_pair_events(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "osample").write_bytes(b"rows")
            records = [
                dict(type="header", stack_lower=100, stack_upper=65636,
                     page_size=20, frequency=1000, format="v2"),
                dict(type="storage", requested=1, selected=1, fallback=1,
                     payload=0, ceiling=0),
            ]
            names = ("ready", "page_indices", "query", "page_indices",
                     "edit_to_flush", "page_indices", "close")
            for i, name in enumerate(names, 1):
                records.append(dict(type="operation", sequence=i, name=name,
                                    ticks_hi=int(i == 3), ticks_lo=i,
                                    operations=1, frequency=1000))

            def read():
                (root / "tsample").write_text("\n".join(map(json.dumps, records)))
                return events(root, "sample", 0, ("query L", "next", "quit"), b"rows")

            values = read()
            self.assertEqual(values["01 query L count"], 2**32 + 3)
            self.assertEqual(values["02 next indices"], 6)
            records[1]["fallback"] = 4
            with self.assertRaises(ValueError):
                read()
            records[1]["fallback"] = 1
            records.pop()
            with self.assertRaises(ValueError):
                read()
