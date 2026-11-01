"""Measure the source rig's root and pelvis trajectory without retargeting."""
import argparse
import json
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import retarget_player_world


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path)
    parser.add_argument("--player-scale", type=float, default=1.36)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.exists():
        raise FileExistsError(args.output)
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    basis = retarget_player_world.source_basis(armature, prefix)
    first, last = (round(value) for value in action.frame_range)
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    roots = [bone.name for bone in armature.data.bones if bone.parent is None]
    names = list(dict.fromkeys([*roots, prefix + "Hips"]))
    origins = {}
    scale_to_player = None
    if args.skeleton:
        bones = import_mixamo.read_skeleton(args.skeleton)
        worlds = retarget_player_world.retarget_dual_sword_arms.build_worlds(bones, {}, 0)
        hip_index = next(index for index, bone in enumerate(bones) if bone["name"] == "player_Wast")
        source_height = (basis @ (armature.matrix_world.to_3x3() @
                         armature.data.bones[prefix + "Hips"].head_local)).y
        if source_height <= 0:
            raise ValueError("Source pelvis height must be positive")
        scale_to_player = worlds[hip_index].translation.y * args.player_scale / source_height
    samples = []
    for frame in range(first, last + 1):
        bpy.context.scene.frame_set(frame)
        positions = {}
        for obj in (armature, armature.parent):
            if obj is None:
                continue
            name = "object:" + obj.name
            point = basis @ obj.matrix_world.translation
            if name not in origins:
                origins[name] = point.copy()
            positions[name] = list(point - origins[name])
        for name in names:
            point = basis @ armature.pose.bones[name].matrix.translation
            if name not in origins:
                origins[name] = point.copy()
            positions[name] = list(point - origins[name])
        samples.append({"time": (frame - first) / fps, "offsets": positions})
    data = {"source": str(args.fbx), "fps": fps, "frames": len(samples),
            "duration": len(samples) / fps, "basis_units": "imported armature local units",
            "object_units": "Blender imported world units", "scale_to_player": scale_to_player,
            "samples": samples}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("x", encoding="utf-8") as file:
        json.dump(data, file, indent=2)
    print("ROOT_TRAJECTORY", len(samples), "frames", "scale_to_player", scale_to_player, "last", samples[-1])


if __name__ == "__main__":
    main()
