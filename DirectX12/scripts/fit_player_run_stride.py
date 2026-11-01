"""Bake a measured, constant-speed stance into a separate original Player run clip."""
import argparse
import hashlib
import json
import math
import statistics
import sys
from pathlib import Path

from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid
import retarget_dual_sword_arms


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--skeleton', type=Path, required=True)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--speed', type=float, default=8.0)
    parser.add_argument('--tempo', type=float, default=2.2)
    parser.add_argument('--scale', type=float, default=1.36)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    if any(not math.isfinite(value) or value <= 0 for value in (args.speed, args.tempo, args.scale)):
        raise ValueError('Speed, tempo and scale must be positive and finite')
    if args.output.exists() or args.report.exists():
        raise FileExistsError('Output/report must be new')
    bones = import_mixamo.read_skeleton(args.skeleton)
    original, duration = make_player_run_hybrid.read_clip(args.source)
    names = {bone['name']: index for index, bone in enumerate(bones)}
    chains = {side: tuple(names['player_' + part + '_' + side]
                         for part in ('UpperLeg', 'Foreleg', 'Foot', 'Toe')) for side in ('L', 'R')}
    count = 240
    step = duration / count
    times = [index * step for index in range(count)]
    raw = [analyze_dual_sword_retarget.target_worlds(bones, original, time) for time in times]
    contacts = {}
    for side, (_, _, _, toe) in chains.items():
        points = [frame[toe].translation * args.scale for frame in raw]
        velocities = [(points[(i + 1) % count] - points[(i - 1) % count]) / (2 * step)
                      for i in range(count)]
        low = min(point.y for point in points)
        peak = max(velocity.z for velocity in velocities)
        mask = [point.y < low + .02 and abs(velocity.y) < .2 and velocity.z > peak * .6
                for point, velocity in zip(points, velocities)]
        groups = []
        for i in range(count):
            if mask[i] and not mask[(i - 1) % count]:
                group = []
                j = i
                while mask[j % count] and len(group) < count:
                    group.append(j)
                    j += 1
                groups.append(group)
        if len(groups) != 1 or len(groups[0]) < 8:
            raise ValueError(f'Expected one measurable stance per foot: {side}')
        group = groups[0]
        start, end = group[0] * step, group[-1] * step
        middle = (start + end) / 2
        point = analyze_dual_sword_retarget.target_worlds(bones, original, middle % duration)[toe].translation
        contacts[side] = {'start': start, 'end': end, 'middle': middle,
                          'point': list(point), 'height': low / args.scale,
                          'median_speed': statistics.median(velocities[i % count].z for i in group),
                          'samples': len(group)}
    reference = statistics.mean(contact['median_speed'] for contact in contacts.values())
    stride = args.speed / (args.tempo * reference)
    count = 720
    times = [round(i * duration / count / args.tempo * 4800) / 4800 * args.tempo for i in range(count)]
    raw = [analyze_dual_sword_retarget.target_worlds(bones, original, time) for time in times]
    tracks = {index: [(time / args.tempo, *make_player_run_hybrid.sample(keys, time)) for time in times]
              for index, keys in original.items()}
    max_error = 0
    clamped = 0
    leg_lengths = {side: [] for side in chains}
    core_errors = {side: [] for side in chains}
    half_blend = .10
    for frame_index, time in enumerate(times):
        worlds = retarget_dual_sword_arms.build_worlds(bones, tracks, frame_index)
        for side, (upper, knee, ankle, toe) in chains.items():
            original_worlds = raw[frame_index]
            contact = contacts[side]
            relative = (time - contact['middle'] + duration / 2) % duration - duration / 2
            half_stance = (contact['end'] - contact['start']) / 2
            edge = max(0, abs(relative) - half_stance)
            alpha = min(1, edge / half_blend)
            weight = 1 - alpha * alpha * (3 - 2 * alpha)
            current = original_worlds[toe].translation
            swing = current.copy()
            stance = Vector(contact['point'])
            stance.y = contact['height']
            stance.z += args.speed / (args.tempo * args.scale) * relative
            target_toe = swing.lerp(stance, weight)
            ankle_offset = original_worlds[toe].translation - original_worlds[ankle].translation
            target = target_toe - ankle_offset
            start = worlds[upper].translation
            length_a = (worlds[knee].translation - start).length
            length_b = (worlds[ankle].translation - worlds[knee].translation).length
            pole = original_worlds[knee].translation - original_worlds[upper].translation
            toward = target - start
            distance = toward.length
            if distance < .00001:
                raise ValueError('Degenerate foot target')
            reached_distance = min(max(distance, abs(length_a - length_b) + .000001),
                                   length_a + length_b - .000001)
            direction = toward / distance
            reached = start + direction * reached_distance
            along = (length_a * length_a - length_b * length_b + reached_distance * reached_distance) / (2 * reached_distance)
            bend = math.sqrt(max(0, length_a * length_a - along * along))
            perpendicular = pole - direction * pole.dot(direction)
            if perpendicular.length < .00001:
                perpendicular = direction.cross(Vector((1, 0, 0)))
            joint = start + direction * along + perpendicular.normalized() * bend
            error = distance - reached_distance
            clamped += abs(error) > .0001
            max_error = max(max_error, abs(error) * args.scale)
            foot_rotation = original_worlds[ankle].to_quaternion()
            worlds = retarget_dual_sword_arms.aim_child(bones, tracks, frame_index, worlds, upper, knee, joint - start)
            worlds = retarget_dual_sword_arms.aim_child(bones, tracks, frame_index, worlds, knee, ankle,
                                                      reached - worlds[knee].translation)
            retarget_dual_sword_arms.set_world_rotation(bones, tracks, frame_index, worlds, ankle, foot_rotation)
            worlds = retarget_dual_sword_arms.build_worlds(bones, tracks, frame_index)
            leg_lengths[side].append(((worlds[knee].translation - worlds[upper].translation).length,
                                      (worlds[ankle].translation - worlds[knee].translation).length))
            if edge == 0:
                core_errors[side].append((worlds[toe].translation - target_toe).length * args.scale)
    output_duration = duration / args.tempo
    for keys in tracks.values():
        keys.append((output_duration, *keys[0][1:]))
    payload = retarget_dual_sword_arms.encode(tracks, output_duration, args.name, len(bones))
    summary = {'source_sha256': hashlib.sha256(args.source.read_bytes()).hexdigest(),
               'name': args.name, 'speed': args.speed, 'tempo': args.tempo, 'stride_ratio': stride,
               'duration': output_duration, 'source_duration': duration, 'scale': args.scale,
               'contacts': contacts, 'clamped_samples': clamped, 'max_reach_error': max_error,
               'max_stance_position_error': {side: max(values) for side, values in core_errors.items()},
               'upper_body_unchanged': all(tracks[index][i][1:] == make_player_run_hybrid.sample(original[index], times[i])
                   for index in tracks if index not in {bone for chain in chains.values() for bone in chain[:3]}
                   for i in range(count))}
    for side, values in leg_lengths.items():
        if max(abs(a - values[0][0]) + abs(b - values[0][1]) for a, b in values) > .00001:
            raise ValueError('Bone lengths changed')
    if not summary['upper_body_unchanged']:
        raise ValueError('Original upper body changed')
    # 到達不能な案も記録するが、クリップは出力しない.
    summary['accepted_geometry'] = max_error < .002 and clamped == 0
    with args.report.open('x', encoding='utf-8') as file:
        json.dump(summary, file, indent=2)
    if not summary['accepted_geometry']:
        raise ValueError(f'Unreachable foot target: {clamped} samples, {max_error:.6f} units')
    with args.output.open('xb') as file:
        file.write(payload)
    print('RUN_STRIDE_WROTE', args.output, 'tempo', args.tempo, 'stride', stride)


if __name__ == '__main__':
    main()
