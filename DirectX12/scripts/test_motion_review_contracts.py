"""CPU checks for capture coverage and audit reuse; no Blender or game launch."""
import argparse
import ast
import hashlib
import json
import math
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch


SCRIPTS = Path(__file__).resolve().parent


def functions(filename, names, **environment):
    path = SCRIPTS / filename
    tree = ast.parse(path.read_text(encoding='utf-8-sig'))
    nodes = [node for node in tree.body if isinstance(node, ast.FunctionDef) and node.name in names]
    if len(nodes) != len(names):
        raise AssertionError('Missing tested definition')
    exec(compile(ast.Module(body=nodes, type_ignores=[]), str(path), 'exec'), environment)
    return environment


class MotionReviewTests(unittest.TestCase):
    def setUp(self):
        self.coverage = functions('verify_motion_probe_poses.py', ['validate_coverage'], math=math)['validate_coverage']
        self.manifest = {'clips': [{'clip': 'first'}, {'clip': 'second'}]}
        self.bones = ['player_Wast', 'player_Head', 'player_Hand_L', 'player_Hand_R', 'player_Toe_L', 'player_Toe_R']
        self.sequence = []
        for index in range(2):
            for time in (0.0, 0.5, 1.0):
                self.sequence.append(dict(frame=len(self.sequence), index=index, clip=['first', 'second'][index], time=time))
        self.sequence.append(dict(frame=6, index=0, clip='first', time=0.0))
        self.rows = [dict(**sample, bone=bone) for sample in self.sequence for bone in self.bones]

    def test_valid_sparse_and_full_capture(self):
        self.coverage(self.rows, self.manifest)
        self.coverage(self.rows, self.manifest, self.sequence)

    def test_duplicate_bone_cannot_replace_other_bones(self):
        rows = [dict(row) for row in self.rows]
        for row in rows[:6]:
            row['bone'] = self.bones[0]
        for sequence in (None, self.sequence):
            with self.assertRaises(ValueError):
                self.coverage(rows, self.manifest, sequence)

    def test_missing_bone_and_conflicting_frame(self):
        for rows in (self.rows[1:], [dict(row, index=1, clip='second') if row['bone'] == self.bones[0] else row for row in self.rows]):
            with self.assertRaises(ValueError):
                self.coverage(rows, self.manifest, self.sequence)

    def test_sequence_identity_and_finite_time(self):
        for sequence in (self.sequence[:-1], self.sequence + [self.sequence[0]],
                         [dict(row, time=0.25) if row['frame'] == 1 else row for row in self.sequence]):
            with self.assertRaises(ValueError):
                self.coverage(self.rows, self.manifest, sequence)
        for value in (math.nan, math.inf, -1.0):
            rows = [dict(row, time=value) if row['frame'] == 1 else row for row in self.rows]
            with self.assertRaises(ValueError):
                self.coverage(rows, self.manifest)

    def test_sparse_repeated_time_is_not_three_poses(self):
        rows = [dict(row, time=0.0) for row in self.rows]
        with self.assertRaises(ValueError):
            self.coverage(rows, self.manifest)

    def test_provenance_covers_inputs_options_and_checker(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            paths = {name: root / name for name in ('skeleton', 'clip', 'audit', 'grip', 'retarget', 'import', 'reader')}
            for name, path in paths.items():
                path.write_text(name)
            env = dict(Path=Path, hashlib=hashlib, __file__=str(paths['audit']))
            for name, filename in (('adjust_player_sword_grip', 'grip'), ('analyze_dual_sword_retarget', 'retarget'),
                                   ('import_mixamo', 'import'), ('make_player_run_hybrid', 'reader')):
                env[name] = SimpleNamespace(__file__=str(paths[filename]))
            provenance = functions('audit_player_head_sword.py', ['input_provenance'], **env)['input_provenance']
            original = provenance(paths['skeleton'], paths['clip'], fast=True, pose_samples=True)
            self.assertEqual(original, provenance(paths['skeleton'], paths['clip'], fast=True, pose_samples=True))
            self.assertNotEqual(original, provenance(paths['skeleton'], paths['clip'], fast=False, pose_samples=True))
            for path in paths.values():
                previous = path.read_bytes()
                path.write_bytes(previous + b' changed')
                self.assertNotEqual(original, provenance(paths['skeleton'], paths['clip'], fast=True, pose_samples=True))
                path.write_bytes(previous)

    def test_pack_rejects_stale_cache_before_playlist_annotation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            manifest_path = root / 'DirectX12/Data/Json/Debug/PlayerMotionPlaylist.json'
            manifest_path.parent.mkdir(parents=True)
            original = json.dumps({'clips': [{'clip': 'first'}]})
            manifest_path.write_text(original)
            output = root / 'audit'
            output.mkdir()
            (output / 'first.json').write_text(json.dumps({'clip': 'old', 'samples': 3, 'crossing_samples': {}}))
            leaf = SimpleNamespace(input_provenance=lambda *a, **kw: {'sha256': 'new'}, main=lambda: self.fail('Unexpected regeneration'))
            main = functions('audit_dual_sword_pack.py', ['main'], argparse=argparse, Path=Path,
                             json=json, sys=sys, audit_player_head_sword=leaf)['main']
            with patch.object(sys, 'argv', ['audit', '--', '--project', str(root), '--output', str(output), '--annotate-playlist']):
                with self.assertRaisesRegex(ValueError, 'Stale audit'):
                    main()
            self.assertEqual(original, manifest_path.read_text())
            self.assertFalse((output / 'summary.json').exists())

    def test_forward_metrics_use_same_axis(self):
        tree = ast.parse((SCRIPTS / 'analyze_dual_sword_retarget.py').read_text(encoding='utf-8-sig'))
        expressions = {}
        for node in ast.walk(tree):
            if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute) and node.func.attr == 'append':
                target = node.func.value
                if isinstance(target, ast.Subscript) and isinstance(target.slice, ast.Constant):
                    if target.slice.value in ('source_hand_forward', 'target_hand_forward'):
                        expressions[target.slice.value] = ast.Expression(node.args[0])
        self.assertEqual(len(expressions), 2)
        for offset in (-2.0, 0.0, 3.0):
            source = {'w': SimpleNamespace(z=offset / 2), 'chest': SimpleNamespace(z=0.0)}
            target = {'w': SimpleNamespace(z=offset), 'chest': SimpleNamespace(z=0.0)}
            env = dict(source_positions=source, target_positions=target, wrist='w', scale=2.0)
            values = [eval(compile(expr, '<actual forward expression>', 'eval'), env) for expr in expressions.values()]
            self.assertEqual(values, [offset, offset])


if __name__ == '__main__':
    unittest.main()
