import csv
import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from visual_qa import visual_report


class SampledVisualTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.run_dir = Path(temp.name)
        self.game = self.run_dir / 'game'
        self.game.mkdir()
        sequence = json.dumps({'steps': [{'held': 0, 'extraHeld': 0, 'move': [0, 0]}] * 3}).encode()
        digest = hashlib.sha256(sequence).hexdigest()
        (self.run_dir / 'sequence.json').write_bytes(sequence)
        (self.run_dir / 'summary.json').write_text(json.dumps({
            'outcome': 'completed', 'processNaturalExit': True, 'processExitCode': 0,
            'quitAcknowledged': True, 'capture': True, 'stepsRequested': 3, 'stepsCompleted': 3,
            'sequenceSha256': digest, 'captureEveryNSteps': 2, 'captureImportantRanges': [],
            'captureExpectedCount': 2,
        }))
        self.case = {'sequence_sha256': digest, 'checks': [
            {'name': 'numeric at skipped step', 'step': 1, 'source': 'states', 'field': 'x', 'op': 'eq', 'value': 1}
        ]}
        times = [0.1, 0.2, 0.3]
        self.write_csv(self.game / 'states.csv', [
            dict(frame=i, elapsed=t, simulation_dt=.1, clip_time=0, playback_speed=1,
                 x=i, y=0, z=0, yaw=0, hp=100, boss_hp=3000) for i, t in enumerate(times)
        ])
        self.write_csv(self.game / 'fixed_steps.csv', [
            dict(step=i, simulation_seconds=t, held=0, extra_held=0, move_x=0, move_y=0)
            for i, t in enumerate(times)
        ])
        self.write_csv(self.game / 'captures.csv', [
            dict(frame=i, elapsed=times[i], filename=f'{i:04d}.png') for i in (0, 2)
        ])
        self.manifest = self.run_dir / 'capture_manifest.csv'
        self.rows = [dict(step=i, simulation_seconds=t, status='skipped' if i == 1 else 'saved',
                          filename='' if i == 1 else f'{i:04d}.png') for i, t in enumerate(times)]
        self.write_csv(self.manifest, self.rows)
        for i in (0, 2):
            Image.new('RGB', (32, 32), (80, 80, 80)).save(self.game / f'{i:04d}.png')

    @staticmethod
    def write_csv(path, rows):
        with path.open('w', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=rows[0].keys())
            writer.writeheader()
            writer.writerows(rows)

    def test_planned_skip_preserves_frame_ids_and_numeric_rows(self):
        result = visual_report(self.run_dir, self.case)
        self.assertEqual(result['numeric']['status'], 'pass')
        self.assertEqual(result['visual']['status'], 'review_required')
        self.assertEqual(result['visual']['skipped_steps'], 1)
        self.assertEqual([f['step'] for f in result['visual']['frames']], [0, 2])

    def test_missing_requested_image_is_not_a_skip(self):
        (self.game / '0002.png').unlink()
        result = visual_report(self.run_dir, self.case)
        self.assertEqual(result['numeric']['status'], 'inconclusive')
        self.assertEqual(result['visual']['status'], 'inconclusive')

    def test_manifest_cannot_hide_a_requested_frame(self):
        self.rows[2].update(status='skipped', filename='')
        self.write_csv(self.manifest, self.rows)
        self.assertEqual(visual_report(self.run_dir, self.case)['numeric']['status'], 'inconclusive')

    def test_sampled_run_requires_manifest(self):
        self.manifest.unlink()
        self.assertEqual(visual_report(self.run_dir, self.case)['visual']['status'], 'inconclusive')
