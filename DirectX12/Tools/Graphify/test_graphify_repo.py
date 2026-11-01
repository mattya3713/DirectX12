import contextlib
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import graphify_repo as qa


class GraphifyAdapterTests(unittest.TestCase):
    def setUp(self):
        temp_root = qa.checked_path(qa.REPO, qa.STATE_REL + "/test-temp")
        temp_root.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(dir=temp_root)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / "DirectX12/SourceCode/Player.cpp"
        self.source.parent.mkdir(parents=True)
        self.source.write_text("void PlayerUpdate() {}\n", encoding="utf-8")

    def make_current(self):
        state = qa.state_dir(self.root)
        run = state / "runs/fixture"
        out = run / "graphify-out"
        out.mkdir(parents=True)
        graph = out / "graph.json"
        graph.write_text('{"nodes": []}', encoding="utf-8")
        manifest = {"sources": qa.fingerprint(self.root), "graphify_version": qa.PACKAGE_VERSION,
                    "adapter_sha256": qa.digest(Path(qa.__file__).read_bytes()),
                    "graph_sha256": qa.digest(graph.read_bytes())}
        qa.write_json(run / "manifest.json", manifest)
        qa.write_json(state / "current.json", {"run": "runs/fixture"})
        return graph

    def test_only_allowlisted_code(self):
        for relative in ("Data/secret.cpp", ".ai-project/technical/evidence/secret.py",
                         "DirectX12/SourceCode/token.key", "DirectX12/SourceCode/secret.env",
                         "DirectX12/SourceCode/x64/generated.cpp"):
            path = self.root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("not indexed", encoding="utf-8")
        self.assertEqual(qa.collect_sources(self.root), [self.source])

    def test_reject_escape(self):
        for path in ("../outside", str(self.root / "absolute")):
            with self.subTest(path=path), self.assertRaises(ValueError):
                qa.checked_path(self.root, path)

    def test_junction_root_is_rejected(self):
        original = Path.is_junction
        with patch.object(Path, "is_junction", lambda p: p == self.source.parent or original(p)):
            with self.assertRaises(ValueError):
                qa.collect_sources(self.root)

    def test_nested_junction_is_not_walked(self):
        child = self.source.parent / "external"
        child.mkdir()
        (child / "hidden.cpp").write_text("void Hidden() {}", encoding="utf-8")
        original = Path.is_junction
        with patch.object(Path, "is_junction", lambda p: p == child or original(p)):
            self.assertEqual(qa.collect_sources(self.root), [self.source])

    def test_fresh_graph(self):
        expected = self.make_current()
        self.assertEqual(qa.current_graph(self.root)[1], expected)

    def test_reject_changed_added_deleted_source(self):
        self.make_current()
        self.source.write_text("void NewBehavior() {}", encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "stale"):
            qa.current_graph(self.root)
        self.source.write_text("void PlayerUpdate() {}\n", encoding="utf-8")
        added = self.source.parent / "New.cpp"
        added.write_text("void Added() {}", encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "stale"):
            qa.current_graph(self.root)
        added.unlink()
        self.source.unlink()
        with self.assertRaisesRegex(RuntimeError, "stale"):
            qa.current_graph(self.root)

    def test_reject_corrupt_graph(self):
        graph = self.make_current()
        graph.write_text("changed", encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "integrity"):
            qa.current_graph(self.root)

    def test_reject_unsafe_pointer(self):
        self.make_current()
        qa.write_json(qa.state_dir(self.root) / "current.json", {"run": "../../outside"})
        with self.assertRaises(ValueError):
            qa.current_graph(self.root)

    def test_build_during_source_change_retains_previous_pointer(self):
        self.make_current()
        pointer = qa.state_dir(self.root) / "current.json"
        before = pointer.read_bytes()
        with patch.object(qa, "fingerprint", return_value={}), contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaisesRegex(RuntimeError, "Sources changed during build"):
                qa.build_graph(self.root)
        self.assertEqual(pointer.read_bytes(), before)

    def test_no_remote_or_install_actions(self):
        for action in ("install", "extract", "label", "provider", "global", "watch", "add"):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                qa.main([action])

    def test_network_guard(self):
        for event in ("socket.connect", "socket.getaddrinfo", "socket.sendto"):
            with self.assertRaisesRegex(RuntimeError, "Network access is disabled"):
                qa.block_network(event, ())
        qa.block_network("open", ())

    def test_network_guard_in_process(self):
        code = ("import sys, socket; from graphify_repo import block_network; "
                "sys.addaudithook(block_network); socket.create_connection(('127.0.0.1', 9))")
        result = subprocess.run([sys.executable, "-c", code], cwd=Path(qa.__file__).parent,
                                capture_output=True, text=True, timeout=10)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Network access is disabled", result.stderr)

    def test_real_cpp_extraction_and_direction(self):
        from graphify.extract import extract
        from graphify.build import build_from_json
        self.source.write_text("void Target() {}\nvoid Caller() { Target(); }\n", encoding="utf-8")
        extraction = extract([self.source], root=self.root, cache_root=self.root / "cache", parallel=False)
        graph = build_from_json(extraction, root=self.root, directed=True, dedup=False)
        calls = [(graph.nodes[a]["label"], graph.nodes[b]["label"]) for a, b, d in graph.edges(data=True)
                 if d.get("relation") == "calls"]
        self.assertIn(("Caller()", "Target()"), calls)
        self.assertNotIn(("Target()", "Caller()"), calls)
        self.assertEqual(extraction["input_tokens"] + extraction["output_tokens"], 0)


if __name__ == "__main__":
    unittest.main()
