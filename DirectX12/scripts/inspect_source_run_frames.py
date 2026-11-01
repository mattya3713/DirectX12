"""Inspect the final frames of a Mixamo-format run FBX."""

import argparse
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    first, last = (round(value) for value in action.frame_range)
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    print(f"action={action.name} frames={first}..{last} fps={fps:.4f}")
    bpy.context.scene.frame_set(first)
    initial = {name: armature.pose.bones[prefix + name].matrix.copy()
               for name in import_mixamo.BONE_MAP.values()}
    for frame in sorted(set(range(first, min(first + 5, last + 1))) | set(range(max(first, last - 7), last + 1))):
        bpy.context.scene.frame_set(frame)
        positions = {}
        for name in ("Hips", "LeftToeBase", "RightToeBase"):
            point = armature.pose.bones[prefix + name].matrix.translation
            positions[name] = tuple(round(value, 4) for value in point)
        print(f"frame={frame} positions={positions}")
        gap = max(abs(armature.pose.bones[prefix + name].matrix[row][column] - matrix[row][column])
                  for name, matrix in initial.items() for row in range(4) for column in range(4))
        print("first_frame_matrix_gap", frame, gap)


if __name__ == "__main__":
    main()
