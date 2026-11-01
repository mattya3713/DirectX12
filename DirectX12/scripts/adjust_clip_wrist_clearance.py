"""Generate a small, time-local wrist correction from a head intersection witness."""

import argparse
import json
import math
import struct
import sys
from pathlib import Path

from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid
import retarget_dual_sword_arms


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--skeleton', type=Path, required=True)
    parser.add_argument('--clip', type=Path, required=True)
    parser.add_argument('--audit', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--hand', choices=('L', 'R'), default='L')
    parser.add_argument('--degrees', type=float, default=5.0)
    parser.add_argument('--start', type=float, default=.85)
    parser.add_argument('--end', type=float, default=1.05)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    if args.output.exists():
        raise FileExistsError(args.output)
    if not 0 < args.degrees <= 12 or not 0 <= args.start < args.end:
        raise ValueError('Invalid correction bounds')
    report = json.loads(args.audit.read_text(encoding='utf-8'))
    if Path(report['clip']).resolve() != args.clip.resolve():
        raise ValueError('Witness belongs to another clip')
    hand_name = 'player_Hand_' + args.hand
    witnesses = [item for item in report['witnesses'] if item['side'] == hand_name]
    if not witnesses:
        raise ValueError('No selected sword intersection witness')
    witness = witnesses[len(witnesses) // 2]
    if not args.start < witness['time'] < args.end:
        raise ValueError('Witness outside correction window')
    bones = import_mixamo.read_skeleton(args.skeleton)
    tracks, duration = make_player_run_hybrid.read_clip(args.clip)
    hand = next(i for i, bone in enumerate(bones) if bone['name'] == hand_name)
    head = next(i for i, bone in enumerate(bones) if bone['name'] == 'player_Head')
    data, vertex_offset, _, _, slot_bones, _ = adjust_player_sword_grip.load(args.skeleton)
    vertex_count = adjust_player_sword_grip.HEADER.unpack_from(data)[2]
    rest = analyze_dual_sword_retarget.target_worlds(bones, {}, 0)
    head_points = []
    for index in range(vertex_count):
        base = vertex_offset + index * adjust_player_sword_grip.VERTEX_SIZE
        slots = struct.unpack_from('<4H', data, base + 32)
        weights = struct.unpack_from('<4f', data, base + 40)
        if sum(weight for slot, weight in zip(slots, weights) if weight > 1e-6 and slot_bones[slot] == head) >= .5:
            head_points.append(Vector(struct.unpack_from('<3f', data, base)))
    if not head_points:
        raise ValueError('Missing head geometry')
    center = Vector(tuple((min(point[axis] for point in head_points) + max(point[axis] for point in head_points)) / 2
                          for axis in range(3)))
    center_local = rest[head].inverted() @ center
    worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, witness['time'])
    point = Vector(witness['point'])
    away = (point - worlds[head] @ center_local).normalized()
    lever = point - worlds[hand].translation
    axis = lever.cross(away)
    if axis.length < 1e-6:
        raise ValueError('Degenerate correction axis')
    axis.normalize()
    changed = []
    for index, key in enumerate(tracks[hand]):
        time = key[0]
        if not args.start < time < args.end:
            continue
        weight = math.sin(math.pi * (time - args.start) / (args.end - args.start)) ** 2
        worlds = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)
        rotation = (Quaternion(axis, math.radians(args.degrees) * weight) @ worlds[hand].to_quaternion()).normalized()
        parent = bones[hand]['parent']
        local = (worlds[parent].to_quaternion().inverted() @ rotation).normalized()
        tracks[hand][index] = (*key[:4], local.x, local.y, local.z, local.w, *key[8:])
        changed.append({'time': time, 'degrees': args.degrees * weight})
    payload = retarget_dual_sword_arms.encode(tracks, duration, args.name, len(bones))
    original, original_duration = make_player_run_hybrid.read_clip(args.clip)
    if duration != original_duration or tracks.keys() != original.keys():
        raise ValueError('Clip structure changed')
    for bone, keys in tracks.items():
        for before, after in zip(original[bone], keys):
            if len(keys) != len(original[bone]) or (bone != hand and before != after):
                raise ValueError('Unrelated track changed')
            if bone == hand and (before[:4] != after[:4] or before[8:] != after[8:]):
                raise ValueError('Wrist position, scale or timing changed')
            if not args.start < before[0] < args.end and before != after:
                raise ValueError('Correction escaped its time window')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open('xb') as file:
        file.write(payload)
    print('WRIST_CLEARANCE_TRIAL', json.dumps({'output': str(args.output), 'world_axis': list(axis), 'keys': changed}))


if __name__ == '__main__':
    main()
