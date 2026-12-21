"""V1.6 tested collision envelope, sky tracks, and non-decorative cut corners."""
import json,sys,unittest,math
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'src'))
import race,main
from race_architecture import add_course_crowns
from geometry import Spatial
PROFILE=json.loads((ROOT/'config/race_entities.json').read_text(encoding='utf-8'))

class OpenSkyAndGlide(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scenes={}
        for mode in ('arena','open','hybrid'):
            p=dict(main.RACE_DEFAULTS,length=24576,variation=95,difficulty='sport',
                   course_style=mode,side_routes='on',seed=1680925042)
            cls.scenes[mode]=race.generate(p,'v16_qa','v16',PROFILE)
    def test_no_24_unit_station_collision_step(self):
        for style,sc in self.scenes.items():
            self.assertFalse(any('flush station base' in b.tag for b in sc.brushes))
            self.assertTrue(sc.metadata['glide_wall_audit']['source_clearance_sample_pass'])
            self.assertGreater(sc.metadata['glide_wall_audit']['samples'],100)
    def test_sky_mode_has_real_open_edges_and_fall_reset(self):
        sc=self.scenes['open']
        self.assertEqual(sc.metadata['course_style'],'open')
        self.assertTrue(sc.metadata['open_drop_reset']['enabled'])
        self.assertTrue(all(f.material=='sky' for b in sc.brushes if b.tag.startswith('outer ') for f in b.faces))
        self.assertTrue(any(e['classname']=='trigger_hurt' and any(b.tag=='open sky fall reset' for b in brushes) for e,brushes in sc.entities))
        exposed=[m['id'] for m in sc.metadata['chapters'] if m['exposed']]
        self.assertGreater(len(exposed),5)
        self.assertFalse(any(b.tag=='outdoor parapet' for b in sc.brushes))
        self.assertTrue(any('structural course wall' in b.tag for b in sc.brushes))  # indoor tunnel
    def test_side_routes_are_real_platforms_and_supported(self):
        for style in ('open','hybrid'):
            sc=self.scenes[style]
            if style=='open':self.assertTrue(sc.metadata['side_routes'])
            self.assertEqual(bool(sc.metadata['side_routes']),any('alternate side deck' in b.tag for b in sc.brushes))
            self.assertTrue(all(r['width_u']>=112 and r['deck_segments']>=3 for r in sc.metadata['side_routes']))
    def test_real_shortcuts_save_distance_and_bridge_void(self):
        for style in ('open','hybrid'):
            sc=self.scenes[style]
            self.assertTrue(sc.metadata['corner_shortcuts'])
            self.assertTrue(all(r['saved_u']>100 for r in sc.metadata['corner_shortcuts']))
            self.assertEqual(sum(b.tag=='inner corner shortcut' for b in sc.brushes),3*len(sc.metadata['corner_shortcuts']))
    def test_crowns_do_not_project_into_runner(self):
        sc=self.scenes['arena']
        from race import Node
        ns=[Node(**v) for v in sc.metadata['centerline']]
        add_course_crowns(sc,ns,sc.metadata['chapters'],set(sc.metadata['discontinuity_after']))
        self.assertGreater(sc.metadata['architecture_finish']['wall_crowns'],10)
        for b in sc.brushes:
            if b.tag!='arena wall crown':continue
            # At a nominal runner eye height the added top profiles are absent.
            self.assertGreater(b.bounds[0][2],200)
    def test_long_jump_pad_has_physical_landing_and_high_target(self):
        for style in ('open','hybrid'):
            sc=self.scenes[style]
            devices=[d for d in sc.metadata['race_devices'] if d['id'].startswith('sky_longshot')]
            self.assertTrue(devices)
            self.assertGreater(max(math.hypot(*d['velocity'][:2]) for d in devices),2100)
            self.assertTrue(all(d['id'] in sc.metadata['device_source_checks'] for d in devices))
    def test_seed_and_theme_stable(self):
        p=dict(main.RACE_DEFAULTS,length=16384,course_style='auto',seed=8183,variation=81,side_routes='auto')
        a=race.generate(p,'stable','stable',PROFILE)
        b=race.generate(p,'stable','stable',PROFILE)
        self.assertEqual(a.text(),b.text())

if __name__=='__main__':unittest.main()
