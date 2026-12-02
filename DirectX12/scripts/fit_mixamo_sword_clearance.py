"""Move an arm around head-surface intersections while preserving blade orientation."""

import math
import struct

import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import adjust_player_sword_grip as mesh
import analyze_dual_sword_retarget as fk
import make_player_run_hybrid as mclp
import retarget_dual_sword_arms as arms


# Player model units. Search in 2 mm steps and allow 2 mm around each surface.
STEP = .002
LIMIT = .10
MARGIN = .002
FADE_KEYS = 3


def surfaces(skeleton, bones, margin):
    data, vo, io, _, slot_bones, submeshes = mesh.load(skeleton)
    header = mesh.HEADER.unpack_from(data)
    slot_base = io + header[3] * 4 + len(bones) * mesh.BONE.size
    offsets = []
    for i in range(len(slot_bones)):
        values = mesh.SLOT.unpack_from(data, slot_base + i * mesh.SLOT.size)[1:]
        offsets.append(Matrix([values[j:j + 4] for j in (0, 4, 8, 12)]).transposed())
    vertices = np.ndarray((header[2], 3), '<f4', data, vo, strides=(56, 4))
    slots = np.ndarray((header[2], 4), '<u2', data, vo + 32, strides=(56, 2))
    weights = np.ndarray((header[2], 4), '<f4', data, vo + 40, strides=(56, 4))
    head_bones = {i for i, b in enumerate(bones) if b["name"] == "player_Head"}
    for i, b in enumerate(bones):
        if b["parent"] in head_bones:
            head_bones.add(i)
    weights_head = np.isin(np.array(slot_bones)[slots], list(head_bones)) * weights
    is_head = weights_head.sum(axis=1) >= .5
    head_faces = []
    swords = {}
    cursor = 0
    for i, (_, count, _) in enumerate(submeshes):
        faces = np.frombuffer(data, dtype='<u4', count=count, offset=io + 4 * cursor).reshape(-1, 3)
        cursor += count
        if i < len(submeshes) - 2:
            head_faces.extend(faces[is_head[faces].all(axis=1)])
        else:
            ids, local = np.unique(faces, return_inverse=True)
            slot = int(slots[ids[0], 0])
            if not np.all(slots[ids, 0] == slot) or not np.allclose(weights[ids, 0], 1):
                raise ValueError("Expected a rigid single-slot sword")
            hand = slot_bones[slot]
            points = [offsets[slot] @ Vector(row) for row in vertices[ids]]
            swords[bones[hand]["name"][-1]] = (hand, points, local.reshape(-1, 3).tolist())
    ids, local = np.unique(head_faces, return_inverse=True)
    head_triangles = local.reshape(-1, 3).tolist()
    points = np.column_stack([vertices[ids], np.ones(len(ids))])
    indices = slots[ids]
    blend = weights[ids]

    def head_tree(worlds):
        matrices = np.array([list(worlds[j] @ offset) for j, offset in zip(slot_bones, offsets)])
        skin = np.einsum('nkij,nj,nk->ni', matrices[indices], points, blend)
        return BVHTree.FromPolygons(skin[:, :3].tolist(), head_triangles, all_triangles=True, epsilon=margin)

    return head_tree, swords


def collision(tree, sword_points, faces, shift, margin=MARGIN):
    shifted = [p + shift for p in sword_points]
    blade = BVHTree.FromPolygons(shifted, faces, all_triangles=True, epsilon=margin)
    return bool(tree.overlap(blade))


def body_directions(rest, names, side):
    # Actor space remains stable when the torso leans or turns through a slash.
    toes = sum((rest[names["player_Toe_" + s]].translation -
                rest[names["player_Foot_" + s]].translation for s in ("L", "R")), Vector())
    front = Vector((0, 0, math.copysign(1, toes.z)))
    left_x = rest[names["player_Hand_L"]].translation.x - rest[names["player_Hand_R"]].translation.x
    outer = Vector((math.copysign(1, left_x) * (1 if side == "L" else -1), 0, 0))
    return [front, (front + outer).normalized(), outer]


def find_contacts(bones, tracks, head_tree, swords, names):
    rest = arms.build_worlds(bones, {}, 0)
    directions = {side: body_directions(rest, names, side) for side in swords}
    times = [key[0] for key in next(iter(tracks.values()))]
    contacts = {s: [] for s in swords}
    # Probe four times per key interval, including contacts between original keys.
    for step in range((len(times) - 1) * 4 + 1):
        index, part = divmod(step, 4)
        t = times[index] if not part else times[index] + (times[index + 1] - times[index]) * part / 4
        worlds = fk.target_worlds(bones, tracks, t)
        head = head_tree(worlds)
        for side, (hand, points, faces) in swords.items():
            posed = [worlds[hand] @ p for p in points]
            if not collision(head, posed, faces, Vector()):
                continue
            distances = []
            for direction in directions[side]:
                distance = next((j * STEP for j in range(1, round(LIMIT / STEP) + 1)
                                 if not collision(head, posed, faces, direction * (j * STEP))), math.inf)
                distances.append(distance)
            contacts[side].append((step / 4, distances))
    return contacts, directions


def intervals(samples):
    groups = []
    for frame, distances in samples:
        if not groups or frame - groups[-1][-1][0] > 2 * FADE_KEYS:
            groups.append([])
        groups[-1].append((frame, distances))
    for group in groups:
        peaks = [max(row[1][i] for row in group) for i in range(3)]
        choice = min(range(3), key=peaks.__getitem__)
        if not math.isfinite(peaks[choice]):
            raise ValueError("No forward/lateral clearance within the displacement limit")
        yield group, choice


def fit(skeleton, bones, base, name):
    tracks, duration = mclp.read_clip(base)
    names = {b["name"]: i for i, b in enumerate(bones)}
    tree, swords = surfaces(skeleton, bones, MARGIN)
    contacts, directions = find_contacts(bones, tracks, tree, swords, names)
    log = []
    for side, samples in contacts.items():
        upper, elbow, wrist = [names[f"player_{part}_{side}"] for part in ("UpperArm", "Forearm", "Hand")]
        for group, direction_index in intervals(samples):
            for i in range(len(tracks[wrist])):
                # Cosine falloff outside each detected pose, combined by maximum.
                distance = max((distances[direction_index] + STEP) *
                               (1 + math.cos(math.pi * min(1, abs(i - frame) / FADE_KEYS))) / 2
                               for frame, distances in group)
                if distance < 1e-7:
                    continue
                worlds = arms.build_worlds(bones, tracks, i)
                shoulder, joint, hand = [worlds[j].translation for j in (upper, elbow, wrist)]
                hand_q = worlds[wrist].to_quaternion()
                direction = directions[side][direction_index]
                target, bend, clamp = arms.solve_elbow(shoulder, hand + direction * distance,
                                                       (joint - shoulder).length, (hand - joint).length,
                                                       joint - shoulder)
                worlds = arms.aim_child(bones, tracks, i, worlds, upper, elbow, bend - shoulder)
                worlds = arms.aim_child(bones, tracks, i, worlds, elbow, wrist, target - worlds[elbow].translation)
                arms.set_world_rotation(bones, tracks, i, worlds, wrist, hand_q)
                log.append(dict(side=side, key=i, direction=("front", "diagonal", "outside")[direction_index],
                                displacement=(worlds[wrist].translation - hand).length, reach_clamp=clamp))
    return arms.encode(tracks, duration, name, len(bones)), log


def check_mesh(skeleton, bones, clip):
    tracks, _ = mclp.read_clip(clip)
    tree, swords = surfaces(skeleton, bones, 0.0)
    times = [k[0] for k in next(iter(tracks.values()))]
    count = (len(times) - 1) * 8 + 1
    hits = {side: [] for side in swords}
    for sample in range(count):
        i, part = divmod(sample, 8)
        t = times[i] if not part else times[i] + (times[i + 1] - times[i]) * part / 8
        worlds = fk.target_worlds(bones, tracks, t)
        head = tree(worlds)
        for side, (hand, points, faces) in swords.items():
            posed = [worlds[hand] @ p for p in points]
            if collision(head, posed, faces, Vector(), margin=0):
                hits[side].append(t)
    return dict(samples=count, hits=hits)
