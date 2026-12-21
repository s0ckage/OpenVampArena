import json
from pathlib import Path
import sys
import unittest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))

from main import normalize
from map_id import parse
from race import generate
from race_audit import audit
from race_open import resolve_style
from server_worker import recipe


class RaceRecipeTests(unittest.TestCase):
    def test_revision_and_mode_are_part_of_the_map_id(self):
        self.assertEqual(parse('21120000000424'), (21, 'race', 2, 424))
        self.assertEqual(recipe('19120000000424')[1]['course_style'], 'hybrid')
        self.assertEqual(recipe('21120000000424')[1]['course_style'], 'auto')
        for code in ('20120000000424', '21220000000424', '21140000000424'):
            with self.subTest(code=code), self.assertRaises(ValueError):
                parse(code)

    def test_each_length_can_be_fully_covered_mixed_or_outdoor(self):
        for slot in (1, 2, 3):
            with self.subTest(slot=slot):
                styles = [resolve_style(recipe(f'211{slot}{seed:010d}')[1])
                          for seed in (424, 425, 431)]
                self.assertEqual(styles, ['arena', 'hybrid', 'open'])

    def test_covered_course_uses_flat_decks_and_physical_obstacles(self):
        mode, options = recipe('21120000000424')
        profile = json.loads((ROOT / 'config/race_entities.json').read_text())
        scene = generate(normalize(mode, options), 'ova_gen_21120000000424', 'race_test', profile)
        self.assertFalse(any(c['exposed'] or c['open_sky'] for c in scene.metadata['chapters']))
        decks = [b for b in scene.brushes if b.tag == 'island deck']
        self.assertTrue(decks)
        for deck in decks:
            self.assertTrue(any(face.normal[2] > .9999 for face in deck.faces))
        self.assertGreaterEqual(len(scene.metadata['obstacles']), 2)
        self.assertGreaterEqual(audit(scene)['witnesses']['shot'], 2)


if __name__ == '__main__':
    unittest.main()
