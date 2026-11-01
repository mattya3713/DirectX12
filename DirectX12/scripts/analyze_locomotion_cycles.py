"""Measure loop contact phases before mixing directional running clips."""
import argparse
import json
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--clip", type=Path, action="append", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bones = import_mixamo.read_skeleton(args.skeleton)
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    results = []
    count = 120
    for path in args.clip:
        tracks, duration = make_player_run_hybrid.read_clip(path)
        worlds = [analyze_dual_sword_retarget.target_worlds(bones, tracks, i * duration / count)
                  for i in range(count)]
        item = {"clip": str(path), "duration": duration, "feet": {}}
        for side in ("L", "R"):
            points = [frame[names["player_Toe_" + side]].translation * 1.36 for frame in worlds]
            low = min(point.y for point in points)
            contact = [point.y <= low + 0.03 for point in points]
            entries = [i / count for i in range(count) if contact[i] and not contact[i - 1]]
            velocities = [(points[(i + 1) % count] - points[i]) * count / duration
                          for i in range(count) if contact[i] and contact[(i + 1) % count]]
            item["feet"][side] = {
                "contact_entries": entries, "min_height": low,
                "stance_samples": len(velocities),
                "median_vx": statistics.median(v.x for v in velocities) if velocities else None,
                "median_vz": statistics.median(v.z for v in velocities) if velocities else None,
            }
        results.append(item)
    with args.output.open("x", encoding="utf-8") as file:
        json.dump(results, file, indent=2)
    print("LOCOMOTION_CYCLES", json.dumps(results))


if __name__ == "__main__":
    main()
