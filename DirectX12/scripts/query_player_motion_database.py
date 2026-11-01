"""Search the runtime comparison database offline, without changing gameplay animation."""
import argparse
import json
import math
from pathlib import Path


def validate(database):
    dimensions = database['dimensions']
    if database['version'] != 1 or dimensions != 32 or not database['clips']:
        raise ValueError('Unsupported or empty motion database')
    for field in ('mean', 'scale', 'weights'):
        values = database[field]
        if len(values) != dimensions or not all(math.isfinite(value) for value in values):
            raise ValueError('Invalid normalization: ' + field)
        if field != 'mean' and min(values) <= 0:
            raise ValueError('Normalization must be positive')
    samples = 0
    names = set()
    for clip in database['clips']:
        if clip['clip'] in names or not clip['samples']:
            raise ValueError('Duplicate or empty clip')
        names.add(clip['clip'])
        previous = -1.0
        for sample in clip['samples']:
            values, time = sample['values'], sample['time']
            if len(values) != dimensions or not all(math.isfinite(value) for value in values):
                raise ValueError('Invalid feature row')
            if not previous < time <= clip['valid_end'] + 1e-6:
                raise ValueError('Invalid sample time')
            previous = time
            samples += 1
    if samples != database['sample_count']:
        raise ValueError('Sample count differs')


def search(database, query, limit=5):
    if limit <= 0 or len(query) != database['dimensions'] or not all(math.isfinite(value) for value in query):
        raise ValueError('Invalid query vector')
    results = []
    for clip in database['clips']:
        for sample in clip['samples']:
            cost = sum(weight * ((actual - desired) / scale) ** 2
                       for actual, desired, scale, weight in zip(
                           sample['values'], query, database['scale'], database['weights']))
            results.append({'clip': clip['clip'], 'kind': clip['kind'], 'time': sample['time'], 'cost': cost})
    return sorted(results, key=lambda result: (result['cost'], result['clip'], result['time']))[:limit]


def movement_query(database, sample, velocity, facing):
    if not all(math.isfinite(value) for value in (*velocity, *facing)) or math.hypot(*facing) < 1e-5:
        raise ValueError('Expected finite velocity and nonzero facing')
    magnitude = math.hypot(*facing)
    query = sample['values'][:]
    query[18:20] = velocity
    for index, horizon in enumerate(database['horizons']):
        start = 20 + index * 4
        query[start:start + 4] = [velocity[0] * horizon, velocity[1] * horizon,
                                 facing[0] / magnitude, facing[1] / magnitude]
    return query


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--database', type=Path, required=True)
    parser.add_argument('--pose-clip')
    parser.add_argument('--time', type=float, default=0.0)
    parser.add_argument('--velocity', nargs=2, type=float, default=(0.0, 0.0), metavar=('X', 'Z'))
    parser.add_argument('--facing', nargs=2, type=float, metavar=('X', 'Z'))
    parser.add_argument('--limit', type=int, default=5)
    args = parser.parse_args()
    if not math.isfinite(args.time) or args.limit <= 0:
        parser.error('Expected finite time and positive result limit')
    database = json.loads(args.database.read_text(encoding='utf-8'))
    validate(database)
    clip = next((clip for clip in database['clips'] if clip['clip'] == args.pose_clip), None) if args.pose_clip else database['clips'][0]
    if clip is None:
        parser.error('Pose clip is not in the database')
    sample = min(clip['samples'], key=lambda sample: abs(sample['time'] - args.time))
    query = movement_query(database, sample, args.velocity, args.facing or clip['canonical_forward_xz'])
    print(json.dumps({'pose': {'clip': clip['clip'], 'time': sample['time']},
                      'velocity_xz': args.velocity, 'results': search(database, query, args.limit)}, indent=2))


if __name__ == '__main__':
    main()
