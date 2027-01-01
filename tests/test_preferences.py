"""Synthetic, fully confirmed cases separate from catalogue measurements."""

import unittest
from tools.preference_reference import evaluate, select, main


def release(id, **changes):
    r = dict(
        id=id,
        chipset=2,
        mask=32,
        chip=1024,
        fast=1024,
        total=2048,
        cpu=68000,
        video=1,
        edition=0,
        uncertain=False,
        version="v1.9",
        size=20,
        name="alpha",
    )
    return dict(r, **changes)


class Rules(unittest.TestCase):
    def test_priority(self):
        french = release(1)
        german = release(2, chipset=3, mask=64)
        for p, expected in [(main, 2), (main._replace(reverse=1), 1)]:
            for group in [[french, german], [german, french]]:
                self.assertEqual(select([group], p), {0: expected})
                self.assertEqual(select([group], p._replace(chipset=2)), {0: 1})
                self.assertEqual(
                    select([group], p._replace(languages="F", chip=512)), {}
                )
            for field, value in dict(
                total=8192, chip=2049, fast=2049, cpu=68040, uncertain=True
            ).items():
                self.assertEqual(
                    select([[french, dict(german, **{field: value})]], p), {0: 1}
                )
        self.assertEqual(
            select([[dict(french, total=8192), german]], main._replace(languages="F")),
            {},
        )

    def test_ties(self):
        a = release(5)
        for b in [
            release(4),
            release(4, name="aa"),
            release(4, size=19),
            release(4, version="v1.10"),
            release(4, version="v1.9.1"),
            release(4, version="v1.9.0"),
        ]:
            self.assertEqual(select([[b, a], [a, b]], main), {0: 4, 1: 4})
        for changes in [dict(edition=1), dict(video=2), dict(video=0)]:
            self.assertEqual(select([[a, release(1, **changes)]], main), {0: 5})

    def test_masks(self):
        self.assertEqual(
            select([[release(1, mask=0), release(2, mask=104)]], main), {0: 2}
        )
        self.assertEqual(evaluate(release(1, mask=1024), main)[0], ["language"])
        self.assertEqual(
            select([[release(1, mask=1024)]], main._replace(languages="FDE*")), {0: 1}
        )
        self.assertEqual(select([[release(1, video=2)]], main._replace(pal=1)), {})
        self.assertEqual(
            select([[release(1, uncertain=True)]], main._replace(strict=1)), {}
        )
