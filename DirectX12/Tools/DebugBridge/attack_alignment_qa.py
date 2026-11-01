import argparse
import csv
import hashlib
import html
import json
import math
import os
import struct
import sys
from pathlib import Path

from analyze_qa import analyze
from collision_qa import draw_capsule, validate_snapshot, vector
from visual_qa import decode_frame_marker


def sha(data):
    return hashlib.sha256(data).hexdigest()


def finite(value, name, minimum=0):
    if type(value) not in (int, float) or not math.isfinite(value) or value < minimum:
        raise ValueError(f'Invalid {name}')
    return value


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def freeze_contract(selection, repo):
    if not isinstance(selection, dict) or set(selection) - {'path', 'required_states', 'require_all_windows'}:
        raise ValueError('Invalid attack_alignment selection')
    root = Path(repo).resolve(strict=True)
    path = (root / selection['path']).resolve(strict=True)
    if not path.is_relative_to(root) or path.suffix != '.json':
        raise ValueError('Attack contract must be a repository JSON file')
    raw = path.read_bytes()
    contract = json.loads(raw.decode('utf-8-sig'))
    contract['contract_source'] = {'path': path.relative_to(root).as_posix(), 'sha256': sha(raw)}
    contract['required_states'] = selection['required_states']
    contract['require_all_windows'] = selection.get('require_all_windows', True)
    for state in contract['states']:
        source = (root / state['settings']).resolve(strict=True)
        if not source.is_relative_to(root) or source.suffix != '.json':
            raise ValueError('Attack settings must be a repository JSON file')
        data = source.read_bytes()
        settings = json.loads(data.decode('utf-8-sig'))
        state.update(settings_sha256=sha(data), clip=settings['AnimationClip'],
                     animation_speed=settings['AnimationSpeed'], windows=settings['ColliderWindows'])
    validate_contract(contract)
    return contract


def validate_contract(contract):
    if contract['schema'] != 'attack-contract-v1' or not isinstance(contract['basis'], str) or not contract['basis'].strip():
        raise ValueError('Attack contract needs schema and basis')
    for name in ('position_tolerance', 'time_tolerance', 'clip_tolerance'):
        if finite(contract[name], name) == 0:
            raise ValueError('Tolerance must be positive')
    ids = []
    for state in contract['states']:
        if type(state['id']) is not int or state['id'] < 0 or state['id'] in ids:
            raise ValueError('Duplicate or invalid state')
        ids.append(state['id'])
        if not state['clip'] or finite(state['animation_speed'], 'animation speed') == 0:
            raise ValueError('Invalid clip configuration')
        end = 0
        if not state['windows']:
            raise ValueError('No attack windows')
        for window in state['windows']:
            start, duration = finite(window['start'], 'window start'), finite(window['duration'], 'duration')
            if duration <= 0 or start < end or duration <= contract['time_tolerance'] * 2:
                raise ValueError('Overlapping, empty or unresolved attack window')
            end = start + duration
    inactive = contract['inactive_states']
    required = contract['required_states']
    if (not ids or not isinstance(required, list) or not required or len(set(required)) != len(required) or
            any(type(v) is not int or v not in ids for v in required) or
            any(type(v) is not int or v < 0 or v in ids for v in inactive) or
            type(contract['require_all_windows']) is not bool):
        raise ValueError('Invalid required/inactive states')
    if len(contract['weapons']) != 2 or {w['side'] for w in contract['weapons']} != {'L', 'R'}:
        raise ValueError('Player contract needs both hands')
    for weapon in contract['weapons']:
        vector(weapon['start'], 3)
        vector(weapon['end'], 3)
        if not weapon['bone'] or finite(weapon['radius'], 'weapon radius') == 0:
            raise ValueError('Invalid weapon reference')


def window_bounds(window):
    start = f32(window['start'])
    return start, f32(start + f32(window['duration']))


def crossed_windows(windows, previous, current):
    if previous == current:
        return []
    return [i for i, window in enumerate(windows)
            if current >= window_bounds(window)[0] and previous < window_bounds(window)[1]]


def transform(local, probes):
    origin = probes[0]
    return [origin[axis] + sum(local[k] * (probes[k + 1][axis] - origin[axis]) for k in range(3)) for axis in range(3)]


def endpoint_error(a, b):
    direct = max(math.dist(a['start'], b['start']), math.dist(a['end'], b['end']))
    reverse = max(math.dist(a['start'], b['end']), math.dist(a['end'], b['start']))
    return min(direct, reverse)


def inspect_alignment(snapshots, contract):
    validate_contract(contract)
    definitions = {s['id']: s for s in contract['states']}
    findings, rows, unsupported = [], [], set()
    visited, reached = set(), set()
    tolerance = contract['time_tolerance']
    previous_probe = None
    epoch = 0
    activations = {}

    def finding(frame, kind, message, side=None):
        findings.append({'frame': frame, 'kind': kind, 'message': message, 'side': side, 'image': f'{frame:04d}.png'})

    for frame, snapshot in enumerate(snapshots):
        probe = snapshot.get('attack_alignment')
        if not probe or probe.get('schema') != 'attack-alignment-v1':
            raise ValueError('attack-alignment-v1 observation is missing; old captures cannot prove alignment')
        state_id = probe['state']
        if type(state_id) is not int or not isinstance(probe['clip'], str):
            raise ValueError('Invalid observed state/clip')
        for field in ('clip_seconds', 'clip_duration', 'playback_speed'):
            finite(probe[field], field)
        scale = vector(probe['scale'], 3)
        if min(scale) <= 0 or max(scale) - min(scale) > 1e-6:
            raise ValueError('Weapon reference requires a positive uniform model scale')
        if len(probe['hands']) != 2 or {h['side'] for h in probe['hands']} != {'R', 'L'}:
            raise ValueError('Missing or duplicate hand observation')
        if len({h['collider_id'] for h in probe['hands']}) != 2:
            raise ValueError('Both hands refer to one collider')
        colliders = {c['id']: c for c in snapshot['colliders']}
        definition = definitions.get(state_id)
        combat = probe['combat']
        current = previous = None
        expected = []
        if definition:
            visited.add(state_id)
            if not isinstance(combat, dict):
                raise ValueError('Attack state clock is missing')
            current, previous = finite(combat['current'], 'current state time'), finite(combat['previous'], 'previous state time')
            if current < previous:
                raise ValueError('State clock moved backwards inside an update')
            prior_combat = previous_probe['combat'] if previous_probe else None
            same_state = previous_probe and previous_probe['state'] == state_id and prior_combat
            if not same_state or (current == previous == 0 and prior_combat['current'] > 0):
                epoch += 1
            elif abs(previous - prior_combat['current']) > tolerance:
                finding(frame, 'clock_discontinuity', 'Previous state time does not match the preceding observation')
            if (probe['clip'] != definition['clip'] or combat['clip'] != definition['clip'] or
                    abs(finite(combat['animation_speed'], 'configured speed') - definition['animation_speed']) > tolerance):
                finding(frame, 'clip_configuration', 'State and rendered animation disagree with the frozen contract')
            observed_windows = combat['windows']
            if len(observed_windows) != len(definition['windows']) or any(
                    abs(finite(a[k], k) - b[k]) > tolerance
                    for a, b in zip(observed_windows, definition['windows']) for k in ('start', 'duration')):
                raise ValueError('Loaded collider windows differ from the frozen settings; recheck deployment')
            for window in observed_windows:
                if type(window['activation']) is not int or window['activation'] < 0:
                    raise ValueError('Invalid window activation')
            expected = crossed_windows(definition['windows'], previous, current)
            reached.update((state_id, index) for index in expected)
            expected_clip = min(current * definition['animation_speed'], probe['clip_duration'])
            if abs(probe['clip_seconds'] - expected_clip) > contract['clip_tolerance']:
                finding(frame, 'animation_clock', f'Rendered clip {probe["clip_seconds"]:.6f}s; state clock implies {expected_clip:.6f}s')
        elif state_id not in contract['inactive_states']:
            unsupported.add(state_id)

        for spec in contract['weapons']:
            hand = next(h for h in probe['hands'] if h['side'] == spec['side'])
            if hand['bone'] != spec['bone'] or len(hand['probes']) != 4:
                raise ValueError('Hand basis does not match the weapon reference')
            for point in hand['probes']:
                vector(point, 3)
            collider = colliders.get(hand['collider_id'])
            if not collider or collider['shape'] != 1 or collider['group'] not in (0, 2, 0xFFFFFFFF):
                raise ValueError('Player hand collider identity is invalid')
            if (definition or collider['active']) and collider['group'] != 2:
                finding(frame, 'attack_mask', 'Attack collider has no PlayerAttack mask', spec['side'])
            reference = {'start': transform(spec['start'], hand['probes']), 'end': transform(spec['end'], hand['probes']),
                         'radius': spec['radius'] * max(scale)}
            expected_active = bool(expected) if definition or state_id in contract['inactive_states'] else None
            error = radius_error = None
            if expected_active is not None and collider['active'] != expected_active:
                finding(frame, 'missing_active' if expected_active else 'active_outside_window',
                        f'Expected active={expected_active}, recorded active={collider["active"]}', spec['side'])
            # Current-pose capsules remain updated during normal-combo windup and recovery.
            if definition:
                error = endpoint_error(collider, reference)
                radius_error = abs(collider['radius'] - reference['radius'])
                if error > contract['position_tolerance']:
                    finding(frame, 'position_mismatch', f'Endpoint error {error:.7f} world units', spec['side'])
                if radius_error > contract['position_tolerance']:
                    finding(frame, 'radius_mismatch', f'Radius error {radius_error:.7f} world units', spec['side'])
                trace = collider['trace']
                if expected_active and (not collider['has_trace'] or not trace):
                    finding(frame, 'missing_trace', 'Active interval has no swept samples', spec['side'])
                samples_by_window = {index: [] for index in expected}
                for sample in trace:
                    seconds = previous + (current - previous) * sample['fraction']
                    matches = [index for index in expected if
                               window_bounds(definition['windows'][index])[0] - tolerance <= seconds <=
                               window_bounds(definition['windows'][index])[1] + tolerance]
                    if len(matches) != 1:
                        finding(frame, 'trace_outside_window', f'Sample at state time {seconds:.7f}s', spec['side'])
                        continue
                    index = matches[0]
                    samples_by_window[index].append(seconds)
                    expected_id = combat['windows'][index]['activation']
                    if expected_id <= 0 or sample['activation'] != expected_id:
                        finding(frame, 'activation_mismatch', f'Wrong attack identity in window {index}', spec['side'])
                    key = (epoch, index)
                    if key in activations and activations[key] != expected_id:
                        finding(frame, 'activation_changed', f'Attack identity changed during window {index}', spec['side'])
                    activations[key] = expected_id
                    if sample['fraction'] == 1.0 and endpoint_error(sample, reference) > contract['position_tolerance']:
                        finding(frame, 'trace_end_pose', 'End-of-update trace differs from the rendered hand reference', spec['side'])
                for index, times in samples_by_window.items():
                    start, end = window_bounds(definition['windows'][index])
                    first, last = max(previous, start), min(current, end)
                    if not times or abs(min(times) - first) > tolerance or abs(max(times) - last) > tolerance:
                        finding(frame, 'trace_window_gap', f'Samples do not cover crossed window {index}', spec['side'])
            rows.append({'frame': frame, 'state': state_id, 'clip': probe['clip'], 'clip_seconds': probe['clip_seconds'],
                         'state_previous': previous, 'state_seconds': current, 'side': spec['side'],
                         'expected_windows': expected, 'expected_active': expected_active, 'actual_active': collider['active'],
                         'position_error': error, 'radius_error': radius_error, 'reference': reference,
                         'collider_id': collider['id'], 'sample_count': len(collider['trace'])})
        previous_probe = probe
    missing_states = sorted(set(contract['required_states']) - visited)
    missing_windows = [[state, index] for state in contract['required_states']
                       for index in range(len(definitions[state]['windows'])) if (state, index) not in reached]
    incomplete = not snapshots or missing_states or unsupported or (contract['require_all_windows'] and missing_windows)
    status = 'fail' if findings else 'inconclusive' if incomplete else 'pass'
    return {'schema': 'attack-alignment-report-v1', 'status': status, 'visual_status': 'review_required',
            'findings': findings, 'rows': rows, 'coverage': {'visited_states': sorted(visited),
            'reached_windows': [list(v) for v in sorted(reached)], 'missing_states': missing_states,
            'missing_windows': missing_windows, 'unsupported_states': sorted(unsupported)},
            'limits': ['Pass means agreement with the frozen state-window and hand-local reference contract.',
                       'The artistic timing of a swing and the full skinned weapon surface still need image review.',
                       'Interior swept poses are time-checked; only fraction=1 is compared with the final rendered pose.',
                       'Boss, special attacks, real-time performance and native input latency are outside this contract.']}


def review(run_dir, output_dir):
    from PIL import Image, ImageDraw
    run, output = Path(run_dir).resolve(strict=True), Path(output_dir).resolve()
    case = json.loads((run / 'case.json').read_text(encoding='utf-8-sig'))
    contract = case['attack_alignment']
    numeric = analyze(run, case)
    if numeric['status'] == 'inconclusive':
        raise ValueError('Input/state evidence is inconsistent')
    summary = json.loads((run / 'summary.json').read_text(encoding='utf-8-sig'))
    if summary.get('frameMarker') != 'magenta16-v1':
        raise ValueError('Verified image markers are required')
    with (run / 'game/states.csv').open(encoding='utf-8-sig', newline='') as source:
        states = list(csv.DictReader(source))
    geometry = run / 'game/collision_geometry.jsonl'
    snapshots = [json.loads(line) for line in geometry.read_text(encoding='utf-8').splitlines()]
    if not snapshots or len(snapshots) != len(states):
        raise ValueError('Geometry/state frame count mismatch')
    hashes = {}
    for frame, (snapshot, state) in enumerate(zip(snapshots, states)):
        validate_snapshot(snapshot, frame, summary['runId'], float(state['elapsed']))
        if snapshot.get('attack_alignment', {}).get('state') != int(state['state']):
            raise ValueError('Observed attack state differs from state CSV')
        path = run / 'game' / f'{frame:04d}.png'
        with Image.open(path) as image:
            if decode_frame_marker(image.convert('RGB')) != frame:
                raise ValueError('Rendered image identity mismatch')
            x, y, w, h = snapshot['camera']['image_rect']
            if x < 0 or y < 0 or x + w > image.width + 1 or y + h > image.height + 1:
                raise ValueError('Clipped Game View mapping')
        hashes[path.name] = sha(path.read_bytes())
    result = inspect_alignment(snapshots, contract)
    result.update(run=str(run), numeric_status=numeric['status'], exe_sha256=summary['exeSha256'],
                  sequence_sha256=summary['sequenceSha256'], image_sha256=hashes, contract=contract,
                  evidence_origin=summary.get('evidenceOrigin', 'game_capture'),
                  geometry_sha256=sha(geometry.read_bytes()), tool_sha256=sha(Path(__file__).read_bytes()),
                  evidence_sha256={name: sha((run / name).read_bytes()) for name in
                                   ('case.json', 'summary.json', 'sequence.json', 'game/states.csv', 'game/fixed_steps.csv')})
    output.mkdir(parents=False, exist_ok=False)
    rows_by_frame = {}
    for row in result['rows']:
        rows_by_frame.setdefault(row['frame'], []).append(row)
    frames = []
    for frame, snapshot in enumerate(snapshots):
        rows = rows_by_frame[frame]
        issues = [f for f in result['findings'] if f['frame'] == frame]
        with Image.open(run / 'game' / f'{frame:04d}.png') as image:
            image = image.convert('RGB')
            layer = Image.new('RGBA', image.size)
            draw = ImageDraw.Draw(layer)
            for row in rows:
                collider = next(c for c in snapshot['colliders'] if c['id'] == row['collider_id'])
                draw_capsule(draw, row['reference'], snapshot['camera'], (50, 255, 100), True)
                if collider['active']:
                    draw_capsule(draw, collider, snapshot['camera'], (255, 50, 70), True)
                for sample in collider['trace']:
                    draw_capsule(draw, sample, snapshot['camera'], (255, 180, 40), False)
            x, y, w, h = snapshot['camera']['image_rect']
            bounds = (int(x), int(y), int(x + w), int(y + h))
            image.paste(layer.crop(bounds), bounds[:2], layer.crop(bounds))
            draw = ImageDraw.Draw(image)
            draw.rectangle((0, 0, image.width, 55), fill='black')
            title = f'frame {frame} state {rows[0]["state"]} clip {rows[0]["clip"]} {rows[0]["clip_seconds"]:.4f}s'
            draw.text((6, 4), title, fill='white')
            draw.text((6, 21), 'ANNOTATED COPY: green=hand reference red=active collider orange=swept samples', fill='white')
            draw.text((6, 38), '; '.join(sorted({f['kind'] for f in issues})) or 'Contract checked; visual review required', fill='red' if issues else 'white')
            image.save(output / f'{frame:04d}.png')
        frames.append({'frame': frame, 'title': title, 'rows': rows, 'findings': issues,
                       'original': Path(os.path.relpath(run / 'game' / f'{frame:04d}.png', output)).as_posix()})
    with (output / 'timeline.csv').open('x', encoding='utf-8', newline='') as target:
        fields = [key for key in result['rows'][0] if key != 'reference']
        writer = csv.DictWriter(target, fieldnames=fields, extrasaction='ignore')
        writer.writeheader()
        writer.writerows(result['rows'])
    data = json.dumps(frames, ensure_ascii=False).replace('<', '\\u003c')
    page = '''<!doctype html><meta charset="utf-8"><title>Attack alignment QA</title>
<style>body{font:16px system-ui;background:#17191d;color:#eee;margin:24px}img{max-width:100%}button,input{margin:8px}pre{white-space:pre-wrap}.bad{color:#ff6c79}a{color:#93bfff}</style>
<h1>Attack alignment QA</h1><p>STATUS_TEXT — state-window contract; visual review still required.</p>
<button id="prev">Previous</button><button id="next">Next</button><button id="issue">Next finding</button>
<input id="frame" type="range" min="0" max="MAX_FRAME" value="0"><span id="title"></span>
<p><a id="original" target="_blank">Original capture</a></p><img id="image"><pre id="details"></pre>
<script>const frames=FRAME_DATA;const slider=document.getElementById('frame');
function show(){const f=frames[+slider.value];document.getElementById('title').textContent=f.title;
document.getElementById('image').src=String(f.frame).padStart(4,'0')+'.png';document.getElementById('original').href=f.original;
document.getElementById('details').textContent=JSON.stringify({checks:f.rows,findings:f.findings},null,2);}
slider.oninput=show;document.getElementById('prev').onclick=()=>{slider.value=Math.max(0,+slider.value-1);show()};
document.getElementById('next').onclick=()=>{slider.value=Math.min(frames.length-1,+slider.value+1);show()};
document.getElementById('issue').onclick=()=>{const f=frames.find(f=>f.frame>+slider.value&&f.findings.length)||frames.find(f=>f.findings.length);if(f){slider.value=f.frame;show()}};show();</script>'''
    page = page.replace('STATUS_TEXT', html.escape(result['status'])).replace('MAX_FRAME', str(len(frames) - 1)).replace('FRAME_DATA', data)
    (output / 'index.html').write_text(page, encoding='utf-8')
    (output / 'attack_alignment_report.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return result


def main():
    parser = argparse.ArgumentParser(description='Check attack timing and position against a frozen state/weapon contract.')
    parser.add_argument('run_dir')
    parser.add_argument('output_dir')
    args = parser.parse_args()
    try:
        result = review(args.run_dir, args.output_dir)
        print(json.dumps({'status': result['status'], 'findings': len(result['findings']), 'coverage': result['coverage'],
                          'output': str(Path(args.output_dir).resolve())}, indent=2))
        return {'pass': 0, 'fail': 1, 'inconclusive': 2}[result['status']]
    except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
        print(json.dumps({'status': 'inconclusive', 'error': str(exc)}))
        return 2


if __name__ == '__main__':
    sys.exit(main())
