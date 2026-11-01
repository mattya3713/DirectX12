import csv
import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from image_foot_qa import inspect, similarity_parameters, write_artifacts

try:
    import cv2
    import numpy as np
    from PIL import Image, ImageDraw
    HAS_TRACKING = True
except ImportError:
    HAS_TRACKING = False


@unittest.skipUnless(HAS_TRACKING, 'Install the isolated image-tracking dependencies')
class ImageFootTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / 'game').mkdir()
        (self.root / 'sequence.json').write_text('{}', encoding='utf-8')
        sha = hashlib.sha256((self.root / 'sequence.json').read_bytes()).hexdigest()
        self.summary = {'evidenceOrigin': 'synthetic_image_fixture', 'fixtureDescription': 'Generated textured floor and shoe.',
                        'framesGenerated': 6, 'frameMarker': 'magenta16-v1', 'sequenceSha256': sha}
        self.plan = {'sequence_sha256': sha, 'start_frame': 0, 'end_frame': 5,
                     'image_size': [640, 400], 'foot_roi': [290, 250, 28, 20],
                     'floor_rois': [[30, 150, 200, 190], [390, 150, 200, 190]],
                     'candidate_pixels': 3, 'vertical_limit_pixels': 2,
                     'contact': {'assessment': 'supported', 'source': 'images_only',
                                 'basis': 'Synthetic stationary-height textured shoe on a textured floor.'}}
        generator = np.random.default_rng(197)
        self.floor = generator.integers(20, 120, (400, 640), dtype=np.uint8)
        self.shoe = generator.integers(140, 255, (20, 28), dtype=np.uint8)

    def fixture(self, camera_step=0, shoe_step=0, hide_at=None, featureless_floor=False, rotate=False):
        rows = []
        for frame in range(6):
            shift = camera_step * frame
            floor = np.full_like(self.floor, 40) if featureless_floor else self.floor
            pixels = np.roll(floor, shift, axis=1).copy()
            x = 290 + shift + shoe_step * frame
            if hide_at is None or frame < hide_at:
                pixels[250:270, x:x + 28] = self.shoe
            image = Image.fromarray(pixels).convert('RGB')
            if rotate:
                image = image.rotate(frame * 0.4, resample=Image.Resampling.BILINEAR)
            draw = ImageDraw.Draw(image)
            marker_x = 640 - 160
            draw.rectangle((marker_x, 8, marker_x + 5, 17), fill=(255, 0, 255))
            for bit in range(16):
                left = marker_x + 8 + bit * 8
                draw.rectangle((left, 8, left + 5, 17), fill='white' if frame & (1 << bit) else 'black')
            path = self.root / 'game' / f'{frame:04d}.png'
            image.save(path)
            rows.append({'frame': frame, 'elapsed': (frame + 1) / 30, 'filename': path.name})
        with (self.root / 'game' / 'captures.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=['frame', 'elapsed', 'filename'])
            writer.writeheader()
            writer.writerows(rows)
        (self.root / 'summary.json').write_text(json.dumps(self.summary), encoding='utf-8')
        self.plan['first_image_sha256'] = hashlib.sha256((self.root / 'game' / '0000.png').read_bytes()).hexdigest()

    def test_camera_translation_is_not_shoe_slide(self):
        self.fixture(camera_step=2)
        result = inspect(self.root, self.plan)
        self.assertEqual(result['assessment'], 'below_candidate_threshold', result)
        self.assertLess(result['max_relative_x_pixels'], 1)
        self.assertEqual(result['rendered_frame_identity'], 'verified')

    def test_slide_relative_to_moving_floor_is_candidate(self):
        self.fixture(camera_step=2, shoe_step=2)
        result = inspect(self.root, self.plan)
        self.assertEqual(result['assessment'], 'possible_slide', result)
        self.assertAlmostEqual(result['max_relative_x_pixels'], 10, delta=1)
        self.assertEqual(result['status'], 'review_required')

    def test_floor_rotation_is_compensated(self):
        self.fixture(rotate=True)
        result = inspect(self.root, self.plan)
        self.assertEqual(result['assessment'], 'below_candidate_threshold', result)

    def test_swing_is_not_classified_as_slide(self):
        self.fixture(shoe_step=2)
        self.plan['contact']['assessment'] = 'swing'
        result = inspect(self.root, self.plan)
        self.assertEqual(result['assessment'], 'contact_unverified', result)

    def test_occlusion_is_inconclusive(self):
        self.fixture(hide_at=2)
        result = inspect(self.root, self.plan)
        self.assertEqual(result['status'], 'inconclusive', result)

    def test_textureless_floor_is_inconclusive(self):
        self.fixture(featureless_floor=True)
        result = inspect(self.root, self.plan)
        self.assertEqual(result['status'], 'inconclusive', result)
        self.assertIn('floor', result['error'])

    def test_wrong_marker_is_inconclusive(self):
        self.fixture()
        image = Image.open(self.root / 'game' / '0002.png').copy()
        ImageDraw.Draw(image).rectangle((480, 8, 485, 17), fill='black')
        image.save(self.root / 'game' / '0002.png')
        self.assertEqual(inspect(self.root, self.plan)['status'], 'inconclusive')

    def test_wrong_first_image_is_inconclusive(self):
        self.fixture()
        self.plan['first_image_sha256'] = '0' * 64
        self.assertEqual(inspect(self.root, self.plan)['status'], 'inconclusive')

    def test_unknown_contact_is_not_classified_as_slide(self):
        self.fixture(shoe_step=2)
        self.plan['contact']['assessment'] = 'unknown'
        self.assertEqual(inspect(self.root, self.plan)['assessment'], 'contact_unverified')

    def test_nonfinite_threshold_is_inconclusive(self):
        self.fixture()
        self.plan['candidate_pixels'] = float('nan')
        self.assertEqual(inspect(self.root, self.plan)['status'], 'inconclusive')

    def test_floor_cannot_include_initial_shoe_roi(self):
        self.fixture()
        self.plan['floor_rois'] = [[280, 240, 60, 60]]
        result = inspect(self.root, self.plan)
        self.assertEqual(result['status'], 'inconclusive')
        self.assertIn('overlap', result['error'])

    def test_template_normal_and_slide(self):
        for step, assessment in ((0, 'below_candidate_threshold'), (2, 'possible_slide')):
            with self.subTest(shoe_step=step):
                self.fixture(camera_step=2, shoe_step=step)
                result = inspect(self.root, self.plan, 'template')
                self.assertEqual(result['assessment'], assessment, result)

    def test_output_never_overwrites(self):
        self.fixture()
        output = self.root / 'review'
        result = inspect(self.root, self.plan)
        write_artifacts(result, output)
        with self.assertRaises(FileExistsError):
            write_artifacts(result, output)

    def test_similarity_reports_rotation_and_scale_without_contact_verdict(self):
        source = np.array([[0, 0], [20, 0], [20, 10], [0, 10]], dtype=float)
        angle = np.deg2rad(10)
        matrix = np.array([[np.cos(angle), -np.sin(angle)], [np.sin(angle), np.cos(angle)]]) * .9
        target = source @ matrix.T + [5, -2]
        rotation, scale, residual = similarity_parameters(np, source, target)
        self.assertAlmostEqual(rotation, 10)
        self.assertAlmostEqual(scale, .9)
        self.assertLess(residual, 1e-10)


if __name__ == '__main__':
    unittest.main()
