#!/usr/bin/env python3
"""Read-only metadata probe for a Windows C++/DirectX repository.

Requires Python 3.10+ and Git. Does not build, run the game, change encodings,
edit project files, stage files, or execute repository scripts.
Output is evidence for an agent, NOT a successful verification verdict.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

MAX_BYTES = 2 * 1024 * 1024
SOURCE_SUFFIXES = {
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl",
    ".hlsl", ".hlsli", ".vcxproj", ".filters", ".sln", ".slnx"
}

def git(root: Path, *args: str, required: bool = True) -> bytes:
    env = dict(os.environ, GIT_OPTIONAL_LOCKS="0", GIT_PAGER="cat")
    proc = subprocess.run(
        ["git", "--no-pager", "-C", str(root), *args],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30,
        env=env, check=False,
    )
    if proc.returncode and required:
        detail = proc.stderr.decode("utf-8", "replace").strip()
        raise RuntimeError(f"git {args[0]} failed ({proc.returncode}): {detail}")
    return proc.stdout if not proc.returncode else b""

def paths_from_nul(data: bytes) -> list[str]:
    return [part.decode("utf-8", "surrogateescape")
            for part in data.split(b"\0") if part]

def inside(root: Path, rel: str) -> Path:
    path = (root / rel).resolve()
    try:
        path.relative_to(root)
    except ValueError as exc:
        raise ValueError(f"Path escapes repository: {rel}") from exc
    return path

def metadata(data: bytes, total_size: int) -> dict:
    # Test UTF-32 before UTF-16 because their BOMs overlap.
    bom = "none"
    for signature, label in [
        (b"\xff\xfe\x00\x00", "UTF-32LE"),
        (b"\x00\x00\xfe\xff", "UTF-32BE"),
        (b"\xef\xbb\xbf", "UTF-8"),
        (b"\xff\xfe", "UTF-16LE"),
        (b"\xfe\xff", "UTF-16BE"),
    ]:
        if data.startswith(signature):
            bom = label
            break
    result = {
        "bytes": total_size, "sample_bytes": len(data),
        "sample_truncated": total_size > len(data), "bom": bom,
        "encoding_without_bom": "not inferred",
    }
    if bom in {"none", "UTF-8"}:
        crlf = data.count(b"\r\n")
        result["sample_newlines"] = {
            "crlf": crlf, "lf_only": data.count(b"\n") - crlf,
            "cr_only": data.count(b"\r") - crlf,
        }
    return result

def file_metadata(path: Path) -> dict:
    size = path.stat().st_size
    with path.open("rb") as stream:
        return metadata(stream.read(MAX_BYTES), size)

def base_metadata(root: Path, base: str | None, rel: str) -> dict | None:
    if not base:
        return None
    spec = f"{base}:{rel}"
    size_raw = git(root, "cat-file", "-s", spec, required=False).strip()
    if not size_raw:
        return None
    size = int(size_raw)
    if size > MAX_BYTES:
        return {"bytes": size, "inspection": "skipped: baseline exceeds 2 MiB"}
    data = git(root, "cat-file", "blob", spec)
    return metadata(data, len(data))

def xml_summary(root: Path, rel: str) -> dict:
    """Report literal items only; do not evaluate MSBuild or import targets."""
    info: dict = {
        "path": rel, "configurations": [], "items": [], "unresolved_items": [],
        "imports": [], "note": "Literal XML only; MSBuild conditions/imports are NOT evaluated.",
    }
    try:
        path = inside(root, rel)
        if not path.is_file():
            info["error"] = "not a regular file"
            return info
        if path.stat().st_size > MAX_BYTES:
            info["error"] = "XML exceeds 2 MiB; inspect with project tooling"
            return info
        tree = ET.parse(path)
        def visit(node, inherited_conditions):
            tag = node.tag.rsplit("}", 1)[-1]
            conditions = list(inherited_conditions)
            if node.get("Condition"):
                conditions.append(node.get("Condition"))
            inc = node.get("Include")
            if tag == "ProjectConfiguration" and inc:
                info["configurations"].append(inc)
            if tag == "Import":
                info["imports"].append(node.get("Project", ""))
            if tag in {"ClCompile", "ClInclude"} and inc:
                entry = {"kind": tag, "include": inc, "conditions": conditions}
                if any(token in inc for token in ("$(", "@(", "%(", "*", "?", ";")):
                    info["unresolved_items"].append(entry)
                else:
                    try:
                        target = (path.parent / inc.replace("\\", "/")).resolve()
                        entry["repo_path"] = target.relative_to(root).as_posix()
                        info["items"].append(entry)
                    except ValueError:
                        entry["reason"] = "outside repository or machine-specific path"
                        info["unresolved_items"].append(entry)
            for child in node:
                visit(child, conditions)
        visit(tree.getroot(), [])
    except (OSError, ET.ParseError, ValueError) as exc:
        info["error"] = str(exc)
    return info

def probe(start: Path, base_arg: str = "HEAD", selected: list[str] | None = None) -> dict:
    root_text = git(start.resolve(), "rev-parse", "--show-toplevel").decode("utf-8").strip()
    root = Path(root_text).resolve()
    head = git(root, "rev-parse", "--verify", "HEAD", required=False).decode().strip() or None
    if base_arg == "HEAD" and head is None:
        base = None
    else:
        # Convert the input to a commit hash before using it in other git calls.
        base = git(root, "rev-parse", "--verify", "--end-of-options",
                   f"{base_arg}^{{commit}}").decode().strip()
    tracked = set(paths_from_nul(git(root, "ls-files", "-z")))
    untracked = set(paths_from_nul(
        git(root, "ls-files", "--others", "--exclude-standard", "-z")))
    all_paths = sorted(tracked | untracked)
    changed = set(untracked)
    if base:
        changed.update(paths_from_nul(git(
            root, "diff", "--no-ext-diff", "--no-textconv", "--no-renames",
            "--name-only", "-z", base, "--")))
        changed.update(paths_from_nul(git(
            root, "diff", "--no-ext-diff", "--no-textconv", "--no-renames",
            "--cached", "--name-only", "-z", base, "--")))
    else:
        changed.update(tracked)

    if selected:
        inspected_paths = []
        for rel in selected:
            # CLI paths are repository-root-relative, not invocation-CWD-relative.
            path = inside(root, rel)
            inspected_paths.append(path.relative_to(root).as_posix())
    else:
        inspected_paths = sorted(
            p for p in changed if Path(p).suffix.lower() in SOURCE_SUFFIXES)

    project_paths = [p for p in all_paths if p.endswith(".vcxproj")]
    xml_docs = []
    for rel in project_paths[:60]:
        xml_docs.append(xml_summary(root, rel))
        filters = rel + ".filters"
        if filters in all_paths:
            xml_docs.append(xml_summary(root, filters))

    items = []
    for rel in inspected_paths[:200]:
        item: dict = {"path": rel, "changed": rel in changed}
        try:
            path = inside(root, rel)
            item["exists"] = path.is_file()
            if path.is_file():
                item["current"] = file_metadata(path)
            item["baseline"] = base_metadata(root, base, rel)
            before = item["baseline"]
            now = item.get("current", {})
            item["bom_changed"] = (
                before.get("bom") != now.get("bom")
                if before and "bom" in before and "bom" in now else None)
            item["literal_project_entries"] = []
            for doc in xml_docs:
                for entry in doc["items"]:
                    if entry["repo_path"].casefold() == rel.casefold():
                        item["literal_project_entries"].append({
                            "project": doc["path"], "kind": entry["kind"],
                            "conditions": entry["conditions"],
                        })
        except (OSError, ValueError, RuntimeError) as exc:
            item["inspection_error"] = str(exc)
        items.append(item)

    hints = [
        "AGENTS.md", "DESIGN.md", ".github/copilot-instructions.md",
        ".ai-project/technical/repo_map.md", "scripts/check-bom.ps1",
        ".vscode/tasks.json", ".vscode/launch.json",
    ]
    guidance = [
        p for p in all_paths if Path(p).name in {"AGENTS.md", "DESIGN.md", "SKILL.md"}
        or p.endswith(".instructions.md") or p == ".github/copilot-instructions.md"
    ]
    scripts = [
        p for p in all_paths
        if Path(p).suffix.lower() in {".ps1", ".cmd", ".bat", ".py", ".sh"}
        and any(s in p.lower() for s in (
            "build", "test", "verify", "bom", "launch", "capture", "graphify"))
        and not p.startswith(".github/skills/senzan-investigation/scripts/")
    ]
    graphify_paths = [p for p in all_paths if "graphify" in p.lower()]
    # Avoid reporting huge item inventories; the useful matches are in inspected files.
    compact_projects = [{
        "path": doc["path"], "configurations": doc["configurations"],
        "literal_item_count": len(doc["items"]),
        "unresolved_item_count": len(doc["unresolved_items"]),
        "unresolved_items_sample": doc["unresolved_items"][:10],
        "imports": doc["imports"][:30], "note": doc["note"],
        **({"error": doc["error"]} if "error" in doc else {}),
    } for doc in xml_docs]
    def limited(values, cap=100):
        return {"total": len(values), "shown": values[:cap], "truncated": len(values) > cap}
    return {
        "schema": "senzan-repo-probe/1",
        "root": str(root), "head": head, "comparison_base": base,
        "read_only": True,
        "hints_are_not_confirmed_project_rules": {
            p: {"exists": inside(root, p).is_file()} for p in hints
        },
        "guidance_files": limited(guidance),
        "solutions": limited([p for p in all_paths if p.endswith((".sln", ".slnx"))]),
        "build_system_candidates": limited([
            p for p in all_paths if Path(p).name in {
                "CMakeLists.txt", "CMakePresets.json", "CMakeUserPresets.json",
                "Directory.Build.props", "Directory.Build.targets"
            }
        ]),
        "candidate_scripts_not_executed": limited(scripts),
        "graphify_path_candidates_not_executed": limited(graphify_paths),
        "changed_paths": limited(sorted(changed), 200),
        "projects": compact_projects,
        "project_scan_truncated": len(project_paths) > 60,
        "inspected_files": items,
        "file_scan_truncated": len(inspected_paths) > 200,
        "limitations": [
            "No script, build, test, game, GPU, or Graphify command was executed.",
            "No BOM does not identify the text encoding and is not itself an error.",
            "Literal .vcxproj/.filters entries do not prove configuration-specific compilation.",
            ".filters describes IDE organization, not an independent compilation requirement.",
            "Ignored files are not inventoried; candidate hints are checked explicitly.",
            "A missing matching item does not prove exclusion: imports, generators, and conditions need inspection.",
        ],
    }

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="Repository directory (default: current directory)")
    parser.add_argument("--base", default="HEAD", help="Baseline commit/ref; default HEAD")
    parser.add_argument("--path", action="append", default=None,
                        help="Inspect a repository-root-relative path; repeatable")
    args = parser.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    try:
        result = probe(Path(args.root), args.base, args.path)
    except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired) as exc:
        print(json.dumps({"error": str(exc)}, ensure_ascii=True, indent=2))
        return 2
    # ensure_ascii avoids invalid surrogates for unusual Git filenames on Windows.
    print(json.dumps(result, ensure_ascii=True, indent=2))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
