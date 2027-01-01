"""Single-lane fixtures. Chipset levels describe machines, never external IDs."""

from typing import NamedTuple


class Lane(NamedTuple):
    level: int = 3
    chip: int = 2048
    fast: int = 2048
    other: int = 0
    cpu: int = 68020
    languages: str = "Fr,De,En"
    order: str = "LVCMER"  # R is numeric release version
    strict: int = 0
    pal: int = 0
    mode: int = 0
    ceiling: int = 1
    platform: int = 0
    edition: int = 0
    exclude_de: int = 0


main = Lane()
profiles = dict(
    main=main,
    english=main._replace(languages="En"),
    priority=main._replace(order="CLVMER"),
    ecs=main._replace(level=2),
    pal=main._replace(pal=1),
    low=main._replace(mode=1),
    uncapped=main._replace(ceiling=0),
    one=main._replace(chip=1024, fast=0),
    two=main._replace(fast=0),
    expanded=main._replace(fast=8192),
    strict=main._replace(strict=1),
    standard=main._replace(mode=2),
    enhanced=main._replace(mode=3),
    ignore=main._replace(mode=4),
    split=main._replace(chip=512, fast=3584),
    any=main._replace(languages="Fr,De,En,Any"),
    ordinary=main._replace(platform=1, edition=1),
    cd32=main._replace(platform=2, mode=1),
    alternate=main._replace(edition=2),
    exclude=main._replace(exclude_de=1),
    version=main._replace(order="RLVCME"),
    german=main._replace(languages="De"),
    english_low=main._replace(languages="En", mode=1),
    other=main._replace(fast=0, other=2048),
)
