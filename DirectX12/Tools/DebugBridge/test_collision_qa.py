import copy
import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from collision_qa import inspect_geometry, project, review, segment_distance, validate_snapshot


def capsule(identity, group, target, x=0):
    return {'id': identity, 'source_id': identity, 'group': group, 'target': target,
            'shape': 1, 'active': True, 'activation': 1, 'start': [x, 0, 0], 'end': [x, 1, 0],
            'radius': 0.25, 'has_trace': False, 'trace_pending': False, 'trace': [], 'events': []}


def snapshot(frame=0):
    identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    return {'schema': 'collision-v2', 'run_id': 'test', 'frame': frame, 'draw_frame': frame,
            'phase': 'post_collision_post_draw', 'hp_phase': 'previous_collision_consumed',
            'elapsed': (frame + 1) / 60,
            'camera': {'view': identity[:], 'proj': identity[:], 'viewport': [0, 0, 1280, 720],
                       'mapping': 'submitted_scene_texture_quad', 'image_rect': [0, 0, 1280, 720]},
            'colliders': [capsule(1, 2, 16), capsule(2, 16, 2, 0.2)]}


class GeometryTest(unittest.TestCase):
    def test_sphere_sweep_is_not_a_point_sample_verdict(self):
        data = [snapshot(i) for i in range(2)]
        for item in data:
            item['colliders'][0].update(has_trace=True, trace=[
                dict(start=[x, 0, 0], end=[x, 0, 0], radius=.25, activation=1,
                     fraction=fraction, sphere_sweep=sweep)
                for x, fraction, sweep in ((-4, 0, False), (4, 1, True))])
        for i, item in enumerate(data):
            validate_snapshot(item, i, 'test', (i+1)/60)
        result = inspect_geometry(data, [{'boss_hp': 100}]*2)
        self.assertEqual({p['status'] for p in result['pairs']}, {'sphere_sweep_unverified'})
        self.assertEqual(result['status'], 'review_required')
        for field, value in (('sphere_sweep', 1), ('fraction', 0), ('activation', 0),
                             ('end', [5, 0, 0]), ('radius', .3)):
            invalid = copy.deepcopy(data[0])
            invalid['colliders'][0]['trace'][1][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate_snapshot(invalid, 0, 'test', 1/60)

    def test_segments_cross_and_degenerate(self):
        self.assertAlmostEqual(segment_distance([0, 0, 0], [2, 0, 0], [1, -1, 0], [1, 1, 0]), 0)
        self.assertAlmostEqual(segment_distance([0, 0, 0], [0, 0, 0], [3, 4, 0], [3, 4, 0]), 5)
        self.assertAlmostEqual(segment_distance([0, 0, 0], [0, 1, 0], [2, 0, 0], [2, 1, 0]), 2)
        self.assertAlmostEqual(segment_distance([0, 0, 0], [0, 1, 0], [0, 2, 0], [0, 3, 0]), 1)

    def test_row_vector_projection(self):
        camera = snapshot()['camera']
        self.assertEqual(project([0, 0, 0.5], camera), (640, 360))
        camera['view'][12] = 0.5
        self.assertEqual(project([0, 0, 0.5], camera), (960, 360))
        self.assertIsNone(project([0, 0, -1], camera))

    def test_docked_image_projection_uses_image_quad_not_swapchain(self):
        camera = snapshot()['camera']
        camera['image_rect'] = [242, 97, 1028, 578]
        self.assertEqual(project([0, 0, .5], camera), (756, 386))
        data = snapshot()
        del data['camera']['image_rect']
        with self.assertRaises(KeyError):
            validate_snapshot(data, 0, 'test', 1 / 60)

    def test_invalid_identity_phase_and_camera(self):
        for field, value in [('run_id', 'other'), ('frame', 2), ('draw_frame', 2),
                             ('phase', 'before_collision'), ('elapsed', 5)]:
            data = snapshot()
            data[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate_snapshot(data, 0, 'test', 1 / 60)
        data = snapshot()
        data['camera']['view'][0] = float('nan')
        with self.assertRaises(ValueError):
            validate_snapshot(data, 0, 'test', 1 / 60)

    def test_trace_rejects_unconsumed_negative_and_reordered_samples(self):
        data = snapshot()
        weapon = data['colliders'][0]
        weapon.update(has_trace=True, trace=[dict(start=[0, 0, 0], end=[0, 1, 0], radius=.1, activation=1, fraction=.5)])
        validate_snapshot(data, 0, 'test', 1 / 60)
        for fraction in (-.1, float('nan'), 1.1):
            weapon['trace'][0]['fraction'] = fraction
            with self.assertRaises(ValueError):
                validate_snapshot(data, 0, 'test', 1 / 60)
        weapon['trace'][0]['fraction'] = .5
        weapon['trace_pending'] = True
        with self.assertRaises(ValueError):
            validate_snapshot(data, 0, 'test', 1 / 60)

    def test_nonfinite_snapshot_or_reference_time_is_rejected(self):
        for value in (float('nan'), float('inf'), -float('inf')):
            with self.subTest(source='snapshot', value=value):
                data = snapshot()
                data['elapsed'] = value
                with self.assertRaises(ValueError):
                    validate_snapshot(data, 0, 'test', 1 / 60)
            with self.subTest(source='reference', value=value):
                with self.assertRaises(ValueError):
                    validate_snapshot(snapshot(), 0, 'test', value)
            with self.subTest(source='both', value=value):
                data = snapshot()
                data['elapsed'] = value
                with self.assertRaises(ValueError):
                    validate_snapshot(data, 0, 'test', value)

    def test_overlap_missing_event_is_candidate_not_proven_bug(self):
        result = inspect_geometry([snapshot(), snapshot(1)], [{'boss_hp': 100}] * 2)
        self.assertEqual(result['status'], 'candidate')
        self.assertEqual(result['pairs'][0]['status'], 'receiver_motion_unverified')
        self.assertEqual(result['pairs'][1]['status'], 'sample_overlap_without_event_candidate')

    def test_zero_trace_activation_uses_current_identity_without_mutation(self):
        data = [snapshot(), snapshot(1)]
        weapon = data[1]['colliders'][0]
        weapon.update(activation=7, has_trace=True,
                      trace=[dict(start=[0, 0, 0], end=[0, 1, 0], radius=.25, activation=0, fraction=.5)],
                      events=[dict(other_id=2, self_activation=7, other_activation=1,
                                   amount=0, contact=[0, 0, 0])])
        original = copy.deepcopy(data)
        validate_snapshot(data[1], 1, 'test', 2 / 60)
        result = inspect_geometry(data, [{'boss_hp': 100}] * 2)
        rows = [row for row in result['pairs'] if row['frame'] == 1]
        self.assertEqual([(row['activation'], row['sample_count'], row['collision_events']) for row in rows],
                         [(7, 1, 1)])
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(data, original)

    def test_invalid_trace_identity_still_rejected(self):
        for activation in (-1, 2, 0.5, True):
            data = snapshot()
            data['colliders'][0].update(has_trace=True,
                trace=[dict(start=[0, 0, 0], end=[0, 1, 0], radius=.25, activation=activation, fraction=.5)])
            with self.subTest(activation=activation), self.assertRaisesRegex(ValueError, 'trace activation'):
                validate_snapshot(data, 0, 'test', 1 / 60)

    def test_boss_default_trace_identity_is_valid(self):
        data = snapshot()
        data['colliders'].append(capsule(3, 8, 36))
        data['colliders'][-1].update(has_trace=True,
            trace=[dict(start=[0, 0, 0], end=[0, 1, 0], radius=.25, activation=0, fraction=.5)])
        validate_snapshot(data, 0, 'test', 1 / 60)

    def test_far_miss_is_not_an_overlap_candidate(self):
        data = [snapshot(), snapshot(1)]
        for item in data:
            item['colliders'][0]['start'][0] = 10
            item['colliders'][0]['end'][0] = 10
        result = inspect_geometry(data, [{'boss_hp': 100}] * 2)
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(result['first_contacts'], [])

    def test_boss_damage_and_parry_are_separate_pairs(self):
        data = [snapshot(i) for i in range(3)]
        for item in data:
            weapon = capsule(3, 8, 4 | 32)
            weapon['vertical_sweep'] = False
            weapon['events'] = [{'other_id': 4, 'self_activation': 1}, {'other_id': 5, 'self_activation': 1}]
            item['colliders'] = [weapon, capsule(4, 4, 8), capsule(5, 32, 8)]
        result = inspect_geometry(data, [{'hp': hp} for hp in (100, 100, 100)])
        self.assertEqual(len(result['pairs']), 6)
        self.assertEqual(len(result['first_contacts']), 2)
        damage, parry = result['first_contacts']
        self.assertEqual((damage['hp_field'], damage['next_frame_hp_delta']), ('hp', 0))
        self.assertIsNone(parry['hp_field'])
        self.assertIsNone(parry['next_frame_hp_delta'])
        self.assertEqual(result['status'], 'review_required')

    def test_boss_missing_event_and_miss(self):
        for x, expected in ((0, 'candidate'), (10, 'review_required')):
            data = [snapshot(i) for i in range(2)]
            for item in data:
                weapon = capsule(3, 8, 4, x)
                weapon['vertical_sweep'] = False
                item['colliders'] = [weapon, capsule(4, 4, 8)]
            self.assertEqual(inspect_geometry(data, [{'hp': 100}] * 2)['status'], expected)

    def test_sweep_and_legacy_boss_observation_are_not_static_passes(self):
        for sweep, expected in ((True, 'vertical_sweep_unverified'), (None, 'source_sweep_unrecorded')):
            data = [snapshot(i) for i in range(2)]
            for item in data:
                weapon = capsule(3, 8, 4)
                if sweep is not None:
                    weapon['vertical_sweep'] = sweep
                item['colliders'] = [weapon, capsule(4, 4, 8)]
            result = inspect_geometry(data, [{'hp': 100}] * 2)
            self.assertEqual({row['status'] for row in result['pairs']}, {expected})
            self.assertEqual(result['status'], 'review_required')

    def test_shout_push_does_not_claim_hp_damage(self):
        data = [snapshot(i) for i in range(2)]
        for item in data:
            weapon = capsule(3, 512, 64)
            weapon['events'] = [{'other_id': 4, 'self_activation': 1}]
            item['colliders'] = [weapon, capsule(4, 64, 512)]
        result = inspect_geometry(data, [{}, {}])
        self.assertEqual(len(result['first_contacts']), 1)
        self.assertIsNone(result['first_contacts'][0]['hp_field'])

    def test_sweep_pose_validation(self):
        data = snapshot()
        weapon = data['colliders'][0]
        weapon.update(vertical_sweep=True, sweep_begin={'center': [0, 1, 0], 'height': 2, 'radius': .5})
        validate_snapshot(data, 0, 'test', 1 / 60)
        weapon['sweep_begin']['height'] = -1
        with self.assertRaisesRegex(ValueError, 'sweep pose'):
            validate_snapshot(data, 0, 'test', 1 / 60)

    def test_moving_receiver_does_not_assert_static_geometry(self):
        data = [snapshot(), snapshot(1)]
        data[1]['colliders'][1]['start'][0] = .1
        self.assertEqual(inspect_geometry(data, [{'boss_hp': 100}] * 2)['status'], 'review_required')

    def test_two_hands_and_repeated_frames_link_hp_once(self):
        data = [snapshot(i) for i in range(3)]
        for item in data:
            weapon = item['colliders'][0]
            weapon['events'] = [{'other_id': 2, 'self_activation': 1}]
            secondary = copy.deepcopy(weapon)
            secondary['id'] = 3
            item['colliders'].append(secondary)
        result = inspect_geometry(data, [{'boss_hp': hp} for hp in (100, 75, 75)])
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(len(result['first_contacts']), 1)
        self.assertEqual(result['first_contacts'][0]['next_frame_boss_hp_delta'], -25)

    def test_one_trace_window_cannot_hide_another_missing_event(self):
        data = [snapshot(), snapshot(1)]
        weapon = data[1]['colliders'][0]
        weapon.update(activation=2, has_trace=True, trace=[dict(start=[0, 0, 0], end=[0, 1, 0], radius=.25, activation=i, fraction=.5)
                                            for i in (1, 2)], events=[{'other_id': 2, 'self_activation': 1}])
        result = inspect_geometry(data, [{'boss_hp': 100}] * 2)
        self.assertEqual(result['status'], 'candidate')
        candidates = [p for p in result['pairs'] if p['status'].endswith('_candidate')]
        self.assertEqual([p['activation'] for p in candidates], [2])


class ReviewEvidenceTest(unittest.TestCase):
    def setUp(self):
        from PIL import Image, ImageDraw
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.game = self.root / 'game'
        self.game.mkdir()
        self.output = self.root / 'review'
        self.data = snapshot()
        self.data['camera']['viewport'] = [0, 0, 640, 360]
        self.data['camera']['image_rect'] = [100, 40, 480, 270]
        image = Image.new('RGB', (640, 360), '#303030')
        draw = ImageDraw.Draw(image)
        draw.rectangle([480, 8, 485, 17], fill=(255, 0, 255))
        for bit in range(16):
            draw.rectangle([488 + bit * 8, 8, 493 + bit * 8, 17], fill='black')
        image.save(self.game / '0000.png')
        self.original_sha = hashlib.sha256((self.game / '0000.png').read_bytes()).hexdigest()
        for name in ('case.json', 'sequence.json'):
            (self.root / name).write_text('{}', encoding='utf-8')
        (self.root / 'summary.json').write_text(json.dumps({'runId': 'test', 'frameMarker': 'magenta16-v1',
                                                          'evidenceOrigin': 'synthetic_image_fixture'}), encoding='utf-8')
        (self.game / 'states.csv').write_text('frame,elapsed,boss_hp\n0,0.016666666666666666,100\n', encoding='utf-8')
        (self.game / 'fixed_steps.csv').write_text('step\n0\n', encoding='utf-8')
        self.write_geometry()
        # 数値検査器とは切り離し、画像とgeometryの対応拒否だけを検査する.
        self.numeric = patch('collision_qa.analyze', return_value={'status': 'pass'})
        self.numeric.start()
        self.addCleanup(self.numeric.stop)

    def write_geometry(self):
        (self.game / 'collision_geometry.jsonl').write_text(json.dumps(self.data) + '\n', encoding='utf-8')

    def test_annotation_preserves_original_and_refuses_overwrite(self):
        result = review(self.root, self.output)
        self.assertEqual(result['image_status'], 'review_required')
        self.assertEqual(result['image_sha256']['0000.png'], self.original_sha)
        self.assertEqual(hashlib.sha256((self.game / '0000.png').read_bytes()).hexdigest(), self.original_sha)
        self.assertTrue((self.output / '0000.png').is_file())
        with self.assertRaises(FileExistsError):
            review(self.root, self.output)

    def test_old_geometry_without_display_mapping_is_rejected(self):
        self.data['schema'] = 'collision-v1'
        self.write_geometry()
        with self.assertRaises(ValueError):
            review(self.root, self.output)
        self.assertFalse(self.output.exists())

    def test_wrong_image_marker_is_rejected_before_output(self):
        from PIL import Image
        with Image.open(self.game / '0000.png') as image:
            image.putpixel((491, 13), (255, 255, 255))
            image.save(self.game / '0000.png')
        with self.assertRaisesRegex(ValueError, 'Image frame'):
            review(self.root, self.output)
        self.assertFalse(self.output.exists())

    def test_clipped_display_region_is_rejected(self):
        self.data['camera']['image_rect'][0] = 200
        self.write_geometry()
        with self.assertRaisesRegex(ValueError, 'clipped'):
            review(self.root, self.output)

    def test_missing_geometry_frame_is_rejected(self):
        (self.game / 'collision_geometry.jsonl').write_text('', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'counts differ'):
            review(self.root, self.output)


if __name__ == '__main__':
    unittest.main()
