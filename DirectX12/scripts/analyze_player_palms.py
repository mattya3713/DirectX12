"""Compare animated finger-root frames directly between FBX and Player."""

import argparse
import json
import math
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid
import retarget_player_world


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--clip", type=Path, required=True)
    parser.add_argument("--end-frame", type=int)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, _ = make_player_run_hybrid.read_clip(args.clip)
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    basis = retarget_player_world.source_basis(armature, prefix)
    first, last = (round(value) for value in action.frame_range)
    if args.end_frame is not None:
        if not first <= args.end_frame <= last:
            raise ValueError("End frame is outside the source action")
        last = args.end_frame
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    gaps = {side: [] for side in ("L", "R")}
    edges = [("Wast", "Spine"), ("Spine", "Spine1"), ("Spine1", "Spine2"),
             ("Spine2", "Neck"), ("Neck", "Head")]
    for side in ("L", "R"):
        edges.extend((f"{parent}_{side}", f"{child}_{side}")
                     for parent, child in (("Shoulder", "UpperArm"), ("UpperArm", "Forearm"),
                                           ("Forearm", "Hand"), ("UpperLeg", "Foreleg"),
                                           ("Foreleg", "Foot"), ("Foot", "Toe")))
    direction_gaps = {parent: [] for parent, _ in edges}
    for frame in range(first, last + 1):
        bpy.context.scene.frame_set(frame)
        worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, (frame - first) / fps)
        for parent, child in edges:
            target_parent, target_child = "player_" + parent, "player_" + child
            actual = worlds[names[target_child]].translation - worlds[names[target_parent]].translation
            source_parent = prefix + import_mixamo.BONE_MAP[target_parent]
            source_child = prefix + import_mixamo.BONE_MAP[target_child]
            expected = basis @ (armature.pose.bones[source_child].matrix.translation
                                - armature.pose.bones[source_parent].matrix.translation)
            direction_gaps[parent].append(math.degrees(actual.angle(expected)))
        for side, source_side in (("L", "Left"), ("R", "Right")):
            target_points = [worlds[names[f"player_{part}_{side}"]].translation
                             for part in ("Hand", "Middle", "Index", "Pinky")]
            source_points = [basis @ armature.pose.bones[prefix + source_side + part].matrix.translation
                             for part in ("Hand", "HandMiddle1", "HandIndex1", "HandPinky1")]
            target_frame = retarget_player_world.palm_frame(*target_points).to_quaternion()
            source_frame = retarget_player_world.palm_frame(*source_points).to_quaternion()
            angle = target_frame.rotation_difference(source_frame).angle
            gaps[side].append(math.degrees(min(angle, 2.0 * math.pi - angle)))
    print("PALM_RESULT", json.dumps({"clip": str(args.clip), "frames": last - first + 1,
                                    "max_angle_degrees": {side: max(values) for side, values in gaps.items()},
                                    "max_segment_angle_degrees": {part: max(values) for part, values in direction_gaps.items()}},
                                   ensure_ascii=True))


if __name__ == "__main__":
    main()
