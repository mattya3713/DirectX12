"""Bake the source run's hand targets onto the Player's shoulder and arm chains."""

import argparse
import math
import os
import struct
import sys
import tempfile
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip
import import_mixamo
import make_player_run_hybrid


HEADER = struct.Struct("<4s3If")
KEY = struct.Struct("<f3f4f3f")


def build_worlds(bones, tracks, frame_index):
    worlds = []
    for index, bone in enumerate(bones):
        key = tracks[index][frame_index] if index in tracks else None
        if key is None:
            position, rotation, scale = bone["position"], bone["rotation"], Vector(bone["scale"])
        else:
            position = Vector(key[1:4])
            rotation = Quaternion((key[7], *key[4:7])).normalized()
            scale = Vector(key[8:11])
        local = Matrix.Translation(position) @ rotation.to_matrix().to_4x4() @ Matrix.Diagonal((*scale, 1.0))
        parent = bone["parent"]
        worlds.append(worlds[parent] @ local if parent >= 0 else local)
    return worlds


def set_world_rotation(bones, tracks, frame_index, worlds, index, world_rotation):
    parent = bones[index]["parent"]
    local_rotation = (worlds[parent].to_quaternion().inverted() @ world_rotation).normalized() if parent >= 0 else world_rotation
    key = tracks[index][frame_index]
    tracks[index][frame_index] = (*key[:4], local_rotation.x, local_rotation.y,
                                  local_rotation.z, local_rotation.w, *key[8:])


def aim_child(bones, tracks, frame_index, worlds, joint, child, direction):
    current = worlds[child].translation - worlds[joint].translation
    if current.length < 1e-6 or direction.length < 1e-6:
        raise ValueError("Degenerate shoulder or arm segment")
    delta = current.rotation_difference(direction)
    desired = (delta @ worlds[joint].to_quaternion()).normalized()
    set_world_rotation(bones, tracks, frame_index, worlds, joint, desired)
    return build_worlds(bones, tracks, frame_index)


def solve_elbow(start, goal, upper_length, lower_length, pole):
    toward = goal - start
    distance = toward.length
    if distance < 1e-5:
        raise ValueError("Wrist target coincides with upper-arm root")
    maximum = (upper_length + lower_length) * 0.998
    minimum = abs(upper_length - lower_length) + 0.001
    reached = start + toward.normalized() * min(max(distance, minimum), maximum)
    direction = (reached - start).normalized()
    clamped_distance = (reached - start).length
    along = (upper_length * upper_length - lower_length * lower_length
             + clamped_distance * clamped_distance) / (2.0 * clamped_distance)
    bend = math.sqrt(max(0.0, upper_length * upper_length - along * along))
    perpendicular = pole - direction * pole.dot(direction)
    if perpendicular.length < 1e-5:
        perpendicular = direction.cross(Vector((0.0, 1.0, 0.0)))
    if perpendicular.length < 1e-5:
        perpendicular = direction.cross(Vector((1.0, 0.0, 0.0)))
    elbow = start + direction * along + perpendicular.normalized() * bend
    return reached, elbow, distance - clamped_distance


def encode(tracks, duration, name, bone_count):
    name_bytes = name.encode("ascii")
    payload = bytearray(HEADER.pack(b"MCLP", 2, len(tracks), len(name_bytes), duration))
    for index, keys in tracks.items():
        payload.extend(struct.pack("<II", index, len(keys)))
        for key in keys:
            payload.extend(KEY.pack(*key))
    payload.extend(name_bytes)
    import_mixamo.validate_clip(payload, name, bone_count)
    return payload


def aim_swords(skeleton_path, bones, tracks, directions, mode):
    data, vertex_offset, index_offset, raw_bones, slots, submeshes = adjust_player_sword_grip.load(skeleton_path)
    slot_offset = index_offset + adjust_player_sword_grip.HEADER.unpack_from(data)[3] * 4 + len(raw_bones) * adjust_player_sword_grip.BONE.size
    index_cursor = 0
    for submesh_index, (_, index_count, _) in enumerate(submeshes):
        indices = struct.unpack_from(f"<{index_count}I", data, index_offset + index_cursor * 4)
        index_cursor += index_count
        if submesh_index < len(submeshes) - 2:
            continue
        hand_indices = {slots[struct.unpack_from("<H", data, vertex_offset + vertex_index * 56 + 32)[0]]
                        for vertex_index in indices}
        if len(hand_indices) != 1:
            raise ValueError("Sword mesh must have one hand bone")
        hand_index = hand_indices.pop()
        side = bones[hand_index]["name"].removeprefix("player_Hand_")
        if side not in directions:
            raise ValueError("Sword mesh is not attached to a Player hand")
        local_points = []
        for vertex_index in indices:
            vertex_base = vertex_offset + vertex_index * 56
            raw_point = Vector(struct.unpack_from("<3f", data, vertex_base))
            slot_index = struct.unpack_from("<H", data, vertex_base + 32)[0]
            offset_values = adjust_player_sword_grip.SLOT.unpack_from(
                data, slot_offset + slot_index * adjust_player_sword_grip.SLOT.size)[1:]
            offset = Matrix(tuple(offset_values[row * 4:(row + 1) * 4] for row in range(4))).transposed()
            local_points.append(offset.to_3x3() @ raw_point + offset.translation)
        blade_local = max(local_points, key=lambda point: point.length_squared).normalized()
        desired = Vector(directions[side]).normalized()
        base_rotation = build_worlds(bones, tracks, 0)[hand_index].to_quaternion().normalized()
        corrections = []
        for frame_index, key in enumerate(tracks[hand_index]):
            hand_rotation = (build_worlds(bones, tracks, frame_index)[hand_index].to_quaternion().normalized()
                             if mode == "dynamic" else base_rotation)
            correction = blade_local.rotation_difference(hand_rotation.inverted() @ desired)
            corrections.append(correction)
            original = Quaternion((key[7], *key[4:7])).normalized()
            corrected = (original @ (correction if mode == "dynamic" else corrections[0])).normalized()
            tracks[hand_index][frame_index] = (*key[:4], corrected.x, corrected.y,
                                               corrected.z, corrected.w, *key[8:])
        dots = [((build_worlds(bones, tracks, frame_index)[hand_index].to_quaternion() @ blade_local).normalized()
                 .dot(desired)) for frame_index in range(len(tracks[hand_index]))]
        print(f"BLADE_AIM {side} correction_degrees={min(math.degrees(q.angle) for q in corrections):.2f}"
              f"..{max(math.degrees(q.angle) for q in corrections):.2f} min_direction_dot={min(dots):.4f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fbx", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--wrist-mode", choices=("legacy-world", "source-local"), default="legacy-world")
    parser.add_argument("--wrist-reference", type=Path)
    parser.add_argument("--right-blade-direction", nargs=3, type=float)
    parser.add_argument("--left-blade-direction", nargs=3, type=float)
    parser.add_argument("--blade-aim-mode", choices=("static", "dynamic"), default="static")
    parser.add_argument("--end-frame", type=int)
    parser.add_argument("--close-loop", action="store_true")
    parser.add_argument("--pole-mode", choices=("source", "cyclic"), default="source")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if (args.right_blade_direction is None) != (args.left_blade_direction is None):
        parser.error("Both blade directions must be provided together")
    if args.right_blade_direction is not None:
        for direction in (args.right_blade_direction, args.left_blade_direction):
            if not all(math.isfinite(component) for component in direction) or sum(component ** 2 for component in direction) < 1e-8:
                parser.error("Blade directions must be finite nonzero vectors")
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.base)
    tracks = {index: list(keys) for index, keys in tracks.items()}
    names = {bone["name"]: index for index, bone in enumerate(bones)}
    chest = names["player_Spine2"]
    hip = names["player_Wast"]
    chains = {
        side: tuple(names[f"player_{part}_{side}"] for part in ("Shoulder", "UpperArm", "Forearm", "Hand"))
        for side in ("L", "R")
    }
    frame_times = [key[0] for key in tracks[hip]]
    reference_tracks = None
    if args.wrist_reference is not None:
        reference_tracks, reference_duration = make_player_run_hybrid.read_clip(args.wrist_reference)
        if (abs(reference_duration - duration) > 0.001 or
                [key[0] for key in reference_tracks[hip]] != frame_times):
            raise ValueError("Wrist reference must match the base clip timing")
    if any(len(tracks[index]) != len(frame_times) for chain in chains.values() for index in chain):
        raise ValueError("Shoulder and arm tracks must match the hip frame count")
    armature, prefix, action = import_mixamo.load_source_rig(args.fbx)
    first, last = (round(value) for value in action.frame_range)
    if args.end_frame is not None:
        if args.end_frame < first or args.end_frame > last:
            parser.error(f"End frame {args.end_frame} is outside {first}..{last}")
        last = args.end_frame
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    if len(frame_times) != last - first + 1 or abs(duration - len(frame_times) / fps) > 0.01:
        raise ValueError("Source and base clip do not have the same frame cadence")
    source_rest = armature.data.bones
    vertical = source_rest[prefix + "Head"].matrix_local.translation - source_rest[prefix + "Hips"].matrix_local.translation
    source_axis = import_mixamo.AXIS_Y_UP if vertical.y > abs(vertical.z) else import_mixamo.AXIS_Z_UP
    target_rest = build_worlds(bones, tracks={}, frame_index=0)
    source_hip_height = (source_axis @ source_rest[prefix + "Hips"].matrix_local.translation).y
    scale = target_rest[hip].translation.y / source_hip_height
    if scale <= 0 or not math.isfinite(scale):
        raise ValueError("Invalid source-to-Player scale")
    bind_lengths = {}
    for side, (_, upper, elbow, wrist) in chains.items():
        bind_lengths[side] = ((target_rest[elbow].translation - target_rest[upper].translation).length,
                              (target_rest[wrist].translation - target_rest[elbow].translation).length)
    errors = {side: [] for side in chains}
    clamped = {side: 0 for side in chains}
    raw_poles = {side: [] for side in chains}
    for frame_index in range(len(frame_times)):
        bpy.context.scene.frame_set(first + frame_index)
        source_pose = armature.pose.bones
        for side in chains:
            prefix_side = "Left" if side == "L" else "Right"
            upper = source_axis @ source_pose[prefix + prefix_side + "Arm"].matrix.translation
            elbow = source_axis @ source_pose[prefix + prefix_side + "ForeArm"].matrix.translation
            wrist = source_axis @ source_pose[prefix + prefix_side + "Hand"].matrix.translation
            direction = wrist - upper
            pole = elbow - upper
            pole -= direction * (pole.dot(direction) / direction.length_squared)
            if pole.length < 1e-5:
                raise ValueError(f"Degenerate source elbow pole: {side} frame {frame_index}")
            raw_poles[side].append(pole.normalized())
    cyclic_poles = {}
    for side, raw in raw_poles.items():
        if args.pole_mode == "source":
            cyclic_poles[side] = raw
            continue
        smoothed = raw[:]
        for _ in range(12):
            previous = smoothed[-1]
            smoothed = []
            for pole in raw:
                if pole.dot(previous) < 0.0:
                    pole = -pole
                current = (pole * 0.4 + previous * 0.6).normalized()
                smoothed.append(current)
                previous = current
        cyclic_poles[side] = smoothed
    for frame_index, time in enumerate(frame_times):
        bpy.context.scene.frame_set(first + frame_index)
        source_pose = armature.pose.bones
        source_chest = source_axis @ source_pose[prefix + "Spine2"].matrix.translation
        worlds = build_worlds(bones, tracks, frame_index)
        target_chest = worlds[chest].translation
        for side, chain in chains.items():
            shoulder, upper, elbow, wrist = chain
            prefix_side = "Left" if side == "L" else "Right"
            source_upper = source_axis @ source_pose[prefix + prefix_side + "Arm"].matrix.translation
            source_wrist = source_axis @ source_pose[prefix + prefix_side + "Hand"].matrix.translation
            mapped = lambda position: target_chest + Vector((
                (position.x - source_chest.x) * scale,
                (position.y - source_chest.y) * scale,
                (position.z - source_chest.z) * scale,
            ))
            desired_upper = mapped(source_upper)
            desired_wrist = mapped(source_wrist)
            original_wrist_rotation = (build_worlds(bones, reference_tracks, frame_index)[wrist]
                                       if reference_tracks is not None else worlds[wrist]).to_quaternion().normalized()
            if args.wrist_mode == "source-local":
                source_forearm_bone = source_pose[prefix + prefix_side + "ForeArm"]
                source_hand_bone = source_pose[prefix + prefix_side + "Hand"]
                rest_forearm = source_rest[prefix + prefix_side + "ForeArm"].matrix_local
                rest_hand = source_rest[prefix + prefix_side + "Hand"].matrix_local
                rest_local = (rest_forearm.inverted() @ rest_hand).to_quaternion().normalized()
                pose_local = (source_forearm_bone.matrix.inverted() @ source_hand_bone.matrix).to_quaternion().normalized()
                wrist_local = (bones[wrist]["rotation"] @ rest_local.inverted() @ pose_local).normalized()
            worlds = aim_child(bones, tracks, frame_index, worlds, shoulder, upper,
                               desired_upper - worlds[shoulder].translation)
            start = worlds[upper].translation
            pole = cyclic_poles[side][frame_index]
            goal, desired_joint, reach_error = solve_elbow(start, desired_wrist, *bind_lengths[side], pole)
            if reach_error > 1e-5:
                clamped[side] += 1
            worlds = aim_child(bones, tracks, frame_index, worlds, upper, elbow, desired_joint - start)
            worlds = aim_child(bones, tracks, frame_index, worlds, elbow, wrist,
                               goal - worlds[elbow].translation)
            if args.wrist_mode == "source-local":
                key = tracks[wrist][frame_index]
                tracks[wrist][frame_index] = (*key[:4], wrist_local.x, wrist_local.y,
                                               wrist_local.z, wrist_local.w, *key[8:])
            else:
                set_world_rotation(bones, tracks, frame_index, worlds, wrist, original_wrist_rotation)
            worlds = build_worlds(bones, tracks, frame_index)
            errors[side].append((worlds[wrist].translation - desired_wrist).length)
    if args.right_blade_direction is not None:
        aim_swords(args.skeleton, bones, tracks, {
            "R": args.right_blade_direction,
            "L": args.left_blade_direction,
        }, args.blade_aim_mode)
    if args.close_loop:
        for keys in tracks.values():
            keys.append((duration, *keys[0][1:]))
    output = encode(tracks, duration, args.name, len(bones))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(dir=args.output.parent, suffix=".mclp.tmp", delete=False) as file:
            temporary_path = Path(file.name)
            file.write(output)
            file.flush()
            os.fsync(file.fileno())
        if args.output.exists():
            raise FileExistsError(args.output)
        os.replace(temporary_path, args.output)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
    print(f"RETARGET_WROTE {args.output} frames={len(frame_times)} duration={duration:.3f} "
          f"max_wrist_error_L={max(errors['L']):.5f} max_wrist_error_R={max(errors['R']):.5f} "
          f"reach_clamped_L={clamped['L']} reach_clamped_R={clamped['R']}")


if __name__ == "__main__":
    main()
