"""Stage an LF AmigaDOS campaign in a new PC: directory."""

from pathlib import Path
import shutil
import sys

runs = {"warm": (1, 4, 0), "control": (-1, 4, 0)}
for i in range(6):
    for k in ([1, 2] if i % 2 == 0 else [2, 1]):
        runs[f"p{k}{i}"] = (k, 4, 0)
runs.update(
    chars=(1, 1, 0),
    plain=(1, 0, 0),
    planes=(3, 4, 0),
    dense=(1, 4, 1),
    demand=(0, 4, 0),
)
for i in range(4):
    runs[f"mem{i}"] = (i, 4, 0)
runs["memdense"] = (1, 4, 1)


def stage(root):
    root.mkdir()
    for mode, name in (("release", "pr"), ("profile", "pm")):
        shutil.copyfile(Path("build/amiga") / mode / "preferences", root / name)
    shutil.copyfile(root.parent / "Games.v2.cat", root / "games")
    with (root / "run").open("w", newline="\n") as f:
        print(
            "FailAt 10\nStack 65536\nCD PC:Programming/whdload-catalogue/"
            + root.as_posix(),
            file=f,
        )
        print("Avail >before", file=f)
        for name, args in runs.items():
            print(
                "pm" if name.startswith("mem") else "pr",
                ">" + name,
                "games",
                *args,
                0,
                file=f,
            )
        print("Avail >done", file=f)


if __name__ == "__main__":
    stage(Path(sys.argv[1]))
