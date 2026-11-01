"""Compare hand and arm world-space transforms between two Player clips."""

import argparse
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import make_player_run_hybrid
from retarget_dual_sword_arms import build_worlds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bones = import_mixamo.read_skeleton(args.skeleton)
    base, _ = make_player_run_hybrid.read_clip(args.base)
    candidate, _ = make_player_run_hybrid.read_clip(args.candidate)
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    count = len(next(iter(base.values())))
    for side in ("L", "R"):
        for part in ("Shoulder", "UpperArm", "Forearm", "Hand"):
            index = names[f"player_{part}_{side}"]
            distances = []
            angles = []
            for frame in range(count):
                before = build_worlds(bones, base, frame)[index]
                after = build_worlds(bones, candidate, frame)[index]
                distances.append((before.translation - after.translation).length)
                angles.append(before.to_quaternion().rotation_difference(after.to_quaternion()).angle)
            print(side, part, "position_median", round(statistics.median(distances), 4),
                  "rotation_deg_median", round(statistics.median(angles) * 180 / 3.14159265, 2))


if __name__ == "__main__":
    main()
