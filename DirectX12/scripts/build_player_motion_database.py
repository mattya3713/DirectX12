"""Build a small Player pose-search database from paired RM FBX and MCLP files."""
import argparse
import bisect
import hashlib
import json
import math
import os
import statistics
import struct
import sys
import tempfile
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid
import retarget_player_world

HORIZONS = (0.2, 0.4, 0.6)
JOINTS = ('player_Wast', 'player_Foot_L', 'player_Foot_R')
GROUPS = ((0, 9, 'position', 1.0, 0.05),
          (9, 18, 'velocity', 1.0, 0.1),
          (18, 20, 'root_velocity', 12.0, 0.1),
          (20, 32, 'trajectory', 3.0, 0.1))


def tick_seconds(value):
    return int(struct.unpack('<f', struct.pack('<f', value * 4800.0))[0]) / 4800.0


def rotate_xz(point, yaw):
    cosine, sine = math.cos(yaw), math.sin(yaw)
    return Vector((cosine * point.x - sine * point.z, point.y,
                   sine * point.x + cosine * point.z))


def interpolate(times, points, time):
    if not times[0] - 1e-6 <= time <= times[-1] + 1e-6:
        raise ValueError('Trajectory query outside measured source interval')
    index = bisect.bisect_left(times, time)
    if index == 0:
        return points[0].copy()
    if index == len(times):
        return points[-1].copy()
    alpha = (time - times[index - 1]) / (times[index] - times[index - 1])
    return points[index - 1].lerp(points[index], alpha)


def measured_source(path, bones, names, player_scale):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    armature, prefix, action = import_mixamo.load_source_rig(path)
    basis = retarget_player_world.source_basis(armature, prefix)
    first, last = (round(value) for value in action.frame_range)
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    hip_root = armature.data.bones[prefix + 'Hips']
    while hip_root.parent is not None:
        hip_root = hip_root.parent
    if not math.isfinite(fps) or fps <= 0:
        raise ValueError('Expected finite positive source FPS')
    root = hip_root
    object_root = root.name == prefix + 'Hips'
    rest = analyze_dual_sword_retarget.target_worlds(bones, {}, 0)
    source_height = (basis @ armature.data.bones[prefix + 'Hips'].head_local).y
    if not math.isfinite(source_height) or source_height <= 0 or last <= first:
        raise ValueError('Expected an upright source and at least two frames')
    scale = rest[names['player_Wast']].translation.y * player_scale / source_height
    if not math.isfinite(scale) or scale <= 0:
        raise ValueError('Invalid source-to-Player scale')
    forward = sum((rest[names['player_Toe_' + side]].translation -
                   rest[names['player_Foot_' + side]].translation for side in ('L', 'R')), Vector())
    forward.y = 0
    forward.normalize()
    bpy.context.scene.frame_set(first)
    initial_object_inverse = armature.matrix_world.inverted()
    rest_rotation_inverse = root.matrix_local.to_3x3().inverted()
    times, positions, facings = [], [], []
    for frame in range(first, last + 1):
        bpy.context.scene.frame_set(frame)
        object_delta = initial_object_inverse @ armature.matrix_world
        pose = armature.pose.bones[root.name].matrix
        root_matrix = object_delta if object_root else object_delta @ pose
        position = basis @ root_matrix.translation * scale
        position.y = 0
        rotation = basis @ (object_delta.to_3x3() if object_root else
                            object_delta.to_3x3() @ pose.to_3x3() @ rest_rotation_inverse) @ basis.inverted()
        facing = rotation @ forward
        facing.y = 0
        if facing.length < 1e-5:
            raise ValueError('Root facing has no horizontal component')
        times.append((frame - first) / fps)
        positions.append(position)
        facings.append(facing.normalized())
    origin = positions[0].copy()
    return times, [point - origin for point in positions], facings, scale, list(forward), ('object:' + armature.name if object_root else root.name)


def build_entry(entry, root, bones, names, player_scale):
    filename = Path(entry['source']).name
    suffix = filename.removeprefix('A_DualSwordAnimationV4_').removesuffix('.fbx')
    source = root / '.ai-project/technical/imports/DualSwordAnimationV4/full' / entry['mode'] / filename
    source_hash = hashlib.sha256(source.read_bytes()).hexdigest()
    if source_hash != entry['sha256']:
        raise ValueError('Source checksum differs from playlist: ' + filename)
    clip_path = root / 'DirectX12/Data/Model/mmdl/mstc' / ('player__' + entry['clip'] + '.mclp')
    tracks, duration = make_player_run_hybrid.read_clip(clip_path)
    tracks = {index: [(tick_seconds(key[0]), *key[1:]) for key in keys] for index, keys in tracks.items()}
    times, roots, facings, scale, forward, source_root = measured_source(source, bones, names, player_scale)
    idle = suffix == 'Idle_IP'
    if not idle and abs(duration - len(times) * (times[1] - times[0])) > 0.001:
        raise ValueError(f'Source and imported clip cadence differ: {suffix}, {duration}, {len(times)}, {times[1]}')
    if idle:
        if max(point.length for point in roots) > 0.1:
            raise ValueError('Idle has unexpected world travel')
        roots = [Vector() for _ in roots]
        facings = [Vector(forward) for _ in facings]
    elif (roots[-1] - roots[0]).length < 0.1:
        raise ValueError('RM source has no measurable travel: ' + suffix)
    canonical_yaw = math.atan2(forward[0], forward[2])
    dt = 1 / 30
    end = min(times[-1], tick_seconds(duration))
    valid_end = end if idle else end - HORIZONS[-1]
    features = []
    for index in range(math.floor(valid_end / dt + 1e-6) + 1):
        time = index * dt
        lo, hi = max(0, time - dt), min(end, time + dt)
        facing = interpolate(times, facings, time).normalized()
        yaw = math.atan2(facing.x, facing.z) - canonical_yaw
        position = interpolate(times, roots, time)
        root_velocity = (interpolate(times, roots, hi) - interpolate(times, roots, lo)) / (hi - lo)
        pose = analyze_dual_sword_retarget.target_worlds(bones, tracks, time)
        before = analyze_dual_sword_retarget.target_worlds(bones, tracks, lo)
        after = analyze_dual_sword_retarget.target_worlds(bones, tracks, hi)
        positions, velocities = [], []
        for joint in JOINTS:
            bone_index = names[joint]
            positions.extend(rotate_xz(pose[bone_index].translation * player_scale, yaw))
            velocity = (after[bone_index].translation - before[bone_index].translation) * player_scale / (hi - lo)
            velocities.extend(rotate_xz(velocity + root_velocity, yaw))
        root_local = rotate_xz(root_velocity, yaw)
        vector = [*positions, *velocities, root_local.x, root_local.z]
        for horizon in HORIZONS:
            future_position = position if idle else interpolate(times, roots, time + horizon)
            future_facing = Vector(forward) if idle else interpolate(times, facings, time + horizon).normalized()
            offset = rotate_xz(future_position - position, yaw)
            direction = rotate_xz(future_facing, yaw).normalized()
            vector.extend((offset.x, offset.z, direction.x, direction.z))
        if len(vector) != 32 or not all(math.isfinite(value) for value in vector):
            raise ValueError('Invalid feature vector')
        features.append({'time': time, 'values': vector})
    if not features:
        raise ValueError('No measured future interval: ' + suffix)
    return {'clip': entry['clip'], 'source': entry['source'], 'source_sha256': source_hash,
            'clip_sha256': hashlib.sha256(clip_path.read_bytes()).hexdigest(),
            'kind': 'idle' if idle else ('walk' if suffix.startswith('Walk_') else 'run'),
            'duration': tick_seconds(duration), 'source_root': source_root,
            'source_to_world_scale': scale, 'valid_end': valid_end,
            'mean_root_velocity_xz': [(roots[-1][axis] - roots[0][axis]) / times[-1] for axis in (0, 2)],
            'canonical_forward_xz': [forward[0], forward[2]], 'samples': features}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--player-scale', type=float, default=1.36)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    if args.output.exists():
        raise FileExistsError(args.output)
    if not math.isfinite(args.player_scale) or args.player_scale <= 0:
        raise ValueError('Player scale must be finite and positive')
    root = args.project.resolve()
    skeleton = root / 'DirectX12/Data/Model/mmdl/mskin/player.mskn'
    bones = import_mixamo.read_skeleton(skeleton)
    names = {bone['name']: index for index, bone in enumerate(bones)}
    manifest = json.loads((root / 'DirectX12/Data/Json/Debug/PlayerMotionPlaylist.json').read_text())
    selected = [entry for entry in manifest['clips']
                if Path(entry['source']).name == 'A_DualSwordAnimationV4_Idle_IP.fbx'
                or (entry['mode'] == 'RM' and Path(entry['source']).name.startswith(
                    ('A_DualSwordAnimationV4_Run_', 'A_DualSwordAnimationV4_Walk_')))]
    clips = []
    for entry in selected:
        clip = build_entry(entry, root, bones, names, args.player_scale)
        clips.append(clip)
        print('MEASURED', clip['clip'], len(clip['samples']), clip['mean_root_velocity_xz'], flush=True)
    raw = [sample['values'] for clip in clips for sample in clip['samples']]
    mean = [statistics.fmean(row[index] for row in raw) for index in range(32)]
    standard_deviation = [statistics.pstdev(row[index] for row in raw) for index in range(32)]
    scales, weights = [0.0] * 32, [0.0] * 32
    for start, end, name, weight, floor in GROUPS:
        scale = max(floor, math.sqrt(statistics.fmean(value ** 2 for value in standard_deviation[start:end])))
        for index in range(start, end):
            scales[index], weights[index] = scale, weight / (end - start)
    data = {'version': 1, 'sample_hz': 30, 'dimensions': 32, 'player_scale': args.player_scale,
            'skeleton_sha256': hashlib.sha256(skeleton.read_bytes()).hexdigest(),
            'coordinate_space': 'Player model axes, world-sized, current root yaw removed; +Y up',
            'pose_joints': list(JOINTS), 'horizons': list(HORIZONS),
            'boundary_policy': 'RM ends excluded where measured future is unavailable; no synthetic loop',
            'feature_layout': ['position: hip/left-foot/right-foot xyz',
                               'world velocity: hip/left-foot/right-foot xyz', 'root velocity xz',
                               'future: displacement xz, facing xz per horizon'],
            'mean': mean, 'scale': scales, 'weights': weights,
            'groups': [list(group) for group in GROUPS], 'clips': clips,
            'sample_count': len(raw), 'scope': 'Opt-in runtime comparison database; not default gameplay selection or foot-lock proof'}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=args.output.parent,
                                         suffix='.json.tmp', delete=False) as file:
            temporary = Path(file.name)
            json.dump(data, file, separators=(',', ':'), allow_nan=False)
            file.flush()
            os.fsync(file.fileno())
        if args.output.exists():
            raise FileExistsError(args.output)
        os.rename(temporary, args.output)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)
    print('DATABASE_WROTE', args.output, 'clips', len(clips), 'samples', len(raw))


if __name__ == '__main__':
    main()
