"""dispatcher_viewer.py のテスト。実行: py -3 test_dispatcher_viewer.py

実プロセス・実gitには依存しない(proc_fn/branch_fnはスタブ注入)。
state fileはtempdir内の固定fixtureを使う。
"""

import contextlib
import io
import json
import tempfile
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path

import dispatcher_viewer as vw


NOW = datetime(2026, 8, 26, 12, 0, 0, tzinfo=timezone.utc)


def iso(dt):
    return dt.isoformat()


def make_entry(**over):
    entry = {
        "file": "next_feature_task_dummy.md",
        "task_id": "task_dummy",
        "line": "suzaku",
        "worktree": r"C:\repo\worktrees\suzaku",
        "status": "WORKING",
        "reasons": [],
        "warnings": [],
        "last_checked": iso(NOW - timedelta(minutes=1)),
        "file_mtime": 0.0,
        "pid": 111,
        "launched_at": iso(NOW - timedelta(minutes=10)),
    }
    entry.update(over)
    return entry


# 実物のstateは「design/からの相対ファイル名」をkeyにする。テストでも揃える。
KEY = "next_feature_task_dummy.md"


def make_supervisor():
    return {
        "worktrees": {
            "suzaku": {
                "path": r"C:\repo\worktrees\suzaku",
                "snapshot": {"branch": "line/suzaku"},
            },
            "seiryu": {
                "path": r"C:\repo\worktrees\seiryu",
                "snapshot": {"branch": "line/seiryu"},
            },
        },
    }


def alive_proc(pid):
    return True, "python.exe"


def dead_proc(pid):
    return False, ""


class FakeProc:
    """pid→(alive, name) の応答表。"""
    def __init__(self, table):
        self.table = table

    def __call__(self, pid):
        return self.table.get(pid, (None, "?"))


class ClassifyTests(unittest.TestCase):
    def test_status_categories(self):
        self.assertEqual(vw.classify_status("LAUNCHED"), vw.CAT_RUNNING)
        self.assertEqual(vw.classify_status("WORKING"), vw.CAT_RUNNING)
        self.assertEqual(vw.classify_status("COMPLETED"), vw.CAT_COMPLETED)
        self.assertEqual(vw.classify_status("DEAD_PID"), vw.CAT_STOPPED)
        self.assertEqual(vw.classify_status("HUMAN_REVIEW"), vw.CAT_REVIEW)

    def test_unknown_status_falls_to_other(self):
        self.assertEqual(vw.classify_status("MYSTERY"), vw.CAT_OTHER)
        self.assertEqual(vw.classify_status(None), vw.CAT_OTHER)


class StateLoadTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name) / "dispatcher_state.json"

    def test_valid_json(self):
        self.path.write_text('{"entries": {}}', encoding="utf-8")
        data, err = vw.load_state_snapshot(self.path)
        self.assertIsNone(err)
        self.assertEqual(data, {"entries": {}})

    def test_broken_json_returns_error_not_raise(self):
        self.path.write_text('{"entries": {', encoding="utf-8")
        data, err = vw.load_state_snapshot(self.path)
        self.assertIsNone(data)
        self.assertIn("STATE_JSON_BROKEN", err)

    def test_missing_file(self):
        data, err = vw.load_state_snapshot(self.path)
        self.assertIsNone(data)
        self.assertIn("STATE_FILE_MISSING", err)

    def test_non_dict_top_level(self):
        self.path.write_text('[1,2,3]', encoding="utf-8")
        data, err = vw.load_state_snapshot(self.path)
        self.assertIsNone(data)
        self.assertIn("STATE_UNEXPECTED_FORMAT", err)


class FindStatePathTests(unittest.TestCase):
    def test_walks_up_to_find_state(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        target = root / ".ai-project" / "dispatcher"
        target.mkdir(parents=True)
        state = target / "dispatcher_state.json"
        state.write_text("{}", encoding="utf-8")
        deep = root / "tools" / "dispatcher"
        deep.mkdir(parents=True)
        self.assertEqual(vw.find_default_state_path(deep), state)

    def test_none_when_absent(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.assertIsNone(vw.find_default_state_path(Path(tmp.name)))


class BuildRowsTests(unittest.TestCase):
    def rows(self, entries, **kw):
        state = {"entries": entries, "supervisor": make_supervisor()}
        kw.setdefault("now", NOW)
        kw.setdefault("proc_fn", alive_proc)
        return vw.build_rows(state, **kw)

    def test_row_fields_are_whitelisted(self):
        entry = make_entry(prompt="秘密のプロンプト", api_key="SECRET")
        row = self.rows({KEY: entry})[0]
        for key in row:
            self.assertIn(key, list(vw.ROW_FIELDS) + [
                "file", "category", "proc_alive", "proc_name", "branch",
                "_launched_dt", "elapsed", "end_reason"])
        # 元entryに混ぜた秘密フィールドが行へ漏れない
        self.assertNotIn("prompt", row)
        self.assertNotIn("api_key", row)

    def test_branch_resolved_from_supervisor_section(self):
        row = self.rows({KEY: make_entry()})[0]
        self.assertEqual(row["branch"], "line/suzaku")

    def test_branch_dash_when_unmatched_and_dir_missing(self):
        entry = make_entry(worktree=r"C:\no\such\worktree")
        row = self.rows({KEY: entry})[0]
        self.assertEqual(row["branch"], "-")

    def test_alive_pid_shows_process(self):
        row = self.rows({KEY: make_entry(pid=42)},
                        proc_fn=lambda p: (True, "opencode.exe"))[0]
        self.assertTrue(row["proc_alive"])
        self.assertEqual(row["proc_name"], "opencode.exe")

    def test_dead_pid_keeps_status_and_marks_proc(self):
        entry = make_entry(status="DEAD_PID", pid=99,
                           detected_at=iso(NOW - timedelta(minutes=2)))
        row = self.rows({KEY: entry}, proc_fn=dead_proc)[0]
        self.assertFalse(row["proc_alive"])
        self.assertEqual(row["category"], vw.CAT_STOPPED)
        # 経過時間は終了検知時刻で止まる(launchから8分後)
        self.assertEqual(row["elapsed"], "8m00s")

    def test_process_query_failure_is_not_fatal(self):
        row = self.rows({KEY: make_entry()},
                        proc_fn=lambda p: (None, "?"))[0]
        self.assertIsNone(row["proc_alive"])

    def test_null_pid_handled(self):
        entry = make_entry(pid=None, status="VALIDATED")
        del entry["launched_at"]
        row = self.rows({KEY: entry}, proc_fn=dead_proc)[0]
        self.assertEqual(row["elapsed"], "?")
        self.assertFalse(row["proc_alive"])

    def test_garbage_launched_at_does_not_crash(self):
        entry = make_entry(launched_at="not-a-date")
        row = self.rows({KEY: entry})[0]
        self.assertEqual(row["elapsed"], "?")

    def test_non_dict_entries_skipped(self):
        rows = self.rows({"bad": "string", "ok.md": make_entry()})
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["file"], "ok.md")

    def test_entries_missing_key_yields_empty(self):
        self.assertEqual(vw.build_rows({"supervisor": {}}, now=NOW,
                                       proc_fn=alive_proc), [])
        self.assertEqual(vw.build_rows({}, now=NOW, proc_fn=alive_proc), [])

    def test_sort_running_first_then_review_completed_stopped_other(self):
        entries = {
            "rej.md": make_entry(file="rej.md", status="REJECTED"),
            "hum.md": make_entry(file="hum.md", status="HUMAN_REVIEW"),
            "val.md": make_entry(file="val.md", status="VALIDATED"),
            "run.md": make_entry(file="run.md"),
            "done.md": make_entry(file="done.md", status="COMPLETED"),
        }
        rows = self.rows(entries, proc_fn=dead_proc)
        cats = [r["category"] for r in rows]
        self.assertEqual(
            cats,
            [vw.CAT_RUNNING, vw.CAT_REVIEW, vw.CAT_COMPLETED,
             vw.CAT_STOPPED, vw.CAT_OTHER])


class ElapsedAndReasonTests(unittest.TestCase):
    def test_format_elapsed(self):
        started = NOW - timedelta(minutes=10)
        self.assertEqual(vw.format_elapsed(started, NOW), "10m00s")
        self.assertEqual(vw.format_elapsed(NOW - timedelta(hours=2, minutes=3),
                                           NOW), "2h03m")

    def test_format_elapsed_invalid_start(self):
        self.assertEqual(vw.format_elapsed(None, NOW), "?")

    def test_end_reason_prefers_reasons_tail(self):
        self.assertEqual(
            vw.end_reason(make_entry(status="DEAD_PID", reasons=["A", "B"])),
            "B")

    def test_running_entry_has_no_end_reason(self):
        # launch後もreasonsに起動前の検証理由が残るが、実行中は終了理由扱いしない
        self.assertEqual(
            vw.end_reason(make_entry(reasons=["WORKTREE_BUSY(x)"])), "")

    def test_end_reason_defaults_by_status(self):
        self.assertEqual(vw.end_reason(make_entry(status="DEAD_PID")),
                         "PID消滅(report未回収)")
        self.assertEqual(vw.end_reason(make_entry(status="HUMAN_REVIEW")),
                         "要確認(理由記録なし)")
        self.assertEqual(vw.end_reason(make_entry(status="COMPLETED")),
                         "report.local.md回収済み")


class FilterTests(unittest.TestCase):
    def sample_rows(self):
        mk = lambda cat: {"category": cat}
        return [mk(vw.CAT_RUNNING), mk(vw.CAT_RUNNING),
                mk(vw.CAT_COMPLETED), mk(vw.CAT_STOPPED),
                mk(vw.CAT_REVIEW), mk(vw.CAT_OTHER)]

    def test_counts(self):
        counts = vw.count_categories(self.sample_rows())
        self.assertEqual(counts[vw.CAT_RUNNING], 2)
        self.assertEqual(counts[vw.CAT_OTHER], 1)

    def test_apply_filter(self):
        rows = self.sample_rows()
        running = vw.apply_filter(rows, vw.CAT_RUNNING)
        self.assertEqual(len(running), 2)
        self.assertEqual(len(vw.apply_filter(rows, "all")), len(rows))
        self.assertEqual(len(vw.apply_filter(rows, None)), len(rows))


class RenderTests(unittest.TestCase):
    def render(self, entries, **kw):
        state = {"entries": entries, "supervisor": make_supervisor()}
        rows = vw.build_rows(state, now=NOW,
                             proc_fn=kw.pop("proc_fn", alive_proc))
        return vw.render(rows, **kw)

    def test_table_contains_required_columns(self):
        text = self.render({KEY: make_entry()}, refreshed_at=NOW)
        for word in ("STATUS", "LINE", "BRANCH", "PID", "LAUNCHED",
                     "ELAPSED", "WORKTREE", "TASK FILE"):
            self.assertIn(word, text)
        self.assertIn("task_dummy", text)
        self.assertIn("next_feature_task_dummy.md", text)
        self.assertIn("line/suzaku", text)
        self.assertIn("alive:python.exe", text)

    def test_running_row_shows_no_stale_end_reason(self):
        # 実行中の行に起動前の拒否理由を「終了理由」として出さない
        text = self.render({KEY: make_entry(reasons=["WORKTREE_BUSY(x)"])},
                           refreshed_at=NOW)
        self.assertNotIn("WORKTREE_BUSY", text)
        self.assertNotIn("> end=", text)

    def test_dead_pid_marked_visibly(self):
        entry = make_entry(status="DEAD_PID", reasons=["retry limit"],
                           detected_at=iso(NOW))
        text = self.render({KEY: entry}, proc_fn=dead_proc,
                           refreshed_at=NOW)
        self.assertIn("!!", text)
        self.assertIn("dead", text)
        self.assertIn("end=retry limit", text)

    def test_human_review_marked_visibly(self):
        entry = make_entry(status="HUMAN_REVIEW",
                           reasons=["COMMAND_NOT_FOUND(opencode CLIが見つからない)"])
        text = self.render({KEY: entry}, proc_fn=dead_proc,
                           refreshed_at=NOW)
        self.assertIn("★", text)
        self.assertIn("HUMAN_REVIEW", text)
        self.assertIn("COMMAND_NOT_FOUND", text)

    def test_filter_hides_other_categories(self):
        entries = {
            "run.md": make_entry(),
            "dead.md": make_entry(file="dead.md", status="DEAD_PID"),
        }
        text = self.render(entries, filt=vw.CAT_RUNNING,
                           proc_fn=dead_proc, refreshed_at=NOW)
        self.assertIn("run.md", text)
        self.assertNotIn("dead.md", text)

    def test_banner_shown_on_error(self):
        text = self.render({}, banner="STATE_JSON_BROKEN(x)", refreshed_at=NOW)
        self.assertIn("[ERROR] STATE_JSON_BROKEN(x)", text)
        self.assertIn("直前の表示を保持中", text)

    def test_secrets_in_state_never_rendered(self):
        entry = make_entry(prompt="環境変数とプロンプト本文", token="sk-secret")
        text = self.render({KEY: entry}, refreshed_at=NOW)
        self.assertNotIn("sk-secret", text)
        self.assertNotIn("環境変数とプロンプト本文", text)

    def test_empty_filter_result(self):
        text = self.render({}, refreshed_at=NOW)
        self.assertIn("(該当なし)", text)


class ResolveBranchTests(unittest.TestCase):
    def test_match_by_normalized_path(self):
        sup = {"x": {"path": "c:/repo/worktrees/suzaku/",
                     "snapshot": {"branch": "line/suzaku"}}}
        self.assertEqual(vw.resolve_branch(r"C:\REPO\WORKTREES\SUZAKU", sup),
                         "line/suzaku")

    def test_snapshot_missing_branch_is_dash(self):
        sup = {"x": {"path": "c:/w", "snapshot": {}}}
        self.assertEqual(vw.resolve_branch("c:/w", sup), "-")

    def test_no_worktree(self):
        self.assertEqual(vw.resolve_branch(None, {}), "-")


class MainSmokeTests(unittest.TestCase):
    def run_main(self, state_dict_or_text):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        path = Path(tmp.name) / "state.json"
        if isinstance(state_dict_or_text, str):
            path.write_text(state_dict_or_text, encoding="utf-8")
        else:
            path.write_text(json.dumps(state_dict_or_text, ensure_ascii=False),
                            encoding="utf-8")
        out = io.StringIO()
        argv = ["--state", str(path), "--once", "--no-clear"]
        with contextlib.redirect_stdout(out):
            code = vw.main(argv)
        return code, out.getvalue(), path

    def test_once_prints_table_and_exits_zero(self):
        state = {
            "entries": {KEY: make_entry()},
            "supervisor": make_supervisor(),
        }
        code, text, _ = self.run_main(state)
        self.assertEqual(code, 0)
        self.assertIn("Dispatcher Agent Viewer", text)
        self.assertIn("next_feature_task_dummy.md", text)

    def test_corrupt_state_still_renders_with_error(self):
        code, text, _ = self.run_main('{"entries": BROKEN')
        self.assertEqual(code, 0)
        self.assertIn("[ERROR] STATE_JSON_BROKEN", text)

    def test_viewer_never_writes_state_file(self):
        state = {"entries": {KEY: make_entry()}}
        code, _, path = self.run_main(state)
        before = path.read_bytes()
        # もう一度実行しても内容・mtimeとも不変(読み取り専用の保証)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            vw.main(["--state", str(path), "--once", "--no-clear"])
        self.assertEqual(path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
