import json
import subprocess
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parent
RUNNER = ROOT / 'RunFixedStepQa.ps1'
SEQUENCE = ROOT / 'FixedStepExample.json'


class CaptureCadenceValidationTest(unittest.TestCase):
    def run_validation(self, *options):
        return subprocess.run(
            ['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass',
             '-File', str(RUNNER), '-SequencePath', str(SEQUENCE),
             '-OutputRoot', str(ROOT), '-ValidateOnly', *options],
            capture_output=True, text=True, encoding='utf-8', errors='replace',
            timeout=30, check=False)

    def test_default_captures_every_step(self):
        result = self.run_validation('-Capture')
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report['captureExpectedCount'], report['steps'])
        self.assertFalse(report['gameLaunched'])

    def test_important_window_is_not_skipped(self):
        result = self.run_validation('-Capture', '-CaptureEveryNSteps', '6',
                                     '-ImportantRangesJson', '[{"begin":1,"end":2}]')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)['captureExpectedCount'], 3)

    def test_invalid_and_unsafe_options_are_rejected(self):
        for options in (
            ('-Capture', '-CaptureEveryNSteps', '0'),
            ('-CaptureEveryNSteps', '2'),
            ('-Capture', '-CaptureEveryNSteps', '2', '-CollisionReview'),
            ('-Capture', '-ImportantRangesJson', '[{"begin":2,"end":1}]'),
            ('-Capture', '-ImportantRangesJson', '[{"begin":0,"end":4}]'),
        ):
            with self.subTest(options=options):
                self.assertNotEqual(self.run_validation(*options).returncode, 0)


if __name__ == '__main__':
    unittest.main()
