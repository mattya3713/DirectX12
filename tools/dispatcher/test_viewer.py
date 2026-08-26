"""viewer.py の単体テスト。固定fixtureで表示・状態分類・異常系を検証する。

実行: py -3 test_viewer.py
"""

import json
import tempfile
import unittest
from pathlib import Path

import viewer


def make_state(entries):
    return {"entries": entries}


class TestLoadState(unittest.TestCase):
    def test_valid_json(self):
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json",
                                         delete=False, encoding="utf-8") as f:
            json.dump({"entries": {"a.md": {"status": "VALIDATED"}}}, f)
            name = f.name
        data = viewer.load_state(Path(name))
        self.assertIsNotNone(data)
        self.assertIn("a.md", data["entries"])

    def test_broken_json_returns_none(self):
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json",
                                         delete=False, encoding="utf-8") as f:
            f.write("{broken json")
            name = f.name
        result = viewer.load_state(Path(name))
        self.assertIsNone(result)

    def test_missing_file_returns_none(self):
        result = viewer.load_state(Path("/nonexistent/path/state.json"))
        self.assertIsNone(result)

    def test_missing_entries_key_returns_none(self):
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json",
                                         delete=False, encoding="utf-8") as f:
            json.dump({"other_key": {}}, f)
            name = f.name
        result = viewer.load_state(Path(name))
        self.assertIsNone(result)


class TestFilterEntries(unittest.TestCase):
    def _entries(self):
        return {
            "live.md":    {"status": "WORKING"},
            "launched.md":{"status": "LAUNCHED"},
            "dead.md":    {"status": "DEAD_PID"},
            "review.md":  {"status": "HUMAN_REVIEW"},
            "done.md":    {"status": "COMPLETED"},
            "rejected.md":{"status": "REJECTED"},
            "valid.md":   {"status": "VALIDATED"},
        }

    def test_filter_none_returns_all(self):
        e = self._entries()
        result = viewer.filter_entries(e, None)
        self.assertEqual(set(result.keys()), set(e.keys()))

    def test_filter_all_returns_all(self):
        e = self._entries()
        result = viewer.filter_entries(e, "all")
        self.assertEqual(set(result.keys()), set(e.keys()))

    def test_filter_live(self):
        result = viewer.filter_entries(self._entries(), "live")
        self.assertEqual(set(result.keys()), {"live.md", "launched.md"})

    def test_filter_stopped(self):
        result = viewer.filter_entries(self._entries(), "stopped")
        self.assertEqual(set(result.keys()), {"dead.md"})

    def test_filter_review(self):
        result = viewer.filter_entries(self._entries(), "review")
        self.assertEqual(set(result.keys()), {"review.md"})

    def test_filter_done(self):
        result = viewer.filter_entries(self._entries(), "done")
        self.assertEqual(set(result.keys()), {"done.md", "rejected.md"})

    def test_filter_active(self):
        result = viewer.filter_entries(self._entries(), "active")
        self.assertIn("live.md", result)
        self.assertIn("launched.md", result)
        self.assertIn("dead.md", result)
        self.assertIn("review.md", result)
        self.assertNotIn("done.md", result)
        self.assertNotIn("rejected.md", result)
        self.assertNotIn("valid.md", result)


class TestElapsed(unittest.TestCase):
    def test_seconds(self):
        from datetime import datetime, timezone, timedelta
        ts = (datetime.now(timezone.utc) - timedelta(seconds=45)).isoformat()
        result = viewer.elapsed(ts)
        self.assertTrue(result.endswith("s"), result)

    def test_minutes(self):
        from datetime import datetime, timezone, timedelta
        ts = (datetime.now(timezone.utc) - timedelta(minutes=5)).isoformat()
        result = viewer.elapsed(ts)
        self.assertTrue(result.endswith("m"), result)

    def test_hours(self):
        from datetime import datetime, timezone, timedelta
        ts = (datetime.now(timezone.utc) - timedelta(hours=3, minutes=20)).isoformat()
        result = viewer.elapsed(ts)
        self.assertIn("h", result)

    def test_invalid_returns_empty(self):
        self.assertEqual(viewer.elapsed("not-a-date"), "")

    def test_none_returns_empty(self):
        self.assertEqual(viewer.elapsed(None), "")


class TestStatusLabel(unittest.TestCase):
    def _label_plain(self, entry):
        """ANSIエスケープを除いたlabel文字列。"""
        import re
        return re.sub(r"\033\[[0-9;]*m", "", viewer.status_label(entry))

    def test_working(self):
        label = self._label_plain({"status": "WORKING", "pid": None})
        self.assertIn("WORKING", label)

    def test_dead_pid(self):
        label = self._label_plain({"status": "DEAD_PID"})
        self.assertIn("DEAD", label)

    def test_human_review(self):
        label = self._label_plain({"status": "HUMAN_REVIEW"})
        self.assertIn("HUMAN_REVIEW", label)

    def test_completed(self):
        label = self._label_plain({"status": "COMPLETED"})
        self.assertIn("COMPLETED", label)

    def test_rejected_done(self):
        label = self._label_plain({"status": "REJECTED",
                                    "reasons": ["STATUS_NOT_APPROVED(COMPLETED(x))"]})
        self.assertIn("DONE", label)

    def test_rejected_plain(self):
        label = self._label_plain({"status": "REJECTED", "reasons": ["LINE_UNRESOLVED"]})
        self.assertIn("REJECTED", label)


class TestRender(unittest.TestCase):
    def test_renders_without_crash(self):
        entries = {
            "task_a.md": {
                "status": "WORKING",
                "task_id": "task_a",
                "line": "suzaku",
                "worktree": "C:\\wt\\suzaku",
                "pid": None,
                "launched_at": "2026-08-26T10:00:00+00:00",
                "reasons": [],
                "warnings": [],
                "last_checked": "2026-08-26T10:05:00+00:00",
            },
            "task_b.md": {
                "status": "DEAD_PID",
                "task_id": "task_b",
                "line": "genbu",
                "worktree": None,
                "pid": 99999,
                "launched_at": "2026-08-25T00:00:00+00:00",
                "detected_at": "2026-08-25T01:00:00+00:00",
                "reasons": ["HUMAN_GATE"],
                "warnings": ["TASK_ID_IMPLICIT"],
                "last_checked": "2026-08-26T10:05:00+00:00",
            },
        }
        output = viewer.render(entries, Path("/fake/path.json"))
        self.assertIn("task_a.md", output)
        self.assertIn("task_b.md", output)
        self.assertIn("WORKING", output)
        self.assertIn("DEAD", output)

    def test_empty_entries(self):
        output = viewer.render({}, Path("/fake/path.json"))
        self.assertIn("エントリなし", output)

    def test_prev_error_shown(self):
        output = viewer.render({}, Path("/fake/path.json"), prev_error="テストエラー")
        self.assertIn("テストエラー", output)

    def test_summary_counts(self):
        entries = {
            "a.md": {"status": "WORKING",      "pid": None, "reasons": [], "warnings": []},
            "b.md": {"status": "DEAD_PID",      "pid": None, "reasons": [], "warnings": []},
            "c.md": {"status": "HUMAN_REVIEW",  "pid": None, "reasons": [], "warnings": []},
        }
        output = viewer.render(entries, Path("/fake/path.json"))
        self.assertIn("Live: 1", output)
        self.assertIn("Dead: 1", output)
        self.assertIn("Review: 1", output)


class TestRunOnce(unittest.TestCase):
    def test_valid_state_file(self):
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json",
                                         delete=False, encoding="utf-8") as f:
            json.dump({
                "entries": {
                    "x.md": {"status": "VALIDATED", "reasons": [], "warnings": []}
                }
            }, f)
            name = f.name

        output, state, error = viewer.run_once(Path(name), None, None, None)
        self.assertIn("x.md", output)
        self.assertIsNone(error)
        self.assertIsNotNone(state)

    def test_broken_file_keeps_prev_state(self):
        prev = {"entries": {"prev.md": {"status": "WORKING", "reasons": [], "warnings": []}}}
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json",
                                         delete=False, encoding="utf-8") as f:
            f.write("INVALID")
            name = f.name

        output, state, error = viewer.run_once(Path(name), None, prev, None)
        self.assertIsNotNone(error)
        self.assertIn("prev.md", output)   # 前回の内容が表示されている
        self.assertEqual(state, prev)       # stateは前回のまま


if __name__ == "__main__":
    unittest.main(verbosity=2)
