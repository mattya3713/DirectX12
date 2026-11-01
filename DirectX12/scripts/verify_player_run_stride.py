"""Check exported FK and optional runtime captures of a speed-fitted Player run."""
import argparse
import csv
import hashlib
import json
import statistics
import sys
from pathlib import Path

from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--skeleton', type=Path, required=True)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--fit-report', type=Path, required=True)
    parser.add_argument('--probe', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    fit = json.loads(args.fit_report.read_text())
    if hashlib.sha256(args.source.read_bytes()).hexdigest() != fit['source_sha256']:
        raise ValueError('Source changed after fitting')
    bones = import_mixamo.read_skeleton(args.skeleton)
    indices = {bone['name']: i for i, bone in enumerate(bones)}
    source, source_duration = make_player_run_hybrid.read_clip(args.source)
    candidate, duration = make_player_run_hybrid.read_clip(args.candidate)
    results = {'candidate': fit['name'], 'speed': fit['speed'], 'tempo': fit['tempo'], 'feet': {}}
    if abs(duration * fit['tempo'] - source_duration) > .00001:
        raise ValueError('Wrong exported cadence')
    if set(source) != set(candidate):
        raise ValueError('Track set changed')
    changed = {indices['player_' + part + '_' + side]
               for part in ('UpperLeg', 'Foreleg', 'Foot') for side in ('L', 'R')}
    max_upper_error = 0
    for index, keys in candidate.items():
        if keys[0][1:] != keys[-1][1:]:
            raise ValueError('Output does not close')
        if index not in changed:
            for key in keys[:-1]:
                expected = make_player_run_hybrid.sample(source[index], key[0] * fit['tempo'])
                max_upper_error = max(max_upper_error, max(abs(a-b) for a, b in zip(key[1:], expected)))
    if max_upper_error > .00001:
        raise ValueError('Upper body no longer matches source')
    for side, contact in fit['contacts'].items():
        toe = indices['player_Toe_' + side]
        velocities = []
        original_slip = []
        for i in range(1, 99):
            source_time = contact['start'] + (contact['end'] - contact['start']) * i / 100
            time = source_time / fit['tempo']
            delta = .0005
            points = [analyze_dual_sword_retarget.target_worlds(bones, candidate, t)[toe].translation * fit['scale']
                      for t in (time - delta, time + delta)]
            velocity = (points[1] - points[0]) / (2 * delta)
            velocities.append(Vector((velocity.x, velocity.y, velocity.z - fit['speed'])).length)
            old_points = [analyze_dual_sword_retarget.target_worlds(bones, source, t)[toe].translation * fit['scale']
                          for t in (source_time - delta, source_time + delta)]
            old_velocity = (old_points[1] - old_points[0]) / (2 * delta)
            original_slip.append(Vector((old_velocity.x, old_velocity.y, old_velocity.z - fit['speed'])).length)
        results['feet'][side] = {'fk_core_slip_max': max(velocities),
                                 'fk_core_slip_mean': statistics.mean(velocities),
                                 'original_core_slip_mean_at_8': statistics.mean(original_slip)}
        if max(velocities) > .05:
            raise ValueError(f'FK stance still slides: {side} {max(velocities)}')
    results['max_upper_local_error'] = max_upper_error
    if args.probe:
        rows = list(csv.DictReader((args.probe / 'feet.csv').open(newline='')))
        if not (args.probe / 'result.txt').read_text().startswith('complete'):
            raise ValueError('Runtime probe incomplete')
        for side, contact in fit['contacts'].items():
            samples = [row for row in rows if row['side'] == str(0 if side == 'L' else 1)]
            errors = []
            for a, b in zip(samples, samples[1:]):
                phase_a, phase_b = float(a['clip_time']) * fit['tempo'], float(b['clip_time']) * fit['tempo']
                if (contact['start'] + .008 <= phase_a < phase_b <= contact['end'] - .008):
                    dt = float(b['time']) - float(a['time'])
                    if not .03 < dt < .04:
                        raise ValueError('Wrong capture cadence')
                    pa = Vector([float(a['candidate_' + axis]) for axis in ('x', 'y', 'z')])
                    pb = Vector([float(b['candidate_' + axis]) for axis in ('x', 'y', 'z')])
                    errors.append((pb-pa).length / dt)
                    if a['locked'] != '0' or b['locked'] != '0':
                        raise ValueError('Runtime IK unexpectedly enabled')
            if len(errors) < 5 or max(errors) > .05:
                raise ValueError(f'Runtime stance check failed: {side}, samples={len(errors)}, max={max(errors, default=0)}')
            results['feet'][side]['runtime_core_samples'] = len(errors)
            results['feet'][side]['runtime_core_slip_max'] = max(errors)
    results['scope'] = 'Measured stance core only; swing/contact transitions and visual quality require inspection'
    results['status'] = 'PASS'
    with args.output.open('x', encoding='utf-8') as file:
        json.dump(results, file, indent=2)
    print(json.dumps(results))


if __name__ == '__main__':
    main()
