import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path


@unittest.skipUnless(os.environ.get("SENZAN_CONTRACT_TEST_EXE"), "set SENZAN_CONTRACT_TEST_EXE to the compiled contract test")
class ContractValidatorTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.exe = os.environ["SENZAN_CONTRACT_TEST_EXE"]

    def run_validator(self, directory):
        return subprocess.run([self.exe, str(directory)], capture_output=True, text=True, timeout=10)

    def test_shipped_samples(self):
        samples = Path(__file__).parent / "samples"
        result = self.run_validator(samples)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        count = len(list(samples.glob("*.json")))
        self.assertGreater(count, 0)
        self.assertIn(f"{count} passed, 0 failed", result.stdout)

    def test_empty_and_missing_directory_fail(self):
        for directory in (self.root, self.root / "missing"):
            with self.subTest(directory=directory):
                result = self.run_validator(directory)
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)

    def test_error_reports_first_invalid_field_and_reason(self):
        message = {"protocolVersion": 1, "type": "response", "id": "x", "ok": False, "error": {}}
        (self.root / "invalid.json").write_text(json.dumps(message), encoding="utf-8")
        result = self.run_validator(self.root)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("field 'error.code' - required when ok=false", result.stdout)

    def test_wrong_json_types_fail_without_exception(self):
        cases = [
            [],
            {"protocolVersion": 1, "type": 5},
            {"protocolVersion": 1, "type": "request", "id": "x", "command": 5},
            {"protocolVersion": 1, "type": "response", "id": "x", "ok": False, "error": 5},
            {"protocolVersion": 1, "type": "response", "id": "x", "ok": False, "error": {"code": 5, "message": "x"}},
            {"protocolVersion": 1, "type": "event", "event": 5},
        ]
        for index, value in enumerate(cases):
            (self.root / f"{index}.json").write_text(json.dumps(value), encoding="utf-8")
        result = self.run_validator(self.root)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("0 passed, 6 failed", result.stdout)


if __name__ == "__main__":
    unittest.main()
