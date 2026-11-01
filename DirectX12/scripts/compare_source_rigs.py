"""Check whether the purchased UE and Mixamo versions carry the same poses."""

import argparse
import json
import math
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import retarget_player_world


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ue", type=Path, required=True)
    parser.add_argument("--mixamo", type=Path)
    parser.add_argument("--check-ue-alias", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bpy.ops.import_scene.fbx(filepath=str(args.ue.resolve()))
    ue = next(obj for obj in bpy.data.objects if obj.type == "ARMATURE")
    ue_first, ue_last = ue.animation_data.action.frame_range
    if args.check_ue_alias:
        renamed, _, _ = import_mixamo.load_source_rig(args.ue)
        errors = []
        movement = []
        first_hand = None
        for frame in range(round(ue_first), round(ue_last) + 1):
            bpy.context.scene.frame_set(frame)
            for original, canonical in import_mixamo.UE_BONE_MAP.items():
                before = ue.pose.bones[original].matrix
                after = renamed.pose.bones[canonical].matrix
                errors.append(max(abs(before[row][column] - after[row][column])
                                  for row in range(4) for column in range(4)))
            hand = renamed.pose.bones["LeftHand"].matrix.translation.copy()
            if first_hand is None:
                first_hand = hand.copy()
            movement.append((hand - first_hand).length)
        print("UE_ALIAS_CHECK", "max_matrix_error", max(errors), "hand_motion", max(movement))
        if max(errors) > 0.001 or max(movement) < 1.0:
            raise ValueError("UE bone aliases changed or froze the source animation")
        return
    if args.mixamo is None:
        parser.error("--mixamo is required unless checking UE aliases")
    bpy.ops.import_scene.fbx(filepath=str(args.mixamo.resolve()))
    mixamo, prefix, action = import_mixamo.select_rig()
    mix_first, mix_last = action.frame_range
    mix_basis = retarget_player_world.source_basis(mixamo, prefix)
    ue_basis = import_mixamo.AXIS_Z_UP
    angle_gaps = {side: [] for side in ("l", "r")}
    joint_gaps = {part: [] for part in ("hand_l", "hand_r", "foot_l", "foot_r", "head")}
    ue_height = (ue_basis @ ue.data.bones["pelvis"].head_local).y
    mix_height = (mix_basis @ mixamo.data.bones[prefix + "Hips"].head_local).y
    pairs = {"hand_l": "LeftHand", "hand_r": "RightHand", "foot_l": "LeftFoot", "foot_r": "RightFoot", "head": "Head"}
    for index in range(round(mix_last - mix_first) + 1):
        alpha = index / (mix_last - mix_first)
        mix_frame = mix_first + index
        bpy.context.scene.frame_set(math.floor(mix_frame), subframe=mix_frame % 1.0)
        mix_points = {part: mix_basis @ mixamo.pose.bones[prefix + name].matrix.translation for part, name in pairs.items()}
        mix_hip = mix_basis @ mixamo.pose.bones[prefix + "Hips"].matrix.translation
        mix_palms = {}
        for side, long_side in (("l", "Left"), ("r", "Right")):
            points = [mix_basis @ mixamo.pose.bones[prefix + long_side + part].matrix.translation
                      for part in ("Hand", "HandMiddle1", "HandIndex1", "HandPinky1")]
            mix_palms[side] = retarget_player_world.palm_frame(*points).to_quaternion()
        ue_frame = ue_first + alpha * (ue_last - ue_first)
        bpy.context.scene.frame_set(math.floor(ue_frame), subframe=ue_frame % 1.0)
        ue_hip = ue_basis @ ue.pose.bones["pelvis"].matrix.translation
        for part in pairs:
            ue_point = ue_basis @ ue.pose.bones[part].matrix.translation
            joint_gaps[part].append(((ue_point - ue_hip) / ue_height - (mix_points[part] - mix_hip) / mix_height).length)
        for side in ("l", "r"):
            points = [ue_basis @ ue.pose.bones[part + "_" + side].matrix.translation
                      for part in ("hand", "middle_01", "index_01", "pinky_01")]
            ue_palm = retarget_player_world.palm_frame(*points).to_quaternion()
            angle = ue_palm.rotation_difference(mix_palms[side]).angle
            angle_gaps[side].append(math.degrees(min(angle, 2 * math.pi - angle)))
    print("SOURCE_RIG_COMPARISON", json.dumps({"ue_range": [ue_first, ue_last], "mixamo_range": [mix_first, mix_last],
                                              "palm_max_angle": {side: max(values) for side, values in angle_gaps.items()},
                                              "hip_normalized_joint_max": {part: max(values) for part, values in joint_gaps.items()}}))


if __name__ == "__main__":
    main()
