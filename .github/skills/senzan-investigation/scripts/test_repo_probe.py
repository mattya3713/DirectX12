#!/usr/bin/env python3
"""Exercise repo_probe in disposable Git repositories, never the working project."""
from pathlib import Path
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

from repo_probe import metadata, probe

class ProbeTests(unittest.TestCase):
    def setUp(self):
        if not shutil.which("git"):
            self.skipTest("Git not installed")
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.git("init")
        self.git("config", "user.name", "Skill Test")
        self.git("config", "user.email", "skill-test@example.invalid")
        (self.root / "src").mkdir()
        (self.root / "src/main.cpp").write_bytes(b"\xef\xbb\xbfint main() { return 0; }\r\n")
        (self.root / "Game.vcxproj").write_text(
            '<?xml version="1.0" encoding="utf-8"?>'
            '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">'
            '<ItemGroup><ProjectConfiguration Include="Debug|x64" />'
            '<ProjectConfiguration Include="Release|x64" /></ItemGroup>'
            '<ItemGroup Condition="\'$(Configuration)\'==\'Debug\'">'
            '<ClCompile Include="src\\main.cpp" /></ItemGroup>'
            '<ItemGroup><ClCompile Include="$(GeneratedDir)\\gen.cpp" /></ItemGroup>'
            '<Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />'
            '</Project>', encoding="utf-8")
        (self.root / "Game.vcxproj.filters").write_text(
            '<Project><ItemGroup><ClCompile Include="src\\main.cpp">'
            '<Filter>Source Files</Filter></ClCompile></ItemGroup></Project>',
            encoding="utf-8")
        self.git("add", ".")
        self.git("commit", "-m", "baseline")

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args):
        return subprocess.run(
            ["git", "-C", str(self.root), *args], check=True,
            capture_output=True, timeout=10).stdout

    def find_file(self, result, path):
        return next(x for x in result["inspected_files"] if x["path"] == path)

    def test_clean_inventory(self):
        result = probe(self.root)
        self.assertEqual(result["changed_paths"]["shown"], [])
        project = next(p for p in result["projects"] if p["path"] == "Game.vcxproj")
        self.assertIn("Debug|x64", project["configurations"])
        self.assertEqual(project["unresolved_item_count"], 1)

    def test_bom_change_and_literal_entries(self):
        (self.root / "src/main.cpp").write_bytes(b"int main() { return 1; }\n")
        item = self.find_file(probe(self.root), "src/main.cpp")
        self.assertTrue(item["bom_changed"])
        self.assertEqual(item["baseline"]["bom"], "UTF-8")
        self.assertEqual(item["current"]["bom"], "none")
        self.assertEqual(len(item["literal_project_entries"]), 2)
        entry = next(e for e in item["literal_project_entries"] if e["project"] == "Game.vcxproj")
        self.assertTrue(entry["conditions"])

    def test_untracked_unicode_space_path(self):
        name = "src/新しい ヘッダー.h"
        (self.root / name).write_text("#pragma once\n", encoding="utf-8")
        item = self.find_file(probe(self.root), name)
        self.assertIsNone(item["baseline"])
        self.assertEqual(item["literal_project_entries"], [])

    def test_staged_change_even_when_worktree_matches_head(self):
        original = (self.root / "src/main.cpp").read_bytes()
        (self.root / "src/main.cpp").write_bytes(b"int main() { return 9; }\n")
        self.git("add", "src/main.cpp")
        (self.root / "src/main.cpp").write_bytes(original)
        result = probe(self.root)
        self.assertIn("src/main.cpp", result["changed_paths"]["shown"])

    def test_deleted_file(self):
        (self.root / "src/main.cpp").unlink()
        item = self.find_file(probe(self.root), "src/main.cpp")
        self.assertFalse(item["exists"])
        self.assertEqual(item["baseline"]["bom"], "UTF-8")

    def test_selected_clean_path(self):
        item = self.find_file(probe(self.root, selected=["src/main.cpp"]), "src/main.cpp")
        self.assertFalse(item["changed"])
        self.assertFalse(item["bom_changed"])

    def test_reject_outside_path(self):
        with self.assertRaises(ValueError):
            probe(self.root, selected=["../outside.cpp"])

    def test_invalid_base_fails(self):
        with self.assertRaises(RuntimeError):
            probe(self.root, base_arg="this-ref-does-not-exist")

    def test_malformed_xml_is_reported(self):
        (self.root / "Game.vcxproj").write_text("<Project><broken>", encoding="utf-8")
        result = probe(self.root)
        project = next(p for p in result["projects"] if p["path"] == "Game.vcxproj")
        self.assertIn("error", project)

    def test_baseline_commit(self):
        old = self.git("rev-parse", "HEAD").decode().strip()
        (self.root / "src/new.h").write_text("#pragma once\n", encoding="utf-8")
        self.git("add", ".")
        self.git("commit", "-m", "add header")
        result = probe(self.root, base_arg=old)
        self.assertIn("src/new.h", result["changed_paths"]["shown"])

    def test_cli_outputs_json_and_preserves_repository(self):
        before = self.git("status", "--porcelain=v1")
        proc = subprocess.run(
            [sys.executable, "-S", str(Path(__file__).with_name("repo_probe.py")),
             "--root", str(self.root)],
            capture_output=True, timeout=20, check=True)
        data = json.loads(proc.stdout)
        self.assertTrue(data["read_only"])
        self.assertEqual(before, self.git("status", "--porcelain=v1"))

    def test_unborn_repository(self):
        other = self.root / "new-repository"
        other.mkdir()
        subprocess.run(["git", "-C", str(other), "init"], check=True,
                       capture_output=True, timeout=10)
        (other / "test.cpp").write_text("int value = 1;\n", encoding="utf-8")
        result = probe(other)
        self.assertIsNone(result["head"])
        self.assertIn("test.cpp", result["changed_paths"]["shown"])

class MetadataTests(unittest.TestCase):
    def test_utf32_is_not_misclassified_as_utf16(self):
        self.assertEqual(metadata(b"\xff\xfe\0\0", 4)["bom"], "UTF-32LE")

    def test_no_bom_is_not_encoding_guess(self):
        result = metadata(b"abc\r\ndef\n", 9)
        self.assertEqual(result["bom"], "none")
        self.assertEqual(result["encoding_without_bom"], "not inferred")
        self.assertEqual(result["sample_newlines"]["crlf"], 1)
        self.assertEqual(result["sample_newlines"]["lf_only"], 1)

if __name__ == "__main__":
    unittest.main(verbosity=2)
