import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

from analyze_qa import analyze
from visual_qa import visual_report, write_review
from collision_qa import review as collision_review


def main():
    parser = argparse.ArgumentParser(description='Run one fixed-step Debug QA case without foreground input.')
    parser.add_argument('sequence', type=Path)
    parser.add_argument('case', type=Path)
    parser.add_argument('output_root', type=Path)
    parser.add_argument('--timeout', type=int, default=120, choices=range(5, 601), metavar='5..600')
    parser.add_argument('--capture', action='store_true')
    parser.add_argument('--capture-every-n-steps', type=int, default=1)
    parser.add_argument('--important-ranges-json', default='')
    parser.add_argument('--collision-review', action='store_true')
    parser.add_argument('--view-mode', choices=('default', 'clean', 'side', 'reverse-close', 'feet-oblique'), default='clean')
    args = parser.parse_args()
    try:
        sampling = args.capture_every_n_steps != 1 or bool(args.important_ranges_json.strip())
        if args.capture_every_n_steps < 1 or (sampling and (not args.capture or args.collision_review)):
            raise ValueError('Capture sampling requires capture without collision review and a positive interval')
        case_bytes = args.case.read_bytes()
        case = json.loads(case_bytes.decode('utf-8-sig'))
        if 'attack_alignment' in case and not (args.capture and args.collision_review):
            raise ValueError('Attack alignment requires capture and collision review')
        if 'attack_alignment' in case:
            from attack_alignment_qa import validate_contract
            validate_contract(case['attack_alignment'])
        root = args.output_root.resolve(strict=True)
        sequence = args.sequence.resolve(strict=True)
        if hashlib.sha256(sequence.read_bytes()).hexdigest() != case.get('sequence_sha256', '').lower():
            raise ValueError('Case does not match the input sequence')
        runner = Path(__file__).with_name('RunFixedStepQa.ps1')
        command = ['powershell.exe', '-NoProfile', '-File', str(runner), '-SequencePath', str(sequence),
                   '-OutputRoot', str(root), '-ViewMode', args.view_mode, '-TimeoutSeconds', str(args.timeout)]
        if args.capture:
            command.append('-Capture')
            if sampling:
                command.extend(('-CaptureEveryNSteps', str(args.capture_every_n_steps)))
                if args.important_ranges_json.strip():
                    command.extend(('-ImportantRangesJson', args.important_ranges_json))
        if args.collision_review:
            if not args.capture:
                raise ValueError('Collision image review requires capture')
            command.append('-CollisionReview')
        completed = subprocess.run(command, capture_output=True, text=True, encoding='utf-8', errors='replace',
                                   timeout=args.timeout + 20)
        lines = [line for line in completed.stdout.splitlines() if line.strip()]
        if not lines:
            raise RuntimeError(f'Runner produced no summary: {completed.stderr.strip()}')
        summary = json.loads(lines[-1])
        run_dir = Path(summary['directory']).resolve(strict=True)
        if run_dir.parent != root or not run_dir.name.startswith('fixed_step_qa_'):
            raise ValueError('Runner output directory is outside output root')
        with (run_dir / 'case.json').open('xb') as case_copy:
            case_copy.write(case_bytes)
        result = analyze(run_dir, case)
        if completed.returncode and result['status'] == 'pass':
            result['status'] = 'inconclusive'
            result['findings'].append({'kind': 'evidence', 'message': 'Runner exited with an error', 'step': None, 'image': None})
        if args.capture:
            visual = visual_report(run_dir, case)
            visual_path, visual_page = write_review(run_dir, visual)
            result['visual_status'] = visual['visual']['status']
            result['rendered_frame_identity'] = visual['visual'].get('rendered_frame_identity', 'unverified')
            result['visual_notes'] = visual['visual']['notes']
            result['visual_report'] = visual_path
            result['visual_page'] = visual_page
            if visual['visual']['status'] == 'inconclusive':
                result['status'] = 'inconclusive'
        else:
            result['visual_status'] = 'not_captured'
        if args.collision_review:
            collision = collision_review(run_dir, run_dir / 'collision_review')
            result['collision_status'] = collision['status']
            result['collision_report'] = str(run_dir / 'collision_review' / 'collision_report.json')
        if 'attack_alignment' in case:
            from attack_alignment_qa import review as alignment_review
            alignment = alignment_review(run_dir, run_dir / 'attack_alignment')
            result['attack_alignment_status'] = alignment['status']
            result['attack_alignment_report'] = str(run_dir / 'attack_alignment/attack_alignment_report.json')
            result['attack_alignment_page'] = str(run_dir / 'attack_alignment/index.html')
            if result['status'] != 'inconclusive':
                if alignment['status'] == 'inconclusive':
                    result['status'] = 'inconclusive'
                elif alignment['status'] == 'fail':
                    result['status'] = 'fail'
        report = run_dir / 'qa_report.json'
        with report.open('x', encoding='utf-8') as f:
            json.dump(result, f, ensure_ascii=False, indent=2)
            f.write('\n')
        result['report'] = str(report)
    except (OSError, ValueError, KeyError, TypeError, RuntimeError, subprocess.TimeoutExpired) as exc:
        result = {'status': 'inconclusive', 'findings': [{'kind': 'evidence', 'message': str(exc)}]}
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return {'pass': 0, 'fail': 1, 'inconclusive': 2}[result['status']]


if __name__ == '__main__':
    sys.exit(main())
