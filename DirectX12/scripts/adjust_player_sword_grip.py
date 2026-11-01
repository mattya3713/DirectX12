"""Inspect or rotate the two rigid sword meshes around their bind-pose hands."""

import argparse
import math
import struct
from pathlib import Path


HEADER = struct.Struct("<4s8I2f")
VERTEX_SIZE = 56
BONE = struct.Struct("<64si3f4f3f")
SLOT = struct.Struct("<i16f")
SUBMESH = struct.Struct("<128sII")


def rotate(quaternion, vector):
    x, y, z, w = quaternion
    vx, vy, vz = vector
    cross = (y * vz - z * vy, z * vx - x * vz, x * vy - y * vx)
    t = tuple(2.0 * component for component in cross)
    cross2 = (y * t[2] - z * t[1], z * t[0] - x * t[2], x * t[1] - y * t[0])
    return tuple(vector[i] + w * t[i] + cross2[i] for i in range(3))


def multiply(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    )


def load(path):
    data = bytearray(path.read_bytes())
    magic, version, vertex_count, index_count, bone_count, submesh_count, slot_count, *_ = HEADER.unpack_from(data)
    if magic != b"MSKN" or version != 4 or vertex_count > 65536 or bone_count > 1024:
        raise ValueError("Unexpected Player MSKN format")
    vertex_offset = HEADER.size
    index_offset = vertex_offset + vertex_count * VERTEX_SIZE
    bone_offset = index_offset + index_count * 4
    slot_offset = bone_offset + bone_count * BONE.size
    submesh_offset = slot_offset + slot_count * SLOT.size
    if submesh_offset + submesh_count * SUBMESH.size != len(data):
        raise ValueError("Unexpected MSKN payload length")
    bones = []
    for index in range(bone_count):
        values = BONE.unpack_from(data, bone_offset + index * BONE.size)
        bones.append((values[0].split(b"\0", 1)[0].decode(), values[1], values[2:5], values[5:9]))
    slots = [SLOT.unpack_from(data, slot_offset + i * SLOT.size)[0] for i in range(slot_count)]
    submeshes = [SUBMESH.unpack_from(data, submesh_offset + i * SUBMESH.size) for i in range(submesh_count)]
    return data, vertex_offset, index_offset, bones, slots, submeshes


def world_bones(bones):
    worlds = []
    for _, parent, position, rotation in bones:
        if parent < 0:
            worlds.append((position, rotation))
            continue
        parent_position, parent_rotation = worlds[parent]
        local = rotate(parent_rotation, position)
        worlds.append((tuple(parent_position[i] + local[i] for i in range(3)), multiply(parent_rotation, rotation)))
    return worlds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--right-yaw", type=float, default=0.0)
    parser.add_argument("--left-yaw", type=float, default=0.0)
    args = parser.parse_args()
    if not math.isfinite(args.right_yaw) or not math.isfinite(args.left_yaw):
        parser.error("Angles must be finite")
    if args.output and args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    data, vertex_offset, index_offset, bones, slots, submeshes = load(args.input)
    worlds = world_bones(bones)
    index_cursor = 0
    selected = []
    other_vertices = set()
    for submesh_index, (material, index_count, _) in enumerate(submeshes):
        vertex_indices = set(struct.unpack_from(f"<{index_count}I", data, index_offset + index_cursor * 4))
        index_cursor += index_count
        if submesh_index < len(submeshes) - 2:
            other_vertices.update(vertex_indices)
            continue
        name = material.split(b"\0", 1)[0].decode()
        influences = set()
        for vertex_index in vertex_indices:
            if vertex_index >= (index_offset - vertex_offset) // VERTEX_SIZE:
                raise ValueError("Sword vertex index outside model")
            base = vertex_offset + vertex_index * VERTEX_SIZE
            slot_index = struct.unpack_from("<H", data, base + 32)[0]
            weight = struct.unpack_from("<f", data, base + 40)[0]
            if slot_index >= len(slots) or abs(weight - 1.0) > 1e-5:
                raise ValueError("Sword mesh is not rigidly attached")
            influences.add(slots[slot_index])
        if len(influences) != 1:
            raise ValueError("Sword mesh has multiple hand bones")
        hand_index = influences.pop()
        hand_name = bones[hand_index][0]
        if hand_name not in {"player_Hand_R", "player_Hand_L"}:
            raise ValueError(f"Sword is attached to {hand_name}, not a hand")
        side = hand_name[-1]
        pivot = worlds[hand_index][0]
        angle = args.right_yaw if side == "R" else args.left_yaw
        points = [struct.unpack_from("<3f", data, vertex_offset + i * VERTEX_SIZE) for i in vertex_indices]
        bounds = tuple((min(point[axis] for point in points), max(point[axis] for point in points)) for axis in range(3))
        print(f"{side} submesh={submesh_index} material={name} vertices={len(vertex_indices)} hand={hand_index} pivot={pivot} bounds={bounds} yaw={angle}")
        selected.append((vertex_indices, pivot, angle))
    if not args.output:
        return
    if len(selected) != 2 or selected[0][0] & selected[1][0] or any(vertices & other_vertices for vertices, _, _ in selected):
        raise ValueError("Expected two disjoint sword meshes")
    for vertices, pivot, angle in selected:
        cosine = math.cos(math.radians(angle))
        sine = math.sin(math.radians(angle))
        for vertex_index in vertices:
            base = vertex_offset + vertex_index * VERTEX_SIZE
            x, y, z = struct.unpack_from("<3f", data, base)
            normal_x, normal_y, normal_z = struct.unpack_from("<3f", data, base + 12)
            x -= pivot[0]
            z -= pivot[2]
            struct.pack_into("<3f", data, base, pivot[0] + cosine * x + sine * z, y, pivot[2] - sine * x + cosine * z)
            struct.pack_into("<3f", data, base + 12, cosine * normal_x + sine * normal_z, normal_y, -sine * normal_x + cosine * normal_z)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    print(f"WROTE {args.output}")


if __name__ == "__main__":
    main()
