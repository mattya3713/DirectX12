"""Measure Player toe motion during a running clip."""

import argparse
import math
import statistics
import sys
from pathlib import Path

from mathutils import Quaternion

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--clip", type=Path, required=True)
    parser.add_argument("--world-scale", type=float, default=1.0)
    parser.add_argument("--contact-height", type=float, default=0.04)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])

    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.clip)
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    frame_times = [key[0] for key in tracks[names["player_Wast"]]]
    samples = {side: [] for side in ("L", "R")}
    for time in frame_times:
        worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)
        for side in samples:
            toe = worlds[names[f"player_Toe_{side}"]].translation * args.world_scale
            samples[side].append((toe.x, toe.y, toe.z))

    print(f"clip={args.clip.name} duration={duration:.4f} frames={len(frame_times)} scale={args.world_scale}")
    for frame in range(max(0, len(frame_times) - 4), len(frame_times)):
        max_position_gap = max(
            max(abs(keys[frame][axis] - keys[0][axis]) for axis in range(1, 4))
            for keys in tracks.values() if len(keys) == len(frame_times)
        )
        rotation_gaps = {
            index: math.degrees(Quaternion((keys[frame][7], *keys[frame][4:7])).rotation_difference(
                Quaternion((keys[0][7], *keys[0][4:7]))).angle)
            for index, keys in tracks.items() if len(keys) == len(frame_times)
        }
        rotation_gaps = {index: min(angle, 360.0 - angle) for index, angle in rotation_gaps.items()}
        max_rotation_index = max(rotation_gaps, key=rotation_gaps.get)
        print(f"tail={frame} max_position_gap_from_start={max_position_gap:.6f} "
              f"max_rotation_gap_deg={rotation_gaps[max_rotation_index]:.4f} "
              f"bone={bones[max_rotation_index]['name']}")
    for side, positions in samples.items():
        lowest = min(position[1] for position in positions)
        print(f"{side} lowest_y={lowest:.4f}")
        stance_speeds = []
        for frame, position in enumerate(positions):
            next_frame = (frame + 1) % len(positions)
            next_position = positions[next_frame]
            dt = (frame_times[next_frame] - frame_times[frame]) if next_frame > frame else duration - frame_times[frame]
            if dt <= 1e-6:
                continue
            velocity = tuple((next_position[axis] - position[axis]) / dt for axis in range(3))
            contact = (position[1] <= lowest + args.contact_height and
                       next_position[1] <= lowest + args.contact_height)
            if contact:
                stance_speeds.append(velocity[2])
            print(f"{side} {frame:02d} t={frame_times[frame]:.3f} y={position[1]:.3f} "
                  f"vz={velocity[2]:+.2f} vx={velocity[0]:+.2f} vy={velocity[1]:+.2f} "
                  f"contact={int(contact)}")
        if stance_speeds:
            print("STANCE_SPEED", side, "samples", len(stance_speeds),
                  "median_z", statistics.median(stance_speeds), "mean_z", statistics.mean(stance_speeds))


if __name__ == "__main__":
    main()
