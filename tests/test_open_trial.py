from pathlib import Path
from tempfile import TemporaryDirectory
from tools.open_trial import samples
import unittest


class OpenTrialTest(unittest.TestCase):
    """Nested spans cover shared loops, even when the inner span is long."""

    def read_sample(self, archive=19):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "o0"
            path.write_text("".join(
                f"OPEN {i} 1000 100 2904\nIO 88 325072 13\n"
                f"PHASE 99 1 1 1 1 10 1 30 0 20 {archive} 1 1 25 24 29 80 1 0\n"
                for i in range(2)
            ) + "DONE\n")
            return samples(path)

    def test_exclusive_remainders(self):
        for row in self.read_sample():
            self.assertEqual(row["total_gap"], 1)
            self.assertEqual(row["public_gap"], 4)
            self.assertEqual(row["validation_gap"], 2)
            self.assertEqual(row["variants_gap"], 1)

    def test_impossible_child(self):
        with self.assertRaises(ValueError):
            self.read_sample(21)
