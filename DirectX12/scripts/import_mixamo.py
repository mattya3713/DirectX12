"""Retarget a Mixamo FBX action to the Player MSKN skeleton and write MCLP v2."""

import argparse
import math
import os
import re
import struct
import tempfile
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector


BONE_MAP = {
    "player_Wast": "Hips",
    "player_Spine": "Spine",
    "player_Spine1": "Spine1",
    "player_Spine2": "Spine2",
    "player_Neck": "Neck",
    "player_Head": "Head",
    "player_Shoulder_L": "LeftShoulder",
    "player_UpperArm_L": "LeftArm",
    "player_Forearm_L": "LeftForeArm",
    "player_Hand_L": "LeftHand",
    "player_Shoulder_R": "RightShoulder",
    "player_UpperArm_R": "RightArm",
    "player_Forearm_R": "RightForeArm",
    "player_Hand_R": "RightHand",
    "player_UpperLeg_L": "LeftUpLeg",
    "player_Foreleg_L": "LeftLeg",
    "player_Foot_L": "LeftFoot",
    "player_Toe_L": "LeftToeBase",
    "player_UpperLeg_R": "RightUpLeg",
    "player_Foreleg_R": "RightLeg",
    "player_Foot_R": "RightFoot",
    "player_Toe_R": "RightToeBase",
}
AXIS_Y_UP = Matrix(((1, 0, 0), (0, 1, 0), (0, 0, -1)))
AXIS_Z_UP = Matrix(((1, 0, 0), (0, 0, 1), (0, 1, 0)))
KEY_FORMAT = "<f3f4f3f"
KEY_SIZE = struct.calcsize(KEY_FORMAT)

UE_BONE_MAP = {
    "pelvis": "Hips", "spine_01": "Spine", "spine_03": "Spine1",
    "spine_05": "Spine2", "neck_02": "Neck", "head": "Head",
}
for _side, _label in (("l", "Left"), ("r", "Right")):
    for _ue, _mixamo in (("clavicle", "Shoulder"), ("upperarm", "Arm"),
                         ("lowerarm", "ForeArm"), ("hand", "Hand"),
                         ("thigh", "UpLeg"), ("calf", "Leg"),
                         ("foot", "Foot"), ("ball", "ToeBase"),
                         ("middle_01", "HandMiddle1"), ("index_01", "HandIndex1"),
                         ("pinky_01", "HandPinky1")):
        UE_BONE_MAP[f"{_ue}_{_side}"] = _label + _mixamo


def load_source_rig(path):
    previous = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(path.resolve()))
    imported = [obj for obj in bpy.data.objects if obj not in previous and obj.type == "ARMATURE"]
    if len(imported) != 1:
        raise ValueError("Expected one source armature")
    armature = imported[0]
    if "pelvis" in armature.data.bones and "spine_05" in armature.data.bones:
        missing = set(UE_BONE_MAP) - set(armature.data.bones.keys())
        if missing:
            raise ValueError("UE source lacks bones: " + ", ".join(sorted(missing)))
        for original, canonical in UE_BONE_MAP.items():
            armature.data.bones[original].name = canonical
    return select_rig()


def read_skeleton(path):
    data = path.read_bytes()
    header_format = "<4s8I2f"
    header_size = struct.calcsize(header_format)
    if len(data) < header_size:
        raise ValueError("MSKN header is truncated")
    header = struct.unpack_from(header_format, data)
    if header[0] != b"MSKN" or header[1] != 4:
        raise ValueError("Expected Player MSKN v4")
    offset = header_size + header[2] * 56 + header[3] * 4
    count = header[4]
    if count == 0 or offset + count * 108 > len(data):
        raise ValueError("MSKN bone table is truncated")
    bones = []
    for index in range(count):
        values = struct.unpack_from("<64si3f4f3f", data, offset + index * 108)
        name = values[0].split(b"\0", 1)[0].decode("utf-8")
        parent = values[1]
        if not name or parent >= index or parent < -1:
            raise ValueError(f"Invalid target bone at index {index}")
        bones.append({
            "name": name,
            "parent": parent,
            "position": Vector(values[2:5]),
            "rotation": Quaternion((values[8], *values[5:8])),
            "scale": values[9:12],
        })
    return bones


def select_rig():
    required = set(BONE_MAP.values())
    candidates = []
    for obj in bpy.data.objects:
        if obj.type != "ARMATURE":
            continue
        names = set(obj.pose.bones.keys())
        prefixes = {name[:-4] for name in names if name.endswith("Hips")}
        for prefix in prefixes:
            if all(prefix + name in names for name in required):
                candidates.append((obj, prefix))
    if len(candidates) != 1:
        raise ValueError(f"Expected one Mixamo armature with {len(required)} mapped bones; found {len(candidates)}")
    armature, prefix = candidates[0]
    action = armature.animation_data.action if armature.animation_data else None
    if action is None:
        raise ValueError("Mixamo armature has no active animation action")
    return armature, prefix, action


def build_clip(armature, prefix, action, bones, clip_name, keep_hip_motion, start_frame, end_frame=None, close_loop=False):
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    missing = sorted(set(BONE_MAP) - set(names))
    if missing:
        raise ValueError("Target MSKN lacks bones: " + ", ".join(missing))
    source_for_target = {names[target]: prefix + source for target, source in BONE_MAP.items()}
    rest_rotations = []
    rest_matrices = []
    for bone in bones:
        parent = bone["parent"]
        rest_rotations.append((rest_rotations[parent] @ bone["rotation"] if parent >= 0
                               else bone["rotation"]).normalized())
        local = Matrix.Translation(bone["position"]) @ bone["rotation"].to_matrix().to_4x4()
        rest_matrices.append(rest_matrices[parent] @ local if parent >= 0 else local)
    source_rest = armature.data.bones
    source_pose = armature.pose.bones
    hip_rest = source_rest[prefix + "Hips"].matrix_local.translation
    head_rest = source_rest[prefix + "Head"].matrix_local.translation
    vertical = head_rest - hip_rest
    if vertical.y > max(abs(vertical.z), 1e-6):
        source_axis = AXIS_Y_UP
    elif vertical.z > max(abs(vertical.y), 1e-6):
        source_axis = AXIS_Z_UP
    else:
        raise ValueError("Expected a Y-up or Z-up Mixamo skeleton")
    source_rest_rotations = {
        name: (source_axis @ source_rest[name].matrix_local.to_quaternion().to_matrix()
               @ source_axis).to_quaternion().normalized()
        for name in source_for_target.values()
    }
    leg_alignments = {}
    for side in ("L", "R"):
        source_side = "Left" if side == "L" else "Right"
        for part, child, source_part, source_child in (
            ("UpperLeg", "Foreleg", "UpLeg", "Leg"),
            ("Foreleg", "Foot", "Leg", "Foot"),
            ("Foot", "Toe", "Foot", "ToeBase"),
        ):
            target_name = f"player_{part}_{side}"
            target_vector = (rest_matrices[names[f"player_{child}_{side}"]].translation
                             - rest_matrices[names[target_name]].translation)
            source_vector = source_axis @ (
                source_rest[prefix + source_side + source_child].matrix_local.translation
                - source_rest[prefix + source_side + source_part].matrix_local.translation
            )
            if min(target_vector.length, source_vector.length) < 1e-6:
                raise ValueError(f"Zero-length leg segment: {target_name}")
            leg_alignments[target_name] = source_vector.rotation_difference(target_vector)
        leg_alignments[f"player_Toe_{side}"] = leg_alignments[f"player_Foot_{side}"]
    first = round(action.frame_range[0])
    last = round(action.frame_range[1])
    if start_frame is not None:
        if start_frame < first or start_frame > last:
            raise ValueError(f"Start frame {start_frame} is outside the action range {first}..{last}")
        first = start_frame
    if end_frame is not None:
        if end_frame < first or end_frame > last:
            raise ValueError(f"End frame {end_frame} is outside the range {first}..{last}")
        last = end_frame
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    if not math.isfinite(fps) or fps <= 0 or first < 0 or last < first:
        raise ValueError("Invalid animation frame range or FPS")
    hip_index = names["player_Wast"]
    source_hip_height = (source_axis @ hip_rest).y
    target_hip_height = rest_matrices[hip_index].translation.y
    if source_hip_height <= 0 or target_hip_height <= 0:
        raise ValueError("Expected upright Mixamo and Player skeletons")
    hip_scale = target_hip_height / source_hip_height
    tracks = {index: [] for index in source_for_target}
    for frame in range(first, last + 1):
        bpy.context.scene.frame_set(frame)
        pose_world = []
        for index, bone in enumerate(bones):
            parent = bone["parent"]
            parent_rotation = pose_world[parent] if parent >= 0 else Quaternion()
            position = bone["position"].copy()
            rotation = bone["rotation"].copy()
            source_name = source_for_target.get(index)
            if source_name is not None:
                source_rotation = (source_axis @ source_pose[source_name].matrix.to_quaternion().to_matrix()
                                   @ source_axis).to_quaternion().normalized()
                if bone["name"] in leg_alignments:
                    source_delta = source_rotation @ source_rest_rotations[source_name].inverted()
                    alignment = leg_alignments[bone["name"]]
                    desired_world = (alignment @ source_delta @ alignment.inverted()
                                     @ rest_rotations[index]).normalized()
                else:
                    desired_world = (rest_rotations[index] @ source_rest_rotations[source_name].inverted()
                                     @ source_rotation).normalized()
                rotation = (parent_rotation.inverted() @ desired_world).normalized()
                if index == hip_index:
                    hip_offset = source_axis @ ((source_pose[source_name].matrix.translation
                                          - source_rest[source_name].matrix_local.translation) * hip_scale)
                    if not keep_hip_motion:
                        hip_offset.x = 0.0
                        hip_offset.z = 0.0
                    position += hip_offset
                values = ((frame - first) / fps, *position, rotation.x, rotation.y,
                          rotation.z, rotation.w, *bone["scale"])
                if not all(math.isfinite(value) for value in values):
                    raise ValueError(f"Non-finite key: {bone['name']} frame {frame}")
                tracks[index].append(struct.pack(KEY_FORMAT, *values))
            pose_world.append((parent_rotation @ rotation).normalized())
    encoded_name = clip_name.encode("utf-8")
    duration = (last - first + 1) / fps
    if close_loop:
        for keys in tracks.values():
            first_key = struct.unpack(KEY_FORMAT, keys[0])
            keys.append(struct.pack(KEY_FORMAT, duration, *first_key[1:]))
    payload = bytearray(struct.pack("<4s3If", b"MCLP", 2, len(tracks), len(encoded_name), duration))
    for index, keys in tracks.items():
        payload.extend(struct.pack("<2I", index, len(keys)))
        for key in keys:
            payload.extend(key)
    payload.extend(encoded_name)
    return bytes(payload), len(tracks), len(next(iter(tracks.values()))), duration


def validate_clip(data, clip_name, bone_count):
    magic, version, track_count, name_length, duration = struct.unpack_from("<4s3If", data)
    if magic != b"MCLP" or version != 2 or duration <= 0 or not math.isfinite(duration):
        raise ValueError("Invalid MCLP header")
    offset = 20
    seen = set()
    for _ in range(track_count):
        index, count = struct.unpack_from("<2I", data, offset)
        offset += 8
        if index >= bone_count or index in seen or count == 0:
            raise ValueError("Invalid MCLP bone track")
        seen.add(index)
        previous = -1.0
        for _ in range(count):
            if offset + KEY_SIZE > len(data):
                raise ValueError("Truncated MCLP keyframe")
            values = struct.unpack_from(KEY_FORMAT, data, offset)
            if not all(math.isfinite(value) for value in values) or values[0] <= previous:
                raise ValueError("Invalid MCLP keyframe")
            previous = values[0]
            offset += KEY_SIZE
    if data[offset:] != clip_name.encode("utf-8") or len(data) - offset != name_length:
        raise ValueError("Invalid MCLP clip name or trailing data")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--clip-name", required=True)
    parser.add_argument("--keep-hip-motion", action="store_true")
    parser.add_argument("--start-frame", type=int)
    parser.add_argument("--end-frame", type=int)
    parser.add_argument("--close-loop", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", args.clip_name):
        parser.error("clip name must use ASCII letters, digits and underscores, starting with a letter")
    if not args.fbx.is_file() or not args.skeleton.is_file():
        parser.error("FBX or MSKN input does not exist")
    if args.output.exists() and not args.force and not args.dry_run:
        parser.error(f"output already exists: {args.output} (use --force to replace)")
    armature, prefix, action = load_source_rig(args.fbx)
    bones = read_skeleton(args.skeleton)
    clip, track_count, frame_count, duration = build_clip(
        armature, prefix, action, bones, args.clip_name, args.keep_hip_motion,
        args.start_frame, args.end_frame, args.close_loop
    )
    validate_clip(clip, args.clip_name, len(bones))
    if not args.dry_run:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        temporary_path = None
        try:
            with tempfile.NamedTemporaryFile(dir=args.output.parent, suffix=".mclp.tmp", delete=False) as temp:
                temporary_path = Path(temp.name)
                temp.write(clip)
                temp.flush()
                os.fsync(temp.fileno())
            if args.output.exists() and not args.force:
                raise FileExistsError(args.output)
            os.replace(temporary_path, args.output)
        finally:
            if temporary_path is not None:
                temporary_path.unlink(missing_ok=True)
    mode = "CHECK" if args.dry_run else "WROTE"
    print(f"MIXAMO_IMPORT_{mode} {args.output} clip={args.clip_name} "
          f"tracks={track_count} frames={frame_count} duration={duration:.3f}s "
          f"hip_motion={'keep' if args.keep_hip_motion else 'in_place'}")


if __name__ == "__main__":
    import sys

    try:
        arguments = sys.argv[sys.argv.index("--") + 1:]
        sys.argv = [sys.argv[0], *arguments]
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(f"MIXAMO_IMPORT_ERROR: {error}") from error
