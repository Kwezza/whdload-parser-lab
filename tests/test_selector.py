"""5E.1F.1 policy checks, including synthetic cases without a V2 encoding."""

from itertools import permutations
from pathlib import Path
import unittest

from tools.selector_reference import inventory, evaluate, main, profiles, select


def sample(i, **changes):
    return dict(
        dict(
            id=i,
            name=str(i),
            size=10,
            version="v1",
            minima={},
            uncertain=True,
            languages=[],
            mask=0,
            assumed_english=True,
            assumed_pal=True,
            pal=True,
            platform=None,
            edition=0,
            low=False,
            family=(),
            label=None,
            present=True,
            crc=i,
        ),
        **changes
    )


class Policy(unittest.TestCase):
    def test_pools(self):
        other = profiles["other"]
        for key, value, fits in [
            ("chip", 2049, False),
            ("fast", 1, False),
            ("expansion", 2048, True),
            ("expansion", 2049, False),
            ("other", 2049, False),
            ("total", 4097, False),
            ("cpu", 68040, False),
            ("fast", 0, True),
        ]:
            with self.subTest(key=key, value=value):
                self.assertEqual(
                    bool(select([[sample(0, minima={key: value})]], other)), fits
                )

    def test_override(self):
        a, b = sample(1), sample(2, label=4096)
        key = {0: ("2", 10, True, 2)}
        self.assertEqual(select([[a, b]], main, manual=key), {0: 2})
        with self.assertRaises(KeyError):
            select([[a, b]], profiles["one"], manual=key)
        self.assertEqual(select([[a, b]], profiles["ignore"], manual=key), {0: 2})
        with self.assertRaises(KeyError):
            select(
                [[a, dict(b, minima={"chip": 4096})]], profiles["ignore"], manual=key
            )

    def test_memory_frontier(self):
        numeric = sample(1, label=2048, size=1)
        smaller = sample(2, label=1024, size=5)
        unknown = sample(3, size=3)
        for group in permutations([numeric, smaller, unknown]):
            self.assertEqual(select([group], profiles["low"]), {0: 3})
            self.assertEqual(select([group], profiles["ignore"]), {0: 1})
        # A smaller download can win with either kind of label.
        for p in profiles.values():
            if p.strict or p.platform == 2 or p.languages == "De":
                continue
            self.assertEqual(select([[unknown, smaller]], p), {0: 3})
            self.assertEqual(select([[unknown, dict(smaller, size=1)]], p), {0: 2})

    def test_no_cross_family_elimination(self):
        ordinary = sample(1, version="v1.10", family=("v1.10",))
        low = sample(2, version="v1.9", family=("v1.9",), low=True)
        self.assertEqual(select([[ordinary, low]], profiles["low"]), {0: 1})
        self.assertEqual(
            select(
                [[ordinary, dict(low, version="v1.10", family=ordinary["family"])]],
                profiles["low"],
            ),
            {0: 2},
        )

    def test_tie(self):
        rows = [sample(2, name="tie"), sample(1, name="tie")]
        for order in permutations(rows):
            self.assertEqual(select([order], main), {0: 1})


games = Path("build/e1f1/Games.v2.cat")


@unittest.skipUnless(games.exists(), "requires staged Games pack")
class Games(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.groups = inventory(games)
        cls.rows = sum(cls.groups, [])

    def test_inventory(self):
        self.assertEqual((len(self.groups), len(self.rows)), (2904, 3973))
        tagged = [
            r for r in self.rows if r["low"] or any(e[0] == 8 for e in r["evidence"])
        ]
        numeric = [r for r in tagged if r["label"]]
        for rows, n, t in [(tagged, 149, 87), (numeric, 88, 53)]:
            self.assertEqual((len(rows), len({r["ordinal"] for r in rows})), (n, t))
        rejected = [r for r in self.rows if "label" in evaluate(r, main)[0]]
        self.assertEqual(sorted(r["label"] for r in rejected), [8192, 12288, 15360])
        self.assertEqual(len(set(r["ordinal"] for r in rejected)), 2)
        self.assertTrue(
            all(
                any(not evaluate(r, main)[0] for r in self.groups[i])
                for i in {r["ordinal"] for r in rejected}
            )
        )

    def test_real_families(self):
        def winner(prefix, p):
            g = next(g for g in self.groups if g[0]["name"].startswith(prefix + "_"))
            return self.rows[select([g], profiles[p])[0]]["name"]

        self.assertEqual(winner("Ishar3", "main"), "Ishar3_v1.5_Fr_2664.lha")
        self.assertEqual(winner("Ishar3", "priority"), "Ishar3_v1.5_AGA_2245.lha")
        self.assertEqual(winner("Worms", "cd32"), "Worms_v1.0_CD32_1MB.lha")
        self.assertEqual(winner("Worms", "ordinary"), "Worms_v1.0_1MB_0230.lha")
        self.assertEqual(
            winner("Flashback", "english_low"), "Flashback_v3.5_LowMem_1163.lha"
        )
        self.assertEqual(winner("Flashback", "german"), "Flashback_v3.5_De_0064.lha")
        self.assertEqual(
            winner("Flashback", "low"), "Flashback_v3.5_LowMem_Fr_1736.lha"
        )
        self.assertEqual(
            winner("WormsDirectorsCut", "main"), "WormsDirectorsCut_v1.3_AGA_0605.lha"
        )
        for p in ("main", "low"):
            self.assertEqual(winner("SlamTilt", p), "SlamTilt_v3.6_AGA_1151.lha")
        self.assertIn("Fr_512Kb", winner("TennisCup", "low"))
        self.assertIn("512Kb_0737", winner("TennisCup", "english_low"))
        self.assertIn("_Fr", winner("Ambermoon", "main"))
        self.assertNotIn("NTSC", winner("AfterBurner", "main"))
        soccer = next(r for r in self.rows if "1MbChip_1129" in r["name"])
        self.assertEqual(evaluate(soccer, profiles["split"])[0], ["chip"])
        for token in ("Czech", "English", "German", "French", "Italian", "Polish"):
            pair = [
                r
                for r in self.rows
                if r["name"].startswith("Flashback_")
                and token in (r["languages"] or ["English"])
            ]
            self.assertEqual(len(pair), 2)
            for mode in (1, 2):
                chosen = select([pair], main._replace(mode=mode, languages="Any"))[0]
                self.assertEqual(self.rows[chosen]["low"], mode == 1)
