import argparse
import hashlib
import json
import math
import subprocess
import sys
from pathlib import Path

from analyze_qa import OPS, measured_value


ACTIONS = {'none': 0, 'attack': 6, 'parry': 7, 'dodge': 8, 'special': 10}
VIEWS = ('clean', 'side', 'reverse-close', 'feet-oblique', 'default')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def text(value, name):
    if not isinstance(value, str) or not value.strip() or len(value) > 16000:
        raise ValueError(f'{name} must be nonempty text of at most 16000 characters')
    return value


def initial_conditions(value):
    if not isinstance(value, dict) or not value:
        raise ValueError('initial_conditions must be a nonempty object')
    allowed = {'player_position', 'boss_position', 'player_yaw', 'boss_yaw', 'charge_ult_ratio', 'boss_state'}
    if set(value) - allowed:
        raise ValueError('Unknown initial condition')
    for name, item in value.items():
        if name == 'boss_state' and (type(item) is not int or item not in (3, 4, 5, 6, 7, 10, 11, 12, 13)):
            raise ValueError('Initial Boss state must be a supported combat action')
        if name.endswith('_position'):
            if not isinstance(item, list) or len(item) != 3:
                raise ValueError('Initial position needs three numbers')
            numbers = item
        else:
            numbers = [item]
        if any(type(v) not in (float, int) or not math.isfinite(v) or abs(v) > 10000 for v in numbers):
            raise ValueError('Initial conditions must be finite numbers within QA bounds')
        if name == 'charge_ult_ratio' and not 0 <= item <= 1:
            raise ValueError('Charge ratio must be in 0..1')
    return value


def compile_plan(request, plan, repo_root):
    raw = text(request['text'], 'request')
    if plan['request_sha256'] != digest(raw.encode('utf-8')):
        raise ValueError('Plan belongs to another natural-language request')
    text(plan['interpretation'], 'interpretation')
    text(plan['question'], 'question')
    text(plan['stop_condition'], 'stop_condition')
    text(plan['not_proven'], 'not_proven')
    if not isinstance(plan['visual_review'], list) or not plan['visual_review']:
        raise ValueError('The plan must explain what to inspect in the images')
    for item in plan['visual_review']:
        text(item, 'visual_review')
    evidence = []
    if not isinstance(plan['source_evidence'], list) or not plan['source_evidence']:
        raise ValueError('Expected behavior needs source evidence, not just recorded output')
    for item in plan['source_evidence']:
        text(item['reason'], 'source reason')
        path = (repo_root / item['path']).resolve(strict=True)
        if not path.is_relative_to(repo_root) or path.suffix.lower() not in ('.cpp', '.h', '.json', '.md'):
            raise ValueError('Source evidence must be a code/config/document file inside this repository')
        evidence.append(dict(item, sha256=digest(path.read_bytes())))
    hz = plan['hz']
    if type(hz) is not int or not 1 <= hz <= 240 or plan['view_mode'] not in VIEWS:
        raise ValueError('Invalid sample rate or view')
    if type(plan.get('collision_review', False)) is not bool:
        raise ValueError('collision_review must be boolean')
    segments = plan['segments']
    if not isinstance(segments, list) or not segments:
        raise ValueError('No input segments were provided')
    sequence = {'hz': hz, 'steps': []}
    if 'initial_conditions' in plan:
        sequence['initial_conditions'] = initial_conditions(plan['initial_conditions'])
    for segment in segments:
        count = segment['frames']
        if type(count) is not int or count < 1 or len(sequence['steps']) + count > 10000:
            raise ValueError('Input must contain 1..10000 frames in total')
        held = ACTIONS[segment.get('held', 'none')]
        extra = ACTIONS[segment.get('extra_held', 'none')]
        if held != 0 and held == extra:
            raise ValueError('The same button cannot occupy both input slots')
        move = segment.get('move', [0, 0])
        if (not isinstance(move, list) or len(move) != 2 or
                any(type(v) not in (float, int) or not math.isfinite(v) for v in move) or
                sum(v * v for v in move) > 1.00001):
            raise ValueError('Movement must be a finite two-element vector with length at most one')
        sequence['steps'].extend({'held': held, 'extraHeld': extra, 'move': list(move)} for _ in range(count))
    checks = plan['checks']
    if not isinstance(checks, list) or not checks:
        raise ValueError('At least one numeric observation is required')
    for check in checks:
        text(check['name'], 'check name')
        text(check['basis'], 'check basis')
        field = text(check['field'], 'check field')
        if check['op'] not in OPS or type(check['value']) not in (int, float) or not math.isfinite(check['value']):
            raise ValueError('Invalid comparison')
        dummy = [{field: 0, 'x': 0, 'z': 0} for _ in sequence['steps']]
        measured_value(check, dummy, dummy)
    data = (json.dumps(sequence, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
    case = {'name': plan['interpretation'], 'request': raw, 'request_text_sha256': plan['request_sha256'],
            'experiment_question': plan['question'], 'stop_condition': plan['stop_condition'], 'sequence_sha256': digest(data),
            'checks': checks, 'visual_review': plan['visual_review'], 'not_proven': plan['not_proven'],
            'source_evidence': evidence}
    if 'attack_alignment' in plan:
        if not plan.get('collision_review', False):
            raise ValueError('Attack alignment requires collision_review')
        from attack_alignment_qa import freeze_contract
        case['attack_alignment'] = freeze_contract(plan['attack_alignment'], repo_root)
    return data, case


def write_bundle(request_path, plan_path, output_dir, repo_root):
    request_bytes, plan_bytes = Path(request_path).read_bytes(), Path(plan_path).read_bytes()
    request = json.loads(request_bytes.decode('utf-8-sig'))
    plan = json.loads(plan_bytes.decode('utf-8-sig'))
    sequence, case = compile_plan(request, plan, Path(repo_root).resolve())
    output = Path(output_dir).resolve()
    output.mkdir(parents=False, exist_ok=False)
    (output / 'request.json').write_bytes(request_bytes)
    (output / 'plan.json').write_bytes(plan_bytes)
    (output / 'sequence.json').write_bytes(sequence)
    case_bytes = (json.dumps(case, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
    (output / 'case.json').write_bytes(case_bytes)
    manifest = {'request_sha256': digest(request_bytes), 'plan_sha256': digest(plan_bytes),
                'sequence_sha256': digest(sequence), 'case_sha256': digest(case_bytes),
                'planner': 'Current Codex agent; no keyword classifier or extra model call.',
                'next_action': 'run_then_review_images', 'view_mode': plan['view_mode'],
                'collision_review': plan.get('collision_review', False)}
    if 'initial_conditions' in plan:
        manifest['initial_conditions'] = plan['initial_conditions']
    (output / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    return manifest


def verify_bundle(bundle):
    bundle = Path(bundle).resolve(strict=True)
    manifest = json.loads((bundle / 'manifest.json').read_text(encoding='utf-8'))
    for name in ('request', 'plan', 'sequence', 'case'):
        if digest((bundle / f'{name}.json').read_bytes()) != manifest[f'{name}_sha256']:
            raise ValueError(f'{name} changed after compilation; create a new reviewed bundle')
    if manifest['view_mode'] not in VIEWS:
        raise ValueError('Invalid bundled view')
    plan = json.loads((bundle / 'plan.json').read_text(encoding='utf-8-sig'))
    if manifest['view_mode'] != plan['view_mode']:
        raise ValueError('View differs from the reviewed plan')
    if (type(manifest.get('collision_review', False)) is not bool or
            manifest.get('collision_review', False) != plan.get('collision_review', False)):
        raise ValueError('Collision review differs from the reviewed plan')
    if manifest.get('initial_conditions') != plan.get('initial_conditions'):
        raise ValueError('Initial conditions differ from the reviewed plan')
    return manifest


def main():
    parser = argparse.ArgumentParser(description='Bind a natural-language QA request and agent-authored experiment to the existing game runner.')
    commands = parser.add_subparsers(dest='command', required=True)
    compile_command = commands.add_parser('compile')
    compile_command.add_argument('request')
    compile_command.add_argument('plan')
    compile_command.add_argument('output_dir')
    run_command = commands.add_parser('run')
    run_command.add_argument('bundle')
    run_command.add_argument('output_root')
    run_command.add_argument('--timeout', type=int, choices=range(5, 601), default=120)
    ui_command = commands.add_parser('review-ui', help='Review existing images without launching the game again.')
    ui_command.add_argument('request')
    ui_command.add_argument('annotation')
    ui_command.add_argument('run')
    ui_command.add_argument('output_dir')
    args = parser.parse_args()
    try:
        if args.command == 'compile':
            manifest = write_bundle(args.request, args.plan, args.output_dir, Path(__file__).resolve().parents[3])
            print(json.dumps(manifest, ensure_ascii=False, indent=2))
            return 0
        if args.command == 'review-ui':
            from ui_overlap_qa import write_review
            result = write_review(args.run, args.request, args.annotation, args.output_dir)
            print(json.dumps({'status': result['status'], 'frames': len(result['frames']),
                              'origin': result['evidence_origin'], 'output': str(Path(args.output_dir).resolve())}, indent=2))
            return 2 if result['status'] == 'inconclusive' else 0
        bundle = Path(args.bundle).resolve(strict=True)
        manifest = verify_bundle(bundle)
        output_root = Path(args.output_root).resolve(strict=True)
        if not output_root.is_dir():
            raise ValueError('Output root must be an existing directory')
        command = [sys.executable, str(Path(__file__).with_name('run_auto_qa.py')),
                   str(bundle / 'sequence.json'), str(bundle / 'case.json'), str(output_root),
                   '--capture', '--view-mode', manifest['view_mode'], '--timeout', str(args.timeout)]
        if manifest.get('collision_review', False):
            command.append('--collision-review')
        return subprocess.run(command, check=False).returncode
    except (OSError, ValueError, KeyError, TypeError) as exc:
        print(json.dumps({'status': 'inconclusive', 'error': str(exc)}, ensure_ascii=False))
        return 2


if __name__ == '__main__':
    sys.exit(main())
