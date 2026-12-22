import json,sys,unittest
from pathlib import Path
from tempfile import TemporaryDirectory
ROOT=Path(__file__).resolve().parents[1]; sys.path.insert(0,str(ROOT/'src'))
import main,race
from race_audit import audit
from preview import write_preview
from geometry import Scene, box
from server_worker import failed_job, recipe


class SpatialRaceContracts(unittest.TestCase):
    def test_compact_revision_and_all_three_server_lengths(self):
        from map_id import parse
        entities=json.loads((ROOT/'config/race_entities.json').read_text())
        for slot in (1, 2, 3):
            code=f'751{slot}0000000006'
            self.assertEqual(parse(code), (75, 'race', slot, 6))
            _,options=recipe(code)
            scene=race.generate(main.normalize('race',options),'qa','qa',entities,
                                finish=main.finish_race_scene)
            self.assertEqual(scene.metadata['centerline_revision'],75)
            self.assertEqual(sum(e.get('target')=='ova_finish' for e,_ in scene.entities),1)
        with self.assertRaises(ValueError):parse('76110000000006')

    def test_race_71_preview_uses_the_current_layout_statistics(self):
        _, options = recipe('71110000000006')
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        scene = race.generate(main.normalize('race', options), 'qa', 'qa', entities,
                              finish=main.finish_race_scene)
        with TemporaryDirectory() as destination:
            directory = Path(destination)
            write_preview(scene, directory)
            preview = (directory / 'VORSCHAU.html').read_text(encoding='utf-8')
            self.assertIn('curve_count', preview)
            self.assertIn('total_drop_u', preview)
            self.assertTrue((directory / 'layout.svg').is_file())

    def test_drop_hatches_require_a_new_id_and_keep_the_centre_route_clear(self):
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        _, previous = recipe('71110000000006')
        _, current = recipe('72110000000006')
        previous = main.normalize('race', previous)
        current = main.normalize('race', current)
        old_scene = race.generate(previous, 'qa', 'qa', entities, finish=main.finish_race_scene)
        scene = race.generate(current, 'qa', 'qa', entities, finish=main.finish_race_scene)
        self.assertEqual(scene.metadata['centerline'], old_scene.metadata['centerline'])
        self.assertNotIn('drop_hatches', old_scene.metadata)
        hatches = scene.metadata['drop_hatches']
        self.assertEqual([hatch['role'] for hatch in hatches], ['route', 'warning'])
        self.assertNotEqual(hatches[0]['surface'], hatches[1]['surface'])
        self.assertLess(hatches[0]['trigger_start_u'], hatches[1]['trigger_start_u'])
        self.assertLess(hatches[0]['lateral_bounds_u'][0], 0)
        self.assertGreater(hatches[0]['lateral_bounds_u'][1], 0)
        entities = [entity for entity, _ in scene.entities]
        for hatch in hatches:
            door, = (entity for entity in entities if entity.get('targetname') == hatch['target'])
            touch, = (entity for entity in entities if entity.get('target') == hatch['target'])
            self.assertEqual(door['classname'], 'func_door')
            self.assertEqual(touch['classname'], 'trigger_multiple')
            self.assertEqual(door['dmg'], '0')
        self.assertEqual(scene.metadata['timing'], old_scene.metadata['timing'])
        with self.assertRaises(ValueError):
            recipe('72210000000006')

    def test_round_race_platforms_preserve_the_course_and_landings(self):
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        _, old = recipe('72120000000006')
        _, new = recipe('73120000000006')
        prior = race.generate(main.normalize('race', old), 'qa', 'qa', entities, finish=main.finish_race_scene)
        current = race.generate(main.normalize('race', new), 'qa', 'qa', entities, finish=main.finish_race_scene)
        self.assertEqual(current.metadata['centerline'], prior.metadata['centerline'])
        for key in ('drop_hatches', 'sliding_gates', 'timing'):
            self.assertEqual(current.metadata[key], prior.metadata[key])
        self.assertFalse(any(brush.tag == 'rounded race landing' for brush in prior.brushes))
        platforms = [brush for brush in current.brushes if brush.tag == 'rounded race landing']
        self.assertEqual(len(platforms), 3)
        self.assertTrue(all(brush.solid and len(brush.faces) == 18 for brush in platforms))
        dimensions = next(m['round_decks'] for m in current.metadata['chapters'] if 'round_decks' in m)
        self.assertTrue(all(deck['end_contact_width_u'] >= 96 for deck in dimensions))
        self.assertTrue(all(f'strafe_step_{i}' in current.metadata['weapon_source_checks'] for i in range(1, 5)))

    def test_reported_course_has_animating_gates_and_one_haste_marker(self):
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        _, old = recipe('73130986176301')
        _, new = recipe('74130986176301')
        prior = race.generate(main.normalize('race', old), 'qa', 'qa', entities)
        current = race.generate(main.normalize('race', new), 'qa', 'qa', entities)
        self.assertEqual(current.metadata['centerline'], prior.metadata['centerline'])
        self.assertEqual(current.metadata['timing'], prior.metadata['timing'])
        self.assertEqual(current.metadata['race_haste'], prior.metadata['race_haste'])
        self.assertLess(current.metadata['speed_gate']['speed_u_s'], prior.metadata['speed_gate']['speed_u_s'])
        hatches = current.metadata['drop_hatches']
        left, right = sorted(hatch['lateral_bounds_u'] for hatch in hatches)
        self.assertEqual(left[1], right[0])
        doors = [entity for entity, _ in current.entities if entity.get('classname') == 'func_door']
        self.assertTrue(all(int(door['speed']) < 2300 for door in doors))
        markers = [entity for entity, _ in current.entities if entity.get('classname') == 'item_haste']
        self.assertEqual([str(marker['ovaRaceHasteMarker']) for marker in markers], ['1'])
        self.assertEqual(sum('ova_hasteSeconds' in entity for entity, _ in current.entities), 1)
        self.assertGreater(audit(current)['supported_ground_points'], 700)

    def test_unsupported_floor_probe_requests_the_bounded_seed_retry(self):
        scene = Scene('race', 'qa', 'qa')
        scene.probe_points.append((0, 0, 0))
        with self.assertRaises(race.RaceSourceProbeError) as failure:
            audit(scene)
        self.assertEqual(failed_job('46110475577772', failure.exception), '46110475577772 RETRY\n')

    def test_cubic_curvature_keeps_the_requested_heading_and_smooths_the_joins(self):
        for angle in (-125, 20, 95):
            turns = race.cubic_transition_turn(angle, 60, .18)
            self.assertAlmostEqual(sum(turns), angle)
            self.assertAlmostEqual(turns[0], turns[-1])
            self.assertLess(abs(turns[0]), abs(turns[1]))
            self.assertTrue(all(turn * angle > 0 for turn in turns))
        self.assertAlmostEqual(race.spline_grade(.5), .5)
        self.assertLess(race.spline_grade(.01), .00002)
        self.assertAlmostEqual(race.spline_grade(0), 0)
        self.assertAlmostEqual(race.spline_grade(1), 1)

    def test_curved_recipe_preserves_a_deterministic_centerline_for_each_map_id(self):
        _, options = recipe('41120000027513')
        params = dict(main.RACE_DEFAULTS, **options)
        first = race.plan(params)
        self.assertEqual(race.plan(params), first)
        nodes, chapters, _ = first
        bends = [chapter for chapter in chapters if chapter.get('curvature_profile')]
        self.assertGreaterEqual(len(bends), 2)
        for chapter in bends:
            span = nodes[chapter['first']:chapter['last'] + 1]
            self.assertEqual((span[0].bank, span[-1].bank), (0, 0))
            self.assertEqual(chapter['grade_profile'], 'quintic_spline')

    def test_curved_canyon_exports_the_five_platform_jumps(self):
        _, options = recipe('41130000000006')
        params = dict(main.RACE_DEFAULTS, **options)
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        scene = race.generate(params, 'qa', 'qa', entities, finish=main.finish_race_scene)
        canyon_lines = [
            line for line in scene.metadata['weapon_lines']
            if line['id'].startswith('island_canyon_island_leg_')
        ]
        self.assertEqual(len(canyon_lines), 5)
        for line in canyon_lines:
            self.assertGreater(line['gap_edge_to_edge_u'], 0)
            self.assertGreater(line['landing_depth_u'], 120)

    def test_ordered_checkpoints_use_a_distinct_id_with_the_same_route(self):
        _, previous = recipe('41130000000006')
        _, current = recipe('42130000000006')
        params = dict(main.RACE_DEFAULTS, **current)
        self.assertEqual(race.plan(params), race.plan(dict(main.RACE_DEFAULTS, **previous)))
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        scene = race.generate(params, 'qa', 'qa', entities, finish=main.finish_race_scene)
        timing = scene.metadata['timing']
        self.assertFalse(timing['only_start_finish'])
        self.assertGreaterEqual(timing['checkpoint_count'], 3)
        self.assertEqual(timing['checkpoint_stations_u'], sorted(set(timing['checkpoint_stations_u'])))
        finish = next(entity for entity, _ in scene.entities if entity.get('targetname') == 'ova_finish')
        self.assertEqual(int(finish['ova_orderedCheckpoints']), timing['checkpoint_count'])

    def test_spatial_checkpoint_recipe_preserves_the_route_and_requires_a_new_record_key(self):
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        for slot in (1, 2, 3):
            with self.subTest(slot=slot):
                _, previous = recipe(f'331{slot}0000000006')
                _, current = recipe(f'601{slot}0000000006')
                self.assertEqual(race.plan(main.normalize('race', previous)), race.plan(main.normalize('race', current)))
                scene = race.generate(main.normalize('race', current), 'qa', 'qa', entities, finish=main.finish_race_scene)
                timing = scene.metadata['timing']
                self.assertGreaterEqual(timing['checkpoint_count'], 1)
                self.assertFalse(timing['only_start_finish'])
                checkpoint_names = [entity['targetname'] for entity, _ in scene.entities
                                    if entity['classname'] == 'target_checkpoint']
                self.assertEqual(checkpoint_names, [f'ova_cp_{i:02}' for i in range(1, timing['checkpoint_count'] + 1)])
        for invalid in ('60210000000006', '60140000000006'):
            with self.assertRaises(ValueError):
                recipe(invalid)

    def test_banked_recipe_uses_distinct_lines_and_a_crest_with_flat_joins(self):
        for seed in (6, 27513):
            _, options = recipe(f'4413{seed:010}')
            params = dict(main.RACE_DEFAULTS, **options)
            plan = race.plan(params)
            self.assertEqual(race.plan(params), plan)
            _, previous = recipe(f'4213{seed:010}')
            self.assertNotEqual(race.plan(dict(main.RACE_DEFAULTS, **previous))[0], plan[0])
            nodes, chapters, _ = plan
            bend = next(chapter for chapter in chapters if chapter.get('grade_profile') == 'compound_spline')
            span = nodes[bend['first']:bend['last'] + 1]
            self.assertEqual((span[0].bank, span[-1].bank), (0, 0))
            direction = 1 if bend['rise'] > 0 else -1
            self.assertGreater(max(direction * frame.z for frame in span), direction * span[-1].z)
            self.assertLessEqual(max(abs(frame.bank) for frame in span), bend['bank_slope'])

    def test_stable_record_revision_keeps_banked_routes_for_all_course_lengths(self):
        for slot in (1, 2, 3):
            _, old = recipe(f'441{slot}0000000006')
            _, new = recipe(f'461{slot}0000000006')
            params = main.RACE_DEFAULTS
            self.assertEqual(race.plan(dict(params, **old)), race.plan(dict(params, **new)))
        for invalid in ('46140000000006', '46210000000006'):
            with self.assertRaises(ValueError):
                recipe(invalid)

    def test_short_reversal_keeps_visible_advance_and_curve_paint(self):
        _, options = recipe('42110000000061')
        entities = json.loads((ROOT / 'config/race_entities.json').read_text())
        scene = race.generate(dict(main.RACE_DEFAULTS, **options), 'qa', 'qa', entities,
                              finish=main.finish_race_scene)
        self.assertGreaterEqual(len(scene.metadata['turn_guides']), 4)
        for guide in scene.metadata['turn_guides']:
            self.assertEqual({board['role'] for board in guide['boards']}, {'advance', 'curve'})

    def test_full_turn_spiral_and_ordered_checkpoints(self):
        for revision,seed,elevation_sign in ((35,6,-1),(35,7,1),(36,2,-1),(36,3,1)):
            with self.subTest(revision=revision,seed=seed):
                _,options=recipe(f'{revision}13{seed:010}')
                params=dict(main.RACE_DEFAULTS,**options)
                scene=race.generate(params,'qa','qa',json.loads((ROOT/'config/race_entities.json').read_text()),
                                    finish=main.finish_race_scene)
                spiral=next(c for c in scene.metadata['chapters'] if c['kind']=='spiral')
                turns=1 if revision==35 else 2
                self.assertEqual(abs(sum(spiral['angle'])),360*turns)
                self.assertEqual(spiral['rise']*elevation_sign,1104 if turns==1 else 1984)
                self.assertFalse(spiral['exposed'])
                timing=scene.metadata['timing']
                self.assertGreaterEqual(timing['checkpoint_count'],2+2*turns)
                self.assertEqual(timing['checkpoint_stations_u'], sorted(timing['checkpoint_stations_u']))
                names=[e['targetname'] for e,_ in scene.entities if e['classname']=='target_checkpoint']
                self.assertEqual(names,[f'ova_cp_{i:02}' for i in range(1,len(names)+1)])
                self.assertEqual(len(names),timing['checkpoint_count'])

    def test_grade_bank_and_sign_share_the_same_wall_chord(self):
        start=race.Node(0,0,8,0,320,0,0)
        end=race.Node(8,96,20,5,320,96,0,-.12)
        scene=Scene('race','qa','qa')
        race.add_course_span(scene,start,end,160,192,160,192,24,144,turnhost=(0,1,24,144))
        self.assertEqual(len(scene.brushes),2)
        host=[brush for brush in scene.brushes if hasattr(brush,'turnhost')]
        self.assertEqual(len(host),1)
        endpoints={vertex[:2] for vertex in (host[0].vertices[i] for i in host[0].turnface.ids)}
        self.assertEqual(endpoints,{race.xy_at(start,160),race.xy_at(end,160)})
        self.assertEqual(len(set(scene.brushes[0].vertices)&set(scene.brushes[1].vertices)),4)
        self.assertTrue(all(sum(face.material=='caulk' for face in brush.faces)==2 for brush in scene.brushes))

    def test_new_plan_has_both_elevation_directions_and_flat_join_profiles(self):
        _,options=recipe('33130000000006')
        nodes,chapters,_=race.plan(dict(main.RACE_DEFAULTS,**options))
        bends=[chapter for chapter in chapters if chapter.get('spatial_curve')]
        self.assertTrue(any(chapter['curve_elevation_u']>0 for chapter in bends))
        self.assertTrue(any(chapter['curve_elevation_u']<0 for chapter in bends))
        for chapter in bends:
            span=nodes[chapter['first']:chapter['last']+1]
            self.assertEqual((span[0].bank,span[-1].bank),(0,0))
            self.assertTrue(any(abs(node.bank)>0.08 for node in span))

class CourseContracts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.s=race.generate(dict(main.RACE_DEFAULTS,seed=648462812,start_pad='on'),'qa','qa',json.loads((ROOT/'config/race_entities.json').read_text()))
    def test_air_and_reboost_not_isolated(self):
        s=self.s;self.assertGreater(audit(s)['witnesses']['void'],0);m=s.metadata
        self.assertEqual(len([w for w in m['weapon_lines'] if w['kind']=='island_rj']),4)
        self.assertIn(('wall_fast_line','wall_exit_line'),[(r['from_leg'],r['to_leg']) for r in m['reboost_chain']['transitions']])
        kinds=[w['kind'] for w in m['chapters']];self.assertEqual(kinds[kinds.index('precision_tunnel')+1],'speed_gap')
        gate=next(w for w in m['weapon_lines'] if w['id']=='speed_gap')
        self.assertGreaterEqual(gate['gap_edge_to_edge_u'],480);self.assertGreater(gate['speed_window_u_s'][0],650)
    def test_phantom_floor_rejected(self):
        s=self.s;c=next(p for p in s.metadata['challenge_checks'] if p['kind']=='void');x,y,z=c['point']
        s.add(box(x-2,x+2,y-2,y+2,z-5,z-4.5,tag='injected hidden shelf'))
        try:
            with self.assertRaisesRegex(ValueError,'challenge witness'):audit(s)
        finally:s.brushes.pop()
    def test_features_anchored_to_world(self):
        md=self.s.metadata;a=audit(self.s);self.assertAlmostEqual(a['throat_width_u'],160,places=1);self.assertAlmostEqual(a['throat_height_u'],352,places=1)
        ds={p['kind']:p for p in md['race_devices']}
        import math
        self.assertGreater(ds['start']['launch_foot'][1],md['start']['y']+32)
        self.assertGreaterEqual(math.hypot(*ds['hyper']['velocity'][:2]),1500)
        if 'lift' in ds:
            self.assertGreater(ds['lift']['landing_foot'][2]-ds['lift']['launch_foot'][2],150)
        else:
            self.assertIn(md['postportal_active']['core'],('ground_run','platform_field','precision_tunnel','tactical_bypass'))
        self.assertTrue(any(e.get('classname')=='weapon_plasmagun' for e,_ in self.s.entities))
        self.assertTrue(any(e.get('classname')=='trigger_teleport' for e,_ in self.s.entities))
