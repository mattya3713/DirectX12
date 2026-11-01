import hashlib
import json
import math
from pathlib import Path

from PIL import Image, ImageDraw

from visual_qa import decode_frame_marker, visual_report


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def rectangle(value, size):
    if (not isinstance(value, list) or len(value) != 4 or
            any(type(v) not in (int, float) or not math.isfinite(v) for v in value)):
        raise ValueError('Invalid UI rectangle')
    x, y, w, h = value
    if min(x, y) < 0 or min(w, h) <= 0 or x + w > size[0] or y + h > size[1]:
        raise ValueError('UI rectangle is outside the image')
    return value


def inspect_elements(elements, allowed, size):
    if not isinstance(elements, list) or not elements:
        raise ValueError('No reviewed UI elements')
    by_id, unknown = {}, []
    for element in elements:
        identity = element['id']
        if not isinstance(identity, str) or not identity or identity in by_id:
            raise ValueError('Duplicate or invalid UI identity')
        if element['domain'] not in ('game_hud', 'debug_ui', 'result_ui'):
            raise ValueError('Unknown UI domain')
        if not isinstance(element['basis'], str) or not element['basis'].strip():
            raise ValueError('UI observation needs a basis')
        visibility = element['visibility']
        if visibility not in ('visible', 'hidden_by_design', 'unknown'):
            raise ValueError('Unknown visibility assessment')
        if visibility == 'visible':
            rectangle(element['rect'], size)
        elif visibility == 'unknown':
            unknown.append(identity)
        by_id[identity] = element
    permissions = {}
    for permission in allowed:
        pair = permission['ids']
        if (not isinstance(pair, list) or len(pair) != 2 or pair[0] == pair[1] or
                any(identity not in by_id for identity in pair) or
                not isinstance(permission['basis'], str) or not permission['basis'].strip()):
            raise ValueError('Intentional overlap needs two known elements and a basis')
        key = tuple(sorted(pair))
        if key in permissions:
            raise ValueError('Duplicate overlap permission')
        permissions[key] = permission['basis']
    overlaps = []
    visible = [e for e in elements if e['visibility'] == 'visible']
    for index, a in enumerate(visible):
        ax, ay, aw, ah = a['rect']
        for b in visible[index + 1:]:
            bx, by, bw, bh = b['rect']
            width = max(0, min(ax + aw, bx + bw) - max(ax, bx))
            height = max(0, min(ay + ah, by + bh) - max(ay, by))
            if width <= 0 or height <= 0:
                continue
            pair = tuple(sorted((a['id'], b['id'])))
            overlaps.append({'ids': list(pair), 'domains': [a['domain'], b['domain']],
                             'area_pixels': width * height,
                             'status': 'intentional' if pair in permissions else 'overlap_candidate',
                             'basis': permissions.get(pair, 'Reviewed bounds overlap; glyph/alpha occlusion requires image review.')})
    status = ('inconclusive' if unknown else 'candidate' if any(r['status'] == 'overlap_candidate' for r in overlaps)
              else 'review_required')
    return {'status': status, 'overlaps': overlaps, 'unknown_elements': unknown,
            'limits': 'Authored bounds, not automatic UI detection, OCR, alpha occlusion, contrast or readability scoring.'}


def review(run_dir, request, annotation):
    run = Path(run_dir).resolve(strict=True)
    raw = request['text']
    if not isinstance(raw, str) or not raw.strip() or annotation['request_text_sha256'] != hashlib.sha256(raw.encode('utf-8')).hexdigest():
        raise ValueError('UI analysis belongs to another request')
    if not annotation.get('interpretation') or not annotation.get('stop_condition'):
        raise ValueError('UI analysis needs an interpretation and a finite stop condition')
    summary = json.loads((run / 'summary.json').read_text(encoding='utf-8-sig'))
    synthetic = summary.get('evidenceOrigin') == 'synthetic_image_fixture'
    if synthetic:
        if summary.get('exeSha256') or not summary.get('fixtureDescription'):
            raise ValueError('Synthetic UI controls must not claim a game executable')
        numeric = {'status': 'not_applicable_synthetic_fixture'}
    else:
        case = json.loads((run / 'case.json').read_text(encoding='utf-8-sig'))
        verified = visual_report(run, case)
        numeric = verified['numeric']
        if numeric['status'] == 'inconclusive' or verified['visual'].get('rendered_frame_identity') != 'verified':
            raise ValueError('Original replay evidence is inconsistent')
    if (annotation['run_id'] != summary['runId'] or summary.get('frameMarker') != 'magenta16-v1' or
            annotation['sequence_sha256'].lower() != summary['sequenceSha256'].lower() or
            sha(run / 'sequence.json') != annotation['sequence_sha256'].lower()):
        raise ValueError('UI analysis identity differs from the replay')
    if not isinstance(annotation['frames'], list) or not annotation['frames']:
        raise ValueError('No UI frames to inspect')
    frames, seen = [], set()
    for observation in annotation['frames']:
        frame = observation['frame']
        limit = summary['framesGenerated'] if synthetic else summary['stepsCompleted']
        if type(frame) is not int or not 0 <= frame < limit or frame in seen:
            raise ValueError('Duplicate or out-of-range UI frame')
        seen.add(frame)
        image = run / 'game' / f'{frame:04d}.png'
        if sha(image) != observation['image_sha256'].lower():
            raise ValueError('Reviewed UI image changed')
        with Image.open(image) as pixels:
            if decode_frame_marker(pixels.convert('RGB')) != frame:
                raise ValueError('UI image marker differs')
            if list(pixels.size) != annotation['image_size']:
                raise ValueError('UI image size differs from annotation')
            result = inspect_elements(observation['elements'], observation.get('allowed_overlaps', []), pixels.size)
        result.update(frame=frame, image_sha256=sha(image), elements=observation['elements'])
        frames.append(result)
    status = ('inconclusive' if any(f['status'] == 'inconclusive' for f in frames) else
              'candidate' if any(f['status'] == 'candidate' for f in frames) else 'review_required')
    return {'status': status, 'run': str(run), 'request': raw,
            'request_text_sha256': annotation['request_text_sha256'],
            'evidence_origin': 'synthetic_image_fixture' if synthetic else 'game_capture',
            'numeric_status': numeric['status'], 'frames': frames,
            'interpretation_owner': 'Current Codex agent; image regions and visibility were reviewed, not automatically detected.',
            'reuse': 'Offline analysis of existing evidence, not a new game trial.',
            'evidence_sha256': {name: sha(run / name) for name in
                               (('summary.json', 'sequence.json') if synthetic else
                                ('summary.json', 'sequence.json', 'case.json', 'game/states.csv',
                                 'game/fixed_steps.csv', 'game/captures.csv'))},
            'tool_sha256': sha(Path(__file__)),
            'limits': 'No unqualified normal pass. Unannotated elements, intermediate frames, other resolutions, '
                      'font readability, occlusion and contrast remain outside these rectangle checks.'}


def write_review(run_dir, request_path, annotation_path, output_dir):
    request_path, annotation_path = Path(request_path), Path(annotation_path)
    request_bytes, annotation_bytes = request_path.read_bytes(), annotation_path.read_bytes()
    request = json.loads(request_bytes.decode('utf-8-sig'))
    annotation = json.loads(annotation_bytes.decode('utf-8-sig'))
    result = review(run_dir, request, annotation)
    output = Path(output_dir).resolve()
    output.mkdir(parents=False, exist_ok=False)
    for data, filename in ((request_bytes, 'request.json'), (annotation_bytes, 'annotation.json')):
        with (output / filename).open('xb') as f:
            f.write(data)
    for frame in result['frames']:
        with Image.open(Path(run_dir) / 'game' / f'{frame["frame"]:04d}.png') as original:
            pixels = original.convert('RGB')
        draw = ImageDraw.Draw(pixels)
        candidates = {identity for pair in frame['overlaps'] if pair['status'] == 'overlap_candidate' for identity in pair['ids']}
        for element in frame['elements']:
            if element['visibility'] != 'visible':
                continue
            x, y, w, h = element['rect']
            color = '#ff5555' if element['id'] in candidates else '#55dd99'
            draw.rectangle((x, y, x + w, y + h), outline=color, width=2)
        draw.rectangle((0, pixels.height - 22, pixels.width, pixels.height), fill='black')
        draw.text((5, pixels.height - 18), 'ANNOTATED COPY: reviewed UI bounds, not a readability pass', fill='white')
        pixels.save(output / f'{frame["frame"]:04d}.png')
    result['request_sha256'] = hashlib.sha256(request_bytes).hexdigest()
    result['annotation_sha256'] = hashlib.sha256(annotation_bytes).hexdigest()
    with (output / 'ui_report.json').open('x', encoding='utf-8') as f:
        json.dump(result, f, ensure_ascii=False, indent=2)
        f.write('\n')
    return result
