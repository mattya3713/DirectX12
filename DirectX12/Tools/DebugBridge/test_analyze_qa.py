import csv
import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from analyze_qa import analyze


class AnalyzerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        (self.root / 'game').mkdir()
        sequence = {'hz': 30, 'steps': [{'held': 6, 'extraHeld': 0, 'move': [0, 0]}]}
        data = json.dumps(sequence).encode()
        (self.root / 'sequence.json').write_bytes(data)
        self.hash = hashlib.sha256(data).hexdigest()
        self.summary = {'outcome': 'completed', 'processNaturalExit': True, 'processExitCode': 0,
                        'sequenceSha256': self.hash, 'stepsRequested': 1, 'stepsCompleted': 1,
                        'capture': True, 'quitAcknowledged': True}
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        self.state = {'frame': 0, 'elapsed': .1, 'simulation_dt': .1, 'clip_time': 0, 'playback_speed': 1,
                      'x': 0, 'y': 0, 'z': 0, 'yaw': 0, 'hp': 100, 'boss_hp': 3000, 'state': 3}
        self.step = {'step': 0, 'simulation_seconds': .1, 'held': 6, 'extra_held': 0, 'move_x': 0, 'move_y': 0}
        self.write_rows()
        (self.root / 'game' / '0000.png').touch()
        self.case = {'name': 'attack', 'sequence_sha256': self.hash,
                     'checks': [{'name': 'attack', 'step': 0, 'source': 'states', 'field': 'state', 'op': 'eq', 'value': 3}]}

    def tearDown(self):
        self.tmp.cleanup()

    def write_rows(self):
        for name, row in [('states.csv', self.state), ('fixed_steps.csv', self.step)]:
            with (self.root / 'game' / name).open('w', newline='') as f:
                writer = csv.DictWriter(f, fieldnames=row.keys())
                writer.writeheader()
                writer.writerow(row)

    def test_success(self):
        self.assertEqual(analyze(self.root, self.case)['status'], 'pass')

    def test_initial_fixture_needs_matching_observed_application(self):
        sequence = json.loads((self.root / 'sequence.json').read_text())
        conditions = {'player_position': [0, 0, 2.5], 'boss_yaw': 3.14, 'charge_ult_ratio': 1, 'boss_state': 13}
        sequence['initial_conditions'] = conditions
        data = json.dumps(sequence).encode()
        (self.root / 'sequence.json').write_bytes(data)
        self.summary.update(sequenceSha256=hashlib.sha256(data).hexdigest(), runId='fixture-run')
        self.case['sequence_sha256'] = self.summary['sequenceSha256']
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')
        setup = {'schema': 'setup-v1', 'run_id': 'fixture-run', 'frame': 0, 'conditions': conditions,
                 'pre_ult': 0, 'max_ult': 10000, 'post_ult': 10000,
                 'post_player_position': [0, 0, 2.5], 'post_boss_yaw': 3.14, 'post_boss_state': 13}
        path = self.root / 'game/fixed_setup.json'
        path.write_text(json.dumps(setup))
        self.assertEqual(analyze(self.root, self.case)['status'], 'pass')
        for field, invalid in (('post_player_position', [0, 0, 8]), ('post_boss_yaw', 0),
                               ('post_ult', 0), ('post_boss_state', 3), ('run_id', 'another-run'), ('frame', 1)):
            with self.subTest(field=field):
                changed = dict(setup, **{field: invalid})
                path.write_text(json.dumps(changed))
                self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')

    def test_wrong_state_is_failure_with_frame_and_image(self):
        self.state['state'] = 1
        self.write_rows()
        result = analyze(self.root, self.case)
        self.assertEqual(result['status'], 'fail')
        self.assertEqual(result['findings'][0]['step'], 0)
        self.assertTrue(result['findings'][0]['image'].endswith('0000.png'))

    def test_missing_image_is_inconclusive(self):
        (self.root / 'game' / '0000.png').unlink()
        self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')

    def test_wrong_input_is_inconclusive(self):
        self.step['held'] = 0
        self.write_rows()
        self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')

    def test_nonfinite_recorded_movement_and_time_are_inconclusive(self):
        for field in ('move_x', 'move_y', 'simulation_seconds'):
            original = self.step[field]
            for value in ('nan', 'inf', '-inf'):
                with self.subTest(field=field, value=value):
                    self.step[field] = value
                    self.write_rows()
                    result = analyze(self.root, self.case)
                    self.assertEqual(result['status'], 'inconclusive')
                    self.assertTrue(any(f['kind'] == 'evidence' for f in result['findings']))
            self.step[field] = original

    def test_nonfinite_expected_movement_is_inconclusive(self):
        for value in (float('nan'), float('inf'), -float('inf')):
            with self.subTest(value=value):
                sequence = {'hz': 30, 'steps': [{'held': 6, 'extraHeld': 0, 'move': [value, 0]}]}
                data = json.dumps(sequence).encode()
                (self.root / 'sequence.json').write_bytes(data)
                self.summary['sequenceSha256'] = hashlib.sha256(data).hexdigest()
                (self.root / 'summary.json').write_text(json.dumps(self.summary))
                self.case['sequence_sha256'] = self.summary['sequenceSha256']
                self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')

    def test_nonfinite_position_fails(self):
        self.state['x'] = 'nan'
        self.write_rows()
        self.assertEqual(analyze(self.root, self.case)['status'], 'fail')

    def test_bad_hash_is_inconclusive(self):
        self.case['sequence_sha256'] = 'wrong'
        self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')

    def test_incomplete_run_is_not_pass(self):
        self.summary['outcome'] = 'failed'
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        self.assertNotEqual(analyze(self.root, self.case)['status'], 'pass')

    def test_missing_quit_ack_is_inconclusive(self):
        self.summary['quitAcknowledged'] = False
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        self.assertEqual(analyze(self.root, self.case)['status'], 'inconclusive')


if __name__ == '__main__':
    unittest.main()
