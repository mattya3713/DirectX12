import copy
import json
import math
import tempfile
import unittest
from pathlib import Path

from analyze_qa import measured_value
from qa_request import compile_plan, digest, verify_bundle, write_bundle


class RequestTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / 'Dodge.cpp').write_text('void Enter();', encoding='utf-8')
        self.request = {'text': '横へ逃げてから切り返したいのに、入力が飲まれる感じがする。'}
        self.plan = {'request_sha256': digest(self.request['text'].encode('utf-8')),
                     'interpretation': '回避開始と先行攻撃入力を調べる',
                     'question': '回避の入力到達、移動開始、攻撃遷移のどこに遅延があるか',
                     'stop_condition': 'この入力列を1回実行し、証拠不足なら条件を変える',
                     'not_proven': '実コントローラの入力遅延やジャスト回避成功は対象外',
                     'visual_review': ['姿勢が回避へ変わる時刻と反撃の開始を見る'],
                     'source_evidence': [{'path': 'Dodge.cpp', 'reason': '状態開始の仕様根拠'}],
                     'hz': 60, 'view_mode': 'side',
                     'segments': [{'frames': 2}, {'frames': 1, 'held': 'dodge', 'move': [1, 0]},
                                  {'frames': 2, 'held': 'attack', 'extra_held': 'parry'}],
                     'checks': [{'name': '回避開始', 'step': 2, 'source': 'states', 'field': 'state',
                                 'op': 'eq', 'value': 7, 'basis': '同じ更新で回避状態へ入る'}]}

    def test_agent_interpretation_compiles_arbitrary_wording(self):
        data, case = compile_plan(self.request, self.plan, self.root)
        self.assertEqual(case['request'], self.request['text'])
        steps = json.loads(data)['steps']
        self.assertEqual(len(steps), 5)
        self.assertEqual(steps[2], {'held': 8, 'extraHeld': 0, 'move': [1, 0]})
        self.assertEqual(steps[3]['extraHeld'], 7)
        self.assertEqual(case['sequence_sha256'], digest(data))
        self.assertTrue(case['source_evidence'][0]['sha256'])

    def test_feet_observation_view_is_preserved(self):
        self.plan['view_mode'] = 'feet-oblique'
        request = self.root / 'request.json'
        plan = self.root / 'plan.json'
        request.write_text(json.dumps(self.request), encoding='utf-8')
        plan.write_text(json.dumps(self.plan), encoding='utf-8')
        output = self.root / 'bundle'
        write_bundle(request, plan, output, self.root)
        self.assertEqual(verify_bundle(output)['view_mode'], 'feet-oblique')

    def test_plan_must_match_the_original_request(self):
        self.request['text'] = '画面の文字が重なる'
        with self.assertRaisesRegex(ValueError, 'another natural-language'):
            compile_plan(self.request, self.plan, self.root)

    def test_excessive_or_nonfinite_input_is_rejected(self):
        for mutation in ({'frames': 10001}, {'frames': 1, 'move': [math.nan, 0]},
                         {'frames': 1, 'move': [1, 1]}, {'frames': True}):
            with self.subTest(mutation=mutation):
                plan = copy.deepcopy(self.plan)
                plan['segments'] = [mutation]
                with self.assertRaises(ValueError):
                    compile_plan(self.request, plan, self.root)

    def test_missing_visual_or_source_basis_is_rejected(self):
        for field in ('visual_review', 'source_evidence'):
            plan = copy.deepcopy(self.plan)
            plan[field] = []
            with self.assertRaises(ValueError):
                compile_plan(self.request, plan, self.root)

    def test_out_of_range_expectation_is_rejected_before_launch(self):
        self.plan['checks'][0]['step'] = 5
        with self.assertRaises(ValueError):
            compile_plan(self.request, self.plan, self.root)

    def test_modified_bundle_is_rejected(self):
        request = self.root / 'request.json'
        plan = self.root / 'plan.json'
        request.write_text(json.dumps(self.request), encoding='utf-8')
        plan.write_text(json.dumps(self.plan), encoding='utf-8')
        output = self.root / 'bundle'
        manifest = write_bundle(request, plan, output, self.root)
        self.assertEqual(verify_bundle(output), manifest)
        (output / 'sequence.json').write_text('{}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'sequence changed'):
            verify_bundle(output)

    def test_collision_review_is_explicit_and_tamper_checked(self):
        self.plan['collision_review'] = 'true'
        with self.assertRaises(ValueError):
            compile_plan(self.request, self.plan, self.root)
        self.plan['collision_review'] = True
        request = self.root / 'request.json'
        plan = self.root / 'plan.json'
        request.write_text(json.dumps(self.request), encoding='utf-8')
        plan.write_text(json.dumps(self.plan), encoding='utf-8')
        output = self.root / 'bundle'
        manifest = write_bundle(request, plan, output, self.root)
        self.assertTrue(verify_bundle(output)['collision_review'])
        manifest['collision_review'] = False
        (output / 'manifest.json').write_text(json.dumps(manifest), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'differs from'):
            verify_bundle(output)

    def test_existing_bundle_is_not_overwritten(self):
        request = self.root / 'request.json'
        plan = self.root / 'plan.json'
        request.write_text(json.dumps(self.request), encoding='utf-8')
        plan.write_text(json.dumps(self.plan), encoding='utf-8')
        output = self.root / 'bundle'
        write_bundle(request, plan, output, self.root)
        with self.assertRaises(FileExistsError):
            write_bundle(request, plan, output, self.root)

    def test_initial_conditions_are_explicit_in_hashed_sequence(self):
        self.plan['initial_conditions'] = {'player_position': [0, 0, 2.5], 'boss_position': [0, 0, 4.5],
                                           'player_yaw': 0, 'boss_yaw': math.pi, 'charge_ult_ratio': 1}
        data, case = compile_plan(self.request, self.plan, self.root)
        self.assertEqual(json.loads(data)['initial_conditions'], self.plan['initial_conditions'])
        self.assertEqual(case['sequence_sha256'], digest(data))

    def test_boss_action_setup_is_explicit_and_bounded(self):
        for state in (3, 4, 5, 6, 7, 10, 11, 12, 13):
            self.plan['initial_conditions'] = {'boss_state': state}
            data, _ = compile_plan(self.request, self.plan, self.root)
            self.assertEqual(json.loads(data)['initial_conditions'], {'boss_state': state})
        for state in (0, 1, 2, 8, 9, 14, '13', 13.0, True, None):
            self.plan['initial_conditions'] = {'boss_state': state}
            with self.subTest(state=state), self.assertRaises(ValueError):
                compile_plan(self.request, self.plan, self.root)

    def test_initial_conditions_reject_hidden_or_invalid_changes(self):
        for value in (None, {}, [], {'health': 0}, {'player_yaw': True}, {'charge_ult_ratio': 2},
                      {'player_position': [0, 0]}, {'player_position': [0, math.nan, 0]},
                      {'boss_position': [0, 0, 10001]}):
            with self.subTest(value=value):
                self.plan['initial_conditions'] = value
                with self.assertRaises(ValueError):
                    compile_plan(self.request, self.plan, self.root)

    def test_manifest_cannot_change_view_or_initial_conditions(self):
        self.plan['initial_conditions'] = {'charge_ult_ratio': 1}
        request, plan = self.root / 'request.json', self.root / 'plan.json'
        request.write_text(json.dumps(self.request), encoding='utf-8')
        plan.write_text(json.dumps(self.plan), encoding='utf-8')
        output = self.root / 'bundle'
        original = write_bundle(request, plan, output, self.root)
        for field, value in (('view_mode', 'clean'), ('initial_conditions', {'charge_ult_ratio': 0})):
            manifest = dict(original, **{field: value})
            (output / 'manifest.json').write_text(json.dumps(manifest), encoding='utf-8')
            with self.assertRaises(ValueError):
                verify_bundle(output)


class MeasurementTest(unittest.TestCase):
    def setUp(self):
        self.rows = [{'x': 0, 'z': 0, 'state': 1}, {'x': 3, 'z': 4, 'state': 7},
                     {'x': 6, 'z': 8, 'state': 1}]
        self.check = {'step': 2, 'from_step': 0, 'source': 'states', 'field': 'x'}

    def test_displacement(self):
        self.check['measure'] = 'distance_xz'
        self.assertEqual(measured_value(self.check, self.rows, self.rows), 10)

    def test_delta_and_range_extrema(self):
        self.check['field'] = 'state'
        for measure, expected in (('delta', 0), ('min', 1), ('max', 7), ('value', 1)):
            self.check['measure'] = measure
            self.assertEqual(measured_value(self.check, self.rows, self.rows), expected)

    def test_reversed_range(self):
        self.check['from_step'] = 3
        with self.assertRaises(ValueError):
            measured_value(self.check, self.rows, self.rows)

    def test_nonfinite_position(self):
        self.check['measure'] = 'distance_xz'
        self.rows[-1]['z'] = math.nan
        with self.assertRaises(ValueError):
            measured_value(self.check, self.rows, self.rows)


if __name__ == '__main__':
    unittest.main()
