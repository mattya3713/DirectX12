import argparse
import csv
import json
import math
import statistics
import sys
from pathlib import Path


def inspect(run_dir, height_band=0.04, vertical_speed=0.3, min_samples=3, candidate_speed=0.5):
    root = Path(run_dir).resolve()
    try:
        if not all(math.isfinite(v) and v > 0 for v in (height_band, vertical_speed, candidate_speed)) or min_samples < 3:
            raise ValueError('Thresholds must be finite and positive; min_samples must be at least 3')
        with (root / 'game' / 'states.csv').open(encoding='utf-8-sig', newline='') as f:
            states = list(csv.DictReader(f))
        with (root / 'game' / 'feet_world.csv').open(encoding='utf-8-sig', newline='') as f:
            feet = list(csv.DictReader(f))
        summary = json.loads((root / 'summary.json').read_text(encoding='utf-8-sig'))
        if summary.get('outcome') != 'completed' or not summary.get('processNaturalExit') or summary.get('processExitCode') != 0 or summary.get('quitAcknowledged') is not True:
            raise ValueError('Replay did not complete with a verified quit response')
        count = summary.get('stepsRequested')
        if not isinstance(count, int) or count < 1 or summary.get('stepsCompleted') != count or len(states) != count or len(feet) != 2 * count:
            raise ValueError('Incomplete state or foot samples')
        rows = {'L': [], 'R': []}
        for i, state in enumerate(states):
            if int(state['frame']) != i:
                raise ValueError('State frames are not consecutive')
            time = float(state['elapsed'])
            if not math.isfinite(time) or (i and time <= float(states[i - 1]['elapsed'])):
                raise ValueError('Invalid state time')
        for row in feet:
            side, frame = row['side'], int(row['frame'])
            if side not in rows or frame != len(rows[side]) or frame >= count:
                raise ValueError('Foot frames are missing, duplicated, or out of order')
            t, x, y, z = (float(row[k]) for k in ('elapsed', 'toe_x', 'toe_y', 'toe_z'))
            if not all(math.isfinite(v) for v in (t, x, y, z)) or abs(t - float(states[frame]['elapsed'])) > 1e-6:
                raise ValueError(f'Foot time or position is invalid at frame {frame}')
            rows[side].append((t, x, y, z))
        if any(len(rows[side]) != count for side in rows):
            raise ValueError('Both feet are required for each frame')

        segments = []
        low = min(point[2] for side in rows.values() for point in side)
        for side, samples in rows.items():
            active = []

            def finish():
                if len(active) < min_samples:
                    return
                start, end = active[0], active[-1]
                distances = [math.hypot(samples[b][1] - samples[a][1], samples[b][3] - samples[a][3])
                             for a, b in zip(active, active[1:])]
                speeds = [d / (samples[b][0] - samples[a][0]) for d, a, b in zip(distances, active, active[1:])]
                displacement = math.hypot(samples[end][1] - samples[start][1], samples[end][3] - samples[start][3])
                images = [str(root / 'game' / f'{i:04d}.png') for i in (start, end)
                          if (root / 'game' / f'{i:04d}.png').is_file()]
                segments.append({'side': side, 'start_frame': start, 'end_frame': end,
                                 'start_seconds': samples[start][0], 'end_seconds': samples[end][0],
                                 'toe_height_reference': low, 'net_horizontal_distance': displacement,
                                 'horizontal_path_length': sum(distances), 'mean_horizontal_speed': statistics.mean(speeds),
                                 'max_horizontal_speed': max(speeds), 'images': images,
                                 'assessment': 'possible_slide' if max(speeds) > candidate_speed else 'review_required'})

            for i, point in enumerate(samples):
                dt = point[0] - samples[i - 1][0] if i else 0
                vertical = abs(point[2] - samples[i - 1][2]) / dt if i else math.inf
                candidate = point[2] <= low + height_band and vertical <= vertical_speed
                if candidate and i and samples[i - 1][2] <= low + height_band:
                    if not active:
                        active.append(i - 1)
                    active.append(i)
                else:
                    finish()
                    active = []
            finish()
        return {'status': 'review_required' if segments else 'insufficient_evidence',
                'run': str(root), 'exe_sha256': summary.get('exeSha256'), 'sequence_sha256': summary.get('sequenceSha256'),
                'samples_per_foot': count, 'parameters': {'height_band': height_band, 'vertical_speed': vertical_speed,
                'min_samples': min_samples, 'candidate_speed': candidate_speed}, 'segments': segments,
                'limits': 'Toe bones only. Low-height/low-vertical-speed windows are contact candidates, not verified ground contact; thresholds are uncalibrated. Visual timing and shoe sole contact need review.'}
    except (OSError, ValueError, KeyError, TypeError, csv.Error) as exc:
        return {'status': 'inconclusive', 'run': str(root), 'error': str(exc), 'segments': []}


def main():
    parser = argparse.ArgumentParser(description='Find possible horizontal foot slide in recorded Debug QA runs.')
    parser.add_argument('run_dir')
    parser.add_argument('--height-band', type=float, default=0.04)
    parser.add_argument('--vertical-speed', type=float, default=0.3)
    parser.add_argument('--min-samples', type=int, default=3)
    parser.add_argument('--candidate-speed', type=float, default=0.5)
    args = parser.parse_args()
    result = inspect(args.run_dir, args.height_band, args.vertical_speed, args.min_samples, args.candidate_speed)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 2 if result['status'] in ('inconclusive', 'insufficient_evidence') else 0


if __name__ == '__main__':
    sys.exit(main())
