import argparse
import csv
import hashlib
import json
import math
import sys
from pathlib import Path

from analyze_qa import analyze
from collision_qa import project, validate_snapshot, vector
from visual_qa import decode_frame_marker


def difference(a, b):
    return [x - y for x, y in zip(a, b)]


def length(v):
    return math.sqrt(sum(x * x for x in v))


def basis(foot):
    if foot['local_unit'] != 1 or len(foot['probes']) != 4:
        raise ValueError('Unsupported foot basis probe')
    probes = [vector(p, 3) for p in foot['probes']]
    vector(foot['toe'], 3)
    axes = [difference(p, probes[0]) for p in probes[1:]]
    scales = [length(axis) for axis in axes]
    if any(s < 1e-6 for s in scales):
        raise ValueError('Degenerate foot basis')
    directions = [[v / scale for v in axis] for axis, scale in zip(axes, scales)]
    if any(abs(sum(a * b for a, b in zip(directions[i], directions[j]))) > 1e-3
           for i, j in ((0, 1), (0, 2), (1, 2))):
        raise ValueError('Non-orthogonal foot basis; rotation is unverified')
    a, b, c = directions
    determinant = a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])
    if determinant < 0.99:
        raise ValueError('Reflected foot basis; rotation is unverified')
    return probes[0], directions, scales


def metrics(first, current):
    origin0, axes0, scales0 = basis(first)
    origin, axes, scales = basis(current)
    shift = difference(origin, origin0)
    toe_shift = difference(vector(current['toe'], 3), vector(first['toe'], 3))
    trace = sum(sum(a * b for a, b in zip(x, y)) for x, y in zip(axes0, axes))
    angle = math.degrees(math.acos(max(-1.0, min(1.0, (trace - 1) / 2))))
    return {'ankle_delta': shift, 'ankle_distance_xz': math.hypot(shift[0], shift[2]),
            'ankle_distance_3d': length(shift), 'toe_delta': toe_shift,
            'toe_distance_xz': math.hypot(toe_shift[0], toe_shift[2]),
            'rotation_3d_degrees': angle,
            'axis_scale_ratios': [s / s0 for s, s0 in zip(scales, scales0)],
            'ankle': origin, 'toe': current['toe']}


def inspect(run_dir, start, end):
    from PIL import Image
    run = Path(run_dir).resolve(strict=True)
    summary = json.loads((run / 'summary.json').read_text(encoding='utf-8-sig'))
    case = json.loads((run / 'case.json').read_text(encoding='utf-8-sig'))
    numeric = analyze(run, case)
    if numeric['status'] == 'inconclusive' or summary.get('frameMarker') != 'magenta16-v1':
        raise ValueError('Verified run evidence and frame markers are required')
    with (run / 'game' / 'states.csv').open(encoding='utf-8-sig', newline='') as f:
        states = list(csv.DictReader(f))
    path = run / 'game' / 'collision_geometry.jsonl'
    snapshots = [json.loads(line) for line in path.read_text(encoding='utf-8').splitlines()]
    if len(snapshots) != len(states) or not 0 <= start < end < len(states):
        raise ValueError('Invalid foot pose interval or frame count')
    initial, rows, hashes = None, [], {}
    for frame in range(start, end + 1):
        snapshot = validate_snapshot(snapshots[frame], frame, summary['runId'], float(states[frame]['elapsed']))
        if snapshot.get('foot_basis_schema') != 'foot-basis-v1':
            raise ValueError('Final foot basis was not recorded in this run')
        feet = snapshot['foot_bases']
        if len(feet) != 2 or {f['side'] for f in feet} != {'L', 'R'}:
            raise ValueError('Both unique foot bases are required')
        feet = {f['side']: f for f in feet}
        if initial is None:
            initial = feet
        image_path = run / 'game' / f'{frame:04d}.png'
        with Image.open(image_path) as image:
            if decode_frame_marker(image.convert('RGB')) != frame:
                raise ValueError('Foot pose image marker mismatch')
        hashes[image_path.name] = hashlib.sha256(image_path.read_bytes()).hexdigest()
        for side in ('L', 'R'):
            if feet[side]['bone'] != f'player_Foot_{side}':
                raise ValueError('Unexpected foot bone')
            row = metrics(initial[side], feet[side])
            row.update(frame=frame, side=side,
                       projected_ankle=project(row['ankle'], snapshot['camera']),
                       projected_toe=project(row['toe'], snapshot['camera']))
            rows.append(row)
    return {'status': 'review_required', 'run': str(run), 'start_frame': start, 'end_frame': end,
            'numeric_status': numeric['status'], 'exe_sha256': summary['exeSha256'],
            'sequence_sha256': summary['sequenceSha256'], 'image_sha256': hashes,
            'geometry_sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
            'tool_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
            'frames': rows, 'summary': {side: {
                'max_ankle_distance_xz': max(r['ankle_distance_xz'] for r in rows if r['side'] == side),
                'max_toe_distance_xz': max(r['toe_distance_xz'] for r in rows if r['side'] == side),
                'max_rotation_3d_degrees': max(r['rotation_3d_degrees'] for r in rows if r['side'] == side)
            } for side in ('L', 'R')},
            'limits': 'Bone-transform measurement, separate from image-only tracking. An ankle is not the sole contact point. '
                      'Rotation, deformation and true load-bearing contact need visual/geometry review; no automatic slide/normal verdict.'}


def main():
    parser = argparse.ArgumentParser(description='Measure final ankle translation and rotation separately from image tracking.')
    parser.add_argument('run_dir')
    parser.add_argument('output_json')
    parser.add_argument('--start', type=int, required=True)
    parser.add_argument('--end', type=int, required=True)
    args = parser.parse_args()
    try:
        result = inspect(args.run_dir, args.start, args.end)
        with Path(args.output_json).open('x', encoding='utf-8') as output:
            json.dump(result, output, ensure_ascii=False, indent=2)
        print(json.dumps({'status': result['status'], 'summary': result['summary']}, indent=2))
        return 0
    except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
        print(json.dumps({'status': 'inconclusive', 'error': str(exc)}))
        return 2


if __name__ == '__main__':
    sys.exit(main())
