"""Check runtime selections from the six-stage, in-place matching probe."""
import argparse
import csv
import json
import math
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture', type=Path, required=True)
    parser.add_argument('--database', type=Path, required=True)
    parser.add_argument('--travel-speed', type=float)
    args = parser.parse_args()
    database = json.loads(args.database.read_text(encoding='utf-8-sig'))
    clips = {clip['clip']: clip for clip in database['clips']}
    status = (args.capture / 'result.txt').read_text(encoding='utf-8')
    if not status.startswith('complete\n'):
        raise ValueError('Capture did not complete')
    count = int(next(line.split('=', 1)[1] for line in status.splitlines() if line.startswith('frames=')))
    frames = {}
    with (args.capture / 'matching.csv').open(encoding='utf-8') as stream:
        for frame, name, time, speed in csv.reader(stream):
            frame, time, speed = int(frame), float(time), float(speed)
            if frame >= count:
                continue
            if name not in clips or not math.isfinite(time) or not math.isfinite(speed):
                raise ValueError('Invalid runtime selection')
            if not 0 <= time <= clips[name]['duration'] + 1e-3 or not 0.4 <= speed <= 3:
                raise ValueError('Invalid runtime playback range')
            frames[frame] = (name, time, speed)
    if set(frames) != set(range(count)) or count < (90 if args.travel_speed is not None else 180):
        raise ValueError('Runtime frames missing')
    if args.travel_speed is not None:
        if not math.isfinite(args.travel_speed) or args.travel_speed <= 0:
            raise ValueError('Expected positive travel speed')
        recorded_speed = float(next(line.split('=', 1)[1] for line in status.splitlines() if line.startswith('move_speed=')))
        if recorded_speed != args.travel_speed:
            raise ValueError('Travel speed differs')
        for index in range(12, count):
            clip = clips[frames[index][0]]
            vx, vz = clip['mean_root_velocity_xz']
            if clip['kind'] == 'idle' or -vz / math.hypot(vx, vz) < 0.9:
                raise ValueError('Travel did not select forward movement')
        previous, pairs, maximum = {}, [0, 0], [0.0, 0.0]
        with (args.capture / 'feet.csv').open(encoding='utf-8') as stream:
            for row in csv.DictReader(stream):
                frame, side = int(row['frame']), int(row['side'])
                if frame >= count:
                    continue
                x, z = float(row['candidate_x']), float(row['candidate_z'])
                if side not in (0, 1) or not all(math.isfinite(v) for v in (x, z)):
                    raise ValueError('Invalid foot sample')
                before = previous.get(side)
                if before and frame == before[0] + 1 and row['locked'] == before[1] == '1':
                    maximum[side] = max(maximum[side], math.hypot(x - before[2], z - before[3]))
                    pairs[side] += 1
                previous[side] = frame, row['locked'], x, z
        if min(pairs) <= 0 or max(maximum) > 0.005:
            raise ValueError(f'Foot lock failed: pairs={pairs}, horizontal_step={maximum}')
        result = {'status': 'PASS', 'frames': count, 'travel_speed': recorded_speed,
                  'locked_pairs': pairs, 'max_horizontal_step': maximum,
                  'scope': 'Flat-ground locked intervals only; not whole-gait quality or terrain proof'}
        with (args.capture / 'matching_verification.json').open('x', encoding='utf-8') as stream:
            json.dump(result, stream, indent=2)
        print(json.dumps(result, indent=2))
        return
    checks = []
    directions = ((0, -4), (0, 0), (4, 0), (-4, 0), (0, -8), (0, 0))
    for stage, desired in enumerate(directions):
        observed = [frames[index] for index in range(stage * 30 + 12, (stage + 1) * 30)]
        names = sorted({row[0] for row in observed})
        for name, _, _ in observed:
            clip = clips[name]
            if desired == (0, 0):
                if clip['kind'] != 'idle':
                    raise ValueError('Stop did not select idle: ' + name)
            else:
                if clip['kind'] == 'idle':
                    raise ValueError('Movement selected idle')
                vx, vz = clip['mean_root_velocity_xz']
                cosine = (vx * desired[0] + vz * desired[1]) / (math.hypot(vx, vz) * math.hypot(*desired))
                if cosine < 0.9:
                    raise ValueError('Movement direction differs: ' + name)
                if stage == 4 and clip['kind'] != 'run':
                    raise ValueError('Fast travel did not select run')
        checks.append({'stage': stage, 'desired_xz': desired, 'clips': names})
    result = {'status': 'PASS', 'frames': len(frames), 'stages': checks,
              'scope': 'Runtime search and playback only; not visual quality or foot-slip proof'}
    with (args.capture / 'matching_verification.json').open('x', encoding='utf-8') as stream:
        json.dump(result, stream, indent=2)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
