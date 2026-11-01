"""Match the source knees, ankles and toes on an existing Player clip."""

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
    parser.add_argument("--close-loop", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")

    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.base)
    tracks = {index: list(keys) for index, keys in tracks.items()}
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    hip = names["player_Wast"]
    chains = {
        side: tuple(names[f"player_{part}_{side}"]
                    for part in ("UpperLeg", "Foreleg", "Foot", "Toe"))
        for side in ("L", "R")
    }
    frame_times = [key[0] for key in tracks[hip]]
    if any(len(tracks[index]) != len(frame_times) for chain in chains.values() for index in chain):
        raise ValueError("Leg tracks must match the hip frame count")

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
    scale = target_rest[hip].translation.y / source_hip_height
    if scale <= 0 or not math.isfinite(scale):
        raise ValueError("Invalid source-to-Player scale")
    lengths = {
        side: ((target_rest[knee].translation - target_rest[upper].translation).length,
               (target_rest[ankle].translation - target_rest[knee].translation).length)
        for side, (upper, knee, ankle, _) in chains.items()
    }
    errors = {side: {"ankle": [], "toe": []} for side in chains}
    clamped = {side: 0 for side in chains}

    def mapped(offset):
        value = source_axis @ offset
        return value * scale

    for frame_index in range(len(frame_times)):
        bpy.context.scene.frame_set(first + frame_index)
        source_pose = armature.pose.bones
        source_hip = source_pose[prefix + "Hips"].matrix.translation
        worlds = retarget_dual_sword_arms.build_worlds(bones, tracks, frame_index)
        target_hip = worlds[hip].translation
        for side, (upper, knee, ankle, toe) in chains.items():
            source_side = "Left" if side == "L" else "Right"
            source_upper = source_pose[prefix + source_side + "UpLeg"].matrix.translation
            source_knee = source_pose[prefix + source_side + "Leg"].matrix.translation
            source_ankle = source_pose[prefix + source_side + "Foot"].matrix.translation
            source_toe = source_pose[prefix + source_side + "ToeBase"].matrix.translation
            goal_ankle = target_hip + mapped(source_ankle - source_hip)
            goal_toe = target_hip + mapped(source_toe - source_hip)
            start = worlds[upper].translation
            direction = goal_ankle - start
            if direction.length_squared < 1e-10:
                raise ValueError(f"Ankle target coincides with thigh root: {side} frame {frame_index}")
            source_pole = mapped(source_knee - source_upper)
            source_pole -= direction * (source_pole.dot(direction) / direction.length_squared)
            reached, joint, reach_error = retarget_dual_sword_arms.solve_elbow(
                start, goal_ankle, *lengths[side], source_pole)
            if reach_error > 1e-5:
                clamped[side] += 1
            worlds = retarget_dual_sword_arms.aim_child(
                bones, tracks, frame_index, worlds, upper, knee, joint - start)
            worlds = retarget_dual_sword_arms.aim_child(
                bones, tracks, frame_index, worlds, knee, ankle, reached - worlds[knee].translation)
            worlds = retarget_dual_sword_arms.aim_child(
                bones, tracks, frame_index, worlds, ankle, toe, goal_toe - worlds[ankle].translation)
            errors[side]["ankle"].append((worlds[ankle].translation - goal_ankle).length)
            errors[side]["toe"].append((worlds[toe].translation - goal_toe).length)

    if args.close_loop:
        for keys in tracks.values():
            keys.append((duration, *keys[0][1:]))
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
    print(f"LEG_RETARGET_WROTE {args.output} frames={len(frame_times)} duration={duration:.3f} "
          f"ankle_L={max(errors['L']['ankle']):.5f} ankle_R={max(errors['R']['ankle']):.5f} "
          f"toe_L={max(errors['L']['toe']):.5f} toe_R={max(errors['R']['toe']):.5f} "
          f"clamped_L={clamped['L']} clamped_R={clamped['R']}")


if __name__ == "__main__":
    main()
