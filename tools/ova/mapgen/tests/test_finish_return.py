"""Finish timing has no pointer to later teleport the player's next life."""
import json,math,sys,unittest
from pathlib import Path
R=Path(__file__).resolve().parents[1];sys.path.insert(0,str(R/'src'))
from geometry import Scene
from race import Node,add_timers
class FinishReturn(unittest.TestCase):
    def make(self,**overrides):
        p=json.loads((R/'config/race_entities.json').read_text());p.update(overrides)
        s=Scene('race','finishprobe','probe');a=Node(0,200,0,0,288,200,-1);end=Node(0,15776,0,0,288,15776,10)
        add_timers(s,a,end,(0,128,32),p);return s
    def test_only_the_body_in_separate_full_width_exit_returns(self):
        s=self.make();ents=list(s.entities)
        self.assertFalse(any(e['classname'] in ('target_delay','target_teleporter') or e.get('delay') for e,_ in ents))
        self.assertEqual([e['classname'] for e,_ in ents if e.get('targetname')=='ova_finish'],['target_stopTimer'])
        f,= [brushes[0] for e,brushes in ents if e.get('target')=='ova_finish']
        tr,= [brushes[0] for e,brushes in ents if e['classname']=='trigger_teleport']
        p,= [e for e,_ in ents if e.get('targetname')=='ova_finish_exit_spawn']
        self.assertEqual(p['classname'],'misc_teleporter_dest')
        self.assertEqual(tuple(map(float,p['origin'].split())),(0.,128.,32.))
        lo,hi=tr.bounds
        self.assertGreater(lo[1]-f.bounds[1][1],30) # One hull cannot touch both at once.
        self.assertEqual((lo[0],hi[0],lo[2],hi[2]),(-144.,144.,0.,512.))
        self.assertEqual((lo[1]-15776,hi[1]-15776),(240.,592.))
        self.assertGreater(lo[1],128+15)
    def test_exit_can_be_omitted_without_restoring_delayed_action(self):
        s=self.make(finish_return='off');classes={e['classname'] for e,_ in s.entities}
        self.assertTrue({'target_startTimer','target_stopTimer'}<=classes)
        self.assertFalse(classes & {'trigger_teleport','target_delay','target_teleporter'})
    def test_rejects_obsolete_uncancellable_return(self):
        with self.assertRaisesRegex(ValueError,'target_delay'):self.make(legacy_return_after3=True)
