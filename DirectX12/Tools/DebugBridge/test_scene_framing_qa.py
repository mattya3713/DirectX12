import copy
import math
import unittest

from scene_framing_qa import assess


class SceneFramingTest(unittest.TestCase):
    def setUp(self):
        identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
        self.snapshot = {'frame': 0, 'elapsed': 0, 'camera': {
            'view': identity, 'proj': identity, 'image_rect': [242, 97, 1028, 578]},
            'scene': {'schema': 'scene-probe-v1', 'finisher_playing': True,
                      'finisher_completed': False, 'finisher_builtin': True,
                      'player_framing_sphere': [0, 0, .5, .1]}}

    def test_inside_proxy_is_not_a_visual_pass(self):
        result = assess(self.snapshot)
        self.assertEqual(result['status'], 'proxy_inside_not_visibility_proof')
        self.assertEqual(result['centre_pixels'], (756, 386))

    def test_centre_outside_candidate(self):
        self.snapshot['scene']['player_framing_sphere'][0] = 2
        self.assertEqual(assess(self.snapshot)['status'], 'centre_outside_candidate')

    def test_edge_proxy_candidate(self):
        self.snapshot['scene']['player_framing_sphere'][0] = .95
        self.assertEqual(assess(self.snapshot)['status'], 'proxy_edge_candidate')

    def test_invalid_probe_is_rejected(self):
        for field, value in (('schema', 'old'), ('finisher_playing', 1),
                             ('player_framing_sphere', [0, 0, .5, 0]),
                             ('player_framing_sphere', [math.nan, 0, .5, 1])):
            with self.subTest(field=field, value=value):
                snapshot = copy.deepcopy(self.snapshot)
                snapshot['scene'][field] = value
                with self.assertRaises(ValueError):
                    assess(snapshot)
