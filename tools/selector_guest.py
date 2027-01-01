"""Stage an LF AmigaDOS campaign in a new PC: directory."""

from pathlib import Path
import shutil
import sys

runs = {"warm": (3, 4, 0), "control": (-1, 4, 0)}
for i in range(6):
    for k in ([3, 2] if i % 2 == 0 else [2, 3]):
        runs[f"p{k}{i}"] = (k, 4, 0)
runs["bitmap"] = (1, 4, 0)
runs["demand"] = (0, 4, 0)
for i in range(4):
    runs[f"mem{i}"] = (i, 4, 0)


# Exploratory, unpaired cost of deriving four additional maps in one pass.
probe_runs = dict(
    warm=(4, 4, 0),
    maps=(4, 4, 0),
    bitmap=(1, 4, 0),
    lazy=(3, 4, 0),
    eager=(2, 4, 0),
    mem4=(4, 4, 0),
)


# The explicit byte ceiling requests the full switch sequence for lazy.
combined_runs = {"warm": (5, 4, 0)}
for i in range(6):
    for k in ((3, 5) if i % 2 == 0 else (5, 3)):
        combined_runs[f"p{k}{i}"] = (k, 4, 0)
for k in (3, 5):
    combined_runs[f"mem{k}"] = (k, 4, 0)


retry_runs = {"mem3": (3, 4, 0), "mem5": (5, 4, 0)}


def stage(root, campaign=runs):
    root.mkdir()
    binaries = (("release", "pr"), ("profile", "pm"))
    options = (8192,) if campaign is combined_runs else ()
    if campaign is retry_runs:
        binaries = (("debug", "pm"),)
        options = ("retry",)
    for mode, name in binaries:
        shutil.copyfile(Path("build/amiga") / mode / "selector", root / name)
    shutil.copyfile(root.parent / "Games.v2.cat", root / "games")
    with (root / "run").open("w", newline="\n") as f:
        print(
            "FailAt 10\nStack 65536\nCD PC:Programming/whdload-catalogue/"
            + root.as_posix(),
            file=f,
        )
        print("Avail >before", file=f)
        for name, args in campaign.items():
            print(
                "pm" if name.startswith("mem") else "pr",
                ">" + name,
                "games",
                *args,
                0,
                *options,
                file=f,
            )
        print("Avail >done", file=f)


if __name__ == "__main__":
    campaign = probe_runs if "--probe" in sys.argv else runs
    if "--combined" in sys.argv:
        campaign = combined_runs
    stage(Path(sys.argv[1]), retry_runs if "--retry" in sys.argv else campaign)
