import argparse
import csv
import hashlib
import json
import math
import sys
from pathlib import Path

from analyze_qa import analyze
from visual_qa import decode_frame_marker


PLAYER_ATTACK, ENEMY_DAMAGE = 2, 16
PLAYER_DAMAGE, ENEMY_ATTACK, PLAYER_PARRY = 4, 8, 32
PLAYER_BODY, ENEMY_BODY, BOSS_PUSH = 64, 128, 512
PAIR_TYPES = {(PLAYER_ATTACK, ENEMY_DAMAGE): 'boss_hp',
              (ENEMY_ATTACK, PLAYER_DAMAGE): 'hp',
              (ENEMY_ATTACK, PLAYER_PARRY): None, (BOSS_PUSH, PLAYER_BODY): None}


def vector(value, size):
    if not isinstance(value, list) or len(value) != size:
        raise ValueError('Invalid vector length')
    if any(type(v) not in (int, float) or not math.isfinite(v) for v in value):
        raise ValueError('Non-finite or invalid geometry')
    return value


def subtract(a, b):
    return [x - y for x, y in zip(a, b)]


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def segment_distance(a, b, c, d):
    u, v, w = subtract(b, a), subtract(d, c), subtract(a, c)
    uu, vv, uv, uw, vw = dot(u, u), dot(v, v), dot(u, v), dot(u, w), dot(v, w)
    clamp = lambda x: max(0.0, min(1.0, x))
    if uu <= 1e-20 and vv <= 1e-20:
        return math.sqrt(dot(w, w))
    if uu <= 1e-20:
        s, t = 0.0, clamp(vw / vv)
    elif vv <= 1e-20:
        s, t = clamp(-uw / uu), 0.0
    else:
        denominator = uu * vv - uv * uv
        s = clamp((uv * vw - uw * vv) / denominator) if denominator > 1e-20 else 0.0
        t = (uv * s + vw) / vv
        if t < 0:
            t, s = 0.0, clamp(-uw / uu)
        elif t > 1:
            t, s = 1.0, clamp((uv - uw) / uu)
    residual = [w[i] + s * u[i] - t * v[i] for i in range(3)]
    return math.sqrt(max(0.0, dot(residual, residual)))


def clearance(a, b):
    return segment_distance(a['start'], a['end'], b['start'], b['end']) - a['radius'] - b['radius']


def validate_snapshot(snapshot, frame, run_id, elapsed):
    snapshot_time, reference_time = float(snapshot['elapsed']), float(elapsed)
    if not math.isfinite(snapshot_time) or not math.isfinite(reference_time):
        raise ValueError('Non-finite geometry or reference timestamp')
    if (snapshot['schema'] != 'collision-v2' or snapshot['run_id'] != run_id or
            snapshot['frame'] != frame or snapshot['draw_frame'] != frame or
            snapshot['phase'] != 'post_collision_post_draw' or
            snapshot['hp_phase'] != 'previous_collision_consumed' or
            abs(snapshot_time - reference_time) > 1e-6):
        raise ValueError('Geometry identity or recording phase mismatch')
    camera = snapshot['camera']
    vector(camera['view'], 16)
    vector(camera['proj'], 16)
    viewport = vector(camera['viewport'], 4)
    if viewport[2] <= 0 or viewport[3] <= 0:
        raise ValueError('Invalid viewport')
    rect = vector(camera['image_rect'], 4)
    if camera['mapping'] != 'submitted_scene_texture_quad' or rect[2] <= 0 or rect[3] <= 0:
        raise ValueError('Game View image mapping is unverified')
    identities = set()
    for collider in snapshot['colliders']:
        if type(collider['id']) is not int or collider['id'] < 0 or collider['id'] in identities:
            raise ValueError('Duplicate or invalid collider identity')
        identities.add(collider['id'])
        for field in ('id', 'source_id', 'group', 'target', 'activation', 'shape'):
            if type(collider[field]) is not int or collider[field] < 0:
                raise ValueError('Invalid collider metadata')
        if type(collider['active']) is not bool:
            raise ValueError('Invalid active flag')
        if collider['shape'] == 1:
            for segment in [collider] + collider['trace']:
                vector(segment['start'], 3)
                vector(segment['end'], 3)
                radius = segment['radius']
                if type(radius) not in (int, float) or not math.isfinite(radius) or radius < 0:
                    raise ValueError('Invalid capsule radius')
            previous = -1.0
            previous_sample = None
            for sample in collider['trace']:
                fraction = sample['fraction']
                if not math.isfinite(fraction) or not 0 <= fraction <= 1 or fraction < previous:
                    raise ValueError('Invalid trace order')
                sweep = sample.get('sphere_sweep', False)
                if type(sweep) is not bool:
                    raise ValueError('Invalid sphere sweep flag')
                if sweep and (previous_sample is None or fraction <= previous or
                              sample['start'] != sample['end'] or
                              previous_sample['start'] != previous_sample['end'] or
                              sample['radius'] != previous_sample['radius'] or
                              sample['activation'] != previous_sample['activation']):
                    raise ValueError('Invalid sphere sweep interval')
                previous = fraction
                previous_sample = sample
                if (type(sample['activation']) is not int or
                        not 0 <= sample['activation'] <= collider['activation']):
                    raise ValueError('Invalid trace activation')
            if len(collider['trace']) > 64 or (not collider['active'] and collider['trace']):
                raise ValueError('Invalid trace capacity or inactive trace')
            if collider['trace_pending']:
                raise ValueError('Trace was not consumed by collision detection')
            if 'vertical_sweep' in collider:
                if type(collider['vertical_sweep']) is not bool:
                    raise ValueError('Invalid vertical sweep flag')
                if collider['vertical_sweep']:
                    begin = collider['sweep_begin']
                    vector(begin['center'], 3)
                    if (not collider['active'] or any(type(begin[k]) not in (int, float) or
                            not math.isfinite(begin[k]) or begin[k] < 0 for k in ('radius', 'height'))):
                        raise ValueError('Invalid vertical sweep pose')
        for event in collider['events']:
            vector(event['contact'], 3)
            if not math.isfinite(event['amount']):
                raise ValueError('Invalid collision amount')
            for field in ('other_id', 'self_activation', 'other_activation'):
                if type(event[field]) is not int or event[field] < 0:
                    raise ValueError('Invalid collision event identity')
    return snapshot


def inspect_geometry(snapshots, states):
    pairs, hp_links, seen = [], [], set()
    for frame, snapshot in enumerate(snapshots):
        colliders = snapshot['colliders']
        previous = {c['id']: c for c in snapshots[frame - 1]['colliders']} if frame else {}
        weapons = [c for c in colliders if c['group'] in (PLAYER_ATTACK, ENEMY_ATTACK, BOSS_PUSH) and c['shape'] == 1 and c['active']]
        receivers = [c for c in colliders if c['group'] in (ENEMY_DAMAGE, PLAYER_DAMAGE, PLAYER_PARRY, PLAYER_BODY) and c['shape'] == 1 and c['active']]
        for weapon in weapons:
            for receiver in receivers:
                pair_type = (weapon['group'], receiver['group'])
                if pair_type not in PAIR_TYPES:
                    continue
                if not (weapon['target'] & receiver['group'] and receiver['target'] & weapon['group']):
                    continue
                prior = previous.get(receiver['id'])
                stationary = (prior is not None and prior['active'] and
                              prior['activation'] == receiver['activation'] and
                              all(prior[k] == receiver[k] for k in ('start', 'end', 'radius')))
                samples = weapon['trace'] if weapon['has_trace'] else [weapon]
                # 0はCollisionDetectorが現在の有効化IDへ補う単発trace.
                sample_activation = lambda sample: sample['activation'] or weapon['activation']
                activations = {sample_activation(sample) for sample in samples} | {weapon['activation']}
                hits = [event for event in weapon['events'] if event['other_id'] == receiver['id']]
                for activation in sorted(activations):
                    window_samples = [sample for sample in samples if sample_activation(sample) == activation]
                    window_hits = [hit for hit in hits if hit['self_activation'] == activation]
                    sample_min = min((clearance(sample, receiver) for sample in window_samples), default=None)
                    row = {'frame': frame, 'weapon_id': weapon['id'], 'source_id': weapon['source_id'],
                           'receiver_id': receiver['id'], 'activation': activation,
                           'weapon_group': weapon['group'], 'receiver_group': receiver['group'],
                           'current_pose_clearance': clearance(weapon, receiver), 'sample_min_clearance': sample_min,
                           'sample_count': len(window_samples), 'receiver_stationary': stationary,
                           'collision_events': len(window_hits), 'status': 'review_required'}
                    if any(sample.get('sphere_sweep') for sample in window_samples):
                        row['status'] = 'sphere_sweep_unverified'
                    elif weapon.get('vertical_sweep'):
                        row['status'] = 'vertical_sweep_unverified'
                    elif weapon['group'] == ENEMY_ATTACK and 'vertical_sweep' not in weapon and not weapon['has_trace']:
                        row['status'] = 'source_sweep_unrecorded'
                    elif not stationary:
                        row['status'] = 'receiver_motion_unverified'
                    elif sample_min is not None and sample_min < -1e-6 and not window_hits:
                        row['status'] = 'sample_overlap_without_event_candidate'
                    pairs.append(row)
                for hit in hits:
                    key = (weapon['source_id'], hit['self_activation'], receiver['id'])
                    if key in seen:
                        continue
                    seen.add(key)
                    hp_field = PAIR_TYPES[pair_type]
                    hp_delta = (float(states[frame + 1][hp_field]) - float(states[frame][hp_field])
                                if hp_field is not None and frame + 1 < len(states) else None)
                    link = {'collision_frame': frame, 'hp_frame': frame + 1 if hp_delta is not None else None,
                                     'source_id': key[0], 'activation': key[1], 'receiver_id': key[2],
                                     'receiver_group': receiver['group'], 'hp_field': hp_field,
                                     'next_frame_hp_delta': hp_delta,
                                     'interpretation': 'temporal_association_only_not_damage_causation'}
                    if hp_field == 'boss_hp':
                        link['next_frame_boss_hp_delta'] = hp_delta
                    hp_links.append(link)
    return {'status': 'candidate' if any(p['status'].endswith('_candidate') for p in pairs) else 'review_required',
            'pairs': pairs, 'first_contacts': hp_links,
            'limits': ['Only explicit attack/damage, EnemyAttack/PlayerParry and BossPush/PlayerBody capsule pairs are compared.',
                       'Sample clearance is not a replacement for continuous swept collision detection.',
                       'Explicit vertical sweeps and old Boss records without sweep metadata remain unverified.',
                       'Sphere sweep intervals are recorded but point-sample clearance does not verify their continuous contacts.',
                       'Moving receivers are unverified because previous-pose data is consumed before recording.',
                       'One-frame HP association does not prove damage acceptance or visual agreement.',
                       'No active pair is not proof of normal gameplay.']}


def project(point, camera):
    value = list(point) + [1.0]
    for name in ('view', 'proj'):
        m = camera[name]
        value = [sum(value[row] * m[row * 4 + col] for row in range(4)) for col in range(4)]
    if not all(math.isfinite(v) for v in value) or value[3] <= 1e-6:
        return None
    x, y, z = [v / value[3] for v in value[:3]]
    if not 0 <= z <= 1 or abs(x) > 100 or abs(y) > 100:
        return None
    left, top, width, height = camera['image_rect']
    return left + (x + 1) * width / 2, top + (1 - y) * height / 2


def draw_capsule(draw, capsule, camera, color, rings):
    a, b = project(capsule['start'], camera), project(capsule['end'], camera)
    if a and b:
        draw.line([a, b], fill=color, width=2)
    if not rings:
        return
    for center in (capsule['start'], capsule['end']):
        for axes in ((0, 1), (0, 2), (1, 2)):
            previous = None
            for i in range(25):
                point = list(center)
                angle = i * math.tau / 24
                point[axes[0]] += capsule['radius'] * math.cos(angle)
                point[axes[1]] += capsule['radius'] * math.sin(angle)
                current = project(point, camera)
                if previous and current:
                    draw.line([previous, current], fill=color, width=1)
                previous = current


def review(run_dir, output_dir):
    from PIL import Image, ImageDraw
    run, output = Path(run_dir).resolve(strict=True), Path(output_dir).resolve()
    case = json.loads((run / 'case.json').read_text(encoding='utf-8-sig'))
    numeric = analyze(run, case)
    if numeric['status'] == 'inconclusive':
        raise ValueError('Numeric evidence is inconsistent')
    summary = json.loads((run / 'summary.json').read_text(encoding='utf-8-sig'))
    if summary.get('frameMarker') != 'magenta16-v1':
        raise ValueError('Verified image frame markers are required')
    with (run / 'game' / 'states.csv').open(encoding='utf-8-sig', newline='') as f:
        states = list(csv.DictReader(f))
    geometry_path = run / 'game' / 'collision_geometry.jsonl'
    snapshots = [json.loads(line) for line in geometry_path.read_text(encoding='utf-8').splitlines()]
    if len(snapshots) != len(states):
        raise ValueError('Geometry and state frame counts differ')
    hashes = {}
    for frame, (snapshot, state) in enumerate(zip(snapshots, states)):
        validate_snapshot(snapshot, frame, summary['runId'], float(state['elapsed']))
        path = run / 'game' / f'{frame:04d}.png'
        with Image.open(path) as image:
            if decode_frame_marker(image.convert('RGB')) != frame:
                raise ValueError('Image frame does not match geometry')
            left, top, width, height = snapshot['camera']['image_rect']
            if left < 0 or top < 0 or left + width > image.width + 1 or top + height > image.height + 1:
                raise ValueError('Game View image is clipped or outside the capture')
        hashes[path.name] = hashlib.sha256(path.read_bytes()).hexdigest()
    output.mkdir(parents=False, exist_ok=False)
    result = inspect_geometry(snapshots, states)
    result.update(run=str(run), numeric_status=numeric['status'], image_status='review_required',
                  image_sha256=hashes, geometry_sha256=hashlib.sha256(geometry_path.read_bytes()).hexdigest(),
                  tool_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                  evidence_sha256={name: hashlib.sha256((run / name).read_bytes()).hexdigest()
                                   for name in ('summary.json', 'sequence.json', 'case.json', 'game/states.csv', 'game/fixed_steps.csv')})
    for frame, snapshot in enumerate(snapshots):
        with Image.open(run / 'game' / f'{frame:04d}.png') as image:
            image = image.convert('RGB')
            layer = Image.new('RGBA', image.size)
            draw = ImageDraw.Draw(layer)
            for collider in snapshot['colliders']:
                colors = {PLAYER_ATTACK: (255, 70, 90), ENEMY_ATTACK: (255, 70, 90),
                          ENEMY_DAMAGE: (40, 220, 255), PLAYER_DAMAGE: (40, 220, 255),
                          PLAYER_PARRY: (60, 255, 80), BOSS_PUSH: (220, 100, 255),
                          PLAYER_BODY: (180, 180, 180), ENEMY_BODY: (180, 180, 180)}
                if collider['shape'] != 1 or not collider['active'] or collider['group'] not in colors:
                    continue
                for sample in collider['trace']:
                    draw_capsule(draw, sample, snapshot['camera'], (255, 180, 50), False)
                draw_capsule(draw, collider, snapshot['camera'], colors[collider['group']], True)
                if collider.get('vertical_sweep'):
                    begin = collider['sweep_begin']
                    half = max(0.0, begin['height'] * .5 - begin['radius'])
                    center = begin['center']
                    draw_capsule(draw, {'start': [center[0], center[1] - half, center[2]],
                                       'end': [center[0], center[1] + half, center[2]],
                                       'radius': begin['radius']}, snapshot['camera'], (255, 180, 50), True)
                for event in collider['events']:
                    p = project(event['contact'], snapshot['camera'])
                    if p:
                        draw.ellipse([p[0] - 4, p[1] - 4, p[0] + 4, p[1] + 4], outline='white', width=2)
            left, top, width, height = snapshot['camera']['image_rect']
            bounds = (int(left), int(top), int(left + width), int(top + height))
            image.paste(layer.crop(bounds), bounds[:2], layer.crop(bounds))
            draw = ImageDraw.Draw(image)
            draw.rectangle([0, 0, min(image.width - 1, 650), 38], fill='black')
            draw.text((5, 3), f'ANNOTATED COPY {frame}: red=attack orange=trace cyan=hurt green=parry purple=push grey=body', fill='white')
            draw.text((5, 20), f'Boss HP {states[frame]["boss_hp"]}; collision consumed on next update', fill='white')
            image.save(output / f'{frame:04d}.png')
    (output / 'collision_report.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return result


def main():
    parser = argparse.ArgumentParser(description='Correlate actual collision geometry, frame images and HP without changing game hitboxes.')
    parser.add_argument('run_dir')
    parser.add_argument('output_dir')
    args = parser.parse_args()
    try:
        result = review(args.run_dir, args.output_dir)
        print(json.dumps({'status': result['status'], 'first_contacts': result['first_contacts'],
                          'pairs': len(result['pairs']), 'output': str(Path(args.output_dir).resolve())}, indent=2))
        return 0
    except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
        print(json.dumps({'status': 'inconclusive', 'error': str(exc)}))
        return 2


if __name__ == '__main__':
    sys.exit(main())
