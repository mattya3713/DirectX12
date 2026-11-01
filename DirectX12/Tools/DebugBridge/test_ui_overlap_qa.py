import copy
import hashlib
import json
import math
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

from ui_overlap_qa import inspect_elements, review, sha, write_review


def element(identity, rect, visibility='visible'):
    return {'id': identity, 'rect': rect, 'visibility': visibility, 'domain': 'game_hud',
            'basis': 'Explicitly constructed test fixture, not a game capture.'}


class UiBoundsTest(unittest.TestCase):
    def test_intentional_gauge_overlap_is_not_an_error(self):
        elements = [element('back', [10, 10, 100, 30]), element('fill', [12, 12, 80, 26])]
        result = inspect_elements(elements, [{'ids': ['back', 'fill'], 'basis': 'Gauge fill is inside its frame.'}], (200, 100))
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(result['overlaps'][0]['status'], 'intentional')

    def test_unapproved_overlap_is_only_a_candidate(self):
        result = inspect_elements([element('a', [10, 10, 80, 30]), element('b', [30, 20, 80, 30])], [], (200, 100))
        self.assertEqual(result['status'], 'candidate')
        self.assertEqual(result['overlaps'][0]['area_pixels'], 1200)

    def test_touching_edges_and_hidden_by_design_are_not_candidates(self):
        result = inspect_elements([element('a', [0, 0, 10, 10]), element('b', [10, 0, 10, 10]),
                                   element('c', None, 'hidden_by_design')], [], (100, 100))
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(result['overlaps'], [])

    def test_unknown_is_not_normal(self):
        self.assertEqual(inspect_elements([element('a', None, 'unknown')], [], (100, 100))['status'], 'inconclusive')

    def test_invalid_or_duplicate_annotation_is_rejected(self):
        for elements in ([element('a', [0, 0, 10, 10]), element('a', [10, 10, 10, 10])],
                         [element('a', [0, 0, math.nan, 10])], [element('a', [90, 0, 20, 10])]):
            with self.subTest(elements=elements), self.assertRaises(ValueError):
                inspect_elements(elements, [], (100, 100))

    def test_overlap_permission_needs_a_reason(self):
        with self.assertRaises(ValueError):
            inspect_elements([element('a', [0, 0, 10, 10])], [{'ids': ['a', 'missing'], 'basis': ''}], (100, 100))


class UiEvidenceTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / 'game').mkdir()
        self.image = self.root / 'game/0000.png'
        self.make_image(0)
        sequence = b'{"steps": []}'
        (self.root / 'sequence.json').write_bytes(sequence)
        self.summary = {'evidenceOrigin': 'synthetic_image_fixture', 'fixtureDescription': 'Unit-test image.',
                        'framesGenerated': 1, 'runId': 'test', 'frameMarker': 'magenta16-v1',
                        'sequenceSha256': hashlib.sha256(sequence).hexdigest()}
        self.write_summary()
        self.request = {'text': '文字が重なって読めないか見て'}
        self.annotation = {'request_text_sha256': hashlib.sha256(self.request['text'].encode()).hexdigest(),
                           'interpretation': 'Inspect reviewed text bounds.', 'stop_condition': 'One saved frame.',
                           'run_id': 'test', 'sequence_sha256': self.summary['sequenceSha256'], 'image_size': [1280, 720],
                           'frames': [{'frame': 0, 'image_sha256': sha(self.image),
                                       'elements': [element('a', [10, 20, 100, 30])]}]}

    def make_image(self, frame):
        image = Image.new('RGB', (1280, 720), '#16191e')
        draw = ImageDraw.Draw(image)
        origin = 1280 - 160
        draw.rectangle((origin, 8, origin + 5, 17), fill=(255, 0, 255))
        for bit in range(16):
            x = origin + 8 + bit * 8
            draw.rectangle((x, 8, x + 5, 17), fill='white' if frame & (1 << bit) else 'black')
        image.save(self.image)

    def write_summary(self):
        (self.root / 'summary.json').write_text(json.dumps(self.summary), encoding='utf-8')

    def test_fixture_is_labeled_and_never_gets_normal_pass(self):
        result = review(self.root, self.request, self.annotation)
        self.assertEqual(result['status'], 'review_required')
        self.assertEqual(result['evidence_origin'], 'synthetic_image_fixture')
        self.assertEqual(result['numeric_status'], 'not_applicable_synthetic_fixture')

    def test_wrong_request_or_image_is_rejected(self):
        changed = dict(self.request, text='別の依頼')
        with self.assertRaises(ValueError):
            review(self.root, changed, self.annotation)
        changed = copy.deepcopy(self.annotation)
        changed['frames'][0]['image_sha256'] = '0' * 64
        with self.assertRaises(ValueError):
            review(self.root, self.request, changed)

    def test_wrong_marker_is_rejected_even_with_matching_image_hash(self):
        self.make_image(1)
        self.annotation['frames'][0]['image_sha256'] = sha(self.image)
        with self.assertRaises(ValueError):
            review(self.root, self.request, self.annotation)

    def test_fixture_cannot_claim_a_game_executable(self):
        self.summary['exeSha256'] = 'fake'
        self.write_summary()
        with self.assertRaises(ValueError):
            review(self.root, self.request, self.annotation)

    def test_output_does_not_change_original_and_refuses_overwrite(self):
        request, annotation = self.root / 'request.json', self.root / 'annotation.json'
        request.write_text(json.dumps(self.request), encoding='utf-8')
        annotation.write_text(json.dumps(self.annotation), encoding='utf-8')
        before = sha(self.image)
        output = self.root / 'review'
        write_review(self.root, request, annotation, output)
        self.assertEqual(sha(self.image), before)
        with self.assertRaises(FileExistsError):
            write_review(self.root, request, annotation, output)


if __name__ == '__main__':
    unittest.main()
