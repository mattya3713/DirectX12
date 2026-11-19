import argparse
import csv
import html
import json
import math
import sys
from pathlib import Path

from analyze_qa import analyze, captured_steps


def decode_frame_marker(image):
    width, height = image.size
    if width < 160 or height < 18:
        raise ValueError('Image is too small for the frame marker')
    red, green, blue = image.getpixel((width - 157, 13))[:3]
    if red < 240 or green > 20 or blue < 240:
        raise ValueError('Rendered frame marker is missing')
    value = 0
    for bit in range(16):
        pixel = image.getpixel((width - 149 + bit * 8, 13))[:3]
        if min(pixel) >= 240:
            value |= 1 << bit
        elif max(pixel) > 20:
            raise ValueError('Rendered frame marker has an invalid bit')
    return value


def visual_report(run_dir, case):
    run = Path(run_dir).resolve()
    numeric = analyze(run, case)
    notes = []
    frames = []
    try:
        summary = json.loads((run / 'summary.json').read_text(encoding='utf-8-sig'))
        with (run / 'game' / 'states.csv').open(encoding='utf-8-sig', newline='') as f:
            states = list(csv.DictReader(f))
        with (run / 'game' / 'fixed_steps.csv').open(encoding='utf-8-sig', newline='') as f:
            steps = list(csv.DictReader(f))
        with (run / 'game' / 'captures.csv').open(encoding='utf-8-sig', newline='') as f:
            captures = list(csv.DictReader(f))
        expected = captured_steps(run, summary, steps)
        if not expected or len(states) != len(steps) or len(expected) != len(captures) or len(states) != summary.get('stepsRequested'):
            raise ValueError('Capture or row counts do not match the requested steps')
        try:
            from PIL import Image, ImageStat
            pillow = True
        except ImportError:
            pillow = False
            notes.append({'kind': 'unavailable', 'message': 'Pillow unavailable; image-content checks were not performed'})
        marker_required = summary.get('frameMarker') == 'magenta16-v1'
        if marker_required and not pillow:
            raise ValueError('Pillow is required to verify the rendered frame marker')
        for i, capture in zip(sorted(expected), captures):
            state, step = states[i], steps[i]
            name = f'{i:04d}.png'
            elapsed = float(state['elapsed'])
            image = run / 'game' / name
            if (int(state['frame']) != i or int(step['step']) != i or int(capture['frame']) != i
                    or capture['filename'] != name or not math.isfinite(elapsed)
                    or not math.isfinite(float(capture['elapsed']))
                    or abs(elapsed - float(capture['elapsed'])) > 1e-6 or not image.is_file()):
                raise ValueError(f'Frame {i}: image, index, or time evidence mismatch')
            if pillow:
                with Image.open(image) as source:
                    rgb = source.convert('RGB')
                    if marker_required and decode_frame_marker(rgb) != i:
                        raise ValueError(f'Frame {i}: rendered marker does not match recorded frame')
                    sample = rgb.resize((128, 72))
                    stat = ImageStat.Stat(sample)
                    if max(stat.mean) < 3 and max(stat.stddev) < 3:
                        notes.append({'kind': 'candidate', 'step': i, 'message': 'Nearly black full image; review for intended fades and overlays'})
            frames.append({'step': i, 'elapsed': elapsed, 'image': 'game/' + name,
                           'state': state, 'input': step})
        return {'status': 'review_required', 'run': str(run), 'numeric': numeric, 'hz': summary.get('hz', 30),
                'visual': {'status': 'review_required', 'automated_checks': 'near-black full image' if pillow else 'unavailable',
                           'rendered_frame_identity': 'verified' if marker_required else 'unverified',
                           'notes': notes, 'frames': frames, 'skipped_steps': len(steps) - len(expected),
                           'limits': ('Rendered frame numbers were decoded from pixels and matched to records. Pose quality and collision timing require separate review.'
                                      if marker_required else 'Image and recorded state share frame identifiers; pixel-to-state timing is not independently verified. Visual quality requires review.')}}
    except (OSError, ValueError, KeyError, TypeError, csv.Error) as exc:
        return {'status': 'inconclusive', 'run': str(run), 'numeric': numeric,
                'visual': {'status': 'inconclusive', 'notes': [{'kind': 'evidence', 'message': str(exc)}], 'frames': [],
                           'limits': 'Missing or invalid image evidence is not a visual pass.'}}


def write_review(run_dir, result):
    run = Path(run_dir).resolve()
    report = run / 'visual_review.json'
    page = run / 'visual_review.html'
    if report.exists() or page.exists():
        raise FileExistsError('Visual review already exists; preserve the original evidence')
    data = json.dumps(result, ensure_ascii=False).replace('<', '\\u003c')
    title = html.escape(str(result.get('run', '')))
    content = '''<!doctype html><html lang="ja"><meta charset="utf-8"><title>閃斬 QA</title>
<style>body{background:#16191e;color:#eee;font:16px sans-serif;margin:24px}img{max-width:100%;max-height:70vh}button,input{font-size:16px}pre{white-space:pre-wrap} .warn{color:#ffcf77}</style>
<h1>画面と数値の確認</h1><p class="warn">画面品質は未判定。画像の番号検査と、見た目・当たり判定の品質は別に確認します。</p>
<p>''' + title + '''</p><p id="status"></p><button id="prev">前</button> <button id="play">再生</button> <button id="next">次</button> <input id="slider" type="range" min="0" value="0"> <span id="label"></span><br><img id="frame" alt="記録画像"><pre id="details"></pre><h2>数値の期待値と実測値</h2><pre id="checks"></pre><h2>画像の異常候補</h2><pre id="notes"></pre>
<script>const data=''' + data + '''; const frames=data.visual.frames; let i=0,timer=null;
const slider=document.getElementById('slider'),img=document.getElementById('frame');slider.max=Math.max(0,frames.length-1);
function show(){if(!frames.length){document.getElementById('label').textContent='画像なし';return}const f=frames[i];img.src=f.image;slider.value=i;document.getElementById('label').textContent=`${i+1}/${frames.length} step ${f.step} / ${f.elapsed.toFixed(3)}秒`;document.getElementById('details').textContent=JSON.stringify({state:f.state,input:f.input},null,2)}
document.getElementById('status').textContent='数値判定: '+data.numeric.status+' / 画面: '+data.visual.status+' / 画像内番号: '+(data.visual.rendered_frame_identity||'unverified');
if(data.visual.skipped_steps)document.getElementById('status').textContent+=' / 計画スキップ: '+data.visual.skipped_steps+'（未観測）';
document.getElementById('checks').textContent=JSON.stringify({checks:data.numeric.check_results,findings:data.numeric.findings},null,2);
document.getElementById('notes').textContent=JSON.stringify(data.visual.notes,null,2);
document.getElementById('prev').onclick=()=>{i=Math.max(0,i-1);show()};document.getElementById('next').onclick=()=>{i=Math.min(frames.length-1,i+1);show()};slider.oninput=()=>{i=Number(slider.value);show()};
function playNext(){if(i>=frames.length-1){timer=null;return}const delay=1000*(frames[i+1].step-frames[i].step)/(data.hz||30);timer=setTimeout(()=>{i++;show();playNext()},delay)}
document.getElementById('play').onclick=()=>{if(timer){clearTimeout(timer);timer=null;return}playNext()};show();</script></html>'''
    with report.open('x', encoding='utf-8') as f:
        json.dump(result, f, ensure_ascii=False, indent=2)
        f.write('\n')
    with page.open('x', encoding='utf-8') as f:
        f.write(content)
    return str(report), str(page)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('run')
    parser.add_argument('case')
    args = parser.parse_args()
    try:
        case = json.loads(Path(args.case).read_text(encoding='utf-8-sig'))
        result = visual_report(args.run, case)
        report, page = write_review(args.run, result)
        print(json.dumps({'status': result['status'], 'numeric_status': result['numeric']['status'],
                          'visual_status': result['visual']['status'], 'notes': result['visual']['notes'],
                          'frames': len(result['visual']['frames']), 'report': report, 'page': page}, ensure_ascii=False, indent=2))
        return 0 if result['visual']['status'] == 'review_required' else 2
    except (OSError, ValueError, TypeError) as exc:
        print(json.dumps({'status': 'inconclusive', 'error': str(exc)}, ensure_ascii=False))
        return 2


if __name__ == '__main__':
    sys.exit(main())
