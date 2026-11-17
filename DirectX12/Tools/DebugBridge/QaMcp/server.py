"""Read saved fixed-step QA evidence over local MCP stdio."""

import argparse
from datetime import datetime, timezone
import itertools
import json
import os
from pathlib import Path
import re
import stat
import subprocess
from typing import Any

from mcp.server.fastmcp import FastMCP
from mcp.types import ToolAnnotations


RUN_NAME = re.compile(r"fixed_step_qa_([0-9a-f]{32})", re.ASCII)
RUN_ID = re.compile(r"[0-9a-f]{32}", re.ASCII)
IMAGE_NAME = re.compile(r"[0-9]{4}\.png", re.ASCII)
MAX_JSON = 1024 * 1024
MAX_METADATA_FILE = 32 * 1024 * 1024
MAX_SCAN = 20_000
RUNNER = Path(__file__).resolve().parent.parent / "RunFixedStepQa.ps1"
EVIDENCE = (
    "summary.json", "qa_report.json", "sequence.json", "case.json",
    "initial.json", "protocol.jsonl", "capture_manifest.csv",
    "game/states.csv", "game/fixed_steps.csv", "game/fixed_setup.json",
    "game/captures.csv", "game/queue_frames.csv", "game/queue_session.csv",
    "game/natural_blend.csv", "game/natural_blend.bin",
    "collision_review/collision_report.json",
    "attack_alignment/attack_alignment_report.json", "attack_alignment/index.html",
)
REQUIRED = {"sequence.json", "game/states.csv", "game/fixed_steps.csv"}


class EvidenceError(Exception):
    def __init__(self, reason: str):
        self.reason = reason


def file_info(path: Path, boundary: Path, *, directory: bool = False):
    # The configured tree is a local trusted snapshot. Reject reparse points,
    # including junctions, along every requested path within it.
    try:
        relative = path.relative_to(boundary)
        current = boundary
        for part in ("", *relative.parts):
            current /= part
            info = current.lstat()
            if stat.S_ISLNK(info.st_mode) or (
                getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
            ):
                raise EvidenceError("link_rejected")
        if not path.resolve(strict=True).is_relative_to(boundary):
            raise EvidenceError("outside_root")
        info = path.lstat()
    except FileNotFoundError as exc:
        raise EvidenceError("missing") from exc
    except (OSError, ValueError, RuntimeError) as exc:
        raise EvidenceError("unreadable") from exc
    if directory:
        if not stat.S_ISDIR(info.st_mode):
            raise EvidenceError("not_directory")
    elif not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
        raise EvidenceError("not_regular_file")
    return info


def strict_json(text: str):
    def nonfinite(_):
        raise ValueError("non-finite JSON number")

    return json.loads(text, parse_constant=nonfinite)


def json_object(path: Path, root: Path):
    info = file_info(path, root)
    if info.st_size > MAX_JSON:
        raise EvidenceError("file_too_large")
    try:
        with path.open("rb") as stream:
            data = stream.read(MAX_JSON + 1)
        if len(data) > MAX_JSON:
            raise EvidenceError("file_too_large")
        result = strict_json(data.decode("utf-8-sig"))
        if not isinstance(result, dict):
            raise ValueError("expected a JSON object")
        # Exponents can also overflow to infinity in Python's JSON parser.
        json.dumps(result, allow_nan=False)
        return result
    except (UnicodeError, ValueError, RecursionError) as exc:
        raise EvidenceError("invalid_json") from exc
    except OSError as exc:
        raise EvidenceError("unreadable") from exc


def limited_entries(folder: Path):
    entries = list(itertools.islice(folder.iterdir(), MAX_SCAN + 1))
    if len(entries) > MAX_SCAN:
        raise EvidenceError("scan_limit_exceeded")
    return entries


def error(reason: str):
    return {"status": "error", "reason": reason}


def checked_roots(configured):
    roots = []
    for root_id, path in configured:
        try:
            if path is None:
                raise EvidenceError("invalid_root")
            file_info(path, path, directory=True)
        except (OSError, RuntimeError, EvidenceError):
            roots.append((root_id, None))
        else:
            roots.append((root_id, path))
    return roots


def find_run(roots, run_id: str, root_id: str | None):
    if not RUN_ID.fullmatch(run_id):
        raise EvidenceError("invalid_run_id")
    selected = [(key, root) for key, root in checked_roots(roots) if root_id is None or key == root_id]
    if not selected:
        raise EvidenceError("no_roots_configured" if not roots else "unknown_root_id")
    if any(root is None for _, root in selected):
        raise EvidenceError("invalid_root")
    found = []
    for key, root in selected:
        run = root / f"fixed_step_qa_{run_id}"
        try:
            file_info(run, root, directory=True)
        except EvidenceError as exc:
            if exc.reason != "missing":
                raise
        else:
            found.append((key, root, run))
    if len(found) != 1:
        raise EvidenceError("ambiguous_run_id" if found else "unknown_run_id")
    return found[0]


def create_server(configured):
    server = FastMCP("Senzan QA", instructions="Read saved fixed-step QA evidence and validate saved input sequences.")
    readonly = ToolAnnotations(readOnlyHint=True, destructiveHint=False, idempotentHint=True, openWorldHint=False)

    @server.tool(name="qa.get_capabilities", annotations=readonly)
    def get_capabilities() -> dict[str, Any]:
        """Show evidence roots, available read-only tools and MVP boundaries."""
        roots = checked_roots(configured)
        return {
            "status": "ok" if roots and all(path for _, path in roots) else "incomplete",
            "reason": "no_roots_configured" if not roots else (
                "invalid_root" if any(path is None for _, path in roots) else None
            ),
            "roots": [{"root_id": key, "path": str(path) if path else None, "available": path is not None}
                      for key, path in roots],
            "available": ["list_saved_runs", "read_saved_reports", "validate_saved_sequence"],
            "unsupported": ["launch_game", "send_input", "run_analysis", "judge_visual_quality"],
            "limits": {"json_bytes": MAX_JSON, "evidence_bytes": MAX_METADATA_FILE, "scan_entries": MAX_SCAN},
        }

    @server.tool(name="qa.list_runs", annotations=readonly)
    def list_runs(root_id: str | None = None, offset: int = 0, limit: int = 25) -> dict[str, Any]:
        """List fixed-step run directories directly under the configured evidence roots."""
        if offset < 0 or not 1 <= limit <= 100:
            return error("invalid_page")
        roots = [(key, path) for key, path in checked_roots(configured) if root_id is None or key == root_id]
        if not roots:
            return error("no_roots_configured" if not configured else "unknown_root_id")
        candidates, issues = [], []
        for key, root in roots:
            try:
                if root is None:
                    raise EvidenceError("invalid_root")
                entries = limited_entries(root)
                for entry in entries:
                    match = RUN_NAME.fullmatch(entry.name)
                    if not match:
                        continue
                    try:
                        info = file_info(entry, root, directory=True)
                    except EvidenceError as exc:
                        if len(issues) < 100:
                            issues.append({"root_id": key, "run_id": match[1], "reason": exc.reason})
                    else:
                        candidates.append((getattr(info, "st_birthtime", info.st_ctime), key, match[1], root, entry))
            except (OSError, EvidenceError) as exc:
                issues.append({"root_id": key, "reason": getattr(exc, "reason", "unreadable")})
        candidates.sort(reverse=True)
        runs = []
        for created, key, run_id, root, run in candidates[offset:offset + limit]:
            row = {
                "run_id": run_id, "root_id": key, "directory": run.name,
                "created_at": datetime.fromtimestamp(created, timezone.utc).isoformat(),
            }
            try:
                summary = json_object(run / "summary.json", root)
                if summary.get("runId") != run_id or not isinstance(summary.get("outcome"), str):
                    raise EvidenceError("invalid_summary")
                row.update(summary_status="available", outcome=summary["outcome"])
            except EvidenceError as exc:
                row.update(summary_status="incomplete", reason=exc.reason)
            runs.append(row)
        return {
            "status": "incomplete" if issues or any(r["summary_status"] != "available" for r in runs) else "ok",
            "runs": runs,
            "next_offset": offset + limit if offset + limit < len(candidates) else None,
            "issues": issues,
        }

    @server.tool(name="qa.get_run_report", annotations=readonly)
    def get_run_report(run_id: str, root_id: str | None = None, image_offset: int = 0,
                       image_limit: int = 100) -> dict[str, Any]:
        """Read saved summary and analysis JSON, plus relative paths and sizes for evidence."""
        if image_offset < 0 or not 1 <= image_limit <= 200:
            return error("invalid_page")
        try:
            key, root, run = find_run(configured, run_id, root_id)
        except EvidenceError as exc:
            return error(exc.reason)
        result = {"root_id": key, "directory": run.name, "run_id": run_id, "evidence": [], "issues": []}
        for label, filename in (("summary", "summary.json"), ("qa_report", "qa_report.json")):
            try:
                data = json_object(run / filename, root)
                if label == "summary" and (data.get("runId") != run_id or not isinstance(data.get("outcome"), str)):
                    raise EvidenceError("invalid_summary")
                if label == "qa_report" and data.get("status") not in ("pass", "fail", "inconclusive"):
                    raise EvidenceError("invalid_qa_report")
                result[label] = data
            except EvidenceError as exc:
                result[label] = None
                result["issues"].append({"path": filename, "reason": exc.reason})
        for relative in EVIDENCE:
            try:
                file = file_info(run / relative, root)
                if file.st_size > (MAX_JSON if relative.endswith(".json") else MAX_METADATA_FILE):
                    raise EvidenceError("file_too_large")
            except EvidenceError as exc:
                issue = {"path": relative, "reason": exc.reason}
                if (exc.reason != "missing" or relative in REQUIRED) and issue not in result["issues"]:
                    result["issues"].append(issue)
            else:
                result["evidence"].append({"path": relative, "size_bytes": file.st_size})
        images = []
        try:
            file_info(run / "game", root, directory=True)
            images = sorted(entry.name for entry in limited_entries(run / "game") if IMAGE_NAME.fullmatch(entry.name))
        except (OSError, EvidenceError) as exc:
            if getattr(exc, "reason", None) != "missing":
                result["issues"].append({"path": "game", "reason": getattr(exc, "reason", "unreadable")})
        result["images"] = []
        for filename in images[image_offset:image_offset + image_limit]:
            relative = f"game/{filename}"
            try:
                file = file_info(run / relative, root)
                if file.st_size > MAX_METADATA_FILE:
                    raise EvidenceError("file_too_large")
            except EvidenceError as exc:
                result["issues"].append({"path": relative, "reason": exc.reason})
            else:
                result["images"].append({"path": relative, "size_bytes": file.st_size})
        position = image_offset + image_limit
        result["next_image_offset"] = position if position < len(images) else None
        result["analysis_status"] = (result["qa_report"] or {}).get("status", "unavailable")
        result["human_visual_review"] = "required"
        result["status"] = "incomplete" if result["issues"] else "ok"
        return result

    @server.tool(name="qa.validate_case", annotations=readonly)
    def validate_case(run_id: str, root_id: str | None = None, capture: bool = False,
                      collision_review: bool = False,
                      view_mode: str = "default") -> dict[str, Any]:
        """Validate a saved run's sequence.json using the existing fixed-step validator."""
        if view_mode not in ("default", "clean", "side", "reverse-close", "feet-oblique"):
            return error("invalid_view_mode")
        try:
            _, root, run = find_run(configured, run_id, root_id)
            sequence = run / "sequence.json"
            if file_info(sequence, root).st_size > MAX_JSON:
                raise EvidenceError("file_too_large")
        except EvidenceError as exc:
            return error(exc.reason)
        powershell = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32/WindowsPowerShell/v1.0/powershell.exe"
        command = [str(powershell), "-NoProfile", "-NonInteractive", "-File", str(RUNNER),
                   "-SequencePath", str(sequence), "-OutputRoot", str(run),
                   "-ViewMode", view_mode, "-ValidateOnly"]
        if capture:
            command.append("-Capture")
        if collision_review:
            command.append("-CollisionReview")
        try:
            completed = subprocess.run(command, cwd=RUNNER.parent, stdin=subprocess.DEVNULL,
                                       capture_output=True, text=True, encoding="utf-8", errors="replace",
                                       timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
        except (OSError, subprocess.TimeoutExpired):
            return error("validator_unavailable")
        if completed.returncode:
            return {"status": "invalid", "reason": "validator_rejected", "valid": False, "gameLaunched": False}
        try:
            validation = strict_json(completed.stdout)
            if validation["valid"] is not True or validation["gameLaunched"] is not False:
                return error("unexpected_validator_output")
        except (ValueError, TypeError, KeyError):
            return error("unexpected_validator_output")
        return {"status": "ok", "validation": validation}

    return server


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence-root", type=Path, action="append", default=[])
    args = parser.parse_args()
    configured = []
    for i, path in enumerate(args.evidence_root, 1):
        try:
            canonical = path.resolve(strict=True)
        except (OSError, RuntimeError):
            canonical = None
        configured.append((f"root-{i}", canonical))
    create_server(configured).run(transport="stdio")


if __name__ == "__main__":
    main()
