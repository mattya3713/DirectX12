"""Check pose identity, requested travel, boundaries, and malformed input."""
import argparse
import copy
import hashlib
import json
import math
import time
from pathlib import Path

import query_player_motion_database as motion


def run(database):
    motion.validate(database)
    identity_count = 0
    for clip in database['clips']:
        for sample in clip['samples'][::max(1, len(clip['samples']) // 5)]:
            result = motion.search(database, sample['values'], 1)[0]
            if result['cost'] != 0:
                raise AssertionError('Exact feature search is not zero cost')
            identity_count += 1
        if clip['kind'] != 'idle' and clip['valid_end'] + max(database['horizons']) > clip['duration'] + 1e-6:
            raise AssertionError('Future trajectory exceeds source duration')
    idle = next(clip for clip in database['clips'] if clip['kind'] == 'idle')
    cases = [('idle', (0, 0)), ('walk_fw', (0, -3)), ('run_fw', (0, -6)),
             ('walk_bw', (0, 3)), ('run_bw', (0, 4.5)),
             ('walk_l', (3, 0)), ('walk_r', (-3, 0)),
             ('run_l', (6, 0)), ('run_r', (-6, 0)),
             ('run_fl', (4.3, -4.3)), ('run_fr', (-4.3, -4.3)),
             ('run_bl', (3.2, 3.2)), ('run_br', (-3.2, 3.2))]
    results = []
    elapsed = []
    for name, velocity in cases:
        query = motion.movement_query(database, idle['samples'][0], velocity, idle['canonical_forward_xz'])
        started = time.perf_counter()
        result = motion.search(database, query, 1)[0]
        elapsed.append((time.perf_counter() - started) * 1000)
        clip = next(clip for clip in database['clips'] if clip['clip'] == result['clip'])
        sample = next(sample for sample in clip['samples'] if sample['time'] == result['time'])
        measured = sample['values'][18:20]
        expected_kind = name.split('_')[0]
        if result['kind'] != expected_kind:
            raise AssertionError(f'{name}: selected {result}')
        if expected_kind != 'idle':
            direction_dot = sum(a * b for a, b in zip(measured, velocity)) / (math.hypot(*measured) * math.hypot(*velocity))
            if direction_dot < 0.95 or not 0.65 < math.hypot(*measured) / math.hypot(*velocity) < 1.35:
                raise AssertionError(f'{name}: travel differs: {measured}')
        results.append({'case': name, 'requested_velocity_xz': velocity, 'selected_velocity_xz': measured, **result})
    rejected = 0
    for field, value in (('scale', 0.0), ('weights', -1.0), ('mean', float('nan'))):
        broken = copy.deepcopy(database)
        broken[field][0] = value
        try:
            motion.validate(broken)
        except ValueError:
            rejected += 1
        else:
            raise AssertionError('Accepted malformed ' + field)
    try:
        motion.search(database, [float('nan')] * 32)
    except ValueError:
        rejected += 1
    else:
        raise AssertionError('Accepted non-finite query')
    return {'status': 'PASS', 'clips': len(database['clips']), 'samples': database['sample_count'],
            'identity_cases': identity_count, 'movement_cases': results, 'malformed_rejected': rejected,
            'python_search_ms_max': max(elapsed),
            'scope': 'Offline numerical checks only; no runtime transitions or visual foot-sliding verdict'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--database', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--project', type=Path, required=True)
    args = parser.parse_args()
    if args.report.exists():
        raise FileExistsError(args.report)
    database = json.loads(args.database.read_text(encoding='utf-8'))
    skeleton = args.project / 'DirectX12/Data/Model/mmdl/mskin/player.mskn'
    if hashlib.sha256(skeleton.read_bytes()).hexdigest() != database['skeleton_sha256']:
        raise ValueError('Database skeleton is stale')
    for clip in database['clips']:
        source = args.project / '.ai-project/technical/imports/DualSwordAnimationV4/full' / Path(clip['source']).parent.name / Path(clip['source']).name
        target = args.project / 'DirectX12/Data/Model/mmdl/mstc' / ('player__' + clip['clip'] + '.mclp')
        for path, field in ((source, 'source_sha256'), (target, 'clip_sha256')):
            if hashlib.sha256(path.read_bytes()).hexdigest() != clip[field]:
                raise ValueError('Database input is stale: ' + str(path))
    report = run(database)
    report['verified_input_checksums'] = 1 + len(database['clips']) * 2
    report['database_sha256'] = hashlib.sha256(args.database.read_bytes()).hexdigest()
    args.report.parent.mkdir(parents=True, exist_ok=True)
    with args.report.open('x', encoding='utf-8') as file:
        json.dump(report, file, indent=2, allow_nan=False)
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
