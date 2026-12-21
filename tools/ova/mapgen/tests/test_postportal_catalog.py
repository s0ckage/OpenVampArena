"""Every authored post-transfer recipe is reachable, unique and builds real world brushes."""
import json,sys,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'src'))
import race,main
from race_portal_catalog import RECIPES
from randomness import RNG
PROFILE=json.loads((ROOT/'config/race_entities.json').read_text())
class PostPortalCatalogue(unittest.TestCase):
 def test_catalogue_has_twenty_distinct_motion_and_architecture_combinations(self):
  self.assertEqual(len(RECIPES),20)
  self.assertEqual(len({(r['core'],r['architecture']) for r in RECIPES}),20)
  self.assertEqual(len({r['core'] for r in RECIPES}),5)
  self.assertEqual(len({r['architecture'] for r in RECIPES}),4)
 def test_each_recipe_maps_to_real_world_silhouette(self):
  seeds={}
  for seed in range(1,500):
   i=RNG(seed,'postportal-recipe').next(20)
   seeds.setdefault(i,seed)
   if len(seeds)==20:break
  self.assertEqual(len(seeds),20)
  for i,seed in sorted(seeds.items()):
   with self.subTest(recipe=i):
    p=dict(main.RACE_DEFAULTS,length=16384,seed=seed,variation=80,open_percent=20)
    sc=race.generate(p,'qa','qa',PROFILE)
    a=sc.metadata['postportal_active'];self.assertEqual(a['index'],i)
    self.assertEqual(a['recipe'],RECIPES[i]['id'])
    built=sc.metadata['postportal_3d_structures'];self.assertEqual(len(built),1)
    self.assertGreaterEqual(built[0]['wall_frames'],4)
    self.assertTrue(any('postportal' in b.tag for b in sc.brushes))
    self.assertEqual(sum(m['kind']=='portal_transfer' for m in sc.metadata['chapters']),1)
    self.assertEqual(sc.metadata['chapters'][next(j for j,m in enumerate(sc.metadata['chapters']) if m['kind']=='portal_transfer')+1]['kind'],RECIPES[i]['core'])
 def test_startpad_is_measurable_and_entirely_on_intro_runway(self):
  p=dict(main.RACE_DEFAULTS,seed=648462812,start_pad='on')
  sc=race.generate(p,'qa','qa',PROFILE)
  pad=next(d for d in sc.metadata['race_devices'] if d['id']=='start_launch')
  self.assertGreaterEqual((pad['velocity'][0]**2+pad['velocity'][1]**2)**.5,700)
  self.assertLessEqual(pad['landing_foot'][1]+pad['visual']['length']/2,640)
  self.assertAlmostEqual(pad['landing_foot'][2],pad['launch_foot'][2])
if __name__=='__main__':unittest.main()
