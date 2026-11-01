"""Bake a separate flat-ground sole-clearance trial; never replaces source assets."""

import argparse
import bisect
import copy
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import sys
import tempfile

import numpy as np
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import adjust_player_sword_grip as mesh_io
import import_mixamo
import make_player_run_hybrid as clip_io
import retarget_dual_sword_arms as clip_writer

EPSILON = 1e-5
REACH_MARGIN = .001


def runtime_slerp(first, second, alpha):
    first, second = np.asarray(first, dtype=np.float32), np.asarray(second, dtype=np.float32)
    alpha = np.float32(alpha)
    cosine = np.float32(np.dot(first, second))
    sign = np.float32(-1 if cosine < 0 else 1)
    cosine *= sign
    if cosine < np.float32(1.0 - .00001):
        sine = math.sqrt(max(0, 1.0 - float(cosine) ** 2))
        angle = math.atan2(sine, float(cosine))
        weights = (np.float32(math.sin((1.0 - float(alpha)) * angle) / sine),
                   np.float32(math.sin(float(alpha) * angle) / sine))
    else:
        weights = (np.float32(1 - alpha), alpha)
    result = first * weights[0] + second * np.float32(weights[1] * sign)
    return tuple(float(value) for value in result)


def sample_track(keys, time, tick=None):
    # ゲームは秒ではなく4800Hzの整数キー時刻で区間を探す.
    ticks = [int(np.float32(np.float32(key[0]) * np.float32(4800))) for key in keys]
    if any(b <= a for a, b in zip(ticks, ticks[1:])):
        raise ValueError('Track keys collapse at runtime tick resolution')
    current = np.float32(np.float32(time) * np.float32(4800) if tick is None else tick)
    if current <= ticks[0]:
        return keys[0][1:]
    if current >= ticks[-1]:
        return keys[-1][1:]
    index = bisect.bisect_left(ticks, current)
    first, second = keys[index - 1], keys[index]
    alpha = np.float32((current - np.float32(ticks[index - 1])) / np.float32(ticks[index] - ticks[index - 1]))
    position = np.asarray(first[1:4], dtype=np.float32) + alpha * (np.asarray(second[1:4], dtype=np.float32) - np.asarray(first[1:4], dtype=np.float32))
    scale = np.asarray(first[8:11], dtype=np.float32) + alpha * (np.asarray(second[8:11], dtype=np.float32) - np.asarray(first[8:11], dtype=np.float32))
    return (*position, *runtime_slerp(first[4:8], second[4:8], alpha), *scale)


def target_worlds(bones, tracks, time, tick=None):
    worlds = []
    for index, bone in enumerate(bones):
        if index in tracks:
            values = sample_track(tracks[index], time, tick)
            position, rotation, scale = Vector(values[:3]), Quaternion((values[6], *values[3:6])), values[7:10]
        else:
            position, rotation, scale = bone['position'].copy(), bone['rotation'], bone['scale']
        if bone['parent'] < 0:
            position.x, position.z = bone['position'].x, bone['position'].z
        local = Matrix.Translation(position) @ rotation.to_matrix().to_4x4() @ Matrix.Diagonal((*scale, 1))
        worlds.append(worlds[bone['parent']] @ local if bone['parent'] >= 0 else local)
    return worlds


def rotation_error(first, second):
    delta = (first.normalized().inverted() @ second.normalized()).normalized()
    return 2 * math.atan2(math.sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z), abs(delta.w))


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def set_world_rotation(bones, tracks, time, frame, bone, rotation, tick=None):
    worlds = target_worlds(bones, tracks, time, tick)
    parent = bones[bone]['parent']
    local = (worlds[parent].to_quaternion().inverted() @ rotation).normalized() if parent >= 0 else rotation.normalized()
    key = tracks[bone][frame]
    tracks[bone][frame] = (*key[:4], local.x, local.y, local.z, local.w, *key[8:])
    return target_worlds(bones, tracks, time, tick)


def aim_joint(bones, tracks, time, frame, worlds, joint, child, target_direction, tick=None):
    current = worlds[child].translation - worlds[joint].translation
    if min(current.length, target_direction.length) < EPSILON:
        raise ValueError('Degenerate leg direction')
    first, second = current.normalized(), target_direction.normalized()
    axis = first.cross(second)
    cosine = max(-1.0, min(1.0, first.dot(second)))
    if axis.length < 1e-12:
        if cosine > 0:
            return worlds
        axis = first.cross(Vector((0, 1, 0)))
        if axis.length < 1e-12:
            axis = first.cross(Vector((1, 0, 0)))
        delta = Quaternion(axis.normalized(), math.pi)
    else:
        # acos(dot)では小さな回転が丸め落ち、細分化したキーで到達誤差が残る.
        delta = Quaternion(axis.normalized(), math.atan2(axis.length, cosine))
    rotation = delta @ worlds[joint].to_quaternion()
    return set_world_rotation(bones, tracks, time, frame, joint, rotation, tick)


def solve_leg(bones, tracks, time, frame, chain, target, original, tick=None):
    upper, lower, ankle, _ = chain
    hip, knee, foot = [original[index].translation for index in chain[:3]]
    first, second = (knee - hip).length, (foot - knee).length
    offset = target - hip
    distance = offset.length
    if min(first, second, distance) < EPSILON:
        raise ValueError('Degenerate leg segment/target')
    if not abs(first - second) + REACH_MARGIN <= distance <= first + second - REACH_MARGIN:
        raise ValueError(f'Unreachable ankle target: distance={distance}, lengths={first},{second}')
    direction = offset.normalized()
    pole = knee - hip
    pole -= direction * pole.dot(direction)
    if pole.length < EPSILON:
        pole = direction.cross(Vector((0, 1, 0)))
    if pole.length < EPSILON:
        pole = direction.cross(Vector((1, 0, 0)))
    if pole.length < EPSILON:
        raise ValueError('Degenerate knee pole')
    along = (first * first - second * second + distance * distance) / (2 * distance)
    bend = math.sqrt(max(0, first * first - along * along))
    desired_knee = hip + direction * along + pole.normalized() * bend
    worlds = target_worlds(bones, tracks, time, tick)
    worlds = aim_joint(bones, tracks, time, frame, worlds, upper, lower, desired_knee - hip, tick)
    worlds = aim_joint(bones, tracks, time, frame, worlds, lower, ankle, target - worlds[lower].translation, tick)
    worlds = set_world_rotation(bones, tracks, time, frame, ankle, original[ankle].to_quaternion(), tick)
    error = (worlds[ankle].translation - target).length
    lengths = ((worlds[lower].translation - hip).length, (worlds[ankle].translation - worlds[lower].translation).length)
    angle_error = rotation_error(worlds[ankle].to_quaternion(), original[ankle].to_quaternion())
    if error > EPSILON or max(abs(first - lengths[0]), abs(second - lengths[1])) > EPSILON or angle_error > EPSILON:
        raise ValueError(f'IK invariant failure: target={error}, rotation={angle_error}')
    return worlds, dict(target_error=error, ankle_rotation_error_rad=angle_error,
                        reach_margin=min(distance - abs(first - second), first + second - distance))


class Skin:
    def __init__(self, path):
        data, vertex_offset, index_offset, _, slots, _ = mesh_io.load(path)
        self.bones = import_mixamo.read_skeleton(path)
        names = {bone['name']: index for index, bone in enumerate(self.bones)}
        self.chains = {side: tuple(names[f'player_{part}_{side}'] for part in ('UpperLeg', 'Foreleg', 'Foot', 'Toe')) for side in ('L', 'R')}
        for chain in self.chains.values():
            if any(self.bones[child]['parent'] != parent for parent, child in zip(chain, chain[1:])):
                raise ValueError('Leg chain is not direct parent/child')
        self.slots = slots
        if not slots or any(index < 0 or index >= len(self.bones) for index in slots):
            raise ValueError('Invalid skin slot bone')
        header = mesh_io.HEADER.unpack_from(data)
        slot_offset = index_offset + header[3] * 4 + len(self.bones) * mesh_io.BONE.size
        self.offsets = []
        for index in range(len(slots)):
            values = mesh_io.SLOT.unpack_from(data, slot_offset + index * mesh_io.SLOT.size)[1:]
            if not all(math.isfinite(value) for value in values):
                raise ValueError('Nonfinite inverse bind')
            self.offsets.append(Matrix(tuple(values[row * 4:(row + 1) * 4] for row in range(4))).transposed())
        used = set(struct.unpack_from(f'<{header[3]}I', data, index_offset))
        if not used or max(used) >= header[2]:
            raise ValueError('Invalid mesh index')
        groups = {side: {'candidate': [], 'halo': []} for side in self.chains}
        for index in sorted(used):
            base = vertex_offset + index * mesh_io.VERTEX_SIZE
            position = (*struct.unpack_from('<3f', data, base), 1)
            indices = struct.unpack_from('<4H', data, base + 32)
            weights = struct.unpack_from('<4f', data, base + 40)
            if not all(math.isfinite(value) for value in (*position, *weights)) or min(weights) < 0 or sum(weights) <= .0001:
                raise ValueError('Invalid vertex weights/position')
            if max(indices) >= len(slots):
                raise ValueError('Vertex references invalid skin slot')
            normalized = tuple(weight / sum(weights) for weight in weights)
            for side, chain in self.chains.items():
                foot_weight = sum(weight for slot, weight in zip(indices, normalized) if slots[slot] in chain[2:])
                row = (position, indices, normalized, index)
                if foot_weight > 0:
                    groups[side]['halo'].append(row)
                if foot_weight >= .5:
                    groups[side]['candidate'].append(row)
        self.groups = {}
        for side, group in groups.items():
            self.groups[side] = {}
            for name, rows in group.items():
                if not rows:
                    raise ValueError(f'Empty {side}/{name} vertex set')
                self.groups[side][name] = (np.asarray([row[0] for row in rows]),
                                           np.asarray([row[1] for row in rows], dtype=np.intp),
                                           np.asarray([row[2] for row in rows]), [row[3] for row in rows])

    def measure(self, worlds, side, scale):
        palette = np.asarray([np.asarray(worlds[bone] @ offset) for bone, offset in zip(self.slots, self.offsets)])
        result = {}
        for name, (positions, indices, weights, vertex_ids) in self.groups[side].items():
            points = np.zeros((len(positions), 4))
            for influence in range(4):
                points += np.einsum('nij,nj->ni', palette[indices[:, influence]], positions) * weights[:, influence, None]
            heights = points[:, 1] * scale
            lowest = int(np.argmin(heights))
            result[name] = dict(min_y=float(heights[lowest]), vertex=vertex_ids[lowest], count=len(positions))
        return result


def check_tracks(skin, tracks, duration):
    leg_bones = {index for chain in skin.chains.values() for index in chain[:3]}
    required = {index for chain in skin.chains.values() for index in chain}
    if not required.issubset(tracks):
        raise ValueError('Missing leg tracks')
    times = [key[0] for key in tracks[next(iter(leg_bones))]]
    if not times or any(b <= a for a, b in zip(times, times[1:])) or times[0] < 0 or times[-1] > duration:
        raise ValueError('Invalid key time grid')
    if any([key[0] for key in tracks[index]] != times for index in leg_bones):
        raise ValueError('Unsupported unaligned leg key times')
    for index, keys in tracks.items():
        if index < 0 or index >= len(skin.bones) or not keys:
            raise ValueError('Invalid bone track')
        if any(not all(math.isfinite(value) for value in key) for key in keys):
            raise ValueError('Nonfinite clip key')
        if any(b[0] <= a[0] for a, b in zip(keys, keys[1:])):
            raise ValueError('Unsorted clip track')
        if any(sum(value * value for value in key[4:8]) < EPSILON for key in keys):
            raise ValueError('Invalid rotation quaternion')
    ancestors = set(required)
    for bone in tuple(required):
        while skin.bones[bone]['parent'] >= 0:
            bone = skin.bones[bone]['parent']
            ancestors.add(bone)
    for bone in ancestors:
        scales = [key[8:11] for key in tracks[bone]] if bone in tracks else [skin.bones[bone]['scale']]
        if any(min(scale) <= 0 or max(scale) - min(scale) > EPSILON for scale in scales):
            raise ValueError('Only positive uniform bone scale is supported')
    return times, leg_bones


def fit(skin, source, duration, scale, ground):
    times, leg_bones = check_tracks(skin, source, duration)
    tracks = copy.deepcopy(source)
    key_results = []
    for frame, time in enumerate(times):
        # 読込時に切り捨てられるキー時刻で解く. 保存する秒値は変えない.
        tick = int(np.float32(np.float32(time) * np.float32(4800)))
        original = target_worlds(skin.bones, source, time, tick)
        for side, chain in skin.chains.items():
            before = skin.measure(original, side, scale)
            worlds = target_worlds(skin.bones, tracks, time, tick)
            lift = 0.0
            info = dict(target_error=0.0, ankle_rotation_error_rad=0.0, reach_margin=None)
            for iteration in range(32):
                measured = skin.measure(worlds, side, scale)
                residual = max(0.0, ground - measured['halo']['min_y'])
                if residual <= EPSILON * .1:
                    break
                lift += residual
                # 毎回元の脚から解き、補正を重ねた誤差や膝の向きを持ち越さない.
                for bone in chain[:3]:
                    tracks[bone][frame] = source[bone][frame]
                target = original[chain[2]].translation + Vector((0, lift / scale, 0))
                try:
                    worlds, info = solve_leg(skin.bones, tracks, time, frame, chain, target, original, tick)
                except ValueError as error:
                    raise ValueError(f'{error}; time={time}, side={side}, iteration={iteration}') from error
            else:
                raise ValueError(f'Sole residual did not converge at {time}/{side}')
            knee_delta = (worlds[chain[1]].translation - original[chain[1]].translation).length * scale
            key_results.append(dict(time=time, side=side, before=before, after=measured,
                                    lift_world=lift, iterations=iteration, knee_delta_world=knee_delta, **info))
    for bone in leg_bones:
        for index in range(1, len(tracks[bone])):
            previous, current = tracks[bone][index - 1], tracks[bone][index]
            if sum(a * b for a, b in zip(previous[4:8], current[4:8])) < 0:
                tracks[bone][index] = (*current[:4], *(-value for value in current[4:8]), *current[8:])
    for bone in source:
        if bone not in leg_bones and tracks[bone] != source[bone]:
            raise ValueError('Non-leg track changed')
        if any(a[:4] != b[:4] or a[8:] != b[8:] for a, b in zip(source[bone], tracks[bone])):
            raise ValueError('Translation/scale/time changed')
    return tracks, key_results


def validate(skin, source, candidate, scale, ground):
    times = sorted({key[0] for clip in (source, candidate) for keys in clip.values() for key in keys})
    times = sorted(set(times + [(a + b) / 2 for a, b in zip(times, times[1:])]))
    ticks = {float(np.float32(np.float32(time) * np.float32(4800))) for time in times}
    key_ticks = sorted({int(np.float32(np.float32(key[0]) * np.float32(4800)))
                        for clip in (source, candidate) for keys in clip.values() for key in keys})
    temporal_ticks = set(key_ticks) | {(a + b) / 2 for a, b in zip(key_ticks, key_ticks[1:])}
    ticks.update(temporal_ticks)
    samples, failures = [], []
    previous = {}
    for tick in sorted(ticks):
        time = tick / 4800
        before = target_worlds(skin.bones, source, time, tick)
        after = target_worlds(skin.bones, candidate, time, tick)
        for side, chain in skin.chains.items():
            original, corrected = skin.measure(before, side, scale), skin.measure(after, side, scale)
            residual = max(0.0, ground - corrected['halo']['min_y'])
            delta = rotation_error(before[chain[2]].to_quaternion(), after[chain[2]].to_quaternion())
            sample = dict(time=time, runtime_tick=tick, side=side, original=original, corrected=corrected,
                          residual=residual, ankle_rotation_error_rad=delta)
            if residual > EPSILON:
                failures.append(dict(kind='sole_residual', time=time, runtime_tick=tick, side=side, value=residual))
            if delta > EPSILON:
                failures.append(dict(kind='ankle_rotation_interpolation', time=time, runtime_tick=tick, side=side, value=delta))
            # ほぼ同時刻のfloat丸め差を微分して速度にしない. 位置検査は全点で続ける.
            if tick in temporal_ticks and side in previous:
                old_time, old_before, old_after = previous[side]
                for part, bone in zip(('upper', 'lower', 'ankle'), chain[:3]):
                    first = rotation_error(old_before[bone].to_quaternion(), before[bone].to_quaternion())
                    second = rotation_error(old_after[bone].to_quaternion(), after[bone].to_quaternion())
                    sample[f'{part}_source_step_rad'] = first
                    sample[f'{part}_candidate_step_rad'] = second
                    sample[f'{part}_source_speed_rad'] = first / (time - old_time)
                    sample[f'{part}_candidate_speed_rad'] = second / (time - old_time)
                    sample['dt'] = time - old_time
            if tick in temporal_ticks:
                previous[side] = (time, before, after)
            samples.append(sample)
    # 元の最大姿勢差分を超える候補は自動採用せず、比較結果に残す.
    for side in skin.chains:
        for part in ('upper', 'lower', 'ankle'):
            subset = [sample for sample in samples if sample['side'] == side and f'{part}_source_step_rad' in sample]
            original_max = max((sample[f'{part}_source_speed_rad'] for sample in subset), default=0)
            candidate_max = max((sample[f'{part}_candidate_speed_rad'] for sample in subset), default=0)
            if candidate_max > original_max + EPSILON:
                failures.append(dict(kind='larger_pose_speed', side=side, part=part, original=original_max, candidate=candidate_max))
    return samples, failures


def refinement_time(grid, tick):
    ticks = [int(np.float32(np.float32(time) * np.float32(4800))) for time in grid]
    index = bisect.bisect_left(ticks, tick)
    if index == 0 or index == len(ticks) or ticks[index] == tick:
        raise ValueError('Serialized key invariant failed; subdivision cannot conceal it')
    if ticks[index] - ticks[index - 1] < 2:
        raise ValueError('Refinement exceeds the runtime 4800-tick key resolution')
    midpoint = (ticks[index - 1] + ticks[index]) // 2
    time = np.float32(midpoint / 4800)
    for _ in range(4):
        actual = int(np.float32(time * np.float32(4800)))
        if actual == midpoint:
            return float(time)
        time = np.nextafter(time, np.float32(math.inf if actual < midpoint else -math.inf))
    raise ValueError('Cannot represent the refinement key tick')


def decode_candidate(encoded, directory):
    directory.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=directory, delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(encoded)
        return clip_io.read_clip(temporary)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def adaptive_fit(skin, source, duration, scale, ground, name, directory, subdivisions):
    grid, leg_bones = check_tracks(skin, source, duration)
    history = []
    for depth in range(subdivisions + 1):
        expanded = copy.deepcopy(source)
        for bone in leg_bones:
            originals = {key[0]: key for key in source[bone]}
            expanded[bone] = []
            for time in grid:
                tick = int(np.float32(np.float32(time) * np.float32(4800)))
                key = originals[time] if time in originals else (time, *sample_track(source[bone], time, tick))
                expanded[bone].append(key)
        tracks, keys = fit(skin, expanded, duration, scale, ground)
        encoded = clip_writer.encode(tracks, duration, name, len(skin.bones))
        candidate, decoded_duration = decode_candidate(encoded, directory)
        if decoded_duration != duration:
            raise ValueError('Duration changed')
        for bone in source:
            if bone not in leg_bones and candidate[bone] != source[bone]:
                raise ValueError('Serialized non-leg track changed')
            by_time = {key[0]: key for key in candidate[bone]}
            for original in source[bone]:
                key = by_time[original[0]]
                if key[:4] != original[:4] or key[8:] != original[8:]:
                    raise ValueError('Original key time/translation/scale changed')
        samples, failures = validate(skin, source, candidate, scale, ground)
        geometry = [failure for failure in failures if 'time' in failure]
        history.append(dict(depth=depth, leg_key_count=len(grid), geometry_failures=len(geometry),
                            temporal_flags=len(failures) - len(geometry),
                            max_residual=max(sample['residual'] for sample in samples)))
        if not geometry or depth == subdivisions:
            return encoded, keys, samples, failures, history
        added = set()
        for failure in geometry:
            try:
                added.add(refinement_time(grid, failure['runtime_tick']))
            except ValueError as error:
                raise ValueError(str(error) + ': ' + json.dumps(dict(failure=failure, depth=depth, history=history))) from error
        next_grid = sorted(set(grid) | added)
        ticks = [int(np.float32(np.float32(time) * np.float32(4800))) for time in next_grid]
        if next_grid == grid or any(b <= a for a, b in zip(ticks, ticks[1:])):
            raise ValueError('Refinement exceeds the runtime 4800-tick key resolution')
        grid = next_grid


def publish(path, payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        # linkは既存出力を置換しない. 一時ファイルだけを後で解放する.
        os.link(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('skeleton', 'clip', 'output', 'report'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--actor-scale', type=float, required=True)
    parser.add_argument('--ground-y', type=float, default=0)
    parser.add_argument('--max-subdivisions', type=int, default=6)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else None)
    paths = [path.resolve() for path in (args.skeleton, args.clip, args.output, args.report)]
    if len(set(paths)) != 4 or args.output.exists() or args.report.exists():
        parser.error('Paths must be distinct; output and report must not exist')
    if not math.isfinite(args.actor_scale) or args.actor_scale <= 0 or not math.isfinite(args.ground_y):
        parser.error('Invalid actor scale/ground')
    if not args.name or not args.name.isascii():
        parser.error('A distinct ASCII trial name is required')
    if not 0 <= args.max_subdivisions <= 8:
        parser.error('Subdivision budget must be 0..8')
    raw = args.clip.read_bytes()
    header = clip_io.HEADER.unpack_from(raw)
    if raw[-header[3]:].decode('ascii') == args.name:
        parser.error('Trial name must differ from source clip name')
    hashes = {str(path.resolve()): digest(path) for path in (args.skeleton, args.clip)}
    report = dict(passed=False, adopted=False, input_sha256=hashes,
                  runtime_sampler_status='SDK_SLERP_AND_TRS_CHECKED_GAME_PENDING',
                  actor_scale=args.actor_scale, ground_y=args.ground_y,
                  scope='Upright uniform-scale flat-ground derivative trial. Not a runtime blend/terrain guarantee.')
    try:
        skin = Skin(args.skeleton)
        source, duration = clip_io.read_clip(args.clip)
        encoded, keys, samples, failures, history = adaptive_fit(
            skin, source, duration, args.actor_scale, args.ground_y, args.name, args.output.parent, args.max_subdivisions)
        # ローカル計算の検証だけではゲーム内の接地や遷移までは保証できない.
        failures.append(dict(kind='runtime_gameplay_unverified', reference='compare_sdk_fk_20261021.cpp'))
        report.update(key_results=keys, samples=samples, failures=failures,
                      refinement_history=history,
                      output_sha256=hashlib.sha256(encoded).hexdigest(), passed=not failures,
                      candidate_status='UNADOPTED_TRIAL', candidate_path=str(args.output.resolve()))
        if any(digest(Path(path)) != expected for path, expected in hashes.items()):
            raise ValueError('Source asset changed during fitting')
        publish(args.output, encoded)
    except (ValueError, RuntimeError, OSError, KeyError, IndexError, struct.error) as error:
        report['error'] = str(error)
        report['passed'] = False
    publish(args.report, json.dumps(report, indent=2).encode('utf-8'))
    print(json.dumps({key: value for key, value in report.items() if key not in ('key_results', 'samples', 'input_sha256')}, indent=2))
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
