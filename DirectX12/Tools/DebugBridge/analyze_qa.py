import argparse
import csv
import hashlib
import json
import math
import operator
import sys
from pathlib import Path


OPS = {'eq': operator.eq, 'ne': operator.ne, 'gt': operator.gt,
       'ge': operator.ge, 'lt': operator.lt, 'le': operator.le}


def captured_steps(run, summary, steps):
    """Validate deliberate skips against the recorded capture policy."""
    manifest = run / 'capture_manifest.csv'
    if not summary.get('capture'):
        return set()
    if not manifest.exists() and not any(key in summary for key in (
            'captureEveryNSteps', 'captureImportantRanges', 'captureExpectedCount')):
        return set(range(len(steps)))  # Older runs requested every image.
    interval = summary['captureEveryNSteps']
    ranges = summary['captureImportantRanges']
    if type(interval) is not int or interval < 1 or not isinstance(ranges, list):
        raise ValueError('Invalid capture policy')
    expected = set(range(0, len(steps), interval))
    for window in ranges:
        first, last = window['begin'], window['end']
        if type(first) is not int or type(last) is not int or not 0 <= first <= last < len(steps):
            raise ValueError('Invalid important capture range')
        expected.update(range(first, last + 1))
    if type(summary['captureExpectedCount']) is not int or summary['captureExpectedCount'] != len(expected):
        raise ValueError('Capture policy count mismatch')
    with manifest.open(encoding='utf-8-sig', newline='') as f:
        rows = list(csv.DictReader(f))
    if len(rows) != len(steps):
        raise ValueError('Capture manifest row count mismatch')
    for i, (row, step) in enumerate(zip(rows, steps)):
        wanted = i in expected
        t, recorded = float(row['simulation_seconds']), float(step['simulation_seconds'])
        if (int(row['step']) != i or int(step['step']) != i
                or row['status'] != ('saved' if wanted else 'skipped')
                or row['filename'] != (f'{i:04d}.png' if wanted else '')
                or not math.isfinite(t) or not math.isfinite(recorded) or abs(t - recorded) > 1e-6):
            raise ValueError(f'Frame {i}: capture manifest does not match policy, index, or time')
        if not wanted and (run / 'game' / f'{i:04d}.png').exists():
            raise ValueError(f'Frame {i}: unexpected image for skipped step')
    return expected


def measured_value(check, states, steps):
    index = check['step']
    if type(index) is not int or not 0 <= index < len(states):
        raise ValueError('step outside recorded range')
    if check['source'] not in ('states', 'steps'):
        raise ValueError('invalid source')
    rows = states if check['source'] == 'states' else steps
    measure = check.get('measure', 'value')
    start = check.get('from_step', index)
    if type(start) is not int or not 0 <= start <= index:
        raise ValueError('from_step outside measurement range')
    if measure == 'distance_xz':
        if check['source'] != 'states':
            raise ValueError('distance_xz requires player states')
        values = [float(rows[i][axis]) for i in (start, index) for axis in ('x', 'z')]
        if not all(math.isfinite(value) for value in values):
            raise ValueError('non-finite position')
        return math.hypot(values[2] - values[0], values[3] - values[1])
    if measure not in ('value', 'delta', 'min', 'max'):
        raise ValueError('unknown measurement')
    values = [float(rows[i][check['field']]) for i in range(start, index + 1)]
    if not all(math.isfinite(value) for value in values):
        raise ValueError('non-finite measurement')
    if measure == 'delta':
        return values[-1] - values[0]
    if measure == 'min':
        return min(values)
    if measure == 'max':
        return max(values)
    return values[-1]


def analyze(run_dir, case):
    run_dir = Path(run_dir).resolve()
    findings = []
    check_results = []

    def issue(kind, message, step=None):
        image = run_dir / 'game' / f'{step:04d}.png' if step is not None else None
        findings.append({'kind': kind, 'message': message, 'step': step,
                         'image': str(image) if image and image.is_file() else None})

    try:
        summary = json.loads((run_dir / 'summary.json').read_text(encoding='utf-8-sig'))
        sequence_bytes = (run_dir / 'sequence.json').read_bytes()
        sequence = json.loads(sequence_bytes.decode('utf-8-sig'))
        with (run_dir / 'game' / 'states.csv').open(encoding='utf-8-sig', newline='') as f:
            states = list(csv.DictReader(f))
        with (run_dir / 'game' / 'fixed_steps.csv').open(encoding='utf-8-sig', newline='') as f:
            steps = list(csv.DictReader(f))
    except (OSError, ValueError, UnicodeError) as exc:
        return {'status': 'inconclusive', 'run': str(run_dir),
                'findings': [{'kind': 'evidence', 'message': str(exc), 'step': None, 'image': None}]}

    if summary.get('outcome') != 'completed' or not summary.get('processNaturalExit') or summary.get('processExitCode') != 0:
        issue('execution', f"Run did not complete cleanly: {summary.get('error', '')}")
    if summary.get('quitAcknowledged') is not True:
        issue('evidence', 'Quit acknowledgement was not recorded')
    if hashlib.sha256(sequence_bytes).hexdigest().lower() != str(summary.get('sequenceSha256', '')).lower():
        issue('evidence', 'Sequence hash differs from summary')
    requested = summary.get('stepsRequested')
    if not isinstance(requested, int) or requested <= 0 or summary.get('stepsCompleted') != requested:
        issue('evidence', 'Incomplete step count')
    if requested != len(sequence.get('steps', [])) or requested != len(states) or requested != len(steps):
        issue('evidence', 'Sequence and recorded row counts differ')
    if case.get('sequence_sha256', '').lower() != hashlib.sha256(sequence_bytes).hexdigest():
        issue('evidence', 'Case does not match this input sequence')

    if 'initial_conditions' in sequence:
        try:
            setup = json.loads((run_dir / 'game/fixed_setup.json').read_text(encoding='utf-8-sig'))
            conditions = sequence['initial_conditions']
            if (setup['schema'] != 'setup-v1' or setup['run_id'] != summary['runId'] or
                    setup['frame'] != 0 or setup['conditions'] != conditions):
                raise ValueError('Initial condition identity mismatch')
            for name, expected in conditions.items():
                if name == 'charge_ult_ratio':
                    before, maximum, actual = (float(setup[k]) for k in ('pre_ult', 'max_ult', 'post_ult'))
                    if not all(math.isfinite(v) for v in (before, maximum, actual)) or maximum <= 0:
                        raise ValueError('Invalid initial gauge observation')
                    target = min(max(before + maximum * expected, 0), maximum)
                    if abs(actual - target) > 1e-4:
                        raise ValueError('Gauge charge was not applied')
                else:
                    actual = setup['post_' + name]
                    pairs = zip(actual, expected) if name.endswith('_position') else [(actual, expected)]
                    if name.endswith('_position') and (not isinstance(actual, list) or len(actual) != 3):
                        raise ValueError('Invalid initial position observation')
                    if any(not math.isfinite(float(a)) or abs(float(a) - float(b)) > 1e-5 for a, b in pairs):
                        raise ValueError('Initial transform was not applied')
        except (OSError, ValueError, KeyError, TypeError) as exc:
            issue('evidence', f'Initial conditions unverified: {exc}', 0)

    try:
        expected_images = captured_steps(run_dir, summary, steps)
    except (OSError, ValueError, KeyError, TypeError, csv.Error) as exc:
        issue('evidence', f'Capture manifest unverified: {exc}')
        expected_images = set()

    for i, (state, step, expected) in enumerate(zip(states, steps, sequence.get('steps', []))):
        try:
            if int(state['frame']) != i or int(step['step']) != i:
                issue('evidence', 'Frame index mismatch', i)
            if int(step['held']) != expected['held'] or int(step['extra_held']) != expected['extraHeld']:
                issue('evidence', 'Recorded button input differs from sequence', i)
            for axis, col in enumerate(('move_x', 'move_y')):
                actual_move, expected_move = float(step[col]), float(expected['move'][axis])
                if not math.isfinite(actual_move) or not math.isfinite(expected_move):
                    raise ValueError('Non-finite recorded or expected movement')
                if abs(actual_move - expected_move) > 1e-6:
                    issue('evidence', 'Recorded movement differs from sequence', i)
            state_time, step_time = float(state['elapsed']), float(step['simulation_seconds'])
            if not math.isfinite(state_time) or not math.isfinite(step_time):
                raise ValueError('Non-finite state or input timestamp')
            if abs(state_time - step_time) > 1e-6:
                issue('evidence', 'State and input timestamps differ', i)
            for col in ('elapsed', 'simulation_dt', 'clip_time', 'playback_speed', 'x', 'y', 'z', 'yaw', 'hp', 'boss_hp'):
                if not math.isfinite(float(state[col])):
                    issue('invariant', f'Non-finite {col}', i)
            if i in expected_images and not (run_dir / 'game' / f'{i:04d}.png').is_file():
                issue('evidence', 'Captured image is missing', i)
        except (KeyError, ValueError, TypeError, IndexError) as exc:
            issue('evidence', f'Invalid row: {exc}', i)

    checks = case.get('checks', [])
    if not isinstance(checks, list) or not checks:
        issue('evidence', 'No expectations provided')
    else:
        for check in checks:
            try:
                index = check['step']
                actual = measured_value(check, states, steps)
                expected = float(check['value'])
                if not math.isfinite(actual) or not math.isfinite(expected):
                    raise ValueError('non-finite comparison')
                matched = OPS[check['op']](actual, expected)
                check_results.append({'name': check['name'], 'step': index, 'field': check['field'],
                                      'actual': actual, 'op': check['op'], 'expected': expected,
                                      'matched': matched})
                if 'measure' in check:
                    check_results[-1].update(measure=check['measure'], from_step=check.get('from_step', index))
                if not matched:
                    issue('expectation', f"{check['name']}: {check['field']} was {actual}, expected {check['op']} {expected}", index)
            except (KeyError, ValueError, TypeError, IndexError) as exc:
                issue('evidence', f'Invalid expectation: {exc}')

    status = ('inconclusive' if any(f['kind'] == 'evidence' for f in findings)
              else 'fail' if findings else 'pass')
    return {'status': status, 'run': str(run_dir), 'case': case.get('name'),
            'exe_sha256': summary.get('exeSha256'), 'sequence_sha256': summary.get('sequenceSha256'),
            'steps_requested': requested, 'checks': len(checks), 'check_results': check_results, 'findings': findings,
            'scope': 'Recorded Debug VirtualPad state only; images and gameplay feel require visual review.'}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('run_dir')
    parser.add_argument('case')
    args = parser.parse_args()
    try:
        case = json.loads(Path(args.case).read_text(encoding='utf-8-sig'))
        result = analyze(args.run_dir, case)
    except (OSError, ValueError, UnicodeError, TypeError) as exc:
        result = {'status': 'inconclusive', 'findings': [{'kind': 'evidence', 'message': str(exc)}]}
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return {'pass': 0, 'fail': 1, 'inconclusive': 2}[result['status']]


if __name__ == '__main__':
    sys.exit(main())
