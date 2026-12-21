"""Reference geometry and physical failure cases (not OVA runtime tests)."""
import math,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'src'))
from geometry import Scene,box
from race_devices import add_pad,add_teleport,add_loadout,check_pads,weapon_window,add_weapon_line,check_weapon_lines,check_reboost_chain

class TestDevices(unittest.TestCase):
    def setUp(self):
        self.s=Scene('race','QA','qa');self.s.add(box(-160,160,-160,80,-32,0));self.tr=box(-8,8,-8,8,0,4,'trigger',solid=False)
    def pad(self):return add_pad(self.s,'a','hyper',self.tr,(0,0,0),(0,640,0),100)
    def test_inverse_aim_and_outer_contacts(self):
        self.s.add(box(-100,100,570,720,-32,0));r=self.pad();self.assertEqual(r['apex_target'],(0,320,102));self.assertEqual(r['velocity'],(0,640,400));self.assertEqual(check_pads(self.s),['a'])
    def test_head_collision(self):
        self.s.add(box(-100,100,570,720,-32,0));self.s.add(box(-150,150,280,360,150,170));self.pad();self.assertRaises(ValueError,check_pads,self.s)
    def test_landing_footprint(self):
        self.s.add(box(-17,17,570,720,-32,0));self.pad();self.assertRaises(ValueError,check_pads,self.s)
    def test_teleport_and_weapons(self):
        self.s.spawn((0,0,24));r=add_teleport(self.s,'b',self.tr,(0,0,0),0);self.assertEqual(r['destination_origin'],(0,0,24));check_pads(self.s);add_loadout(self.s,(0,0,24));add_loadout(self.s,(0,0,24));self.assertEqual(sum(e['classname']=='weapon_plasmagun' for e,_ in self.s.entities),1)
class TestWeaponLines(unittest.TestCase):
    def setUp(self):
        self.s=Scene('race','QA','qa');self.s.add(box(-160,160,-160,0,-32,0));self.s.add(box(-160,160,480,760,-32,0))
    def rec(self):
        return add_weapon_line(self.s,'speed_00','rocket',(0,0,0),(0,480,0),280,320,400)
    def test_too_slow_is_short(self):
        r=self.rec(); self.assertEqual(check_weapon_lines(self.s),['speed_00'])
        t=r['flight_seconds'];lo=r['speed_window_u_s'][0];self.assertAlmostEqual(lo,547)
        self.assertLess(r['launch_foot'][1]+(lo-1)*t,r['landing_edge'][1]+27)
        self.assertGreaterEqual(len(r['variants']),3)
    def test_thin_or_stale_target(self):
        with self.assertRaises(ValueError):weapon_window((0,0,0),(0,480,0),54,320,400)
        add_weapon_line(self.s,'wrong','rocket',(0,0,0),(0,440,0),280,320,400)
        with self.assertRaisesRegex(ValueError,'declared gap edge'):check_weapon_lines(self.s)
    def test_continuous_head_collision(self):
        self.rec();self.s.add(box(-50,50,247,247.05,146,200,tag='thin beam'))
        with self.assertRaisesRegex(ValueError,'thin beam'):check_weapon_lines(self.s)
    def test_rotation_and_raised_target(self):
        r=weapon_window((0,0,0),(200,200,32),200,200,400)
        self.assertAlmostEqual(r['projected_hull_half_u'][0],15*math.sqrt(2))
        self.assertLess(r['flight_seconds'],1)
        with self.assertRaises(ValueError):weapon_window((0,0,0),(200,200,100),200,200,400)
class TestReboostChain(unittest.TestCase):
    def build(self,vz=355,missing_ground=False):
        s=Scene('race','QA','qa')
        for i in range(4):
            start=i*448;end=start+224
            if missing_ground and i==1:
                s.add(box(-160,160,end,end+128,-32,0));s.add(box(-160,160,end+176,end+224,-32,0))
            else:s.add(box(-160,160,end,end+224,-32,0))
            add_weapon_line(s,'island_leg_'+str(i+1),'island_rj',(0,start,0),(0,end,0),224,320,vz)
        return s
    def test_real_ground_connections(self):
        r=check_reboost_chain(self.build());self.assertEqual(len(r['transitions']),3)
        t=r['transitions'][0];self.assertAlmostEqual(t['ground_length_u'],72)
        self.assertTrue(r['all_nominal_intervals_meet_ioq3_reference']);self.assertFalse(r['ova_verified'])
    def test_refire_is_a_measurement_not_a_guarantee(self):
        r=check_reboost_chain(self.build(160));self.assertFalse(r['all_nominal_intervals_meet_ioq3_reference'])
        self.assertLess(r['transitions'][0]['reference_margin_ms'],0)
    def test_supported_endpoints_do_not_bridge_a_hole(self):
        with self.assertRaisesRegex(ValueError,'unsupported'):check_reboost_chain(self.build(missing_ground=True))
if __name__=='__main__':unittest.main()
