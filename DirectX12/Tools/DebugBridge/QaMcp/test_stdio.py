"""Verify the pilot over MCP stdio with the official SDK client."""

import _winapi
import argparse
import asyncio
from contextlib import asynccontextmanager
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

from server import MAX_JSON, RUNNER


TOOLS = {"qa.get_capabilities", "qa.list_runs", "qa.get_run_report", "qa.validate_case"}
ROOT = Path(__file__).resolve().parent
SEQUENCE = {"hz": 60, "steps": [{"held": 0, "extraHeld": 0, "move": [0, 0]}]}


@asynccontextmanager
async def connect(*roots: Path):
    args = [str(ROOT / "server.py")]
    for root in roots:
        args.extend(["--evidence-root", str(root)])
    async with asyncio.timeout(90):
        async with stdio_client(StdioServerParameters(command=sys.executable, args=args)) as (reader, writer):
            async with ClientSession(reader, writer) as session:
                initialized = await session.initialize()
                assert initialized.serverInfo.name == "Senzan QA"
                yield session


async def call(session, tool, **args):
    result = await session.call_tool("qa." + tool, args)
    assert not result.isError, result
    return result.structuredContent


def write_json(path, value):
    path.write_text(json.dumps(value), encoding="utf-8")


def make_run(root, run_id):
    run = root / f"fixed_step_qa_{run_id}"
    (run / "game").mkdir(parents=True)
    write_json(run / "summary.json", {"runId": run_id, "outcome": "completed"})
    write_json(run / "qa_report.json", {"status": "pass"})
    write_json(run / "sequence.json", SEQUENCE)
    # Planned capture gaps must preserve original frame numbers across pages.
    for name in ("states.csv", "fixed_steps.csv", "0000.png", "0006.png"):
        (run / "game" / name).write_bytes(b"fixture")
    return run


def fingerprint(run):
    return {
        path.relative_to(run).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in (run / "summary.json", run / "qa_report.json", run / "sequence.json",
                     run / "game/states.csv", run / "game/fixed_steps.csv")
    }


def direct_validate(run, *options, runner=RUNNER):
    powershell = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32/WindowsPowerShell/v1.0/powershell.exe"
    return subprocess.run([str(powershell), "-NoProfile", "-NonInteractive", "-File", str(runner),
                           "-SequencePath", str(run / "sequence.json"), "-OutputRoot", str(run),
                           "-ValidateOnly", *options], capture_output=True, text=True, encoding="utf-8", errors="replace",
                          timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)


async def test_fixtures(directory, shared_runner):
    root = directory / "evidence"
    outside = directory / "outside"
    other = directory / "second_root"
    other.mkdir()
    valid = make_run(root, "1" * 32)
    broken = make_run(root, "2" * 32)
    missing = make_run(root, "3" * 32)
    oversized = make_run(root, "4" * 32)
    foreign = make_run(outside, "5" * 32)
    linked_game = make_run(root, "6" * 32)
    duplicate = make_run(other, "1" * 32)
    payload = b'{"secret":"content outside the evidence root"}'
    (foreign / "game/0002.png").write_bytes(payload)
    os.link(foreign / "game/0002.png", valid / "game/0002.png")
    _winapi.CreateJunction(str(foreign), str(root / foreign.name))
    (linked_game / "game").rename(linked_game / "game_fixture")
    _winapi.CreateJunction(str(foreign / "game"), str(linked_game / "game"))
    (broken / "qa_report.json").write_text("{", encoding="utf-8")
    write_json(broken / "sequence.json", {"hz": 0, "steps": SEQUENCE["steps"]})
    (missing / "summary.json").unlink()
    (oversized / "summary.json").write_bytes(b"x" * (MAX_JSON + 1))
    (oversized / "sequence.json").write_bytes(b"x" * (MAX_JSON + 1))
    before = fingerprint(valid)
    before_entries = sorted(p.relative_to(root) for p in root.glob("*/**/*"))

    async with connect() as session:
        assert (await call(session, "get_capabilities"))["reason"] == "no_roots_configured"
        assert (await call(session, "list_runs"))["reason"] == "no_roots_configured"
        assert (await call(session, "get_run_report", run_id="1" * 32))["reason"] == "no_roots_configured"
    async with connect(directory / "does_not_exist") as session:
        assert (await call(session, "list_runs"))["issues"][0]["reason"] == "invalid_root"

    async with connect(root, other) as session:
        listed_tools = await session.list_tools()
        assert {tool.name for tool in listed_tools.tools} == TOOLS
        assert all(tool.annotations.readOnlyHint for tool in listed_tools.tools)
        assert len((await call(session, "get_capabilities"))["roots"]) == 2
        assert (await call(session, "get_run_report", run_id="1" * 32))["reason"] == "ambiguous_run_id"
        listed = await call(session, "list_runs", root_id="root-1")
        assert len(listed["runs"]) == 5
        assert {"root_id": "root-1", "run_id": "5" * 32, "reason": "link_rejected"} in listed["issues"]
        assert (await call(session, "list_runs", root_id="../outside"))["reason"] == "unknown_root_id"
        assert (await call(session, "list_runs", limit=1))["next_offset"] == 1
        for run_id in ("../outside", str(foreign), "..\\outside", "1" * 32 + ":stream"):
            assert (await call(session, "get_run_report", run_id=run_id))["reason"] == "invalid_run_id"
        for run_id, reason in (("0", "unknown_run_id"), ("5", "link_rejected")):
            assert (await call(session, "get_run_report", run_id=run_id * 32))["reason"] == reason
            assert (await call(session, "validate_case", run_id=run_id * 32))["reason"] == reason
        report = await call(session, "get_run_report", run_id="1" * 32, root_id="root-1", image_limit=1)
        assert report["status"] == "ok" and report["analysis_status"] == "pass"
        assert report["human_visual_review"] == "required"
        assert report["images"] == [{"path": "game/0000.png", "size_bytes": 7}]
        assert report["next_image_offset"] == 1
        page = await call(session, "get_run_report", run_id="1" * 32, root_id="root-1", image_offset=1)
        assert page["issues"] == [{"path": "game/0002.png", "reason": "not_regular_file"}]
        assert page["images"] == [{"path": "game/0006.png", "size_bytes": 7}]
        for run_id, path, reason in (("2", "qa_report.json", "invalid_json"),
                                     ("3", "summary.json", "missing"),
                                     ("4", "summary.json", "file_too_large"),
                                     ("6", "game", "link_rejected")):
            report = await call(session, "get_run_report", run_id=run_id * 32)
            assert report["status"] == "incomplete"
            assert {"path": path, "reason": reason} in report["issues"]
            assert "content outside" not in json.dumps(report)
        assert (await call(session, "validate_case", run_id="4" * 32))["reason"] == "file_too_large"
        for run, run_id, kwargs, flags in (
            (valid, "1", {}, []),
            (duplicate, "1", {"capture": True, "collision_review": True, "view_mode": "side"},
             ["-Capture", "-CollisionReview", "-ViewMode", "side"]),
            (broken, "2", {}, []),
            (valid, "1", {"collision_review": True}, ["-CollisionReview"]),
        ):
            result = await call(session, "validate_case", run_id=run_id * 32,
                                root_id="root-2" if run == duplicate else "root-1", **kwargs)
            direct = direct_validate(run, *flags)
            assert (result["status"] == "ok") == (direct.returncode == 0), (result, direct.stderr)
            if direct.returncode == 0:
                assert result["validation"] == json.loads(direct.stdout)
                assert result["validation"]["gameLaunched"] is False
            else:
                assert result["valid"] is False and result["gameLaunched"] is False
            if shared_runner:
                shared = direct_validate(run, *flags, runner=shared_runner)
                assert (shared.returncode == 0) == (direct.returncode == 0)
    assert fingerprint(valid) == before
    assert sorted(p.relative_to(root) for p in root.glob("*/**/*")) == before_entries
    print("PASS: initialize, four tools, no/invalid roots, pagination, duplicate and unknown IDs, traversal, "
          "junction and hard-link controls, oversized/malformed/missing files, validator parity, no evidence writes")


async def test_saved_run(run):
    before = fingerprint(run)
    async with connect(run.parent) as session:
        run_id = run.name.removeprefix("fixed_step_qa_")
        summary = await call(session, "get_run_report", run_id=run_id, image_limit=2)
        assert summary["status"] == "ok", summary["issues"]
        assert summary["summary"] == json.loads((run / "summary.json").read_text(encoding="utf-8-sig"))
        assert summary["qa_report"] == json.loads((run / "qa_report.json").read_text(encoding="utf-8-sig"))
        assert summary["images"]
        validation = await call(session, "validate_case", run_id=run_id, capture=True)
        assert validation["status"] == "ok" and validation["validation"]["gameLaunched"] is False
    assert fingerprint(run) == before
    print(f"PASS: existing run {run_id}, report and sequence returned unchanged, image metadata listed")


async def main(args):
    with tempfile.TemporaryDirectory(prefix="qa-mcp-", dir=args.scratch) as folder:
        await test_fixtures(Path(folder), args.shared_runner)
    if args.saved_run:
        await test_saved_run(args.saved_run.resolve(strict=True))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scratch", type=Path)
    parser.add_argument("--saved-run", type=Path)
    parser.add_argument("--shared-runner", type=Path)
    asyncio.run(main(parser.parse_args()))
