"""Local, source-only Graphify entry point for Senzan."""

import argparse
import contextlib
from collections import Counter
from datetime import datetime, timezone
import hashlib
import io
from importlib.metadata import version
import json
import os
from pathlib import Path
import sys
import uuid


PACKAGE_VERSION = "0.9.100"
REPO = Path(__file__).resolve().parents[3]
SOURCE_ROOTS = (
    "DirectX12/SourceCode", "DirectX12/Tools/DebugBridge",
    "DirectX12/Tools/Graphify", "DirectX12/scripts",
)
EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".py", ".ps1"}
SKIP_DIRS = {".git", "__pycache__", "node_modules", "bin", "obj", "x64", ".venv"}
STATE_REL = ".ai-project/technical/graphify"


def checked_path(root, relative):
    if root.is_symlink() or root.is_junction():
        raise ValueError(f"Root must not be a link: {root}")
    relative = Path(relative)
    if relative.is_absolute() or relative.drive or ".." in relative.parts:
        raise ValueError(f"Unsafe relative path: {relative}")
    current = root
    for part in relative.parts:
        current = current / part
        if current.is_symlink() or current.is_junction():
            raise ValueError(f"Links are not allowed: {current}")
    if not current.resolve().is_relative_to(root.resolve()):
        raise ValueError(f"Path escapes root: {relative}")
    return current


def collect_sources(root):
    found = []
    for relative in SOURCE_ROOTS:
        source = checked_path(root, relative)
        if not source.is_dir():
            continue
        for directory, dirs, names in os.walk(source, followlinks=False):
            base = Path(directory)
            dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS
                             and not (base / d).is_symlink() and not (base / d).is_junction())
            for name in sorted(names):
                path = base / name
                if path.suffix.lower() in EXTENSIONS:
                    checked_path(root, path.relative_to(root))
                    found.append(path)
    return sorted(found)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def fingerprint(root):
    return {p.relative_to(root).as_posix(): digest(p.read_bytes()) for p in collect_sources(root)}


def write_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def require_version():
    actual = version("graphifyy")
    if actual != PACKAGE_VERSION:
        raise RuntimeError(f"Expected graphifyy {PACKAGE_VERSION}, found {actual}. Run setup.")


def block_network(event, args):
    if event in {"socket.connect", "socket.getaddrinfo", "socket.gethostbyname", "socket.sendto"}:
        raise RuntimeError("Network access is disabled in the Senzan Graphify adapter.")


def state_dir(root):
    return checked_path(root, STATE_REL)


def current_graph(root):
    state = state_dir(root)
    pointer = json.loads(checked_path(state, "current.json").read_text(encoding="utf-8"))
    run = checked_path(state, pointer["run"])
    manifest = json.loads(checked_path(run, "manifest.json").read_text(encoding="utf-8"))
    if manifest.get("adapter_sha256") != digest(Path(__file__).read_bytes()):
        raise RuntimeError("Graph adapter changed; rebuild the graph.")
    if manifest.get("graphify_version") != PACKAGE_VERSION:
        raise RuntimeError("Graph package version changed; rebuild the graph.")
    if manifest["sources"] != fingerprint(root):
        raise RuntimeError("Graph is stale (source added, changed or deleted); run build.")
    graph = checked_path(run, "graphify-out/graph.json")
    if digest(graph.read_bytes()) != manifest["graph_sha256"]:
        raise RuntimeError("Graph integrity check failed; rebuild the graph.")
    return run, graph, manifest


def build_graph(root):
    from graphify.extract import extract
    from graphify.build import build_from_json
    from graphify.cluster import cluster, score_all, label_communities_by_hub
    from graphify.analyze import god_nodes, surprising_connections, suggest_questions
    from graphify.export import to_json
    from graphify.exporters.html import to_html
    from graphify.report import generate

    started = datetime.now(timezone.utc)
    state = state_dir(root)
    run = checked_path(state, "runs/" + started.strftime("%Y%m%dT%H%M%SZ") + "-" + uuid.uuid4().hex[:8])
    snapshot = run / "input"
    out = run / "graphify-out"
    snapshot.mkdir(parents=True)
    out.mkdir()
    sources = {}
    for path in collect_sources(root):
        relative = path.relative_to(root)
        data = path.read_bytes()
        sources[relative.as_posix()] = digest(data)
        target = snapshot / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    if not sources:
        raise RuntimeError("No allowed source files found.")
    paths = [snapshot / p for p in sources]
    print(f"Extracting {len(paths)} source files locally (one worker).", flush=True)
    diagnostics = io.StringIO()
    with contextlib.redirect_stderr(diagnostics):
        extraction = extract(paths, root=snapshot, cache_root=run, parallel=False, max_workers=1)
        graph = build_from_json(extraction, root=snapshot, directed=True, dedup=False)
    warning_text = diagnostics.getvalue()
    (out / "extraction-warnings.log").write_text(warning_text, encoding="utf-8")
    print(warning_text, end="", file=sys.stderr)
    if not graph:
        raise RuntimeError("Extraction produced no nodes; previous graph retained.")
    communities = cluster(graph)
    labels = label_communities_by_hub(graph, communities)
    if not to_json(graph, communities, str(out / "graph.json"), community_labels=labels):
        raise RuntimeError("Graphify refused graph export.")
    html_written = to_html(graph, communities, str(out / "graph.html"),
                           community_labels=labels, node_limit=1500)
    failed = [Path(p).relative_to(snapshot).as_posix() for p in extraction.get("failed_sources", [])]
    skipped = [Path(p).relative_to(snapshot).as_posix() for p in extraction.get("skipped_sources", [])]
    covered = {n.get("source_file") for n in extraction["nodes"]}
    uncovered = sorted(set(sources) - covered)
    health = {
        "raw_nodes": len(extraction["nodes"]), "raw_edges": len(extraction["edges"]),
        "built_nodes": graph.number_of_nodes(), "built_edges": graph.number_of_edges(),
        "note": "Simple directed graph can collapse parallel relations; raw and built counts differ.",
    }
    counts = Counter(d.get("confidence", "UNSPECIFIED") for _, _, d in graph.edges(data=True))
    manifest = {
        "schema": "senzan-graphify-v1", "created_utc": started.isoformat(),
        "graphify_version": PACKAGE_VERSION, "adapter_sha256": digest(Path(__file__).read_bytes()),
        "sources": sources, "roots": list(SOURCE_ROOTS),
        "nodes": graph.number_of_nodes(), "edges": graph.number_of_edges(),
        "communities": len(communities), "confidence": dict(counts),
        "failed_sources": failed, "skipped_sources": skipped, "uncovered_sources": uncovered,
        "graph_health": health, "input_tokens": extraction["input_tokens"],
        "extraction_warnings": warning_text,
        "output_tokens": extraction["output_tokens"], "html_written": html_written,
        "graph_sha256": digest((out / "graph.json").read_bytes()),
    }
    report = generate(graph, communities, score_all(graph, communities), labels,
                      god_nodes(graph), surprising_connections(graph, communities),
                      {"total_files": len(paths), "total_words": sum(len(p.read_text(encoding="utf-8-sig").split()) for p in paths)},
                      {"input": 0, "output": 0}, root.name,
                      suggested_questions=suggest_questions(graph, communities, labels))
    report += "\n## Senzan adapter boundaries\n\n"
    report += "Local AST only; no model calls. Static edges are not runtime proof, test results or profiling results.\n"
    report += "Virtual dispatch, templates, macros and ServiceLocator paths can be missing or ambiguous.\n"
    report += "Source snapshot only; assets, shaders, documents, external evidence and build outputs excluded.\n"
    report += "HTML uses the upstream vis-network CDN; JSON/report/CLI work without it. HTML was not visually verified.\n"
    report += f"\nFailed files: {len(failed)}; intentionally skipped: {len(skipped)}; without nodes: {len(uncovered)}.\n"
    report += f"\nBuild accounting: `{json.dumps(health, ensure_ascii=False)}`\n"
    report += "\n### Extraction warnings\n\n```text\n" + (warning_text or "None reported.\n") + "```\n"
    report += "\n### Test discovery candidates (not test execution)\n\n"
    tests = [p for p in sources if Path(p).stem.lower().startswith("test_") or "test" in Path(p).stem.lower()]
    report += "\n".join(f"- `{p}`" for p in tests) + "\n"
    report += "\n### Profiling entry candidates (not measured hotspots)\n\n"
    report += "\n".join(f"- `{p}`" for p in sources if "profil" in Path(p).stem.lower()) + "\n"
    (out / "GRAPH_REPORT.md").write_text(report, encoding="utf-8")
    write_json(run / "manifest.json", manifest)
    if fingerprint(root) != sources:
        raise RuntimeError("Sources changed during build; previous graph retained. Retry after editing stops.")
    temporary = state / f"current-{uuid.uuid4().hex}.tmp"
    write_json(temporary, {"run": run.relative_to(state).as_posix()})
    temporary.replace(state / "current.json")
    print(json.dumps({"run": str(run), **{k: manifest[k] for k in
          ("nodes", "edges", "communities", "confidence", "failed_sources", "uncovered_sources", "input_tokens", "output_tokens")}}, indent=2))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("build", "status", "query", "explain", "affected", "path"))
    parser.add_argument("text", nargs="?")
    parser.add_argument("target", nargs="?")
    parser.add_argument("--depth", type=int, choices=range(1, 6), default=2)
    options = parser.parse_args(argv)
    os.environ["GRAPHIFY_OUT"] = "graphify-out"
    os.environ["GRAPHIFY_NO_AUTO_REFRESH"] = "1"
    os.environ["GRAPHIFY_NO_TIPS"] = "1"
    os.environ["GRAPHIFY_QUERY_LOG_DISABLE"] = "1"
    sys.addaudithook(block_network)
    require_version()
    if options.action == "build":
        build_graph(REPO)
        return 0
    run, graph, manifest = current_graph(REPO)
    if options.action == "status":
        print(json.dumps({"fresh": True, "run": str(run), "source_files": len(manifest["sources"]),
                          "nodes": manifest["nodes"], "edges": manifest["edges"],
                          "failed_sources": manifest["failed_sources"],
                          "uncovered_sources": manifest["uncovered_sources"],
                          "extraction_warnings": manifest.get("extraction_warnings", "")}, indent=2))
        return 0
    if not options.text or options.text.startswith("-"):
        parser.error("A symbol name, source path or question is required.")
    args = ["graphify", options.action, options.text]
    if options.action == "path":
        if not options.target or options.target.startswith("-"):
            parser.error("path needs a second symbol name.")
        args.append(options.target)
    if options.action == "query":
        args.extend(["--budget", "1800"])
    if options.action == "affected":
        args.extend(["--depth", str(options.depth)])
    args.extend(["--graph", str(graph)])
    # Use only local read/query commands, without upstream installation hooks.
    from graphify.cli import dispatch_command
    old_argv = sys.argv
    try:
        sys.argv = args
        dispatch_command(options.action)
    finally:
        sys.argv = old_argv
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, RuntimeError) as error:
        print(f"Graphify: {error}", file=sys.stderr)
        sys.exit(2)
