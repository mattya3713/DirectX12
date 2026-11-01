"""Find sword edges crossing the skinned Player head surface."""

import argparse
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


def input_provenance(skeleton, clip, fast=False, pose_samples=False, start=None, end=None, sample_step=1 / 240):
    paths = {'skeleton': skeleton, 'clip': clip, 'audit': Path(__file__),
             'grip': Path(adjust_player_sword_grip.__file__),
             'retarget': Path(analyze_dual_sword_retarget.__file__),
             'import': Path(import_mixamo.__file__), 'clip_reader': Path(make_player_run_hybrid.__file__)}
    return {'schema': 1, 'sha256': {name: hashlib.sha256(Path(path).read_bytes()).hexdigest() for name, path in paths.items()},
            'options': {'fast': fast, 'pose_samples': pose_samples, 'start': start, 'end': end, 'sample_step': sample_step}}


def crossing(tree, first, second):
    delta = second - first
    length = delta.length
    if length < 1e-7:
        return None
    point, normal, face, distance = tree.ray_cast(first, delta / length, length)
    if point is None or distance <= 1e-5 or distance >= length - 1e-5:
        return None
    return point, face, distance


def self_test():
    plane = BVHTree.FromPolygons(
        [Vector((-1, -1, 0)), Vector((1, -1, 0)), Vector((0, 1, 0))],
        [(0, 1, 2)], all_triangles=True, epsilon=0.0)
    assert crossing(plane, Vector((0, 0, -1)), Vector((0, 0, 1))) is not None
    assert crossing(plane, Vector((2, 0, -1)), Vector((2, 0, 1))) is None
    assert crossing(plane, Vector((0, 0, -1)), Vector((0, 0, -0.1))) is None
    assert crossing(plane, Vector((0, 0, 0)), Vector((0, 0, 1))) is None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--skeleton', type=Path, required=True)
    parser.add_argument('--clip', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--start', type=float)
    parser.add_argument('--end', type=float)
    parser.add_argument('--sample-step', type=float, default=1 / 240)
    parser.add_argument('--fast', action='store_true')
    parser.add_argument('--pose-samples', action='store_true')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    if args.output.exists():
        raise FileExistsError(args.output)
    self_test()
    data, vertex_offset, index_offset, _, slot_bones, submeshes = adjust_player_sword_grip.load(args.skeleton)
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.clip)
    vertex_count = adjust_player_sword_grip.HEADER.unpack_from(data)[2]
    index_count = adjust_player_sword_grip.HEADER.unpack_from(data)[3]
    slot_offset = index_offset + index_count * 4 + len(bones) * adjust_player_sword_grip.BONE.size
    offsets = []
    for index, bone in enumerate(slot_bones):
        if not 0 <= bone < len(bones):
            raise ValueError('Invalid skin slot')
        values = adjust_player_sword_grip.SLOT.unpack_from(data, slot_offset + index * adjust_player_sword_grip.SLOT.size)[1:]
        offsets.append(Matrix(tuple(values[row * 4:(row + 1) * 4] for row in range(4))).transposed())
    head = next(i for i, bone in enumerate(bones) if bone['name'] == 'player_Head')
    head_bones = {head}
    for index, bone in enumerate(bones):
        if bone['parent'] in head_bones:
            head_bones.add(index)
    vertices = []
    head_vertices = set()
    for index in range(vertex_count):
        base = vertex_offset + index * adjust_player_sword_grip.VERTEX_SIZE
        position = Vector(struct.unpack_from('<3f', data, base))
        slots = struct.unpack_from('<4H', data, base + 32)
        weights = struct.unpack_from('<4f', data, base + 40)
        if abs(sum(weights) - 1.0) > .001:
            raise ValueError('Invalid skin weights')
        influences = [(slot, weight) for slot, weight in zip(slots, weights) if weight > 1e-6]
        vertices.append((position, influences))
        if sum(weight for slot, weight in influences if slot_bones[slot] in head_bones) >= .5:
            head_vertices.add(index)
    head_faces = []
    head_materials = []
    swords = []
    cursor = 0
    for mesh_index, (material, count, _) in enumerate(submeshes):
        indices = struct.unpack_from(f'<{count}I', data, index_offset + cursor * 4)
        cursor += count
        faces = [indices[i:i + 3] for i in range(0, count, 3)]
        if mesh_index < len(submeshes) - 2:
            selected = [face for face in faces if all(index in head_vertices for index in face)]
            head_faces.extend(selected)
            head_materials.extend([material.split(b'\0', 1)[0].decode()] * len(selected))
        else:
            edges = {tuple(sorted(edge)) for a, b, c in faces for edge in ((a, b), (b, c), (c, a))}
            first_vertex = indices[0]
            hand = slot_bones[vertices[first_vertex][1][0][0]]
            if bones[hand]['name'] not in ('player_Hand_L', 'player_Hand_R'):
                raise ValueError('Unexpected sword attachment')
            swords.append((bones[hand]['name'], sorted(edges), faces))
    if not head_faces or len(swords) != 2:
        raise ValueError('Missing head or sword surface')
    key_times = sorted({key[0] for keys in tracks.values() for key in keys})
    times = sorted(set(key_times + [(a + b) / 2 for a, b in zip(key_times, key_times[1:])]))
    if args.pose_samples:
        if args.start is not None or args.end is not None:
            raise ValueError('Pose samples cannot be combined with dense sampling')
        times = [key_times[0], (key_times[0] + key_times[-1]) / 2, key_times[-1]]
    if args.start is not None or args.end is not None:
        if args.start is None or args.end is None or not 0 <= args.start < args.end <= duration or not math.isfinite(args.sample_step) or args.sample_step <= 0:
            raise ValueError('Invalid dense sampling interval')
        times = sorted(set([time for time in times if args.start <= time <= args.end] +
                           [args.start + i * args.sample_step for i in range(math.floor((args.end - args.start) / args.sample_step) + 1)] + [args.end]))
    witnesses = []
    head_edges = sorted({tuple(sorted(edge)) for a, b, c in head_faces for edge in ((a, b), (b, c), (c, a))})
    if args.fast:
        import numpy as np
        positions = np.array([[*position, 1] for position, _ in vertices], dtype=np.float32)
        slot_indices = np.zeros((len(vertices), 4), dtype=np.int32)
        weight_array = np.zeros((len(vertices), 4), dtype=np.float32)
        for index, (_, influences) in enumerate(vertices):
            for column, (slot, weight) in enumerate(influences):
                slot_indices[index, column] = slot
                weight_array[index, column] = weight
        edge_indices = np.array(head_edges, dtype=np.int32)
    hit_samples = {side: 0 for side, _, _ in swords}
    for time in times:
        worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)
        skin = [worlds[bone] @ offset for bone, offset in zip(slot_bones, offsets)]
        if args.fast:
            matrices = np.array([list(matrix) for matrix in skin], dtype=np.float32)
            transformed = np.einsum('nkij,nj->nki', matrices[slot_indices], positions)
            coords = np.sum(transformed[:, :, :3] * weight_array[:, :, None], axis=1)
            points = [Vector(row) for row in coords]
            if time == times[0]:
                for index in range(0, len(vertices), 97):
                    position, influences = vertices[index]
                    reference = sum(((skin[slot] @ position) * weight for slot, weight in influences), Vector())
                    if (reference - points[index]).length > 1e-5:
                        raise ValueError('Fast skinning differs from reference')
        else:
            points = [sum(((skin[slot] @ position) * weight for slot, weight in influences), Vector())
                      for position, influences in vertices]
        tree = BVHTree.FromPolygons(points, head_faces, all_triangles=True, epsilon=0.0)
        for side, edges, sword_faces in swords:
            found = False
            for a, b in edges:
                result = crossing(tree, points[a], points[b])
                if result is not None:
                    hit_samples[side] += 1
                    point, face, distance = result
                    witnesses.append({'time': time, 'side': side, 'edge': [a, b],
                                      'head_triangle': list(head_faces[face]), 'point': list(point),
                                      'head_material': head_materials[face],
                                      'distance_along_edge': distance})
                    found = True
                    break
            if found:
                continue
            sword_points = [points[index] for index in {index for face in sword_faces for index in face}]
            bounds = [(min(point[axis] for point in sword_points), max(point[axis] for point in sword_points))
                      for axis in range(3)]
            sword_tree = BVHTree.FromPolygons(points, sword_faces, all_triangles=True, epsilon=0.0)
            candidates = head_edges
            if args.fast:
                edge_points = coords[edge_indices]
                low = np.array([bound[0] for bound in bounds])
                high = np.array([bound[1] for bound in bounds])
                mask = np.all((edge_points.max(axis=1) >= low) & (edge_points.min(axis=1) <= high), axis=1)
                candidates = edge_indices[mask]
            for a, b in candidates:
                a, b = int(a), int(b)
                if not args.fast and any(max(points[a][axis], points[b][axis]) < low or min(points[a][axis], points[b][axis]) > high
                       for axis, (low, high) in enumerate(bounds)):
                    continue
                result = crossing(sword_tree, points[a], points[b])
                if result is not None:
                    hit_samples[side] += 1
                    point, face, distance = result
                    witnesses.append({'time': time, 'side': side, 'head_edge': [a, b],
                                      'sword_triangle': list(sword_faces[face]), 'point': list(point),
                                      'distance_along_edge': distance})
                    break
    report = {'clip': str(args.clip), 'duration': duration, 'samples': len(times),
              'provenance': input_provenance(args.skeleton, args.clip, args.fast, args.pose_samples, args.start, args.end, args.sample_step),
              'sample_interval': [times[0], times[-1]],
              'head_faces': len(head_faces), 'head_bones': [bones[i]['name'] for i in sorted(head_bones)],
              'crossing_samples': hit_samples, 'witnesses': witnesses,
              'scope': 'Head-dominant triangles; edge surface crossings in both directions at keys and midpoints. Not whole-body, coplanar, containment or continuous collision proof.'}
    if args.pose_samples:
        report['scope'] = 'Head-dominant triangles; first/middle/last pose only. Not full-motion or whole-body collision proof.'
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open('x', encoding='utf-8') as file:
        json.dump(report, file, indent=2)
    print('HEAD_SWORD_AUDIT', len(times), 'samples', len(head_faces), 'head_faces', hit_samples)


if __name__ == '__main__':
    main()
