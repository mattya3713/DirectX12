"""Compare sampled runtime bone positions with the imported clip, without crossfade."""
import argparse
import csv
import json
import math
import struct
import sys
from pathlib import Path

from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import analyze_dual_sword_retarget
import import_mixamo
import make_player_run_hybrid


def validate_coverage(rows, manifest, sequence=None):
    expected_bones = {'player_Wast', 'player_Head', 'player_Hand_L', 'player_Hand_R', 'player_Toe_L', 'player_Toe_R'}
    clips = [entry['clip'] for entry in manifest['clips']]
    samples = {}
    frames = set()
    for row in rows:
        frame, index, time = int(row['frame']), int(row['index']), float(row['time'])
        if frame < 0 or not 0 <= index < len(clips) or clips[index] != row['clip'] or not math.isfinite(time) or time < 0:
            raise ValueError('Invalid pose sample identity')
        key = (frame, index, row['clip'], time)
        if key not in samples:
            if frame in frames:
                raise ValueError('Conflicting pose frame')
            frames.add(frame)
            samples[key] = set()
        if row['bone'] not in expected_bones or row['bone'] in samples[key]:
            raise ValueError('Unexpected or duplicate probe bone')
        samples[key].add(row['bone'])
    if not samples or any(bones != expected_bones for bones in samples.values()):
        raise ValueError('Incomplete six-bone sample')
    if sequence is not None:
        keys = [(int(row['frame']), int(row['index']), row['clip'], float(row['time'])) for row in sequence]
        if len(set(keys)) != len(keys) or set(keys) != set(samples):
            raise ValueError('Pose samples differ from sequence')
    else:
        for index, name in enumerate(clips):
            times = [key[3] for key in samples if key[1] == index]
            expected_count = 4 if index == 0 else 3
            if len(times) != expected_count or len(set(times)) < 3:
                raise ValueError(f'Incomplete first/middle/last poses: {name}')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--probe', type=Path, required=True)
    parser.add_argument('--full-sequence', action='store_true')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    root = args.project / 'DirectX12'
    bones = import_mixamo.read_skeleton(root / 'Data/Model/mmdl/mskin/player.mskn')
    indices = {bone['name']: index for index, bone in enumerate(bones)}
    manifest = json.loads((root / 'Data/Json/Debug/PlayerMotionPlaylist.json').read_text())
    expected = {entry['clip'] for entry in manifest['clips']}
    clips = {}
    worlds = {}
    seen = set()
    maximum = 0.0
    with (args.probe / 'bone_pose.csv').open(newline='') as file:
        rows = list(csv.DictReader(file))
    sequence = None
    if args.full_sequence:
        with (args.probe / 'sequence.csv').open(newline='') as file:
            sequence = list(csv.DictReader(file))
    validate_coverage(rows, manifest, sequence)
    for row in rows:
        name, time = row['clip'], float(row['time'])
        if not math.isfinite(time):
            raise ValueError(f'Non-finite sample time: {name}')
        if name not in clips:
            clips[name] = make_player_run_hybrid.read_clip(root / 'Data/Model/mmdl/mstc' / ('player__' + name + '.mclp'))[0]
            # Runtime keys use integer 4800Hz ticks, including float32 multiplication.
            clips[name] = {index: [(int(struct.unpack('<f', struct.pack('<f', key[0] * 4800.0))[0]) / 4800.0, *key[1:])
                                   for key in keys] for index, keys in clips[name].items()}
        if (name, time) not in worlds:
            worlds[name, time] = analyze_dual_sword_retarget.target_worlds(bones, clips[name], time)
        position = worlds[name, time][indices[row['bone']]].translation
        coordinates = [float(row[axis]) for axis in ('x', 'y', 'z')]
        if not all(math.isfinite(value) for value in coordinates):
            raise ValueError(f'Non-finite bone position: {name} {time} {row["bone"]}')
        actual = Vector(coordinates)
        error = (actual - position).length
        maximum = max(maximum, error)
        if not math.isfinite(error) or error > 0.0001:
            raise ValueError(f'Runtime pose differs: {name} {time} {row["bone"]} {error}')
        seen.add(name)
    if seen != expected or (not args.full_sequence and len(rows) != (len(expected) * 3 + 1) * 6):
        raise ValueError('Incomplete runtime pose coverage')
    if args.full_sequence:
        if len(rows) != len(sequence) * 6 or int(sequence[-1]['cycles']) != 1 or int(sequence[-1]['index']) != 0:
            raise ValueError('Incomplete full sequence')
        for index, entry in enumerate(manifest['clips']):
            part = [row for row in sequence if int(row['index']) == index and int(row['cycles']) == 0]
            if not part or any(row['clip'] != entry['clip'] for row in part):
                raise ValueError('Sequence selection differs from playlist')
            duration = float(part[-1]['duration'])
            if not math.isfinite(duration) or duration < 0.0 or abs(float(part[-1]['time']) - duration) > 0.00001:
                raise ValueError('Sequence omitted endpoint')
            times = [float(row['time']) for row in part]
            if times[0] > 1 / 30 + 0.00001 or any(not 0 < b - a <= 1 / 30 + 0.00001 for a, b in zip(times, times[1:])):
                raise ValueError('Sequence time skipped or froze')
    report = {'clips': len(seen), 'bone_samples': len(rows), 'max_position_error': maximum,
              'scope': ('Full 30Hz sequence' if args.full_sequence else 'First/middle/last pose') + '; six bone positions. Not mesh intersection proof.'}
    with (args.probe / 'pose_verification.json').open('x', encoding='utf-8') as file:
        json.dump(report, file, indent=2)
    print('RUNTIME_POSE_PASS', report)


if __name__ == '__main__':
    main()
