"""Audit three poses per playlist clip; retain witnesses, not a full-motion proof."""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import audit_player_head_sword


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--annotate-playlist', action='store_true')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    args.output.mkdir(parents=True, exist_ok=True)
    root = args.project / 'DirectX12'
    manifest = json.loads((root / 'Data/Json/Debug/PlayerMotionPlaylist.json').read_text())
    results = []
    for index, entry in enumerate(manifest['clips']):
        report_path = args.output / (entry['clip'] + '.json')
        skeleton_path = root / 'Data/Model/mmdl/mskin/player.mskn'
        clip_path = root / 'Data/Model/mmdl/mstc' / ('player__' + entry['clip'] + '.mclp')
        provenance = audit_player_head_sword.input_provenance(skeleton_path, clip_path, fast=True, pose_samples=True)
        if report_path.exists():
            report = json.loads(report_path.read_text())
            if report.get('provenance') != provenance or Path(report.get('clip', '')).resolve() != clip_path.resolve():
                raise ValueError(f'Stale audit report; use a new output directory: {report_path}')
        if not report_path.exists():
            sys.argv = ['audit', '--', '--skeleton', str(skeleton_path), '--clip', str(clip_path),
                        '--output', str(report_path), '--fast', '--pose-samples']
            audit_player_head_sword.main()
        report = json.loads(report_path.read_text())
        results.append({'clip': entry['clip'], 'samples': report['samples'],
                        'crossing_samples': report['crossing_samples']})
        print(f"PACK_AUDIT {index + 1}/{len(manifest['clips'])} {entry['clip']}", flush=True)
    summary = {'scope': 'First/middle/last pose only; not full-motion collision proof.',
               'clips': results, 'warning_clips': sum(any(item['crossing_samples'].values()) for item in results)}
    (args.output / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    if args.annotate_playlist:
        by_name = {entry['clip']: entry for entry in results}
        for entry in manifest['clips']:
            entry['head_sword_review'] = any(by_name[entry['clip']]['crossing_samples'].values())
        manifest['head_sword_check_scope'] = summary['scope']
        (root / 'Data/Json/Debug/PlayerMotionPlaylist.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    print('PACK_AUDIT_COMPLETE', len(results), 'warnings', summary['warning_clips'], flush=True)


if __name__ == '__main__':
    main()
