"""dispatcher_state.json の軽量Viewer。起動中Agentの一覧表示専用。

Dispatcherの状態ファイルとPID生存状況を読み取って表示するだけで、
状態の書き換え・プロセスの起動/停止は一切行わない(読み取り専用)。
stateは一定間隔で再読込し、JSONが壊れても直前の表示を保持して
エラー行を出し続ける。

使い方:
    py -3 dispatcher_viewer.py --once              # 1回だけ表示して終了
    py -3 dispatcher_viewer.py                     # 5秒間隔で自動更新
    py -3 dispatcher_viewer.py --filter review     # 要確認のみ
    py -3 dispatcher_viewer.py --interval 30

フィルタ(実行中キーで切替可能): running / completed / stopped / review / all
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent

# 表示する項目はホワイトリストで明示する。entryに未来のフィールドが
# 増えても(プロンプト本文や認証情報等)誤って表示されないようにするため。
ROW_FIELDS = (
    "task_id", "file", "line", "worktree",
    "pid", "status", "launched_at", "detected_at",
    "manifest", "attempts", "last_checked",
)

# 状態→フィルタ分類。specの4分類+その他。
CAT_RUNNING = "running"      # LAUNCHED / WORKING (HANDOFF_PENDING含む)
CAT_COMPLETED = "completed"  # COMPLETED
CAT_STOPPED = "stopped"      # DEAD_PID / STALE / RETRY_PENDING / REJECTED
CAT_REVIEW = "review"        # HUMAN_REVIEW
CAT_OTHER = "other"          # VALIDATED / DISCOVERED 等の起動前状態

CATEGORY_ORDER = (CAT_RUNNING, CAT_REVIEW, CAT_COMPLETED, CAT_STOPPED, CAT_OTHER)

STATUS_CATEGORY = {
    "LAUNCHED": CAT_RUNNING,
    "WORKING": CAT_RUNNING,
    "HANDOFF_PENDING": CAT_RUNNING,
    "COMPLETED": CAT_COMPLETED,
    "DEAD_PID": CAT_STOPPED,
    "STALE": CAT_STOPPED,
    "RETRY_PENDING": CAT_STOPPED,
    "REJECTED": CAT_STOPPED,
    "HUMAN_REVIEW": CAT_REVIEW,
}

# 画面での見落とし防止用の目印。PID消滅と要確認は一覧で即分かるようにする。
STATUS_MARK = {
    "DEAD_PID": "!!",
    "HUMAN_REVIEW": "★",
}

FILTER_KEYS = {
    "r": CAT_RUNNING, "c": CAT_COMPLETED, "s": CAT_STOPPED,
    "h": CAT_REVIEW, "a": "all",
}


def classify_status(status):
    return STATUS_CATEGORY.get(status, CAT_OTHER)


def find_default_state_path(start=None):
    """script位置から上へ辿り、dispatcher_state.json を探す。

    本体repoでもworktreeでも同じ相対配置になっている前提。見つからない場合はNone。
    """
    p = (start or HERE).resolve()
    for cand in [p] + list(p.parents):
        path = cand / ".ai-project" / "dispatcher" / "dispatcher_state.json"
        if path.is_file():
            return path
    return None


def load_state_snapshot(path):
    """state fileを1回読む。(data or None, error_message or None) を返す。

    ファイル欠損・JSON破損・権限エラーいずれも例外にせよではなく
    エラーメッセージに変換する。呼び出し側は直前の表示を保持できる。
    """
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except FileNotFoundError:
        return None, "STATE_FILE_MISSING(%s)" % path
    except json.JSONDecodeError as exc:
        return None, "STATE_JSON_BROKEN(%s)" % exc
    except OSError as exc:
        return None, "STATE_READ_ERROR(%s)" % exc
    if not isinstance(data, dict):
        return None, "STATE_UNEXPECTED_FORMAT(top=%s)" % type(data).__name__
    return data, None


_proc_cache = {}


def query_process(pid):
    """tasklistでPIDの生存とイメージ名を調べる。戻り値: (alive|None, name)"""
    key = "%s@%d" % (pid, int(time.time() // 5))
    if key in _proc_cache:
        return _proc_cache[key]
    alive, name = _query_process_uncached(pid)
    _proc_cache[key] = (alive, name)
    return alive, name


def _query_process_uncached(pid):
    if not pid:
        return False, ""
    try:
        out = subprocess.run(
            ["tasklist", "/FI", "PID eq %s" % int(pid), "/FO", "CSV", "/NH"],
            capture_output=True, text=True, timeout=10,
        )
    except (OSError, ValueError, subprocess.SubprocessError):
        return None, "?"
    for line in (out.stdout or "").splitlines():
        # 一致なし時は "INFO: ... タスクは実行されていません" が返る
        m = re.match(r'"([^"]+)","(\d+)"', line.strip())
        if m and int(m.group(2)) == int(pid):
            return True, m.group(1)
    return False, ""


_branch_cache = {}


def resolve_branch(worktree, supervisor_worktrees):
    """worktreeパスに対応するbranch名。supervisor欄→git の順で探す。"""
    if not worktree:
        return "-"
    norm = os.path.normcase(os.path.normpath(str(worktree)))
    for info in (supervisor_worktrees or {}).values():
        if not isinstance(info, dict):
            continue
        p = info.get("path")
        if not p:
            continue
        if os.path.normcase(os.path.normpath(str(p))) == norm:
            branch = ((info.get("snapshot") or {}).get("branch")) if \
                isinstance(info.get("snapshot"), dict) else None
            return branch or "-"
    if norm in _branch_cache:
        return _branch_cache[norm]
    git = shutil.which("git")
    branch = "-"
    if git and Path(worktree).is_dir():
        try:
            out = subprocess.run(
                [git, "-C", str(worktree), "branch", "--show-current"],
                capture_output=True, text=True, timeout=10,
            )
            if out.returncode == 0 and (out.stdout or "").strip():
                branch = out.stdout.strip()
        except (OSError, subprocess.SubprocessError):
            pass
    _branch_cache[norm] = branch
    return branch


def parse_iso(ts):
    try:
        dt = datetime.fromisoformat(ts)
    except (TypeError, ValueError):
        return None
    if dt.tzinfo is None:
        dt = dt.replace(tzinfo=timezone.utc)
    return dt


def format_elapsed(started, ended):
    if started is None:
        return "?"
    secs = max((ended - started).total_seconds(), 0)
    mins, s = divmod(int(secs), 60)
    h, m = divmod(mins, 60)
    if h:
        return "%dh%02dm" % (h, m)
    return "%dm%02ds" % (m, s)


def end_reason(entry):
    """直近の終了理由。reasons末尾を優先し、無ければ状態から補う。

    実行中は終了していないため常に空。launch後もreasonsには起動前の
    検証理由(WORKTREE_BUSY等)が残り続けるので、実行中表示に流すと誤解される。
    """
    status = entry.get("status")
    if status in ("LAUNCHED", "WORKING", "HANDOFF_PENDING"):
        return ""
    reasons = entry.get("reasons")
    if isinstance(reasons, list) and reasons:
        return str(reasons[-1])
    if status == "DEAD_PID":
        return "PID消滅(report未回収)"
    if status == "HUMAN_REVIEW":
        return "要確認(理由記録なし)"
    if status == "COMPLETED":
        return "report.local.md回収済み"
    if status == "STALE":
        return "タスクファイル削除"
    return ""


def build_rows(state, now=None, proc_fn=query_process, branch_fn=resolve_branch):
    """state JSONから表示行(whitelist項目のみ)を作る。壊れたentryは飛ばさず
    可能な範囲で表示する(クラッシュさせない)。"""
    now = now or datetime.now(timezone.utc)
    supervisor_wt = state.get("supervisor", {}).get("worktrees") \
        if isinstance(state.get("supervisor"), dict) else {}
    rows = []
    entries = state.get("entries")
    if not isinstance(entries, dict):
        return rows
    for rel, entry in entries.items():
        if not isinstance(entry, dict):
            continue
        row = {k: entry.get(k) for k in ROW_FIELDS}
        row["file"] = rel
        row["category"] = classify_status(row["status"])
        pid = row["pid"]
        alive, pname = (False, "") if not pid else proc_fn(pid)
        row["proc_alive"] = alive
        row["proc_name"] = pname
        row["branch"] = branch_fn(row["worktree"], supervisor_wt)
        launched = parse_iso(row["launched_at"])
        row["_launched_dt"] = launched
        detected = parse_iso(row["detected_at"])
        elapsed_end = detected if (detected and row["category"] != CAT_RUNNING) else now
        row["elapsed"] = format_elapsed(launched, elapsed_end)
        row["end_reason"] = end_reason(entry)
        rows.append(row)

    def sort_key(r):
        rank = CATEGORY_ORDER.index(r["category"])
        return (rank, str(r.get("file") or ""))
    rows.sort(key=sort_key)
    return rows


def apply_filter(rows, category):
    if category in (None, "all"):
        return list(rows)
    return [r for r in rows if r["category"] == category]


def count_categories(rows):
    counts = {c: 0 for c in CATEGORY_ORDER}
    for r in rows:
        counts[r["category"]] += 1
    return counts


def _fit(text, width):
    text = str(text if text is not None else "-")
    return text if len(text) <= width else text[: width - 1] + "~"


def render(rows, banner=None, refreshed_at=None, filt="all", verbose=False):
    counts = count_categories(rows)
    shown = apply_filter(rows, filt)
    lines = []
    stamp = (refreshed_at or datetime.now(timezone.utc)).astimezone() \
        .strftime("%Y-%m-%d %H:%M:%S")
    lines.append("== Dispatcher Agent Viewer  %s  filter=%s ==" % (stamp, filt))
    lines.append("起動中:%d  完了:%d  停止:%d  要確認:%d  その他:%d"
                 % (counts[CAT_RUNNING], counts[CAT_COMPLETED],
                    counts[CAT_STOPPED], counts[CAT_REVIEW], counts[CAT_OTHER]))
    lines.append("keys: r=起動中 c=完了 s=停止 h=要確認 a=全件 q=終了")
    if banner:
        lines.append("[ERROR] %s  ← 直前の表示を保持中" % banner)
    header = ("%-14s %-7s %-11s %-6s %-18s %-11s %-7s %-9s %-30s %s"
              % ("STATUS", "LINE", "BRANCH", "PID", "PROCESS", "LAUNCHED",
                 "ELAPSED", "WORKTREE", "TASK FILE", "TASK ID"))
    lines.append(header)
    if not shown:
        lines.append("(該当なし)")
    for r in shown:
        mark = STATUS_MARK.get(r["status"], "")
        # 目印付きでも列幅を崩さないよう、status本体は固定幅にして末尾へ付ける
        status_cell = ("%s%s" % (_fit(r["status"], 12), mark)).ljust(14)
        if r["pid"]:
            if r["proc_alive"] is True:
                proc = "alive:%s" % r["proc_name"]
            elif r["proc_alive"] is False:
                proc = "dead"
            else:
                proc = "unknown"
        else:
            proc = "-"
        wt_name = Path(str(r["worktree"] or "-")).name or "-"
        line = ("%s %-7s %-11s %-6s %-18s %-11s %-7s %-9s %-30s %s"
                % (status_cell,
                   _fit(r["line"] or "-", 7),
                   _fit(r["branch"], 11),
                   _fit(r["pid"] or "-", 6),
                   _fit(proc, 18),
                   _fit(r["_launched_dt"].astimezone().strftime("%m-%d %H:%M")
                        if r["_launched_dt"] else "-", 11),
                   _fit(r["elapsed"], 7),
                   _fit(wt_name, 9),
                   _fit(r["file"], 30),
                   _fit(r["task_id"] or "-", 24)))
        lines.append(line.rstrip())
        detail_bits = []
        if verbose:
            detail_bits.append("worktree=%s" % (r["worktree"] or "-"))
            if r["manifest"]:
                detail_bits.append("manifest=%s" % r["manifest"])
            if r["attempts"] is not None:
                detail_bits.append("attempts=%s" % r["attempts"])
        if r["end_reason"]:
            detail_bits.insert(0, "end=%s" % r["end_reason"])
        if r["category"] == CAT_RUNNING and r["proc_alive"] is None:
            detail_bits.append("process照会失敗")
        if detail_bits:
            lines.append("    > %s" % "  ".join(detail_bits))
    return "\n".join(lines)


def read_key_timeout(timeout_sec):
    """timeout秒だけキー入力を待ち、押されていればその文字を返す。

    Windows(msvcrt)以外では単純にsleepする。コンソールがない場合も無視する。
    """
    try:
        import msvcrt
    except ImportError:
        time.sleep(timeout_sec)
        return None
    deadline = time.time() + max(timeout_sec, 0.1)
    while time.time() < deadline:
        if msvcrt.kbhit():
            ch = msvcrt.getwch()
            return ch if ch.isprintable() else None
        time.sleep(0.05)
    return None


def enable_vt():
    """Windows conhostでANSIエスケープを有効化する定番の手。失敗しても無害。"""
    if os.name == "nt":
        os.system("")


CLEAR_SEQ = "\x1b[2J\x1b[H"


def write_frame(text, clear=True):
    if clear:
        sys.stdout.write(CLEAR_SEQ + text + "\n")
    else:
        rule = "-" * 78
        sys.stdout.write("\n%s\n%s\n" % (rule, text))
    sys.stdout.flush()


def run(args):
    state_path = args.state or find_default_state_path()
    if state_path is None:
        print("[ERROR] dispatcher_state.json が見つかりません "
              "(--state で明示指定してください)")
        return 1
    clear = not args.no_clear and sys.stdout.isatty()
    if clear:
        enable_vt()
    last_rows = []
    banner = None
    filt = args.filter
    while True:
        snap, err = load_state_snapshot(state_path)
        if err is not None:
            # 読み込み失敗時も前回のrowsを捨てない。Dispatcher側の書き込み
            # 中断(tmp置換前)で一瞬空になるケースを潰すのが目的。
            banner = err
        else:
            last_rows = build_rows(snap)
            banner = None
        frame = render(last_rows, banner=banner, filt=filt, verbose=args.verbose)
        write_frame(frame, clear=clear)
        if args.once:
            return 0
        key = read_key_timeout(args.interval)
        if key == "q":
            return 0
        if key and key.lower() in FILTER_KEYS:
            filt = FILTER_KEYS[key.lower()]


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--state", help="dispatcher_state.json のパス(既定: 上位dirを検索)")
    parser.add_argument("--interval", type=float, default=5.0,
                        help="再読込間隔 秒 (default: 5)")
    parser.add_argument("--filter", default="all",
                        choices=["running", "completed", "stopped", "review", "all"],
                        help="表示する分類")
    parser.add_argument("--once", action="store_true", help="1回表示して終了")
    parser.add_argument("--no-clear", action="store_true",
                        help="画面クリアせず追記で表示する")
    parser.add_argument("--verbose", action="store_true",
                        help="worktreeフルパス等の詳細行を追加")
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    try:
        return run(args)
    except KeyboardInterrupt:
        # Viewerを閉じてもDispatcher/Agentには一切触れない
        return 0


if __name__ == "__main__":
    sys.exit(main())
