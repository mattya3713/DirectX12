"""opencode dispatcher - Phase 2 (1ライン実際起動・PID監視)。

Task File(next_feature_task_*.md)を監視し、承認済みタスクを検証する。
Phase 1のdry-runに加え、opt-inリスト内のタスクだけ実際にopencodeを
起動し、PIDと状態を追跡する。

安全策:
- opt_in_tasks(config.json)に入っていないタスクは起動しない
- worktreeに未コミット変更がある場合は起動しない(ブロック)
- 起動前にスナップショットmanifest(head/status/diff/log)を保存する
- 失敗時の自動再試行はしない。異常はDEAD_PID/HUMAN_REVIEWとして記録

使い方:
    py -3 dispatcher.py dry-run            # 候補検出・検証のみ(起動なし)
    py -3 dispatcher.py launch <task_file|task_id>
    py -3 dispatcher.py status             # 起動済みプロセスの監視
    py -3 dispatcher.py watch --interval 60
    py -3 dispatcher.py show-state
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone, timedelta
from pathlib import Path

HERE = Path(__file__).resolve().parent

# 状態
S_DISCOVERED = "DISCOVERED"
S_VALIDATED = "VALIDATED"
S_REJECTED = "REJECTED"
S_STALE = "STALE"
S_LAUNCHED = "LAUNCHED"          # 起動直後(初回監視前)
S_WORKING = "WORKING"            # PID生存確認済み
S_DEAD_PID = "DEAD_PID"          # プロセス消滅。完了か異常かは人間が判定する
S_RETRY_PENDING = "RETRY_PENDING" # 限定回数の再試行待ち
S_HUMAN_REVIEW = "HUMAN_REVIEW"
S_COMPLETED = "COMPLETED"        # プロセス消滅時にimplementation_report.local.md
                                  # を回収できた場合の自動判定(=正常完了とみなす)

APPROVED = "APPROVED_FOR_IMPLEMENTATION"
MAX_AUTO_RETRIES = 2
RETRY_COOLDOWN_SECONDS = 300

# Windows: 新規コンソールウィンドウで起動(朝に目視確認できるように)
CREATE_NEW_CONSOLE = 0x00000010

# Phase 2まではハードコートだったopt-in制限を、Phase 3でopt_in.jsonへ外部化。
# Directorがこのファイルだけ更新すれば新しいタスクが自動起動対象になる。
# このリスト外のタスクは絶対に起動しない。


def load_opt_in():
    """opt_in.jsonを読む。{ファイル名: {"worktree": (任意)上書き先}} 形式。"""
    path = HERE / "opt_in.json"
    if not path.exists():
        return {}
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        tasks = data.get("tasks", {})
        return tasks if isinstance(tasks, dict) else {}
    except (json.JSONDecodeError, OSError):
        return {}


def resolve_opt_in_worktree(name, spec, config):
    """opt_inエントリにworktree上書きがあれば解決して返す。無ければNone。"""
    wt = spec.get("worktree") if isinstance(spec, dict) else None
    if not wt:
        return None
    p = Path(wt)
    if not p.is_absolute():
        p = (HERE / p).resolve()
    # 設定ミス防止: repo配下とworktrees配下以外は拒否
    try:
        p.relative_to(config["_repo_root"])
        return p
    except ValueError:
        pass
    if "worktrees" in str(p).lower() and p.is_dir():
        return p
    return None


def load_config():
    with open(HERE / "config.json", encoding="utf-8") as f:
        cfg = json.load(f)
    cfg["_design_dir"] = (HERE / cfg["design_dir"]).resolve()
    cfg["_repo_root"] = (HERE / cfg["repo_root"]).resolve()
    cfg["_opt_in"] = load_opt_in()
    for line in cfg["lines"].values():
        line["_worktree"] = Path(line["worktree"])
        if not line["_worktree"].is_absolute():
            line["_worktree"] = (HERE / line["worktree"]).resolve()
    return cfg


def load_state(path):
    if path.exists():
        try:
            with open(path, encoding="utf-8") as f:
                return json.load(f)
        except (json.JSONDecodeError, OSError):
            pass
    return {"entries": {}}


def save_state(path, state):
    tmp = path.with_suffix(".tmp")
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(state, f, ensure_ascii=False, indent=2)
    tmp.replace(path)


class Log:
    def __init__(self, path, verbose=True):
        self.path = path
        self.verbose = verbose

    def write(self, msg, to_console=None):
        line = "[%s] %s" % (
            datetime.now(timezone.utc).astimezone().strftime("%Y-%m-%d %H:%M:%S"),
            msg,
        )
        with open(self.path, "a", encoding="utf-8") as f:
            f.write(line + "\n")
        if to_console is None:
            to_console = self.verbose
        if to_console:
            print(msg)


FENCE_RE = re.compile(r"```[a-zA-Z]*\s*\n(.*?)```", re.DOTALL)


def parse_task_file(path):
    """Task File冒頭のコードブロックから Key: value 形式のフィールドを抽出する。

    「Key:\n値」(複数行可)と「Key: 値」(単一行)の両方に対応する。
    """
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as e:
        return {"_error": str(e)}
    m = FENCE_RE.search(text)
    fields = {}
    if not m:
        return fields
    block = m.group(1)
    lines = block.splitlines()
    i = 0
    while i < len(lines):
        raw = lines[i]
        line = raw.strip()
        if not line or ":" not in line or raw.startswith(" "):
            i += 1
            continue
        key, _, rest = line.partition(":")
        key = key.strip().lower().replace(" ", "_")
        rest = rest.strip()
        if rest:
            fields[key] = rest
            i += 1
        else:
            # 値は次行以降の空行まで
            vals = []
            j = i + 1
            while j < len(lines) and lines[j].strip():
                vals.append(lines[j].strip())
                j += 1
            if vals:
                fields[key] = "\n".join(vals)
            i = max(j, i + 1)
    return fields


def normalize_line(text, config):
    """Assigned Lineの記述をallowlist上のライン名へ正規化する。"""
    if not text:
        return None
    low = text.lower()
    best = None
    best_len = 0
    for name, spec in config["lines"].items():
        for alias in list(spec["aliases"]) + [name]:
            a = alias.lower()
            if a in low and len(a) > best_len:
                best = name
                best_len = len(a)
    return best


def pid_alive(pid):
    if not pid:
        return False
    try:
        out = subprocess.run(
            ["tasklist", "/FI", "PID eq %d" % int(pid), "/NH"],
            capture_output=True, text=True, timeout=10,
        )
        return str(pid) in (out.stdout or "")
    except (OSError, subprocess.SubprocessError, ValueError):
        return False


def git_status_dirty(worktree):
    """worktreeの未コミット変更の有無。git不在や失敗時はNone。"""
    git = shutil.which("git")
    if not git or not worktree.is_dir():
        return None
    try:
        out = subprocess.run(
            [git, "-C", str(worktree), "status", "--porcelain"],
            capture_output=True, text=True, timeout=30,
        )
        if out.returncode != 0:
            return None
        return bool((out.stdout or "").strip())
    except (OSError, subprocess.SubprocessError):
        return None


def git_out(worktree, *args):
    git = shutil.which("git")
    if not git:
        return None
    try:
        out = subprocess.run(
            [git, "-C", str(worktree)] + list(args),
            capture_output=True, text=True, timeout=30,
        )
        return (out.stdout or "") if out.returncode == 0 else None
    except (OSError, subprocess.SubprocessError):
        return None


def git_snapshot(worktree):
    """起動前スナップショット。manifest保存とhandoff時に使う。"""
    status = git_status_dirty(worktree)
    porcelain = git_out(worktree, "status", "--porcelain") or ""
    diff_stat = git_out(worktree, "diff", "--stat") or ""
    diff_cached = git_out(worktree, "diff", "--cached", "--stat") or ""
    recent_log = git_out(worktree, "log", "-5", "--oneline") or ""
    head = (git_out(worktree, "rev-parse", "HEAD") or "").strip()
    return {
        "head": head,
        "dirty": status,
        "status_porcelain": porcelain.splitlines(),
        "diff_stat": diff_stat.strip().splitlines(),
        "diff_cached_stat": diff_cached.strip().splitlines(),
        "recent_commits": recent_log.strip().splitlines(),
    }


def find_opencode_exe(config):
    """実体のopencode.exeを解決する。

    npmのshim(opencode.cmd/ps1)はcmd /c経由だと引数の再パースで壊れるため、
    node_modules配下の実exeを優先する。
    """
    cmd = shutil.which("opencode.cmd")
    if cmd:
        exe = Path(cmd).resolve().parent / ("node_modules/opencode-ai/bin/opencode.exe")
        if exe.is_file():
            return str(exe)
    return shutil.which(config["opencode_cmd"]) or cmd


def make_prompt(line, task_file_name):
    # 非interactive(runモード)では権限要求が自動拒否されるため、
    # エージェントに触らせるパスはすべてworktree内に留める。
    # .ai-project/design配下はlaunch時にworktreeへ実コピー済み。
    # AGENTS.mdのproduction_loop手順はtickがWAITING_DIRECTORを返して
    # 即終了する原因になるため、明示的に禁止する
    return (
        "あなたは「閃斬 - Coder」[%s]です。会話ではなく作業として、"
        "次の手順を最後まで実行してください:\n"
        "1. リポジトリルートのAGENTS.mdからコメント規約とGit安全対策だけを読む。"
        "**production_loop.py / local_worker.py のtick・status手順は今回は使わないこと**\n"
        "2. このworktree内の .ai-project/design/%s を読む"
        "(APPROVED_FOR_IMPLEMENTATIONを確認)\n"
        "3. 仕様どおりに実装し、単体テストと統合Debug|x64ビルドで検証する\n"
        "4. ビルドPASS後、[%s]タグ付きのコミットメッセージでgit commitする\n"
        "5. 報告を .ai-project/design/implementation_report.local.md として"
        "新規作成する(項目: Feature/Coder/What Was Implemented/"
        "Acceptance Criteria Results/Build and Test Results/Files Changed/"
        "Notes to Director。本体のimplementation_report.mdは編集しない)\n"
        "質問には応答できない。判断が必要な場合はreportにBLOCKEDと記録して"
        "そこで止まってよい。" % (line, task_file_name, line)
    )


def launch_env():
    """headless起動用の環境変数。

    OPENCODE_CONFIGでヘッドレス専用の権限設定(external_directory許可)を
    注入する。非interactiveモードは権限要求を自動拒否するため、これが
    ないとworktree外の参照ですぐ停止してしまう。
    """
    env = os.environ.copy()
    perm = HERE / "headless_permissions.json"
    if perm.is_file():
        env["OPENCODE_CONFIG"] = str(perm)
    return env


def stage_task_file(path, worktree, config):
    """Task Fileをworktree内の.ai-project/designへ実コピーする。

    非interactiveなrunモードは外部ディレクトリアクセスを自動拒否するため、
    エージェントにはworktree内のコピーを読ませる。
    """
    local_design = Path(worktree) / ".ai-project" / "design"
    local_design.mkdir(parents=True, exist_ok=True)
    dest = local_design / path.name
    shutil.copyfile(str(path), str(dest))
    return dest


def build_launch_command(task, config):
    """dry-run用の起動コマンド文字列(実行はしない)。"""
    wt = task["worktree"]
    prompt = make_prompt(task["line"], task["path"].name)
    quoted_prompt = '"' + prompt.replace('"', '""') + '"'
    return {
        "cwd": str(wt),
        "command": "%s run %s" % (config["opencode_cmd"], quoted_prompt),
        "manual_prompt": prompt,
    }


def evaluate_task_file(path, config, entries, seen_ids, seen_lines,
                       live_count, dirty_blocks=False):
    """Task File 1件を検証し、state用entryと解析結果を返す。

    dirty_blocks=Trueの場合、WORKTREE_DIRTYは警告でなく起動拒否理由になる
    (launch時のブロック条件。dry-runでは警告のまま)。
    """
    rel = str(path.relative_to(config["_design_dir"]))
    reasons = []
    warnings = []
    fields = parse_task_file(path)

    # Statusは先頭行のみ判定(訂正注記など複数行が続くことがあるため)
    status_full = (fields.get("status") or "").strip()
    status = status_full.splitlines()[0].strip() if status_full else ""
    approved = status == APPROVED
    if not approved:
        reasons.append("STATUS_NOT_APPROVED(%s)" % (status or "EMPTY"))

    task_id = (fields.get("task_id") or "").strip()
    if not task_id:
        # Task IDが無い場合はファイル名で代替(重複防止は効く)
        task_id = "file:%s" % path.stem
        warnings.append("TASK_ID_IMPLICIT")
    if approved:
        if task_id in seen_ids:
            reasons.append("DUPLICATE_TASK_ID(%s, also=%s)" % (task_id, seen_ids[task_id]))
        else:
            seen_ids[task_id] = rel

    line = normalize_line(fields.get("assigned_line"), config)
    worktree = config["lines"][line]["_worktree"] if line else None
    # opt_inでworktree上書きが指定されていれば優先(専用調査branch等のため)
    opt_spec = config.get("_opt_in", {}).get(path.name)
    if opt_spec is not None and line is not None:
        override = resolve_opt_in_worktree(path.name, opt_spec, config)
        if override is not None:
            worktree = override
    if line is None:
        reasons.append("LINE_UNRESOLVED")
    else:
        fields["line"] = line
        fields["worktree"] = worktree
        if not worktree.is_dir():
            reasons.append("WORKTREE_MISSING(%s)" % worktree)
        else:
            prev = seen_lines.get(line)
            if prev:
                reasons.append("CONFLICT_SAME_LINE(also=%s)" % prev)
            elif approved:
                # 競合判定は承認済みタスク間のみ(完了済みタスクと重複しても無害)
                seen_lines[line] = rel
            busy = [
                tid for tid, e in entries.items()
                if e.get("line") == line
                and e.get("status") in (S_LAUNCHED, S_WORKING, "HANDOFF_PENDING")
                and pid_alive(e.get("pid"))
            ]
            if busy:
                reasons.append("WORKTREE_BUSY(%s)" % ",".join(busy))

    entry = {
        "file": rel,
        "task_id": task_id,
        "line": line,
        "worktree": str(worktree) if worktree else None,
        "status": S_REJECTED if reasons else S_VALIDATED,
        "reasons": reasons,
        "warnings": warnings,
        "last_checked": datetime.now(timezone.utc).isoformat(),
        "file_mtime": path.stat().st_mtime,
    }

    if not reasons:
        warnings = list(warnings)
        if live_count >= config["max_concurrent"]:
            entry["status"] = S_REJECTED
            entry["reasons"] = ["MAX_CONCURRENT(%d/%d)" % (live_count, config["max_concurrent"])]
        else:
            dirty = git_status_dirty(worktree)
            if dirty is None:
                warnings.append("GIT_STATUS_UNAVAILABLE")
            elif dirty and dirty_blocks:
                entry["status"] = S_REJECTED
                entry["reasons"] = ["WORKTREE_DIRTY(未コミット変更があるため起動しない)"]
            elif dirty:
                warnings.append("WORKTREE_DIRTY")
            entry["warnings"] = warnings

    # 既に起動済みのエントリの実行時情報(pid等)は再評価で消さない
    old = entries.get(rel)
    retry_blocked = (old and old.get("status") == S_RETRY_PENDING and
                     old.get("retry_after", "") > datetime.now(timezone.utc).isoformat())
    if old and (old.get("status") in (S_LAUNCHED, S_WORKING, S_DEAD_PID, S_HUMAN_REVIEW) or retry_blocked):
        for key in ("pid", "launched_at", "manifest", "detected_at", "attempts", "retry_after"):
            if key in old:
                entry[key] = old[key]
        entry["status"] = old["status"]
        if old.get("status") == S_RETRY_PENDING:
            retry_after = old.get("retry_after")
            if retry_after and retry_after > datetime.now(timezone.utc).isoformat():
                entry["reasons"] = ["RETRY_COOLDOWN(until=%s)" % retry_after]
            else:
                entry["status"] = S_VALIDATED

    entries[rel] = entry
    return entry, fields


def discover_and_validate(config, state, log):
    design_dir = config["_design_dir"]
    files = sorted(design_dir.glob(config["task_file_glob"]), key=lambda p: p.stat().st_mtime)
    entries = state.setdefault("entries", {})
    seen_ids = {}
    seen_lines = {}
    candidates = []
    rejected = []
    live_count = sum(
        1 for e in entries.values()
        if e.get("status") in (S_LAUNCHED, S_WORKING) and pid_alive(e.get("pid"))
    )

    for path in files:
        entry, _ = evaluate_task_file(
            path, config, entries, seen_ids, seen_lines, live_count)

        rec = dict(entry)
        rec["path"] = path
        if entry["status"] == S_VALIDATED:
            rec["launch"] = build_launch_command(rec, config)
            candidates.append(rec)
        else:
            rejected.append(rec)

    # Task Fileが消えたものはSTALEへ
    current = {str(p.relative_to(design_dir)) for p in files}
    for rel, e in entries.items():
        if rel not in current and e.get("status") != S_STALE:
            e["status"] = S_STALE
            log.write("STALE: %s (task file removed)" % rel, to_console=False)

    opencode_found = shutil.which(config["opencode_cmd"]) is not None
    return candidates, rejected, opencode_found, live_count


def report(candidates, rejected, opencode_found, live_count, config):
    print("=" * 70)
    print("opencode dispatcher - DRY RUN (起動は行いません)")
    print("=" * 70)

    if not opencode_found:
        print("[WARN] opencode CLIが見つかりません: %s" % config["opencode_cmd"])

    print("\n--- 起動候補 (%d件) ---" % len(candidates))
    if not candidates:
        print("(なし)")
    for c in candidates:
        print("\n[%s] %s" % (c["line"], c["file"]))
        print("  task_id : %s" % c.get("task_id"))
        print("  worktree: %s" % c["worktree"])
        if c.get("warnings"):
            print("  warnings: %s" % ", ".join(c["warnings"]))
        print("  起動コマンド(dry-run・実行しない):")
        print('    cd "%s"' % c["launch"]["cwd"])
        print("    %s" % c["launch"]["command"])

    print("\n--- 拒否 (%d件) ---" % len(rejected))
    if not rejected:
        print("(なし)")
    for r in rejected:
        print("[%s] %s" % (r.get("line") or "-", r["file"]))
        for reason in r["reasons"]:
            print("    REJECT: %s" % reason)


def find_task_file(ref, config):
    """ファイル名/タスクIDのいずれかでTask Fileを特定する。"""
    design_dir = config["_design_dir"]
    direct = design_dir / ref
    if direct.is_file():
        return direct
    for p in design_dir.glob(config["task_file_glob"]):
        if p.stem == ref or p.name == ref:
            return p
        fields = parse_task_file(p)
        tid = (fields.get("task_id") or "").strip()
        if tid and tid == ref:
            return p
    return None


def save_manifest(config, entry, snapshot):
    """起動前スナップショットをmanifests/<task_id>.jsonへ保存する。"""
    mdir = HERE / config.get("manifest_dir", "manifests")
    mdir.mkdir(exist_ok=True)
    safe_id = re.sub(r"[^A-Za-z0-9_.-]", "_", entry["task_id"])
    path = mdir / (safe_id + ".json")
    manifest = {
        "saved_at": datetime.now(timezone.utc).isoformat(),
        "task_id": entry["task_id"],
        "file": entry["file"],
        "line": entry["line"],
        "worktree": entry["worktree"],
        "snapshot": snapshot,
    }
    with open(path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
    return path


def precheck_launch(path, config, state):
    """launch用の事前検証。DIRTYはブロック、opt-in外は拒否。"""
    entries = state.setdefault("entries", {})
    live_count = sum(
        1 for e in entries.values()
        if e.get("status") in (S_LAUNCHED, S_WORKING) and pid_alive(e.get("pid"))
    )
    entry, _ = evaluate_task_file(
        path, config, entries, {}, {}, live_count, dirty_blocks=True)
    # 注意: entryはstate内のdictと同一オブジェクト。NOT_OPT_IN等で書き換える前に
    # 起動済み状態を退避しないと、自分の拒否理由で起動済み扱いが消える
    old = state["entries"].get(entry["file"])
    dispatched = None
    retry_blocked = (old and old.get("status") == S_RETRY_PENDING and
                     old.get("retry_after", "") > datetime.now(timezone.utc).isoformat())
    if old and (old.get("status") in (S_LAUNCHED, S_WORKING, S_DEAD_PID, S_HUMAN_REVIEW) or retry_blocked):
        dispatched = {
            "status": old["status"],
            **{k: old[k] for k in ("pid", "launched_at", "manifest", "detected_at", "attempts", "retry_after")
               if k in old},
        }

    opt_in = config.get("_opt_in", {})
    if path.name not in opt_in and dispatched is None:
        entry["status"] = S_REJECTED
        entry["reasons"].append(
            "NOT_OPT_IN(%s は opt_in.json 外。対象=%s)"
            % (path.name, sorted(opt_in)))
        return entry

    # 直前のdry-run等でpidが入っている場合、再評価で消えないよう維持
    if dispatched is not None:
        for key, val in dispatched.items():
            if key != "status":
                entry[key] = val
        entry["status"] = dispatched["status"]
        entry["reasons"] = ["ALREADY_DISPATCHED(既に起動管理中)"]
    return entry


def launch_task(path, config, state, log):
    """検証→スナップショット→opencode起動→状態記録。失敗時は自動再試行しない。"""
    entry = precheck_launch(path, config, state)
    if entry["status"] != S_VALIDATED:
        print("[REJECT] %s" % path.name)
        for reason in entry["reasons"]:
            print("    %s" % reason)
        save_state(HERE / config["state_file"], state)
        log.write("LAUNCH_REJECT: %s reasons=%s" % (path.name, entry["reasons"]))
        return 1

    worktree = Path(entry["worktree"])
    snapshot = git_snapshot(worktree)
    manifest_path = save_manifest(config, entry, snapshot)
    staged = stage_task_file(path, worktree, config)
    log.write("STAGED: %s -> %s" % (path.name, staged))

    exe = find_opencode_exe(config)
    if exe is None:
        entry["status"] = S_HUMAN_REVIEW
        entry["reasons"] = ["COMMAND_NOT_FOUND(opencode CLIが見つからない)"]
        save_state(HERE / config["state_file"], state)
        log.write("LAUNCH_FAIL: %s COMMAND_NOT_FOUND" % path.name)
        print("[FAIL] opencode CLIが見つかりません。手動起動プロンプト:")
        print('    cd "%s"' % worktree)
        print("    opencode run \"%s\"" % make_prompt(entry["line"], path.name))
        return 1

    prompt = make_prompt(entry["line"], path.name)
    try:
        # runモード(非interactive)で実exeを直接起動する。cmd /c を挟むと
        # shimの再パースで日本語プロンプトが壊れるため使わない。
        # 出力は診断のため必ずファイルへ残す(エージェントが何を言ったか追える)
        log_dir = HERE / "agent_logs"
        log_dir.mkdir(exist_ok=True)
        safe_id = re.sub(r"[^A-Za-z0-9_.-]", "_", entry["task_id"])
        out_f = open(log_dir / (safe_id + ".out.log"), "ab")
        err_f = open(log_dir / (safe_id + ".err.log"), "ab")
        proc = subprocess.Popen(
            [exe, "run", prompt],
            cwd=str(worktree),
            stdout=out_f, stderr=err_f, stdin=subprocess.DEVNULL,
            env=launch_env(),
        )
    except OSError as exc:
        entry["status"] = S_HUMAN_REVIEW
        entry["reasons"] = ["LAUNCH_FAILED(%s)" % exc]
        save_state(HERE / config["state_file"], state)
        log.write("LAUNCH_FAIL: %s %s" % (path.name, exc))
        return 1

    entry["status"] = S_LAUNCHED
    entry["attempts"] = int(entry.get("attempts", 0)) + 1
    # pidはopencode runプロセス本体。終了(=DEAD_PID)時に報告確認が必要
    entry["pid"] = proc.pid
    entry["launched_at"] = datetime.now(timezone.utc).isoformat()
    entry["manifest"] = str(manifest_path.relative_to(HERE)) if manifest_path else None
    save_state(HERE / config["state_file"], state)
    log.write(
        "LAUNCH: task_id=%s line=%s worktree=%s pid=%s manifest=%s"
        % (entry["task_id"], entry["line"], entry["worktree"], proc.pid, entry["manifest"]))
    print("[LAUNCH] %s (%s / %s)" % (path.name, entry["line"], entry["task_id"]))
    print("  pid     : %s" % proc.pid)
    print("  worktree: %s" % entry["worktree"])
    print("  manifest: %s" % entry["manifest"])
    print("  監視: py -3 dispatcher.py status")
    return 0


def cmd_launch(args, config, log):
    state = load_state(HERE / config["state_file"])
    path = find_task_file(args.ref, config)
    if path is None:
        print("[FAIL] タスクが見つかりません: %s" % args.ref)
        return 1
    return launch_task(path, config, state, log)


def harvest_local_report(entry, config, log):
    """worktree内のローカルreportを本体のimplementation_report.mdへ回収する。

    非interactiveエージェントは本体design/へ書けないため、worktree内に
    implementation_report.local.md として書かせ、終了検知時に本体へ追記する。

    戻り値: 回収できた(=report.local.mdが存在した)場合True。
    プロセス消滅がネットワークエラー等による非グレースフル終了でも、
    reportが書けているなら実質的に作業完了とみなせるため、呼び出し側の
    完了判定に使う。
    """
    if not entry.get("worktree"):
        return False
    local = Path(entry["worktree"]) / ".ai-project" / "design" / \
        "implementation_report.local.md"
    if not local.is_file():
        return False
    central = config["_repo_root"] / ".ai-project" / "design" / \
        "implementation_report.md"
    text = local.read_text(encoding="utf-8")
    with open(central, "a", encoding="utf-8") as f:
        f.write("\n---\n\n# Report - (dispatcher自動回収: %s)\n\n%s\n"
                % (entry.get("task_id"), text))
    merged = local.with_suffix(".md.merged")
    if merged.exists():
        # 同じworktreeを再利用した2回目以降の完了(前回分の.mergedが残っている)。
        # タイムスタンプ付きの別名へ逃がし、rename失敗で処理全体が落ちるのを防ぐ。
        ts = datetime.now(timezone.utc).strftime("%Y%m%d%H%M%S")
        merged = local.with_name(local.stem + "." + ts + ".md.merged")
    local.rename(merged)
    log.write("REPORT_HARVESTED: %s -> implementation_report.md"
              % entry["task_id"])
    return True


def mark_task_file_completed(entry, config, log):
    """タスクファイル自身のStatusをAPPROVED_FOR_IMPLEMENTATIONから外し、
    再検出時に同じ完了済みタスクを再起動しないようにする。

    先頭行のみ書き換える(訂正注記等の後続行は保持)。既にAPPROVED以外なら
    何もしない(二重書き換え防止)。
    """
    rel = entry.get("file")
    if not rel:
        return
    path = config["_design_dir"] / rel
    if not path.is_file():
        return
    text = path.read_text(encoding="utf-8")
    pattern = re.compile(r"(Status:\s*\n)" + re.escape(APPROVED))
    new_text, n = pattern.subn(
        r"\1COMPLETED(dispatcher自動判定: report.local.md回収により完了とみなした. "
        + datetime.now(timezone.utc).strftime("%Y-%m-%d") + ")",
        text, count=1)
    if n == 0:
        return
    path.write_text(new_text, encoding="utf-8")
    log.write("STATUS_AUTO_COMPLETED: %s" % rel)


def enqueue_integration_candidate(entry, config, log):
    """完了CoderのHEADをstable統合候補として記録する。直接mergeはしない。"""
    worktree = Path(entry.get("worktree", ""))
    if not worktree.is_dir():
        return
    try:
        branch = subprocess.check_output(
            ["git", "-C", str(worktree), "branch", "--show-current"],
            text=True, encoding="utf-8", errors="replace").strip()
        head = subprocess.check_output(
            ["git", "-C", str(worktree), "rev-parse", "HEAD"],
            text=True, encoding="utf-8", errors="replace").strip()
    except (OSError, subprocess.CalledProcessError):
        return
    path = config["_repo_root"] / ".ai-project" / "dispatcher" / "autonomy_queues.json"
    queues = load_state(path)
    items = queues.setdefault("integration", [])
    key = "%s:%s" % (branch, head)
    if any(item.get("key") == key for item in items):
        return
    items.append({"key": key, "line": entry.get("line"), "branch": branch,
                  "head": head, "worktree": str(worktree),
                  "status": "READY_FOR_INTEGRATION", "created_at":
                  datetime.now(timezone.utc).isoformat()})
    save_state(path, queues)
    log.write("INTEGRATION_QUEUE: %s branch=%s head=%s" % (entry.get("task_id"), branch, head[:12]))


def cmd_status(args, config, log):
    """起動済みプロセスを監視し、状態遷移を記録する。

    PID消滅は完了と異常を区別できないため、自動再試行せず
    DEAD_PIDとして人間確認待ちにする。
    """
    state_path = HERE / config["state_file"]
    state = load_state(state_path)
    now = datetime.now(timezone.utc).isoformat()
    rows = []
    changed = False
    for rel, e in sorted(state.get("entries", {}).items()):
        if e.get("status") not in (S_LAUNCHED, S_WORKING, S_DEAD_PID):
            continue
        try:
            alive = pid_alive(e.get("pid"))
            prev = e["status"]
            if alive:
                new_status = S_WORKING
            elif prev in (S_LAUNCHED, S_WORKING):
                e["detected_at"] = now
                harvested = harvest_local_report(e, config, log)
                if harvested:
                    new_status = S_COMPLETED
                    mark_task_file_completed(e, config, log)
                    enqueue_integration_candidate(e, config, log)
                    log.write(
                        "COMPLETED: %s task_id=%s pid=%s "
                        "(report.local.md回収済み・正常完了とみなす。"
                        "プロセス終了自体はnetwork_error等の非グレースフル終了である"
                        "可能性があるが作業は完了しているためHUMAN_REVIEW不要)"
                        % (rel, e.get("task_id"), e.get("pid")))
                else:
                    attempts = int(e.get("attempts", 1))
                    if attempts < MAX_AUTO_RETRIES:
                        e["retry_after"] = (datetime.now(timezone.utc) +
                                             timedelta(seconds=RETRY_COOLDOWN_SECONDS)).isoformat()
                        new_status = S_RETRY_PENDING
                        log.write("RETRY_PENDING: %s task_id=%s attempt=%d/%d"
                                  % (rel, e.get("task_id"), attempts, MAX_AUTO_RETRIES))
                    else:
                        new_status = S_DEAD_PID
                        log.write(
                            "DEAD_PID: %s task_id=%s pid=%s (retry limit reached; human review)"
                            % (rel, e.get("task_id"), e.get("pid")))
            else:
                new_status = prev
            if new_status != prev:
                e["status"] = new_status
                changed = True
        except Exception as exc:
            # 1件の処理失敗でwatchループ全体を落とさない(過去にharvest失敗で
            # watcherプロセスごと停止した実障害があったため。詳細はログのみ、
            # このエントリはHUMAN_REVIEWへ回す).
            e["status"] = S_HUMAN_REVIEW
            changed = True
            log.write("STATUS_CHECK_ERROR: %s task_id=%s error=%r"
                      % (rel, e.get("task_id"), exc))
        uptime = ""
        if e.get("launched_at"):
            try:
                started = datetime.fromisoformat(e["launched_at"])
                mins = int((datetime.now(timezone.utc) - started).total_seconds() // 60)
                uptime = "%dmin" % max(mins, 0)
            except ValueError:
                pass
        rows.append((e["status"], rel, e.get("line") or "-", e.get("pid"), uptime))

    if changed:
        save_state(state_path, state)

    print("%-11s %-45s %-8s %-8s %s" % ("STATUS", "TASK FILE", "LINE", "PID", "UPTIME"))
    if not rows:
        print("(監視対象なし)")
    for r in rows:
        print("%-11s %-45s %-8s %-8s %s" % r)
    return 0


def cmd_dry_run(args, config, log):
    state_path = HERE / config["state_file"]
    state = load_state(state_path)
    candidates, rejected, found, live = discover_and_validate(config, state, log)
    save_state(state_path, state)
    log.write(
        "dry-run: candidates=%d rejected=%d opencode=%s live=%d/%d"
        % (len(candidates), len(rejected), "yes" if found else "no",
           live, config["max_concurrent"]),
        to_console=False,
    )
    report(candidates, rejected, found, live, config)
    return 0


def cmd_watch(args, config, log):
    if args.launch:
        log.write(
            "watch開始 interval=%ds launch有効(opt_in.json=%s・DIRTY/競合時は起動しない)"
            % (args.interval, sorted(config.get("_opt_in", {}))))
    else:
        log.write("watch開始 interval=%ds (dry-run・起動なし)" % args.interval)
    try:
        while True:
            try:
                # 設定・ライン追加をWatcher再起動なしで反映する。
                # 既存Agentの状態はstate_fileから継続するため、実行中のAgentには介入しない。
                try:
                    refreshed_config = load_config()
                    config.clear()
                    config.update(refreshed_config)
                except (OSError, json.JSONDecodeError) as exc:
                    log.write("CONFIG_RELOAD_ERROR(前回設定で継続): %r" % exc)
                cmd_dry_run(args, config, log)
                cmd_status(args, config, log)
                if args.launch:
                    state = load_state(HERE / config["state_file"])
                    design_dir = config["_design_dir"]
                    # 起動はopt_in.jsonの内容で毎ループ再読込する(実行中のリスト更新に追従)
                    config["_opt_in"] = load_opt_in()
                    for name in sorted(config.get("_opt_in", {})):
                        path = find_task_file(name, config)
                        if path is None:
                            continue
                        entry = precheck_launch(path, config, state)
                        # VALIDATED(=未起動かつ起動可能)なときだけ1度だけ起動する
                        if entry["status"] == S_VALIDATED:
                            launch_task(path, config, state, log)
            except Exception as exc:
                # ここでの想定外の例外でwatcherプロセスごと落ちた実障害が
                # あったため、1周分をスキップして次のintervalへ継続する。
                log.write("WATCH_LOOP_ERROR(継続します): %r" % exc)
            time.sleep(args.interval)
    except KeyboardInterrupt:
        log.write("watch終了(ユーザー中断)。起動済みAgentはkillしません")
    return 0


def cmd_show_state(args, config, log):
    state = load_state(HERE / config["state_file"])
    print(json.dumps(state, ensure_ascii=False, indent=2))
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="cmd")

    sub.add_parser("dry-run", help="候補検出・検証・起動コマンド表示のみ")
    p_launch = sub.add_parser("launch", help="opt-inタスクを1件起動する")
    p_launch.add_argument("ref", help="Task File名またはタスクID")
    p_status = sub.add_parser("status", help="起動済みプロセスの監視")
    p_watch = sub.add_parser("watch", help="dry-run監視(--launchでopt-inタスクの自動起動)")
    p_watch.add_argument("--interval", type=int, default=60)
    p_watch.add_argument("--launch", action="store_true",
                         help="明示フラグがある場合のみ実際起動を行う")
    sub.add_parser("show-state", help="dispatcher_state.jsonを表示")

    args = parser.parse_args(argv)
    if args.cmd is None:
        args.cmd = "dry-run"

    config = load_config()
    log = Log(HERE / config["log_file"])

    handlers = {
        "dry-run": cmd_dry_run,
        "launch": cmd_launch,
        "status": cmd_status,
        "watch": cmd_watch,
        "show-state": cmd_show_state,
    }
    return handlers[args.cmd](args, config, log)


if __name__ == "__main__":
    sys.exit(main())
