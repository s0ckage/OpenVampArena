"""Repeatable source-geometry tests; deliberately NOT advertised as a game test."""
import sys,json,time,unittest,tempfile,zipfile
from pathlib import Path
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'src'))
import main,race
from geometry import box,prism,polygons_overlap,Spatial
PROFILE=json.loads((ROOT/'config/race_entities.json').read_text())

class CoreTests(unittest.TestCase):
    def test_convex_planes_and_clearance(self):
        b=box(-64,64,-64,64,-32,0);s=Spatial([b])
        self.assertFalse(s.blocked((0,0,28.5)));self.assertTrue(s.blocked((0,0,-1)))
        self.assertEqual(s.raw_floors(0,0),[0])
        for face in b.faces:self.assertEqual(len(face.ids),4)
    def test_geometry_rejects_invalid(self):
        with self.assertRaises(ValueError):box(1,0,0,20,0,20)
        with self.assertRaises(ValueError):prism([(0,0),(128,0),(128,128),(0,128)],[0,0,0,0],[20,30,20,30])
    def test_sat_touching_is_allowed(self):
        a=[(0,0),(10,0),(10,10),(0,10)];b=[(10,0),(20,0),(20,10),(10,10)]
        self.assertFalse(polygons_overlap(a,b));self.assertTrue(polygons_overlap(a,[(x-1,y) for x,y in b]))
    def test_race_required_features_and_determinism(self):
        p={**main.RACE_DEFAULTS,'seed':932180159}
        a=race.generate(p,'selftest_r','test_r',PROFILE);b=race.generate(p,'selftest_r','test_r',PROFILE)
        self.assertEqual(a.text(),b.text());m=a.metadata
        self.assertEqual(m['plan_length'],p['length']);self.assertGreaterEqual(m['turn45'],1)
        self.assertGreaterEqual(m['turn90'],1);self.assertGreaterEqual(m['hairpin180'],1)
        self.assertGreaterEqual(m['obstacle_count'],4);self.assertEqual(m['straight_fallbacks'],0)
        self.assertEqual(m['timing']['checkpoint_count'],0);self.assertNotIn('target_checkpoint',a.text())
    def test_small_sport_track(self):
        p={**main.RACE_DEFAULTS,'seed':12345,'length':8192,'variation':100,'difficulty':'sport','open_percent':35}
        sc=race.generate(p,'small_r','test_r',PROFILE)
        self.assertLessEqual(sc.metadata['max_width'],256)
        self.assertLessEqual(sc.metadata['actual_open_length_percent'],35)
    def test_race_only(self):
        from server_worker import recipe
        self.assertEqual(recipe('19110000000317')[0], 'race')
        with self.assertRaises(ValueError): recipe('18240000000317')
        for mode in ('vamp','classic','elimination'):
            with self.assertRaises(ValueError): main.normalize(mode,{})
    def test_strict_parameter_validation(self):
        for bad in [{'seed':-1},{'length':128},{'variation':101},{'oops':5},{'length':True}]:
            with self.assertRaises(ValueError):main.normalize('race',bad)
    def test_safe_extraction(self):
        with tempfile.TemporaryDirectory() as d:
            d=Path(d);z=d/'bad.zip'
            with zipfile.ZipFile(z,'w') as f:f.writestr('../outside.txt','not permitted')
            with self.assertRaises(ValueError):main.safe_extract(z,d/'out')
            self.assertFalse((d/'outside.txt').exists())
    def test_lightmapped_materials(self):
        from materials import write_assets
        with tempfile.TemporaryDirectory() as d:
            d=Path(d);write_assets(d,'tests','graphite');s=(d/'scripts/tests.shader').read_text()
            floor=s.split('textures/tests/floor\n')[1].split('textures/tests/wall\n')[0]
            self.assertIn('map $lightmap',floor);self.assertNotIn('nolightmap',floor)
            self.assertTrue((d/'textures/tests/sky_rt.tga').exists())

def run():
    start=time.monotonic();suite=unittest.defaultTestLoader.loadTestsFromTestCase(CoreTests)
    for module in ('test_devices','test_race_bsp','test_race_flow','test_turn_guides','test_pad_materials','test_race_scenery','test_environment','test_levelshot','test_finish_return','test_download_recovery','test_postportal_catalog','test_open_sky','test_v17_solidworld'):
        suite.addTests(unittest.defaultTestLoader.loadTestsFromName(module))
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    report={'tests_run':result.testsRun,'failures':[(str(t),msg) for t,msg in result.failures],
      'errors':[(str(t),msg) for t,msg in result.errors],'seconds':round(time.monotonic()-start,2),
      'source_tests_pass':result.wasSuccessful(),'q3map2_tested':False,'ova_playtested':False}
    out=ROOT/'output';out.mkdir(exist_ok=True);main.dump(out/'SELFTEST.json',report)
    return result.wasSuccessful()

if __name__=='__main__':sys.exit(0 if run() else 1)
