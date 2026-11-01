import copy
import math
import unittest

from foot_pose_qa import basis, metrics


def foot():
    return {'local_unit': 1, 'probes': [[0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1]], 'toe': [0, 0, 1]}


class FootPoseTest(unittest.TestCase):
    def test_translation_is_separate_from_rotation(self):
        first, current = foot(), foot()
        current['probes'] = [[x + .03, y, z] for x, y, z in current['probes']]
        current['toe'][0] += .03
        result = metrics(first, current)
        self.assertAlmostEqual(result['ankle_distance_xz'], .03)
        self.assertAlmostEqual(result['toe_distance_xz'], .03)
        self.assertAlmostEqual(result['rotation_3d_degrees'], 0)

    def test_rotation_about_ankle_moves_toe_without_ankle_slide(self):
        first, current = foot(), foot()
        current['probes'] = [[0, 0, 0], [0, 0, -1], [0, 1, 0], [1, 0, 0]]
        current['toe'] = [1, 0, 0]
        result = metrics(first, current)
        self.assertAlmostEqual(result['rotation_3d_degrees'], 90)
        self.assertAlmostEqual(result['ankle_distance_xz'], 0)
        self.assertAlmostEqual(result['toe_distance_xz'], math.sqrt(2))

    def test_scale_does_not_become_rotation(self):
        first, current = foot(), foot()
        current['probes'][1] = [2, 0, 0]
        result = metrics(first, current)
        self.assertAlmostEqual(result['rotation_3d_degrees'], 0)
        self.assertEqual(result['axis_scale_ratios'], [2, 1, 1])

    def test_invalid_basis_is_not_a_valid_rotation(self):
        for mutation in ([0, 0, 0], [float('nan'), 0, 0], [-1, 0, 0], [1, 1, 0]):
            data = copy.deepcopy(foot())
            data['probes'][1] = mutation
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                basis(data)


if __name__ == '__main__':
    unittest.main()
