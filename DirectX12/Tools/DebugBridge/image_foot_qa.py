import argparse
import csv
import hashlib
import io
import json
import math
import sys
from pathlib import Path

from visual_qa import decode_frame_marker


def rectangle(value, width, height):
    if not isinstance(value, list) or len(value) != 4 or any(type(v) is not int for v in value):
        raise ValueError('Each ROI must be [x, y, width, height] in integer pixels')
    x, y, w, h = value
    if x < 0 or y < 0 or w < 4 or h < 4 or x + w > width or y + h > height:
        raise ValueError('ROI is too small or outside the image')
    return x, y, w, h


def flow_points(cv, np, previous, current, points, window=15):
    options = dict(winSize=(window, window), maxLevel=2,
                   criteria=(cv.TERM_CRITERIA_EPS | cv.TERM_CRITERIA_COUNT, 30, 0.01))
    following, valid, error = cv.calcOpticalFlowPyrLK(previous, current, points, None, **options)
    if following is None:
        raise ValueError('Optical flow returned no points')
    backward, reverse_valid, _ = cv.calcOpticalFlowPyrLK(current, previous, following, None, **options)
    if backward is None:
        raise ValueError('Reverse optical flow returned no points')
    keep = (valid.ravel() == 1) & (reverse_valid.ravel() == 1)
    keep &= np.isfinite(following).all(axis=(1, 2)) & np.isfinite(backward).all(axis=(1, 2))
    keep &= np.linalg.norm(backward - points, axis=2).ravel() <= 0.75
    keep &= error.ravel() <= 15.0
    return following, keep


def similarity_parameters(np, origin, restored):
    source = origin.reshape(-1, 2).astype(float)
    target = restored.reshape(-1, 2).astype(float)
    system = np.zeros((2 * len(source), 4))
    system[0::2, 0], system[0::2, 1], system[0::2, 2] = source[:, 0], -source[:, 1], 1
    system[1::2, 0], system[1::2, 1], system[1::2, 3] = source[:, 1], source[:, 0], 1
    coefficients, _, rank, _ = np.linalg.lstsq(system, target.ravel(), rcond=None)
    if rank != 4:
        return None, None, None
    a, b = coefficients[:2]
    residual = (system @ coefficients).reshape(-1, 2) - target
    return math.degrees(math.atan2(b, a)), math.hypot(a, b), float(np.median(np.linalg.norm(residual, axis=1)))


def inspect(run_dir, plan, method='lk'):
    root = Path(run_dir).resolve()
    result = {'status': 'inconclusive', 'run': str(root), 'method': method, 'frames': [],
              'contact': plan.get('contact') if isinstance(plan, dict) else None,
              'assessment': 'insufficient_evidence',
              'tracker_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              'threshold_calibration': 'Exploratory pixel thresholds, not calibrated gameplay tolerances.',
              'limits': 'Image-only feature motion, not automatic foot/contact recognition. '
                        'Contact windows and ROIs require visual review. Floor homography assumes a static plane. '
                        'Pixels are not world distance. A tracked shoe can rotate without sliding.'}
    try:
        import cv2 as cv
        import numpy as np
        from PIL import Image
    except ImportError as exc:
        result['error'] = str(exc)
        return result

    try:
        if not isinstance(plan, dict):
            raise ValueError('Annotation must be a JSON object')
        if method not in ('lk', 'template'):
            raise ValueError('Unknown image tracker')
        summary = json.loads((root / 'summary.json').read_text(encoding='utf-8-sig'))
        fixture = summary.get('evidenceOrigin') == 'synthetic_image_fixture'
        result['evidence_origin'] = 'synthetic_image_fixture' if fixture else 'game_capture'
        if fixture:
            if not summary.get('fixtureDescription') or summary.get('exeSha256'):
                raise ValueError('Synthetic fixtures must describe their construction and not claim an executable')
            count = summary['framesGenerated']
        else:
            if (summary.get('outcome') != 'completed' or summary.get('quitAcknowledged') is not True
                    or summary.get('processNaturalExit') is not True or summary.get('processExitCode') != 0):
                raise ValueError('Replay did not finish with verified exit')
            count = summary['stepsRequested']
            if summary.get('stepsCompleted') != count:
                raise ValueError('Replay step count is incomplete')
        if type(count) is not int or count < 2:
            raise ValueError('Invalid recorded frame count')
        if summary.get('frameMarker') != 'magenta16-v1':
            raise ValueError('This image tracker requires verified rendered-frame markers')
        sequence_sha = hashlib.sha256((root / 'sequence.json').read_bytes()).hexdigest()
        if sequence_sha != plan['sequence_sha256'].lower() or sequence_sha != summary['sequenceSha256'].lower():
            raise ValueError('Plan or summary does not match this input sequence')
        start, end = plan['start_frame'], plan['end_frame']
        if type(start) is not int or type(end) is not int or not 0 <= start < end < count or end - start > 95:
            raise ValueError('Choose a consecutive window of 2..96 recorded frames')
        threshold = plan['candidate_pixels']
        vertical_limit = plan['vertical_limit_pixels']
        if any(type(v) not in (float, int) or not math.isfinite(v) or v <= 0 for v in (threshold, vertical_limit)):
            raise ValueError('Pixel thresholds must be finite and positive')
        contact = plan['contact']
        if contact.get('assessment') not in ('supported', 'unknown', 'swing') or contact.get('source') != 'images_only' or not contact.get('basis'):
            raise ValueError('An image-only contact assessment and its visual basis are required')
        with (root / 'game' / 'captures.csv').open(encoding='utf-8-sig', newline='') as stream:
            captures = list(csv.DictReader(stream))
        if len(captures) != count:
            raise ValueError('Capture count differs from completed steps')

        images, hashes, times = [], [], []
        for frame in range(start, end + 1):
            path = root / 'game' / f'{frame:04d}.png'
            capture = captures[frame]
            time = float(capture['elapsed'])
            if (int(capture['frame']) != frame or Path(capture['filename']).name != path.name
                    or not math.isfinite(time) or (times and time <= times[-1])):
                raise ValueError(f'Invalid image index or time at frame {frame}')
            # Decode and fingerprint the same bytes without a second file read.
            raw = path.read_bytes()
            with Image.open(io.BytesIO(raw)) as image:
                if list(image.size) != plan['image_size'] or decode_frame_marker(image) != frame:
                    raise ValueError(f'Rendered image size or marker differs at frame {frame}')
                rgb = image if image.mode == 'RGB' else image.convert('RGB')
                gray = cv.cvtColor(np.asarray(rgb), cv.COLOR_RGB2GRAY)
                images.append(cv.GaussianBlur(gray, (3, 3), 0))
            times.append(time)
            hashes.append(hashlib.sha256(raw).hexdigest())
        if hashes[0] != plan['first_image_sha256'].lower():
            raise ValueError('ROI annotation belongs to a different first image')
        result.update({'opencv_version': cv.__version__, 'numpy_version': np.__version__,
                       'sequence_sha256': sequence_sha, 'image_sha256': hashes,
                       'exe_sha256': summary.get('exeSha256'), 'plan': plan,
                       'rendered_frame_identity': 'verified',
                       'tracking_parameters': {'gaussian_size': 3, 'shoe_window': 7, 'floor_window': 15,
                                               'max_forward_backward_pixels': 0.75, 'max_patch_error': 15,
                                               'min_retained_shoe_fraction': 0.5, 'min_template_correlation': 0.85,
                                               'min_floor_inliers': 8, 'min_floor_inlier_ratio': 0.7}})
        height, width = images[0].shape
        foot_roi = rectangle(plan['foot_roi'], width, height)
        floor_mask = np.zeros_like(images[0])
        for item in plan['floor_rois']:
            x, y, w, h = rectangle(item, width, height)
            floor_mask[y:y + h, x:x + w] = 255
        if not floor_mask.any():
            raise ValueError('A visible static floor region is required')
        x, y, w, h = foot_roi
        if w < 10 or h < 10:
            raise ValueError('Shoe ROI needs at least 10 pixels in each dimension')
        if floor_mask[y:y + h, x:x + w].any():
            raise ValueError('Floor and shoe ROIs must not overlap')
        shoe_mask = np.zeros_like(images[0])
        # Keep tracking windows inside the shoe rather than straddling the floor.
        shoe_mask[y + 3:y + h - 3, x + 3:x + w - 3] = 255
        points = cv.goodFeaturesToTrack(images[0], maxCorners=40, qualityLevel=0.02,
                                       minDistance=2, blockSize=3, mask=shoe_mask)
        if points is None or len(points) < 3:
            raise ValueError('Shoe ROI has fewer than three trackable features')
        initial_count = len(points)
        origin = points.copy()
        cumulative_floor = np.eye(3)
        template = images[0][y:y + h, x:x + w]
        template_position = np.array([x, y], dtype=float)
        if float(template.std()) < 3:
            raise ValueError('Shoe template has insufficient contrast')

        def record(index, floor_inliers=0, floor_ratio=None, match=None):
            inverse = np.linalg.inv(cumulative_floor)
            restored = cv.perspectiveTransform(points, inverse)
            offsets = (restored - origin).reshape(-1, 2)
            movement = np.median(offsets, axis=0)
            spread = float(np.median(np.linalg.norm(offsets - movement, axis=1)))
            if spread > 2.0:
                raise ValueError(f'Shoe features disagree about motion at frame {start + index}')
            rotation, scale, fit_error = None, None, None
            if method == 'lk':
                rotation, scale, fit_error = similarity_parameters(np, origin, restored)
            result['frames'].append({'frame': start + index, 'seconds': times[index],
                                     'relative_x_pixels': float(movement[0]), 'relative_y_pixels': float(movement[1]),
                                     'feature_spread_pixels': spread, 'features': len(points),
                                     'floor_inliers': floor_inliers, 'floor_inlier_ratio': floor_ratio,
                                     'template_score': match, 'shoe_points': points.reshape(-1, 2).tolist(),
                                     'shoe_rotation_degrees': rotation, 'shoe_scale': scale,
                                     'shoe_similarity_fit_error_pixels': fit_error,
                                     'rotation_model': 'measured_similarity' if method == 'lk' else 'translation_only_assumed'})

        record(0)
        for index in range(1, len(images)):
            previous, current = images[index - 1:index + 1]
            floor_points = cv.goodFeaturesToTrack(previous, maxCorners=240, qualityLevel=0.01,
                                                  minDistance=5, blockSize=5, mask=floor_mask)
            if floor_points is None or len(floor_points) < 8:
                raise ValueError(f'Insufficient floor features at frame {start + index - 1}')
            next_floor, keep = flow_points(cv, np, previous, current, floor_points)
            if int(keep.sum()) < 8:
                raise ValueError(f'Floor tracking lost at frame {start + index}')
            homography, inliers = cv.findHomography(floor_points[keep], next_floor[keep], cv.RANSAC, 1.0)
            if homography is None or inliers is None or int(inliers.sum()) < 8 or float(inliers.mean()) < 0.7:
                raise ValueError(f'No reliable floor motion at frame {start + index}')
            selected = floor_points[keep][inliers.ravel() == 1].reshape(-1, 2)
            if np.ptp(selected[:, 0]) < 40 or np.ptp(selected[:, 1]) < 20 or not np.isfinite(homography).all():
                raise ValueError(f'Floor features do not cover a usable area at frame {start + index}')
            cumulative_floor = homography @ cumulative_floor
            score = None
            if method == 'lk':
                following, keep = flow_points(cv, np, previous, current, points, window=7)
                if int(keep.sum()) < max(3, math.ceil(initial_count * 0.5)):
                    raise ValueError(f'Shoe tracking lost at frame {start + index}')
                points, origin = following[keep], origin[keep]
            else:
                left = max(0, int(template_position[0]) - 24)
                top = max(0, int(template_position[1]) - 24)
                right = min(width, int(template_position[0]) + w + 24)
                bottom = min(height, int(template_position[1]) + h + 24)
                scores = cv.matchTemplate(current[top:bottom, left:right], template, cv.TM_CCOEFF_NORMED)
                _, score, _, location = cv.minMaxLoc(scores)
                if score < 0.85:
                    raise ValueError(f'Shoe template no longer matches at frame {start + index}: {score:.3f}')
                template_position = np.array([left + location[0], top + location[1]], dtype=float)
                points = (origin + (template_position - [x, y])).astype(np.float32)
            record(index, int(inliers.sum()), float(inliers.mean()), score)

        max_x = max(abs(item['relative_x_pixels']) for item in result['frames'])
        max_y = max(abs(item['relative_y_pixels']) for item in result['frames'])
        result.update({'max_relative_x_pixels': max_x, 'max_relative_y_pixels': max_y,
                       'rendered_frame_identity': 'verified', 'status': 'review_required'})
        if contact['assessment'] != 'supported':
            result['assessment'] = 'contact_unverified'
        elif max_y > vertical_limit:
            result['assessment'] = 'contact_or_tracking_needs_review'
        else:
            result['assessment'] = 'possible_slide' if max_x > threshold else 'below_candidate_threshold'
    except (OSError, ValueError, KeyError, TypeError, IndexError, csv.Error, cv.error, np.linalg.LinAlgError) as exc:
        result['error'] = str(exc)
    return result


def write_artifacts(result, output_dir):
    from PIL import Image, ImageDraw

    output = Path(output_dir)
    output.mkdir(parents=False, exist_ok=False)
    (output / 'image_foot_report.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    root = Path(result['run'])
    for row in result['frames']:
        with Image.open(root / 'game' / f"{row['frame']:04d}.png") as source:
            image = source.convert('RGB')
        draw = ImageDraw.Draw(image)
        for x, y in row['shoe_points']:
            draw.ellipse((x - 2, y - 2, x + 2, y + 2), fill=(0, 255, 0))
        draw.rectangle((0, image.height - 22, image.width, image.height), fill=(0, 0, 0))
        draw.text((5, image.height - 17), f"{row['frame']}  relative dx={row['relative_x_pixels']:.2f}px dy={row['relative_y_pixels']:.2f}px  {result['assessment']}", fill='white')
        image.save(output / f"{row['frame']:04d}.png")


def main():
    parser = argparse.ArgumentParser(description='Track reviewed shoe/floor regions using images only; never auto-pass foot quality.')
    parser.add_argument('run_dir')
    parser.add_argument('plan')
    parser.add_argument('output_dir')
    parser.add_argument('--packages', help='Optional isolated folder containing cv2 and numpy')
    parser.add_argument('--method', choices=('lk', 'template'), default='lk')
    args = parser.parse_args()
    if args.packages:
        sys.path.insert(0, str(Path(args.packages).resolve()))
    try:
        plan = json.loads(Path(args.plan).read_text(encoding='utf-8-sig'))
        result = inspect(args.run_dir, plan, args.method)
        write_artifacts(result, args.output_dir)
    except (OSError, ValueError) as exc:
        print(str(exc), file=sys.stderr)
        return 2
    print(json.dumps({key: result.get(key) for key in ('status', 'assessment', 'error', 'max_relative_x_pixels', 'max_relative_y_pixels')}, ensure_ascii=False))
    return 2 if result['status'] == 'inconclusive' else 0


if __name__ == '__main__':
    sys.exit(main())
