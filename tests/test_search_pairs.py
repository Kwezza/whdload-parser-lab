"""Clock rollover, schedule and integrity checks for the Games trial."""
import unittest

from tools.search_pairs import counts


class PairsTest(unittest.TestCase):
    def setUp(self):
        self.lines = ["frequency 1000"]
        for term, total, a, b in (("LOTUS", 3, 0, 2), ("LO", 144, 2, 5),
                                  ("LOT", 10, 2, 4)):
            for i in range(7):
                for trial in ((b, a) if i % 2 else (a, b)):
                    end = 1000 if not i else 3
                    self.lines.append(
                        f"{term} {i} {trial} 4294967294 {end} {total}")
        self.lines.append("PASS")

    def test_wrap_and_warmup(self):
        data = counts(self.lines)
        self.assertEqual(len(data), 6)
        for samples in data.values():
            self.assertEqual(samples, [5.0] * 6)

    def test_misordered_or_truncated(self):
        for lines in (self.lines[:-1], self.lines[:3] + self.lines[4:],
                      self.lines[:3] + self.lines[3:5][::-1] + self.lines[5:]):
            with self.assertRaises(ValueError):
                counts(lines)

    def test_wrong_count_and_bad_clock(self):
        for index, value in ((0, "frequency 0"), (1, "LOTUS 0 0 0 1 4"),
                             (1, "LOTUS 0 0 -1 1 3")):
            rows = self.lines.copy()
            rows[index] = value
            with self.assertRaises(ValueError):
                counts(rows)
