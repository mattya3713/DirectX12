import csv
import json
import tempfile
import unittest
from pathlib import Path

from foot_slip_qa import inspect


class FootSlipTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        (self.root / 'game').mkdir()
        self.states = [{'frame': i, 'elapsed': i / 30} for i in range(6)]
        self.feet = [{'frame': i, 'elapsed': i / 30, 'side': side, 'toe_x': 0,
                      'toe_y': 0 if side == 'L' else 1, 'toe_z': 0}
                     for i in range(6) for side in ('L', 'R')]
        self.summary = {'outcome': 'completed', 'processNaturalExit': True, 'processExitCode': 0,
                        'quitAcknowledged': True, 'stepsRequested': 6, 'stepsCompleted': 6}
        self.save()

    def tearDown(self):
        self.temp.cleanup()

    def save(self):
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        for name, rows in [('states.csv', self.states), ('feet_world.csv', self.feet)]:
            with (self.root / 'game' / name).open('w', newline='') as f:
                writer = csv.DictWriter(f, fieldnames=rows[0].keys())
                writer.writeheader()
                writer.writerows(rows)

    def test_stationary_is_not_claimed_pass(self):
        result = inspect(self.root)
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(result['segments'][0]['assessment'], 'review_required')
        self.assertEqual(result['segments'][0]['max_horizontal_speed'], 0)

    def test_horizontal_motion_is_candidate(self):
        for row in self.feet:
            if row['side'] == 'L':
                row['toe_x'] = row['frame'] * .1
        self.save()
        result = inspect(self.root)
        self.assertEqual(result['segments'][0]['assessment'], 'possible_slide')
        self.assertAlmostEqual(result['segments'][0]['max_horizontal_speed'], 3.0)

    def test_vertical_swing_is_not_called_slide(self):
        for row in self.feet:
            row['toe_y'] = row['frame'] * .2
            row['toe_x'] = row['frame'] * .1
        self.save()
        self.assertEqual(inspect(self.root)['status'], 'insufficient_evidence')

    def test_missing_rows_rejected(self):
        self.feet.pop()
        self.save()
        self.assertEqual(inspect(self.root)['status'], 'inconclusive')

    def test_nonfinite_and_time_mismatch_rejected(self):
        self.feet[1]['toe_x'] = 'nan'
        self.save()
        self.assertEqual(inspect(self.root)['status'], 'inconclusive')
        self.feet[1]['toe_x'] = 0
        self.feet[1]['elapsed'] = 42
        self.save()
        self.assertEqual(inspect(self.root)['status'], 'inconclusive')

    def test_incomplete_or_unacknowledged_run_rejected(self):
        self.summary['quitAcknowledged'] = False
        self.save()
        self.assertEqual(inspect(self.root)['status'], 'inconclusive')

    def test_invalid_threshold_rejected(self):
        self.assertEqual(inspect(self.root, candidate_speed=float('nan'))['status'], 'inconclusive')


if __name__ == '__main__':
    unittest.main()
