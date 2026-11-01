import argparse
import csv
import hashlib
import json
from pathlib import Path

from PIL import Image, ImageDraw


def make_control(run_dir, annotation, output_dir, shoe_step=0, camera_step=0, occlude_from=None):
    root, output = Path(run_dir).resolve(), Path(output_dir).resolve()
    frame = annotation['start_frame']
    source_path = root / 'game' / f'{frame:04d}.png'
    source_sha = hashlib.sha256(source_path.read_bytes()).hexdigest()
    if source_sha != annotation['first_image_sha256'].lower():
        raise ValueError('Annotation does not match the source image')
    x, y, w, h = annotation['foot_roi']
    if x < 64:
        raise ValueError('This control needs a visually reviewed floor patch 64 pixels left of the shoe')
    with Image.open(source_path) as image:
        base = image.convert('RGB')
    shoe = base.crop((x, y, x + w, y + h))
    floor = base.crop((x - 64, y, x - 64 + w, y + h))
    base.paste(floor, (x, y))
    output.mkdir(parents=False, exist_ok=False)
    (output / 'game').mkdir()
    sequence = (root / 'sequence.json').read_bytes()
    (output / 'sequence.json').write_bytes(sequence)
    count = 6
    summary = {'evidenceOrigin': 'synthetic_image_fixture', 'framesGenerated': count,
               'fixtureDescription': 'Rectangular shoe ROI translated in a copied game image; not a game replay or a physical contact simulation.',
               'sourceRun': str(root), 'sourceFrame': frame, 'sourceImageSha256': source_sha,
               'shoeStepPixels': shoe_step, 'cameraStepPixels': camera_step, 'occludeFromFrame': occlude_from,
               'sequenceSha256': hashlib.sha256(sequence).hexdigest(), 'frameMarker': 'magenta16-v1'}
    (output / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    rows = []
    for i in range(count):
        image = base.copy()
        if occlude_from is None or i < occlude_from:
            image.paste(shoe, (x + i * shoe_step, y))
        shifted = Image.new('RGB', image.size)
        shifted.paste(image, (i * camera_step, 0))
        draw = ImageDraw.Draw(shifted)
        marker = image.width - 160
        draw.rectangle((marker, 8, marker + 5, 17), fill=(255, 0, 255))
        for bit in range(16):
            left = marker + 8 + bit * 8
            draw.rectangle((left, 8, left + 5, 17), fill='white' if i & (1 << bit) else 'black')
        shifted.save(output / 'game' / f'{i:04d}.png')
        rows.append({'frame': i, 'elapsed': (i + 1) / 30, 'filename': f'{i:04d}.png'})
    with (output / 'game' / 'captures.csv').open('w', newline='') as stream:
        writer = csv.DictWriter(stream, fieldnames=['frame', 'elapsed', 'filename'])
        writer.writeheader()
        writer.writerows(rows)
    plan = dict(annotation, start_frame=0, end_frame=count - 1,
                first_image_sha256=hashlib.sha256((output / 'game' / '0000.png').read_bytes()).hexdigest(),
                contact={'assessment': 'supported', 'source': 'images_only',
                         'basis': 'Artificial translation of a reviewed shoe image at constant height. No actual game contact is implied.'})
    (output / 'plan.json').write_text(json.dumps(plan, indent=2), encoding='utf-8')
    return summary


def main():
    parser = argparse.ArgumentParser(description='Make explicitly synthetic image-only tracking controls; leaves game originals intact.')
    parser.add_argument('run_dir')
    parser.add_argument('annotation')
    parser.add_argument('output_dir')
    parser.add_argument('--shoe-step', type=int, default=0)
    parser.add_argument('--camera-step', type=int, default=0)
    parser.add_argument('--occlude-from', type=int)
    args = parser.parse_args()
    if abs(args.shoe_step) > 4 or abs(args.camera_step) > 4 or (args.occlude_from is not None and not 1 <= args.occlude_from <= 5):
        parser.error('Control translations must be within 4 pixels/step; occlusion starts at 1..5')
    annotation = json.loads(Path(args.annotation).read_text(encoding='utf-8-sig'))
    result = make_control(args.run_dir, annotation, args.output_dir, args.shoe_step, args.camera_step, args.occlude_from)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
