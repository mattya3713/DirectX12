import argparse
import csv
import hashlib
import json
import math
from pathlib import Path

from analyze_qa import analyze
from collision_qa import project, validate_snapshot, vector
from visual_qa import decode_frame_marker


def assess(snapshot):
    scene, camera = snapshot['scene'], snapshot['camera']
    if scene['schema'] != 'scene-probe-v1':
        raise ValueError('Unknown scene probe')
    sphere = vector(scene['player_framing_sphere'], 4)
    if sphere[3] <= 0:
        raise ValueError('Framing radius must be positive')
    for name in ('finisher_playing', 'finisher_completed', 'finisher_builtin'):
        if type(scene[name]) is not bool:
            raise ValueError('Invalid scene phase')
    left, top, width, height = vector(camera['image_rect'], 4)
    if width <= 0 or height <= 0:
        raise ValueError('Invalid Game View rectangle')

    def inside(point):
        return point is not None and left <= point[0] <= left + width and top <= point[1] <= top + height

    centre = project(sphere[:3], camera)
    points = []
    for axis in range(3):
        for sign in (-1, 1):
            point = sphere[:3].copy()
            point[axis] += sign * sphere[3]
            points.append(project(point, camera))
    status = ('centre_outside_candidate' if not inside(centre) else
              'proxy_edge_candidate' if not all(inside(p) for p in points) else
              'proxy_inside_not_visibility_proof')
    margin = (min((centre[0] - left) / width, (left + width - centre[0]) / width,
                  (centre[1] - top) / height, (top + height - centre[1]) / height)
              if centre is not None else None)
    return {'frame': snapshot['frame'], 'elapsed': snapshot['elapsed'], 'status': status,
            'finisher_playing': scene['finisher_playing'], 'finisher_completed': scene['finisher_completed'],
            'centre_pixels': centre, 'centre_margin_fraction': margin,
            'sampled_proxy_pixels': points,
            'scope': 'Actor framing proxy, not mesh bounds, occlusion, alpha visibility or identification among afterimages.'}


def review(run_dir):
    from PIL import Image
    run = Path(run_dir).resolve(strict=True)
    summary = json.loads((run / 'summary.json').read_text(encoding='utf-8-sig'))
    case = json.loads((run / 'case.json').read_text(encoding='utf-8-sig'))
    numeric = analyze(run, case)
    if numeric['status'] == 'inconclusive' or summary.get('frameMarker') != 'magenta16-v1':
        raise ValueError('Verified run and image identity are required')
    with (run / 'game/states.csv').open(encoding='utf-8-sig', newline='') as f:
        states = list(csv.DictReader(f))
    with (run / 'game/fixed_steps.csv').open(encoding='utf-8-sig', newline='') as f:
        steps = list(csv.DictReader(f))
    path = run / 'game/collision_geometry.jsonl'
    snapshots = [json.loads(line) for line in path.read_text(encoding='utf-8').splitlines()]
    if len(snapshots) != len(states) or len(steps) != len(states):
        raise ValueError('Scene rows do not match the run')
    frames, image_hashes = [], {}
    for frame, (snapshot, state, step) in enumerate(zip(snapshots, states, steps)):
        validate_snapshot(snapshot, frame, summary['runId'], float(state['elapsed']))
        for name in ('finisher_playing', 'finisher_completed', 'finisher_builtin'):
            if int(step[name]) != int(snapshot['scene'][name]):
                raise ValueError('Scene phase differs from recorded step')
        image = run / 'game' / f'{frame:04d}.png'
        with Image.open(image) as pixels:
            if decode_frame_marker(pixels.convert('RGB')) != frame:
                raise ValueError('Scene image frame differs')
            left, top, width, height = snapshot['camera']['image_rect']
            if left < 0 or top < 0 or left + width > pixels.width + 1 or top + height > pixels.height + 1:
                raise ValueError('Game View is clipped')
        image_hashes[image.name] = hashlib.sha256(image.read_bytes()).hexdigest()
        frames.append(assess(snapshot))
    playing = [row for row in frames if row['finisher_playing']]
    worst = sorted(playing, key=lambda row: -math.inf if row['centre_margin_fraction'] is None else row['centre_margin_fraction'])
    return {'status': 'review_required', 'run': str(run), 'numeric_status': numeric['status'],
            'playing_frames': len(playing),
            'centre_outside_frames': [r['frame'] for r in playing if r['status'] == 'centre_outside_candidate'],
            'proxy_edge_frames': [r['frame'] for r in playing if r['status'] == 'proxy_edge_candidate'],
            'worst_centre_frames': [r['frame'] for r in worst[:12]], 'frames': frames,
            'image_sha256': image_hashes, 'geometry_sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
            'tool_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
            'limits': 'Six sampled sphere points are not a conservative screen-space mesh bound. '
                      'No outside candidate is not proof of visibility. Inspect actual images for VFX, Boss, '
                      'afterimages, intended fades and hidden HUD. No automatic visual pass.'}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('run')
    parser.add_argument('output')
    args = parser.parse_args()
    try:
        result = review(args.run)
        with Path(args.output).open('x', encoding='utf-8') as f:
            json.dump(result, f, ensure_ascii=False, indent=2)
            f.write('\n')
        print(json.dumps({k: result[k] for k in ('status', 'playing_frames', 'centre_outside_frames',
                                                'proxy_edge_frames', 'worst_centre_frames')}, indent=2))
        return 0
    except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
        print(json.dumps({'status': 'inconclusive', 'error': str(exc)}))
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
