"""Measure source and Player upper-body poses without changing either asset."""

import argparse
import json
import math
import statistics
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import make_player_run_hybrid


JOINTS = {
    "hip": ("player_Wast", "Hips"),
    "spine": ("player_Spine", "Spine"),
    "spine1": ("player_Spine1", "Spine1"),
    "chest": ("player_Spine2", "Spine2"),
    "neck": ("player_Neck", "Neck"),
    "head": ("player_Head", "Head"),
    "shoulder_l": ("player_Shoulder_L", "LeftShoulder"),
    "upper_l": ("player_UpperArm_L", "LeftArm"),
    "elbow_l": ("player_Forearm_L", "LeftForeArm"),
    "wrist_l": ("player_Hand_L", "LeftHand"),
    "shoulder_r": ("player_Shoulder_R", "RightShoulder"),
    "upper_r": ("player_UpperArm_R", "RightArm"),
    "elbow_r": ("player_Forearm_R", "RightForeArm"),
    "wrist_r": ("player_Hand_R", "RightHand"),
    "upperleg_l": ("player_UpperLeg_L", "LeftUpLeg"),
    "knee_l": ("player_Foreleg_L", "LeftLeg"),
    "ankle_l": ("player_Foot_L", "LeftFoot"),
    "toe_l": ("player_Toe_L", "LeftToeBase"),
    "upperleg_r": ("player_UpperLeg_R", "RightUpLeg"),
    "knee_r": ("player_Foreleg_R", "RightLeg"),
    "ankle_r": ("player_Foot_R", "RightFoot"),
    "toe_r": ("player_Toe_R", "RightToeBase"),
}


def angle_degrees(a, b):
    return math.degrees(a.angle(b)) if a.length > 1e-6 and b.length > 1e-6 else None


def summarize(values):
    return {
        "min": round(min(values), 4),
        "median": round(statistics.median(values), 4),
        "max": round(max(values), 4),
    }


def target_worlds(bones, tracks, time):
    worlds = []
    for index, bone in enumerate(bones):
        keys = tracks.get(index)
        if keys:
            values = make_player_run_hybrid.sample(keys, time)
            position = Vector(values[:3])
            rotation = Quaternion((values[6], values[3], values[4], values[5]))
            scale = Vector(values[7:10])
        else:
            position, rotation, scale = bone["position"], bone["rotation"], Vector(bone["scale"])
        local = Matrix.Translation(position) @ rotation.to_matrix().to_4x4() @ Matrix.Diagonal((*scale, 1.0))
        parent = bone["parent"]
        worlds.append(worlds[parent] @ local if parent >= 0 else local)
    return worlds


def measure():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--root-motion-fbx", type=Path)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--clip", type=Path, required=True)
    arguments = sys.argv[sys.argv.index("--") + 1:]
    args = parser.parse_args(arguments)
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.clip)
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    first, last = (round(value) for value in action.frame_range)
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    source_rest = armature.data.bones
    head = source_rest[prefix + "Head"].matrix_local.translation
    hip = source_rest[prefix + "Hips"].matrix_local.translation
    source_axis = (import_mixamo.AXIS_Y_UP if (head - hip).y > abs((head - hip).z)
                   else import_mixamo.AXIS_Z_UP)
    source_basis = source_axis
    source_rest_positions = {
        key: source_axis @ source_rest[prefix + source].matrix_local.translation
        for key, (_, source) in JOINTS.items()
    }
    target_rest = target_worlds(bones, {}, 0.0)
    target_rest_positions = {
        key: target_rest[names[target]].translation
        for key, (target, _) in JOINTS.items()
    }
    source_hip_height = source_rest_positions["hip"].y
    target_hip_height = target_rest_positions["hip"].y
    scale = target_hip_height / source_hip_height
    def mapped_offset(position, origin):
        delta = (position - origin) * scale
        return delta
    rests = {}
    for side in ("l", "r"):
        rests[side] = {}
        for a, b in (("shoulder", "upper"), ("upper", "elbow"), ("elbow", "wrist")):
            start, end = f"{a}_{side}", f"{b}_{side}"
            source_vector = (source_rest_positions[end] - source_rest_positions[start]) * scale
            target_vector = target_rest_positions[end] - target_rest_positions[start]
            rests[side][f"{a}_to_{b}"] = {
                "source_scaled_length": round(source_vector.length, 4),
                "target_length": round(target_vector.length, 4),
                "direction_gap_deg": round(angle_degrees(source_vector, target_vector), 2),
            }

    measures = {side: {name: [] for name in (
        "wrist_position_gap", "elbow_position_gap", "upper_position_gap", "upper_from_chest_gap",
        "source_hand_forward", "target_hand_forward",
        "source_hand_height", "target_hand_height", "source_elbow_bend", "target_elbow_bend",
        "source_shoulder_wrist", "target_shoulder_wrist", "hand_rotation_gap",
        "desired_reach_ratio",
    )} for side in ("l", "r")}
    separation = {"source": [], "target": []}
    chest_gaps = []
    joint_gaps = {key: [] for key in JOINTS if key != "hip"}
    trajectories = {kind: {key: [] for key in ("hip", "wrist_l", "wrist_r", "toe_l", "toe_r")}
                    for kind in ("source", "target")}
    frame_samples = []
    source_rest_rotations = {
        key: (source_basis @ source_rest[prefix + source].matrix_local.to_quaternion().to_matrix()
              @ source_basis.inverted()).to_quaternion().normalized()
        for key, (_, source) in JOINTS.items()
    }
    for frame in range(first, last + 1):
        bpy.context.scene.frame_set(frame)
        time = (frame - first) / fps
        source_positions = {
            key: source_axis @ armature.pose.bones[prefix + source].matrix.translation
            for key, (_, source) in JOINTS.items()
        }
        player = target_worlds(bones, tracks, time)
        target_positions = {
            key: player[names[target]].translation
            for key, (target, _) in JOINTS.items()
        }
        for key in trajectories["source"]:
            trajectories["source"][key].append(source_positions[key] * scale)
            trajectories["target"][key].append(target_positions[key])
        chest_gaps.append((mapped_offset(source_positions["chest"], source_positions["hip"])
                           - (target_positions["chest"] - target_positions["hip"])).length)
        for key in joint_gaps:
            joint_gaps[key].append((mapped_offset(source_positions[key], source_positions["hip"])
                                    - (target_positions[key] - target_positions["hip"])).length)
        separation["source"].append((source_positions["wrist_l"] - source_positions["wrist_r"]).length * scale)
        separation["target"].append((target_positions["wrist_l"] - target_positions["wrist_r"]).length)
        sample = {"frame": frame, "time": round(time, 4), "sides": {}}
        for side in ("l", "r"):
            values = measures[side]
            upper, elbow, wrist = (f"{joint}_{side}" for joint in ("upper", "elbow", "wrist"))
            source_hip = source_positions["hip"]
            target_hip = target_positions["hip"]
            wrist_gap = (mapped_offset(source_positions[wrist], source_positions["chest"])
                         - (target_positions[wrist] - target_positions["chest"]))
            elbow_gap = (mapped_offset(source_positions[elbow], source_positions["chest"])
                         - (target_positions[elbow] - target_positions["chest"]))
            values["wrist_position_gap"].append(wrist_gap.length)
            values["elbow_position_gap"].append(elbow_gap.length)
            values["upper_position_gap"].append((mapped_offset(source_positions[upper], source_positions["chest"])
                                                 - (target_positions[upper] - target_positions["chest"])).length)
            values["upper_from_chest_gap"].append((mapped_offset(source_positions[upper], source_positions["chest"])
                                                   - (target_positions[upper] - target_positions["chest"])).length)
            values["source_hand_forward"].append((source_positions[wrist].z - source_positions["chest"].z) * scale)
            values["target_hand_forward"].append(target_positions[wrist].z - target_positions["chest"].z)
            values["source_hand_height"].append((source_positions[wrist].y - source_positions[upper].y) * scale)
            values["target_hand_height"].append(target_positions[wrist].y - target_positions[upper].y)
            source_bend = angle_degrees(source_positions[upper] - source_positions[elbow],
                                        source_positions[wrist] - source_positions[elbow])
            target_bend = angle_degrees(target_positions[upper] - target_positions[elbow],
                                        target_positions[wrist] - target_positions[elbow])
            values["source_elbow_bend"].append(source_bend)
            values["target_elbow_bend"].append(target_bend)
            values["source_shoulder_wrist"].append((source_positions[wrist] - source_positions[upper]).length * scale)
            values["target_shoulder_wrist"].append((target_positions[wrist] - target_positions[upper]).length)
            desired_wrist = target_positions["chest"] + mapped_offset(source_positions[wrist], source_positions["chest"])
            target_arm_length = (target_rest_positions[elbow] - target_rest_positions[upper]).length + (
                target_rest_positions[wrist] - target_rest_positions[elbow]).length
            values["desired_reach_ratio"].append((desired_wrist - target_positions[upper]).length / target_arm_length)
            target_quaternion = player[names[JOINTS[wrist][0]]].to_quaternion().normalized()
            source_quaternion = (source_basis @ armature.pose.bones[prefix + JOINTS[wrist][1]].matrix.to_quaternion().to_matrix()
                                 @ source_basis.inverted()).to_quaternion().normalized()
            expected = (source_quaternion @ source_rest_rotations[wrist].inverted()
                        @ target_rest[names[JOINTS[wrist][0]]].to_quaternion().normalized()).normalized()
            rotation_gap = target_quaternion.rotation_difference(expected).angle
            values["hand_rotation_gap"].append(math.degrees(min(rotation_gap, 2.0 * math.pi - rotation_gap)))
            sample["sides"][side] = {
                "wrist_gap": round(wrist_gap.length, 4),
                "elbow_gap": round(elbow_gap.length, 4),
                "src_wrist_xz": [round(mapped_offset(source_positions[wrist], source_hip)[axis], 4) for axis in (0, 2)],
                "dst_wrist_xz": [round(target_positions[wrist][axis] - target_hip[axis], 4) for axis in (0, 2)],
            }
        frame_samples.append(sample)
    root_motion = None
    if args.root_motion_fbx:
        existing = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(args.root_motion_fbx.resolve()))
        imported = [obj for obj in bpy.data.objects if obj not in existing and obj.type == "ARMATURE"]
        if len(imported) != 1:
            raise ValueError(f"Expected one root-motion armature, found {len(imported)}")
        motion_armature = imported[0]
        motion_names = list(motion_armature.pose.bones.keys())
        motion_roots = [bone.name for bone in motion_armature.data.bones if bone.parent is None]
        hip_name = next(name for name in motion_names if name.endswith("Hips"))
        motion_prefix = hip_name[:-4]
        motion_action = motion_armature.animation_data.action
        motion_first, motion_last = (round(value) for value in motion_action.frame_range)
        motion_fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
        world_hip_height = (source_axis @ (motion_armature.matrix_world.to_3x3()
                            @ motion_armature.data.bones[hip_name].matrix_local.translation)).y
        object_scale_to_target = target_hip_height / world_hip_height
        motion_local_hip_height = (source_axis @ motion_armature.data.bones[hip_name].matrix_local.translation).y
        motion_local_scale = target_hip_height / motion_local_hip_height
        positions = []
        object_positions = []
        root_positions = {name: [] for name in motion_roots}
        motion_local_poses = []
        for frame in range(motion_first, motion_last + 1):
            bpy.context.scene.frame_set(frame)
            positions.append((source_axis @ (motion_armature.matrix_world
                              @ motion_armature.pose.bones[hip_name].matrix.translation)) * object_scale_to_target)
            object_positions.append((source_axis @ motion_armature.matrix_world.translation) * object_scale_to_target)
            for name in motion_roots:
                root_positions[name].append((source_axis @ (motion_armature.matrix_world
                                             @ motion_armature.pose.bones[name].matrix.translation)) * object_scale_to_target)
            local_hip = motion_armature.pose.bones[hip_name].matrix.translation
            motion_local_poses.append({
                key: (source_axis @ (motion_armature.pose.bones[motion_prefix + source].matrix.translation
                                     - local_hip)) * motion_local_scale
                for key, (_, source) in JOINTS.items() if key in ("wrist_l", "wrist_r", "toe_l", "toe_r")
            })
        horizontal_steps = [math.hypot((b - a).x, (b - a).z) for a, b in zip(positions, positions[1:])]
        displacement = positions[-1] - positions[0]
        paired_count = min(len(motion_local_poses), len(trajectories["source"]["hip"]))
        phase_gaps = [statistics.median(
            (motion_local_poses[i][key] -
             (trajectories["source"][key][(i + shift) % paired_count]
              - trajectories["source"]["hip"][(i + shift) % paired_count])).length
            for i in range(paired_count) for key in ("wrist_l", "wrist_r", "toe_l", "toe_r")
        ) for shift in range(paired_count)]
        root_motion = {
            "frames": [motion_first, motion_last],
            "object_scale_to_target": round(object_scale_to_target, 6),
            "seconds_between_first_last": round((motion_last - motion_first) / motion_fps, 4),
            "displacement_xz": [round(displacement.x, 4), round(displacement.z, 4)],
            "net_horizontal_distance": round(math.hypot(displacement.x, displacement.z), 4),
            "path_horizontal_distance": round(sum(horizontal_steps), 4),
            "net_speed": round(math.hypot(displacement.x, displacement.z) * motion_fps / (motion_last - motion_first), 4),
            "step_distance": summarize(horizontal_steps),
            "best_pose_phase_shift_frames": min(range(paired_count), key=lambda i: phase_gaps[i]),
            "best_pose_median_gap": round(min(phase_gaps), 4),
            "hip_first_last": [[round(value, 4) for value in position] for position in (positions[0], positions[-1])],
            "object_first_last": [[round(value, 4) for value in position] for position in (object_positions[0], object_positions[-1])],
            "root_first_last": {
                name: [[round(value, 4) for value in position] for position in (values[0], values[-1])]
                for name, values in root_positions.items()
            },
        }
    foot_cycle = {}
    loop_seam = {}
    for kind, joint_paths in trajectories.items():
        foot_cycle[kind] = {}
        loop_seam[kind] = {}
        for key, path in joint_paths.items():
            per_frame = [(b - a).length for a, b in zip(path, path[1:])]
            loop_seam[kind][key] = {
                "first_last_distance": round((path[-1] - path[0]).length, 4),
                "median_frame_distance": round(statistics.median(per_frame), 4),
            }
            if not key.startswith("toe"):
                continue
            minimum_y = min(point.y for point in path)
            contact = [i for i, point in enumerate(path) if point.y <= minimum_y + 0.025]
            contact_set = set(contact)
            stance_speeds = [math.hypot((path[i + 1] - path[i]).x, (path[i + 1] - path[i]).z) * fps
                             for i in range(len(path) - 1) if i in contact_set and i + 1 in contact_set]
            foot_cycle[kind][key] = {
                "toe_height": summarize([point.y for point in path]),
                "toe_x_range": [round(min(point.x for point in path), 4), round(max(point.x for point in path), 4)],
                "toe_z_range": [round(min(point.z for point in path), 4), round(max(point.z for point in path), 4)],
                "low_frames": [first + i for i in contact],
                "low_phase_horizontal_speed": summarize(stance_speeds) if stance_speeds else None,
            }
    report = {
        "source": str(args.fbx), "clip": str(args.clip), "frames": [first, last],
        "fps": fps, "duration": duration, "source_to_target_scale": round(scale, 6),
        "rest_positions": {
            key: {
                "source_scaled_from_hip": [round(value, 4) for value in
                                           mapped_offset(source_rest_positions[key], source_rest_positions["hip"])],
                "target_from_hip": [round(value, 4) for value in
                                    (target_rest_positions[key] - target_rest_positions["hip"])],
            }
            for key in JOINTS
        },
        "rest_segments": rests,
        "summary": {side: {name: summarize(values) for name, values in categories.items()}
                    for side, categories in measures.items()},
        "wrist_separation": {name: summarize(values) for name, values in separation.items()},
        "chest_position_gap": summarize(chest_gaps),
        "joint_position_gap": {key: summarize(values) for key, values in joint_gaps.items()},
        "root_motion": root_motion,
        "foot_cycle": foot_cycle,
        "loop_seam": loop_seam,
        "sampled_frames": frame_samples,
    }
    print("ANALYSIS_JSON " + json.dumps(report, ensure_ascii=False))


if __name__ == "__main__":
    measure()
