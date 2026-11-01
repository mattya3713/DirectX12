import json
import io
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import attack_alignment_qa as qa
from test_collision_qa import capsule, snapshot


def contract():
    return {'schema': 'attack-contract-v1', 'basis': 'Synthetic stationary weapon fixture',
            'position_tolerance': .0001, 'time_tolerance': .00002, 'clip_tolerance': .0001,
            'inactive_states': [1, 7], 'required_states': [3], 'require_all_windows': True,
            'states': [{'id': 3, 'clip': 'attack', 'animation_speed': 2,
                        'windows': [{'start': .1, 'duration': .1}]}],
            'weapons': [{'side': side, 'bone': side, 'start': [0, 0, 0], 'end': [0, 1, 0], 'radius': .1}
                        for side in ('R', 'L')]}


def observed(previous=.09, current=.21, definition=None):
    spec = definition or contract()
    data = snapshot()
    windows = spec['states'][0]['windows']
    active = qa.crossed_windows(windows, previous, current)
    data['colliders'] = [capsule(i, 2, 16, (i - 1) * .2) for i in (1, 2)]
    hands = []
    for i, collider in enumerate(data['colliders']):
        x = i * .2
        hands.append({'side': ('R', 'L')[i], 'bone': ('R', 'L')[i], 'collider_id': i + 1,
                      'probes': [[x, 0, 0], [x + 1, 0, 0], [x, 1, 0], [x, 0, 1]]})
        collider.update(radius=.1, active=bool(active), has_trace=bool(active),
                        activation=max((index + 11 for index in active), default=1))
        for index in active:
            start, end = qa.window_bounds(windows[index])
            for time in (max(previous, start), min(current, end)):
                collider['trace'].append({'start': collider['start'][:], 'end': collider['end'][:], 'radius': .1,
                                          'fraction': (time - previous) / (current - previous), 'activation': index + 11})
    data['attack_alignment'] = {'schema': 'attack-alignment-v1', 'state': 3, 'clip': 'attack',
                                'clip_seconds': current * 2, 'clip_duration': 2, 'playback_speed': 2,
                                'scale': [1, 1, 1], 'hands': hands,
                                'combat': {'previous': previous, 'current': current, 'animation_speed': 2,
                                           'clip': 'attack', 'windows': [dict(w, activation=i + 11) for i, w in enumerate(windows)]}}
    return data


class AlignmentTest(unittest.TestCase):
    def check_kind(self, data, kind):
        report = qa.inspect_alignment([data], contract())
        self.assertEqual(report['status'], 'fail')
        self.assertIn(kind, {f['kind'] for f in report['findings']})

    def test_matching_interval_passes_but_requires_visual_review(self):
        report = qa.inspect_alignment([observed()], contract())
        self.assertEqual(report['status'], 'pass')
        self.assertEqual(report['visual_status'], 'review_required')
        self.assertEqual(report['coverage']['reached_windows'], [[3, 0]])

    def test_short_window_crossed_between_endpoints_is_not_lost(self):
        spec = contract()
        spec['states'][0]['windows'][0]['duration'] = .001
        report = qa.inspect_alignment([observed(.09, .12, spec)], spec)
        self.assertEqual(report['status'], 'pass')

    def test_window_end_is_exclusive(self):
        start, end = qa.window_bounds(contract()['states'][0]['windows'][0])
        self.assertEqual(qa.crossed_windows(contract()['states'][0]['windows'], end, end + .01), [])
        self.assertEqual(qa.crossed_windows(contract()['states'][0]['windows'], start, start), [])

    def test_position_and_radius_offsets_are_detected(self):
        data = observed()
        data['colliders'][0]['end'][0] += .2
        self.check_kind(data, 'position_mismatch')
        data = observed()
        data['colliders'][1]['radius'] += .1
        self.check_kind(data, 'radius_mismatch')

    def test_reversed_capsule_endpoints_are_equivalent(self):
        data = observed()
        collider = data['colliders'][0]
        collider['start'], collider['end'] = collider['end'], collider['start']
        self.assertEqual(qa.inspect_alignment([data], contract())['status'], 'pass')

    def test_wrong_clip_and_clock_are_detected(self):
        data = observed()
        data['attack_alignment']['clip'] = 'run'
        self.check_kind(data, 'clip_configuration')
        data = observed()
        data['attack_alignment']['clip_seconds'] += .02
        self.check_kind(data, 'animation_clock')

    def test_missing_active_or_sweep_is_detected(self):
        data = observed()
        data['colliders'][0]['active'] = False
        self.check_kind(data, 'missing_active')
        data = observed()
        data['colliders'][1].update(has_trace=False, trace=[])
        self.check_kind(data, 'missing_trace')

    def test_early_and_late_activation_are_detected(self):
        for previous, current in ((.01, .02), (.21, .22)):
            data = observed(previous, current)
            data['colliders'][0]['active'] = True
            self.check_kind(data, 'active_outside_window')

    def test_cancel_requires_colliders_to_be_disabled(self):
        attack = observed()
        dodge = observed(.21, .22)
        dodge['attack_alignment'].update(state=7, combat=None, clip='dodge')
        self.assertEqual(qa.inspect_alignment([attack, dodge], contract())['status'], 'pass')
        dodge['colliders'][0]['active'] = True
        self.check_kind(dodge, 'active_outside_window')

    def test_initial_secondary_without_attack_mask_is_observed(self):
        idle = observed(0, 0)
        idle['attack_alignment'].update(state=1, combat=None, clip='idle')
        for mask in (0, 0xFFFFFFFF):
            idle['colliders'][1]['group'] = mask
            self.assertEqual(qa.inspect_alignment([idle, observed()], contract())['status'], 'pass')
            data = observed()
            data['colliders'][1]['group'] = mask
            self.check_kind(data, 'attack_mask')

    def test_wrong_trace_time_gap_and_activation_are_detected(self):
        data = observed()
        data['colliders'][0]['trace'][0]['fraction'] = 0
        self.check_kind(data, 'trace_outside_window')
        data = observed()
        data['colliders'][0]['trace'].pop()
        self.check_kind(data, 'trace_window_gap')
        data = observed()
        data['colliders'][0]['trace'][0]['activation'] = 12
        self.check_kind(data, 'activation_mismatch')

    def test_end_trace_must_match_current_pose(self):
        data = observed(.1, .15)
        data['colliders'][0]['trace'][-1]['end'][0] += .1
        self.check_kind(data, 'trace_end_pose')

    def test_clock_discontinuity_is_detected(self):
        result = qa.inspect_alignment([observed(.09, .15), observed(.16, .21)], contract())
        self.assertIn('clock_discontinuity', {f['kind'] for f in result['findings']})

    def test_missing_coverage_and_unsupported_state_do_not_pass(self):
        self.assertEqual(qa.inspect_alignment([observed(.01, .02)], contract())['status'], 'inconclusive')
        data = observed(.21, .22)
        data['attack_alignment'].update(state=9, combat=None)
        self.assertEqual(qa.inspect_alignment([observed(), data], contract())['status'], 'inconclusive')
        self.assertEqual(qa.inspect_alignment([], contract())['status'], 'inconclusive')

    def test_old_capture_or_changed_settings_are_rejected(self):
        data = observed()
        del data['attack_alignment']
        with self.assertRaises(ValueError):
            qa.inspect_alignment([data], contract())
        data = observed()
        data['attack_alignment']['combat']['windows'][0]['start'] += .1
        with self.assertRaisesRegex(ValueError, 'deployment'):
            qa.inspect_alignment([data], contract())

    def test_identity_and_nonfinite_basis_are_rejected(self):
        data = observed()
        data['attack_alignment']['hands'][1]['collider_id'] = 1
        with self.assertRaises(ValueError):
            qa.inspect_alignment([data], contract())
        data = observed()
        data['attack_alignment']['hands'][0]['probes'][1][0] = float('nan')
        with self.assertRaises(ValueError):
            qa.inspect_alignment([data], contract())

    def test_rotated_translated_basis_is_applied(self):
        self.assertEqual(qa.transform([1, 2, 3], [[5, 0, 0], [5, 0, -1], [5, 1, 0], [6, 0, 0]]), [8, 2, -1])

    def test_repository_contract_freezes_all_three_combos(self):
        root = Path(__file__).resolve().parents[3]
        frozen = qa.freeze_contract({'path': 'DirectX12/Tools/DebugBridge/attack_alignment_player.json',
                                     'required_states': [3, 4, 5]}, root)
        self.assertEqual([len(s['windows']) for s in frozen['states']], [1, 2, 5])
        self.assertTrue(all(len(s['settings_sha256']) == 64 for s in frozen['states']))

    def test_request_compiler_freezes_settings_and_requires_recording(self):
        from qa_request import compile_plan, digest
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            spec = contract()
            spec['states'][0]['settings'] = 'attack.json'
            (root / 'reference.json').write_text(json.dumps(spec), encoding='utf-8')
            settings = {'AnimationClip': 'attack', 'AnimationSpeed': 2, 'ColliderWindows': spec['states'][0]['windows']}
            (root / 'attack.json').write_text(json.dumps(settings), encoding='utf-8')
            request = {'text': 'Verify attack timing'}
            plan = {'request_sha256': digest(request['text'].encode()), 'interpretation': 'Check state contract',
                    'question': 'Does the actual collider follow the contract?', 'stop_condition': 'One fixture only',
                    'not_proven': 'Rendering', 'source_evidence': [{'path': 'attack.json', 'reason': 'State windows'}],
                    'hz': 60, 'view_mode': 'clean', 'segments': [{'frames': 1}], 'visual_review': ['Check sword'],
                    'checks': [{'name': 'state', 'step': 0, 'source': 'states', 'field': 'state', 'op': 'eq',
                                'value': 3, 'basis': 'Attack fixture'}],
                    'attack_alignment': {'path': 'reference.json', 'required_states': [3]}}
            with self.assertRaisesRegex(ValueError, 'collision_review'):
                compile_plan(request, plan, root)
            plan['collision_review'] = True
            _, case = compile_plan(request, plan, root)
            frozen = case['attack_alignment']
            (root / 'attack.json').write_text('{}', encoding='utf-8')
            self.assertEqual(frozen['states'][0]['windows'], settings['ColliderWindows'])
            self.assertNotEqual(frozen['states'][0]['settings_sha256'], qa.sha(b'{}'))

    def test_contract_outside_repository_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / 'repo'
            root.mkdir()
            (root.parent / 'outside.json').write_text('{}', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'repository'):
                qa.freeze_contract({'path': '../outside.json', 'required_states': [3]}, root)


class AlignmentEvidenceTest(unittest.TestCase):
    def setUp(self):
        from PIL import Image, ImageDraw
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.game = self.root / 'game'
        self.game.mkdir()
        self.data = observed()
        self.data['camera']['image_rect'] = [100, 40, 480, 270]
        image = Image.new('RGB', (640, 360))
        draw = ImageDraw.Draw(image)
        draw.rectangle([480, 8, 485, 17], fill=(255, 0, 255))
        image.save(self.game / '0000.png')
        self.sha = qa.sha((self.game / '0000.png').read_bytes())
        (self.root / 'case.json').write_text(json.dumps({'attack_alignment': contract()}), encoding='utf-8')
        (self.root / 'sequence.json').write_text('{}', encoding='utf-8')
        (self.root / 'summary.json').write_text(json.dumps({'runId': 'test', 'frameMarker': 'magenta16-v1',
            'exeSha256': 'fixture', 'sequenceSha256': 'fixture', 'evidenceOrigin': 'synthetic_image_fixture'}), encoding='utf-8')
        (self.game / 'states.csv').write_text('frame,elapsed,state\n0,0.016666666666666666,3\n', encoding='utf-8')
        (self.game / 'fixed_steps.csv').write_text('step\n0\n', encoding='utf-8')
        self.write_geometry()
        numeric = patch('attack_alignment_qa.analyze', return_value={'status': 'pass'})
        numeric.start()
        self.addCleanup(numeric.stop)

    def write_geometry(self):
        (self.game / 'collision_geometry.jsonl').write_text(json.dumps(self.data) + '\n', encoding='utf-8')

    def test_report_preserves_original_and_has_frame_navigation(self):
        output = self.root / 'review'
        result = qa.review(self.root, output)
        self.assertEqual(result['status'], 'pass')
        self.assertEqual(result['evidence_origin'], 'synthetic_image_fixture')
        self.assertEqual(qa.sha((self.game / '0000.png').read_bytes()), self.sha)
        self.assertIn('Next finding', (output / 'index.html').read_text(encoding='utf-8'))
        self.assertTrue((output / 'timeline.csv').is_file())
        with self.assertRaises(FileExistsError):
            qa.review(self.root, output)

    def test_wrong_frame_is_rejected_before_report(self):
        from PIL import Image
        with Image.open(self.game / '0000.png') as image:
            image.putpixel((491, 13), (255, 255, 255))
            image.save(self.game / '0000.png')
        with self.assertRaises(ValueError):
            qa.review(self.root, self.root / 'review')
        self.assertFalse((self.root / 'review').exists())

    def test_state_csv_disagreement_is_rejected(self):
        self.data['attack_alignment']['state'] = 7
        self.write_geometry()
        with self.assertRaisesRegex(ValueError, 'CSV'):
            qa.review(self.root, self.root / 'review')


class AlignmentRunnerTest(unittest.TestCase):
    def run_fixture(self, status, invalid_contract=False):
        import run_auto_qa
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            run = root / 'fixed_step_qa_fixture'
            run.mkdir()
            sequence = root / 'input.json'
            sequence.write_bytes(b'{}')
            spec = contract()
            if invalid_contract:
                spec['schema'] = 'invalid'
            case = root / 'input_case.json'
            case.write_text(json.dumps({'sequence_sha256': qa.sha(b'{}'), 'attack_alignment': spec}), encoding='utf-8')
            args = ['run_auto_qa', str(sequence), str(case), str(root), '--capture', '--collision-review']
            with patch('sys.argv', args), patch('sys.stdout', new_callable=io.StringIO), \
                    patch('run_auto_qa.subprocess.run', return_value=SimpleNamespace(
                        stdout=json.dumps({'directory': str(run)}), stderr='', returncode=0)) as process, \
                    patch('run_auto_qa.analyze', return_value={'status': 'pass', 'findings': []}), \
                    patch('run_auto_qa.visual_report', return_value={'visual': {'status': 'review_required', 'notes': []}}), \
                    patch('run_auto_qa.write_review', return_value=('visual.json', 'visual.html')), \
                    patch('run_auto_qa.collision_review', return_value={'status': 'review_required'}), \
                    patch('attack_alignment_qa.review', return_value={'status': status}):
                code = run_auto_qa.main()
            if invalid_contract:
                process.assert_not_called()
                self.assertEqual(code, 2)
            else:
                self.assertEqual(code, {'pass': 0, 'fail': 1, 'inconclusive': 2}[status])
                report = json.loads((run / 'qa_report.json').read_text(encoding='utf-8'))
                self.assertEqual(report['status'], status)
                self.assertEqual(report['attack_alignment_status'], status)

    def test_runner_preserves_alignment_outcomes(self):
        for status in ('pass', 'fail', 'inconclusive'):
            with self.subTest(status=status):
                self.run_fixture(status)

    def test_invalid_contract_is_rejected_before_launch(self):
        self.run_fixture('pass', invalid_contract=True)


if __name__ == '__main__':
    unittest.main()
