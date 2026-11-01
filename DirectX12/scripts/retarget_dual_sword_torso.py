"""Match the source spine and head positions on a Player clip."""

import argparse
import math
import os
import sys
import tempfile
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import make_player_run_hybrid
import retarget_dual_sword_arms


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--end-frame", type=int)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")

    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.base)
    tracks = {index: list(keys) for index, keys in tracks.items()}
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    parts = ("Wast", "Spine", "Spine1", "Spine2", "Neck", "Head")
    source_parts = ("Hips", "Spine", "Spine1", "Spine2", "Neck", "Head")
    chain = tuple(names[f"player_{part}"] for part in parts)
    frame_times = [key[0] for key in tracks[chain[0]]]
    if any(len(tracks[index]) != len(frame_times) for index in chain):
        raise ValueError("Torso tracks must match the hip frame count")

    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    first, last = (round(value) for value in action.frame_range)
    if args.end_frame is not None:
        if not first <= args.end_frame <= last:
            raise ValueError("End frame is outside the source action")
        last = args.end_frame
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    if len(frame_times) != last - first + 1 or abs(duration - len(frame_times) / fps) > 0.01:
        raise ValueError("Source and base clip do not have the same frame cadence")
    source_rest = armature.data.bones
    vertical = (source_rest[prefix + "Head"].matrix_local.translation
                - source_rest[prefix + "Hips"].matrix_local.translation)
    source_axis = import_mixamo.AXIS_Y_UP if vertical.y > abs(vertical.z) else import_mixamo.AXIS_Z_UP
    target_rest = retarget_dual_sword_arms.build_worlds(bones, {}, 0)
    source_hip_height = (source_axis @ source_rest[prefix + "Hips"].matrix_local.translation).y
    scale = target_rest[chain[0]].translation.y / source_hip_height
    if scale <= 0 or not math.isfinite(scale):
        raise ValueError("Invalid source-to-Player scale")
    errors = {name: [] for name in source_parts[1:]}

    for frame_index in range(len(frame_times)):
        bpy.context.scene.frame_set(first + frame_index)
        source_pose = armature.pose.bones
        source_hip = source_pose[prefix + "Hips"].matrix.translation
        worlds = retarget_dual_sword_arms.build_worlds(bones, tracks, frame_index)
        target_hip = worlds[chain[0]].translation
        head_rotation = worlds[chain[-1]].to_quaternion().normalized()
        for parent, child, source_name in zip(chain, chain[1:], source_parts[1:]):
            offset = source_axis @ (source_pose[prefix + source_name].matrix.translation - source_hip)
            goal = target_hip + offset * scale
            worlds = retarget_dual_sword_arms.aim_child(
                bones, tracks, frame_index, worlds, parent, child, goal - worlds[parent].translation)
            errors[source_name].append((worlds[child].translation - goal).length)
        retarget_dual_sword_arms.set_world_rotation(
            bones, tracks, frame_index, worlds, chain[-1], head_rotation)

    payload = retarget_dual_sword_arms.encode(tracks, duration, args.name, len(bones))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(dir=args.output.parent, suffix=".mclp.tmp", delete=False) as file:
            temporary_path = Path(file.name)
            file.write(payload)
            file.flush()
            os.fsync(file.fileno())
        if args.output.exists():
            raise FileExistsError(args.output)
        os.replace(temporary_path, args.output)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
    print("TORSO_RETARGET_WROTE", args.output, "frames", len(frame_times),
          " ".join(f"{part}={max(values):.5f}" for part, values in errors.items()))


if __name__ == "__main__":
    main()
