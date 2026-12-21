"""V1.7 strict topological / architectural quality gate; source geometry only."""
import collections,json,sys,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'src'))
import main,race
from race_exterior import finish_world_solids,verify_closed_world,FORBIDDEN
from race_architecture import add_course_crowns,close_unframed_sky_windows
from map_atmosphere import room_lighting,mark_radar,race_audio
from race_signage import add_turn_guides
from race_scenery import add_scenery
from race import Node
PROFILE=json.loads((ROOT/'config/race_entities.json').read_text())

class Version17ClosedWorld(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.samples={}
        for style,seed,length in (('open',648462812,16384),('hybrid',1680925042,16384),('open',719284,24576)):
            p=dict(main.RACE_DEFAULTS,course_style=style,variation=90,
                   length=length,seed=seed,difficulty='sport',side_routes='on')
            scene=race.generate(p,'audit_'+str(seed), 'audit17', PROFILE)
            main.finish_race_scene(scene,p)
            room_lighting(scene)
            finish_world_solids(scene)
            cls.samples[(style,seed)]=scene
    def test_every_world_and_trigger_brush_is_closed(self):
        for s in self.samples.values():
            a=verify_closed_world(s,True)
            self.assertTrue(a['topologically_closed'])
            self.assertGreater(a['verified_edges'],5000)
    def test_six_complete_sky_brushes_no_hidden_world_faces(self):
        for s in self.samples.values():
            shells=[b for b in s.brushes if b.tag.startswith('outer ')]
            self.assertEqual(len(shells),6)
            self.assertTrue(all(f.material=='sky' for b in shells for f in b.faces))
            self.assertFalse(any(f.material in FORBIDDEN for b in s.brushes for f in b.faces))
            self.assertNotIn('playerclip',s.text())
            self.assertNotIn('caulk',s.text())
            self.assertNotIn('invisible',s.text())
    def test_actual_skyline_windows_and_towers(self):
        for s in self.samples.values():
            landmarks=s.metadata['skyline_landmarks']
            self.assertGreaterEqual(len(landmarks),3)
            self.assertGreaterEqual(len({x['style'] for x in landmarks}),2)
            self.assertTrue(any(x['open_view_through_frame'] for x in landmarks))
            self.assertTrue(any('skyline chapter' in b.tag for b in s.brushes))
            self.assertTrue(any(f.material in ('facade_plate','facade_trim') for b in s.brushes for f in b.faces))
    def test_exterior_landmarks_meet_ground_below_the_fall_reset(self):
        for scene in self.samples.values():
            ground=next(b for b in scene.brushes if b.tag=='exterior ground')
            self.assertEqual(ground.bounds[0][2],scene.metadata['outer_bounds'][0][2])
            ground_z=ground.bounds[1][2]
            self.assertLess(ground_z,scene.metadata['open_drop_reset']['trigger_z_range'][0])
            for tag in ('foundation','service terrace'):
                brushes=[b for b in scene.brushes if b.tag.endswith(tag)]
                self.assertEqual(len(brushes),len(scene.metadata['skyline_landmarks']))
                self.assertTrue(all(b.bounds[0][2]==ground_z for b in brushes))

    def test_pit_liquids_and_structure_keep_race_clearance(self):
        materials=set()
        piers=[]
        for scene in self.samples.values():
            liquids=[b for b in scene.brushes if b.tag in ('pit lava volume','pit acid volume')]
            self.assertTrue(all(not b.solid for b in liquids))
            materials.update(f.material for b in liquids for f in b.faces)
            details=[b for b in scene.brushes if any(f.material=='race_structure' for f in b.faces)]
            self.assertTrue(all(not b.solid and b.detail for b in details))
            piers.extend(b for b in details if b.tag=='island pier foot')
            self.assertTrue(any(f.material=='race_grating' for b in scene.brushes for f in b.faces))
        self.assertEqual(materials,{'lava','acid'})
        self.assertTrue(piers)

    def test_themes_have_distinct_launch_forms_and_reproducible_brushes(self):
        from geometry import Scene
        from race_architecture import THEMES,dress_start
        forms=set()
        for name in THEMES:
            parameters=dict(main.RACE_DEFAULTS,theme=name,seed=4321)
            def themed_launch():
                scene=Scene('race','qa','qa')
                scene.metadata['chapters']=[{'start_s':640}]
                nodes=[Node(0,s,0,0,480,s,-1) for s in (0,128,192,224)]
                dress_start(scene,parameters,nodes)
                self.assertEqual(scene.metadata['architecture_theme'],name)
                self.assertTrue(all(not b.solid for b in scene.brushes))
                verify_closed_world(scene)
                return scene
            first=themed_launch()
            forms.add(first.metadata['launch_architecture']['form'])
            self.assertEqual(first.text(),themed_launch().text())
        self.assertEqual(len(forms),len(THEMES))

    def test_pipe_sections_share_the_same_planes_at_a_curved_join(self):
        from geometry import Scene,Spatial
        from race_finish_geometry import pipe_vault
        scene=Scene('race','qa','qa')
        a=Node(0,0,0,0,288,0,0)
        b=Node(10,128,12,12,272,128,0)
        c=Node(44,244,26,24,288,256,0)
        pipe_vault(scene,a,b,352)
        pipe_vault(scene,b,c,352)
        self.assertEqual(len(scene.brushes),16)
        for left,right in zip(scene.brushes[:8],scene.brushes[8:]):
            self.assertEqual(left.vertices[4:],right.vertices[:4])
        self.assertFalse(Spatial(scene.brushes).blocked((b.x,b.y,b.z+280),(15,15,32)))
        verify_closed_world(scene)

    def test_chamfered_decks_have_two_faces_per_edge(self):
        s=self.samples[('open',648462812)]
        decks=[b for b in s.brushes if b.tag.startswith('machined deck')]
        self.assertGreater(len(decks),10)
        for b in decks:
            edges=collections.Counter(tuple(sorted((a,c))) for f in b.faces for a,c in zip(f.ids,f.ids[1:]+f.ids[:1]))
            self.assertTrue(all(count==2 for count in edges.values()))
    def test_no_inward_architecture_crowns(self):
        for s in self.samples.values():
            self.assertEqual(s.metadata['glide_wall_audit']['source_clearance_sample_pass'],True)

if __name__=='__main__':unittest.main()
