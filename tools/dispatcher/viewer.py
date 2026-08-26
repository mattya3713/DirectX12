"""dispatcher_state.json を読み取り、Agent起動状況を一覧表示する軽量Viewer。

Dispatcherやゲーム本体には一切書き込まない。PIDの生死確認のみ行う。

使い方:
    py -3 viewer.py                        # 全エントリ表示
    py -3 viewer.py --filter live          # 起動中 (LAUNCHED/WORKING)
    py -3 viewer.py --filter done          # 完了扱い (COMPLETED/REJECTED完了系)
    py -3 viewer.py --filter stopped       # 停止 (DEAD_PID)
    py -3 viewer.py --filter review        # 要確認 (HUMAN_REVIEW)
    py -3 viewer.py --filter active        # live + review + DEAD_PID まとめて
    py -3 viewer.py --watch [--interval N] # N秒ごとに自動更新 (デフォルト 10)
"""

import argparse
import json
import os
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_STATE = HERE / "dispatcher_state.json"

# 状態定数 (dispatcher.py と合わせる)
LIVE_STATUSES   = {"LAUNCHED", "WORKING"}
DEAD_STATUSES   = {"DEAD_PID"}
REVIEW_STATUSES = {"HUMAN_REVIEW"}
DONE_STATUSES   = {"COMPLETED", "REJECTED"}

# ターミナルカラー (ANSI。非対応環境ではno-opになる)
_use_color = sys.stdout.isatty() or os.environ.get("FORCE_COLOR")

def _c(code, text):
    if not _use_color:
        return text
    return f"\033[{code}m{text}\033[0m"

def green(t):  return _c("32", t)
def yellow(t): return _c("33", t)
def red(t):    return _c("31", t)
def cyan(t):   return _c("36", t)
def bold(t):   return _c("1",  t)
def dim(t):    return _c("2",  t)


def load_state(path):
    """JSONを読む。破損時は None を返す。"""
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        if not isinstance(data, dict) or "entries" not in data:
            return None
        return data
    except (json.JSONDecodeError, OSError):
        return None


def pid_alive(pid):
    """PIDが生存しているか確認する。確認できない場合はFalse。"""
    if pid is None:
        return False
    try:
        # kill(pid, 0) はWindowsでは使えないため、OpenProcess相当の方法を使う
        import ctypes
        PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
        handle = ctypes.windll.kernel32.OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION, False, pid
        )
        if not handle:
            return False
        exit_code = ctypes.c_ulong(0)
        ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(exit_code))
        ctypes.windll.kernel32.CloseHandle(handle)
        # STILL_ACTIVE == 259
        return exit_code.value == 259
    except Exception:
        return False


def elapsed(ts_str):
    """ISO8601文字列から現在までの経過時間を人間が読みやすい形式で返す。"""
    if not ts_str:
        return ""
    try:
        dt = datetime.fromisoformat(ts_str)
        if dt.tzinfo is None:
            dt = dt.replace(tzinfo=timezone.utc)
        secs = max(0, (datetime.now(timezone.utc) - dt).total_seconds())
        if secs < 60:
            return f"{int(secs)}s"
        if secs < 3600:
            return f"{int(secs // 60)}m"
        if secs < 86400:
            return f"{int(secs // 3600)}h{int((secs % 3600) // 60)}m"
        return f"{int(secs // 86400)}d{int((secs % 86400) // 3600)}h"
    except (ValueError, TypeError):
        return ""


def status_label(entry):
    """状態に応じた色付きラベルを返す。PIDが記録されている場合は生死を反映する。"""
    st = entry.get("status", "?")
    pid = entry.get("pid")

    if st in LIVE_STATUSES:
        if pid is not None:
            alive = pid_alive(pid)
            marker = green("●LIVE") if alive else red("◆DEAD_PID(実態不一致)")
        else:
            marker = green("●" + st)
        return marker
    if st == "DEAD_PID":
        return red("✕DEAD_PID")
    if st == "HUMAN_REVIEW":
        return yellow("⚠ HUMAN_REVIEW")
    if st == "COMPLETED":
        return cyan("✓COMPLETED")
    if st == "VALIDATED":
        return dim("○VALIDATED")
    if st == "REJECTED":
        # 完了系と単純却下を区別する
        reasons = " ".join(entry.get("reasons", []))
        if any(k in reasons for k in ("COMPLETED", "DONE", "ARCHIVED")):
            return dim("✓DONE")
        return dim("—REJECTED")
    return dim(st)


def filter_entries(entries, filt):
    """フィルタ文字列に応じてエントリを絞り込む。"""
    if filt is None or filt == "all":
        return entries

    result = {}
    for k, e in entries.items():
        st = e.get("status", "")
        if filt == "live" and st in LIVE_STATUSES:
            result[k] = e
        elif filt == "stopped" and st in DEAD_STATUSES:
            result[k] = e
        elif filt == "review" and st in REVIEW_STATUSES:
            result[k] = e
        elif filt == "done" and st in DONE_STATUSES:
            result[k] = e
        elif filt == "active" and st in (LIVE_STATUSES | DEAD_STATUSES | REVIEW_STATUSES):
            result[k] = e
    return result


def render(entries, state_path, prev_error=None):
    """エントリを整形して文字列で返す。"""
    lines = []

    now_str = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    lines.append(bold(f"=== Dispatcher Agent Viewer  [{now_str}] ==="))
    lines.append(dim(f"Source: {state_path}"))

    if prev_error:
        lines.append(red(f"[!] 前回の読み込みエラー: {prev_error} — 最後の表示を継続中"))

    if not entries:
        lines.append(dim("  (エントリなし)"))
        return "\n".join(lines)

    lines.append("")

    # PIDを持つアクティブなものを上に、あとはファイル名順
    def sort_key(item):
        e = item[1]
        st = e.get("status", "")
        order = 0 if st in LIVE_STATUSES else (1 if st in (DEAD_STATUSES | REVIEW_STATUSES) else 2)
        return (order, item[0])

    for fname, e in sorted(entries.items(), key=sort_key):
        label = status_label(e)
        task_id = e.get("task_id") or dim("(implicit)")
        line_name = e.get("line") or dim("?")
        worktree = e.get("worktree") or dim("—")
        pid = e.get("pid")
        launched_at = e.get("launched_at", "")
        detected_at = e.get("detected_at", "")

        pid_str = str(pid) if pid else dim("—")
        alive_str = ""
        if pid:
            alive_str = green(" [alive]") if pid_alive(pid) else red(" [dead]")

        elapsed_str = ""
        if launched_at:
            elapsed_str = f"  経過: {elapsed(launched_at)}"
        elif detected_at:
            elapsed_str = f"  停止検知: {elapsed(detected_at)}前"

        lines.append(f"  {label}")
        lines.append(f"    File    : {fname}")
        lines.append(f"    TaskID  : {task_id}")
        lines.append(f"    Line    : {line_name}  Worktree: {worktree}")
        lines.append(f"    PID     : {pid_str}{alive_str}{elapsed_str}")

        reasons = e.get("reasons", [])
        if reasons:
            for r in reasons:
                lines.append(f"    Reason  : {dim(r)}")

        warnings = e.get("warnings", [])
        if warnings:
            lines.append(f"    Warnings: {yellow(', '.join(warnings))}")

        last_checked = e.get("last_checked", "")
        if last_checked:
            lines.append(f"    Checked : {dim(last_checked[:19].replace('T', ' '))}")

        lines.append("")

    total = len(entries)
    live_count = sum(1 for e in entries.values() if e.get("status") in LIVE_STATUSES)
    dead_count  = sum(1 for e in entries.values() if e.get("status") in DEAD_STATUSES)
    review_count = sum(1 for e in entries.values() if e.get("status") in REVIEW_STATUSES)
    lines.append(dim(f"Total: {total}  Live: {live_count}  Dead: {dead_count}  Review: {review_count}"))

    return "\n".join(lines)


def run_once(state_path, filt, prev_state, prev_error):
    """状態ファイルを読み、描画結果と(state, error)を返す。"""
    data = load_state(state_path)
    if data is None:
        error_msg = f"読み込み失敗: {state_path}"
        # 前回の状態を保持して表示する
        if prev_state is not None:
            entries = filter_entries(prev_state.get("entries", {}), filt)
            out = render(entries, state_path, prev_error=error_msg)
        else:
            out = red(error_msg)
        return out, prev_state, error_msg

    entries = filter_entries(data.get("entries", {}), filt)
    out = render(entries, state_path, prev_error=prev_error)
    return out, data, None


def clear_screen():
    os.system("cls" if os.name == "nt" else "clear")


def main():
    parser = argparse.ArgumentParser(description="Dispatcher Agent Viewer")
    parser.add_argument(
        "--state",
        default=str(DEFAULT_STATE),
        help="dispatcher_state.json のパス (デフォルト: dispatcher/dispatcher_state.json)",
    )
    parser.add_argument(
        "--filter",
        choices=["all", "live", "stopped", "review", "done", "active"],
        default="all",
        help="表示するエントリを絞り込む (デフォルト: all)",
    )
    parser.add_argument(
        "--watch",
        action="store_true",
        help="一定間隔で自動更新する",
    )
    parser.add_argument(
        "--interval",
        type=int,
        default=10,
        help="--watch 時の更新間隔(秒、デフォルト: 10)",
    )
    args = parser.parse_args()

    state_path = Path(args.state)
    filt = args.filter if args.filter != "all" else None

    if args.watch:
        prev_state = None
        prev_error = None
        try:
            while True:
                output, prev_state, prev_error = run_once(state_path, filt, prev_state, prev_error)
                clear_screen()
                print(output)
                print(dim(f"\n[自動更新中: {args.interval}秒ごと。Ctrl+C で終了]"))
                time.sleep(args.interval)
        except KeyboardInterrupt:
            print("\n終了しました。Dispatcher/Agentは停止していません。")
    else:
        output, _, _ = run_once(state_path, filt, None, None)
        print(output)


if __name__ == "__main__":
    main()
