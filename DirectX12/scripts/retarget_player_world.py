"""Transfer source world-space rotation and palm orientation before limb fitting."""

import argparse
import os
import sys
import tempfile
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import make_player_run_hybrid
import retarget_dual_sword_arms


def palm_frame(wrist, middle, index, pinky):
    along = (middle - wrist).normalized()
    across = index - pinky
    across -= along * across.dot(along)
    if along.length < 1e-6 or across.length < 1e-6:
        raise ValueError("Degenerate palm reference")
    across.normalize()
    normal = across.cross(along).normalized()
    return Matrix((across, along, normal)).transposed()


def source_basis(armature, prefix):
    rest = armature.data.bones
    vertical = rest[prefix + "Head"].head_local - rest[prefix + "Hips"].head_local
    axis = import_mixamo.AXIS_Y_UP if vertical.y > abs(vertical.z) else import_mixamo.AXIS_Z_UP
    return axis


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--end-frame", type=int)
    parser.add_argument("--fit-directions", action="store_true")
    parser.add_argument("--close-loop", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.base)
    tracks = {index: list(keys) for index, keys in tracks.items()}
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    rest_worlds = retarget_dual_sword_arms.build_worlds(bones, {}, 0)
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    basis = source_basis(armature, prefix)
    inverse_basis = basis.inverted()
    source_rest = armature.data.bones
    first, last = (round(value) for value in action.frame_range)
    if args.end_frame is not None:
        if not first <= args.end_frame <= last:
            raise ValueError("End frame is outside the source action")
        last = args.end_frame
    frame_count = len(tracks[names["player_Wast"]])
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    if frame_count != last - first + 1 or abs(duration - frame_count / fps) > 0.01:
        raise ValueError("Source and base clip do not have the same frame cadence")
    palm_alignments = {}
    for side, source_side in (("L", "Left"), ("R", "Right")):
        target_points = [rest_worlds[names[f"player_{part}_{side}"]].translation
                         for part in ("Hand", "Middle", "Index", "Pinky")]
        source_points = [basis @ source_rest[prefix + source_side + part].head_local
                         for part in ("Hand", "HandMiddle1", "HandIndex1", "HandPinky1")]
        palm_alignments[names[f"player_Hand_{side}"]] = (
            palm_frame(*source_points) @ palm_frame(*target_points).inverted()).to_quaternion()

    source_rest_rotations = {
        names[target]: (basis @ source_rest[prefix + source].matrix_local.to_3x3()
                        @ inverse_basis).to_quaternion().normalized()
        for target, source in import_mixamo.BONE_MAP.items()
    }
    directional_children = {
        "Wast": "Spine", "Spine": "Spine1", "Spine1": "Spine2",
        "Spine2": "Neck", "Neck": "Head",
    }
    for side in ("L", "R"):
        for parent, child in (("Shoulder", "UpperArm"), ("UpperArm", "Forearm"),
                              ("Forearm", "Hand"), ("UpperLeg", "Foreleg"),
                              ("Foreleg", "Foot"), ("Foot", "Toe")):
            directional_children[f"{parent}_{side}"] = f"{child}_{side}"
    for frame_index in range(frame_count):
        bpy.context.scene.frame_set(first + frame_index)
        worlds = retarget_dual_sword_arms.build_worlds(bones, tracks, frame_index)
        for target, source in import_mixamo.BONE_MAP.items():
            index = names[target]
            source_rotation = (basis @ armature.pose.bones[prefix + source].matrix.to_3x3()
                               @ inverse_basis).to_quaternion().normalized()
            delta = source_rotation @ source_rest_rotations[index].inverted()
            alignment = palm_alignments.get(index)
            reference = rest_worlds[index].to_quaternion().normalized()
            desired = (delta @ alignment @ reference if alignment is not None
                       else delta @ reference).normalized()
            retarget_dual_sword_arms.set_world_rotation(
                bones, tracks, frame_index, worlds, index, desired)
            worlds = retarget_dual_sword_arms.build_worlds(bones, tracks, frame_index)
            child_name = directional_children.get(target.removeprefix("player_"))
            if args.fit_directions and child_name is not None:
                target_child = "player_" + child_name
                source_child = import_mixamo.BONE_MAP[target_child]
                direction = basis @ (armature.pose.bones[prefix + source_child].matrix.translation
                                     - armature.pose.bones[prefix + source].matrix.translation)
                worlds = retarget_dual_sword_arms.aim_child(
                    bones, tracks, frame_index, worlds, index, names[target_child], direction)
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
    print("WORLD_RETARGET_WROTE", args.output, "frames", frame_count)


if __name__ == "__main__":
    main()
