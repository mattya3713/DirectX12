"""Measure the two Player sword directions throughout a runtime clip."""

import argparse
import math
import struct
import sys
from pathlib import Path

from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid
import retarget_player_world


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--clip", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])

    data, vertex_offset, index_offset, _, slots, submeshes = adjust_player_sword_grip.load(args.skeleton)
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.clip)
    slot_offset = (index_offset + adjust_player_sword_grip.HEADER.unpack_from(data)[3] * 4
                   + len(bones) * adjust_player_sword_grip.BONE.size)
    swords = {}
    index_cursor = 0
    for submesh_index, (_, count, _) in enumerate(submeshes):
        indices = struct.unpack_from(f"<{count}I", data, index_offset + index_cursor * 4)
        index_cursor += count
        if submesh_index < len(submeshes) - 2:
            continue
        hand_indices = {slots[struct.unpack_from("<H", data, vertex_offset + index * 56 + 32)[0]]
                        for index in indices}
        if len(hand_indices) != 1:
            raise ValueError("Sword must be attached to one hand")
        hand_index = hand_indices.pop()
        side = bones[hand_index]["name"].removeprefix("player_Hand_")
        local_points = []
        for index in indices:
            base = vertex_offset + index * 56
            position = Vector(struct.unpack_from("<3f", data, base))
            slot_index = struct.unpack_from("<H", data, base + 32)[0]
            values = adjust_player_sword_grip.SLOT.unpack_from(
                data, slot_offset + slot_index * adjust_player_sword_grip.SLOT.size)[1:]
            offset = Matrix(tuple(values[row * 4:(row + 1) * 4] for row in range(4))).transposed()
            local_points.append(offset.to_3x3() @ position + offset.translation)
        swords[side] = (hand_index, max(local_points, key=lambda point: point.length_squared))

    frame_times = [key[0] for key in tracks[next(iter(tracks))]]
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    rest_worlds = analyze_dual_sword_retarget.target_worlds(bones, {}, 0.0)
    for side, (hand_index, tip_local) in swords.items():
        blade_local = tip_local.normalized()
        palm = retarget_player_world.palm_frame(*[
            rest_worlds[names[f"player_{part}_{side}"]].translation
            for part in ("Hand", "Middle", "Index", "Pinky")])
        blade_in_palm = palm.inverted() @ (rest_worlds[hand_index].to_quaternion() @ blade_local)
        print("BIND_BLADE_PALM", side, "across/along/normal", tuple(round(value, 4) for value in blade_in_palm))
        directions = []
        tip_positions = []
        for time in frame_times:
            world = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)[hand_index]
            directions.append((world.to_quaternion() @ blade_local).normalized())
            tip_positions.append(world @ tip_local)
        first = directions[0]
        angular_spread = max(math.degrees(first.angle(direction)) for direction in directions)
        print(f"{args.clip.name} {side} frames={len(directions)} duration={duration:.3f} "
              f"max_angle_from_first={angular_spread:.2f}deg "
              f"first={tuple(round(value, 3) for value in first)} "
              f"range_x={min(value.x for value in directions):.3f}..{max(value.x for value in directions):.3f} "
              f"range_y={min(value.y for value in directions):.3f}..{max(value.y for value in directions):.3f} "
              f"range_z={min(value.z for value in directions):.3f}..{max(value.z for value in directions):.3f}")
        speeds = [((tip_positions[index] - tip_positions[index - 1]).length /
                   (frame_times[index] - frame_times[index - 1]), frame_times[index])
                  for index in range(1, len(frame_times))]
        peaks = sorted(speeds, reverse=True)[:8]
        print("TIP_SPEED_PEAKS", side, " ".join(f"{time:.3f}s:{speed:.2f}m/s" for speed, time in peaks))


if __name__ == "__main__":
    main()
