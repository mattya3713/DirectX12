import csv
import json
import unittest

from test_analyze_qa import AnalyzerTest
from visual_qa import visual_report, write_review, decode_frame_marker


class VisualTest(AnalyzerTest):
    def setUp(self):
        super().setUp()
        self.summary['hz'] = 30
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        with (self.root / 'game' / 'captures.csv').open('w', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=['frame', 'elapsed', 'filename'])
            writer.writeheader()
            writer.writerow({'frame': 0, 'elapsed': .1, 'filename': '0000.png'})
        try:
            from PIL import Image
        except ImportError:
            self.skipTest('Pillow is required for image-content tests')
        Image.new('RGB', (32, 32), (0, 0, 0)).save(self.root / 'game' / '0000.png')

    def test_black_frame_is_candidate_not_pass(self):
        result = visual_report(self.root, self.case)
        self.assertEqual(result['visual']['status'], 'review_required')
        self.assertEqual(result['visual']['notes'][0]['kind'], 'candidate')
        self.assertEqual(result['visual']['notes'][0]['step'], 0)

    def test_missing_frame_is_inconclusive(self):
        (self.root / 'game' / '0000.png').unlink()
        self.assertEqual(visual_report(self.root, self.case)['visual']['status'], 'inconclusive')

    def test_timestamp_mismatch_is_inconclusive(self):
        with (self.root / 'game' / 'captures.csv').open('w', newline='') as f:
            f.write('frame,elapsed,filename\n0,0.2,0000.png\n')
        self.assertEqual(visual_report(self.root, self.case)['visual']['status'], 'inconclusive')

    def test_output_does_not_overwrite(self):
        result = visual_report(self.root, self.case)
        write_review(self.root, result)
        with self.assertRaises(FileExistsError):
            write_review(self.root, result)

    def test_rendered_marker_must_match_recorded_frame(self):
        from PIL import Image, ImageDraw
        image = Image.new('RGB', (1280, 720), (80, 80, 80))
        draw = ImageDraw.Draw(image)
        draw.rectangle((1120, 8, 1125, 17), fill=(255, 0, 255))
        for bit in range(16):
            x = 1128 + bit * 8
            draw.rectangle((x, 8, x + 5, 17), fill=(0, 0, 0))
        self.assertEqual(decode_frame_marker(image), 0)
        self.summary['frameMarker'] = 'magenta16-v1'
        (self.root / 'summary.json').write_text(json.dumps(self.summary))
        image.save(self.root / 'game' / '0000.png')
        self.assertEqual(visual_report(self.root, self.case)['visual']['rendered_frame_identity'], 'verified')
        draw.rectangle((1128, 8, 1133, 17), fill=(255, 255, 255))
        image.save(self.root / 'game' / '0000.png')
        self.assertEqual(visual_report(self.root, self.case)['visual']['status'], 'inconclusive')


if __name__ == '__main__':
    unittest.main()
