"""Real outer-wall paint: same structural hull, on the outside, signed phase."""
import sys,unittest,math
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'src'))
from geometry import Scene,Spatial
from race import Node,moved,sweep
from race_signage import add_turn_guides
class TurnGuides(unittest.TestCase):
    def course(self,jump=False):
        ns=[Node(0,0,0,0,288,0,-1)]
        if jump:ns.append(Node(10000,0,0,0,288,0,0))
        moved(ns,900,module=0)
        for a in [15,15,15,-15,-15,-15]:moved(ns,108,turn=a,module=0)
        moved(ns,480,module=0);sc=Scene('race','test','test')
        sc.metadata=dict(centerline=[vars(n) for n in ns],discontinuity_after=[0] if jump else [])
        for i,(a,b) in enumerate(zip(ns,ns[1:])):
            if a.s==b.s:continue
            for side in (-1,1):
                ea=sorted([side*a.width/2,side*(a.width/2+32)]);eb=sorted([side*b.width/2,side*(b.width/2+32)])
                br=sc.add(sweep(a,b,*ea,*eb,24,144,'wall','wall',tag='structural course wall'));br.turnhost=(i,side,24,144)
        return sc
    def test_s_leg_sides_and_geometry(self):
        sc=self.course();old=Spatial(sc.brushes);g=add_turn_guides(sc);new=Spatial(sc.brushes)
        self.assertEqual([t['signed_angle_deg'] for t in g],[45,-45])
        self.assertTrue(all(b.solid for b in sc.brushes))
        for i,t in enumerate(g):
            self.assertTrue(any(b['role']=='advance' for b in t['boards']))
            self.assertTrue(any(b['role']=='curve' for b in t['boards']))
            for b in t['boards']:
                self.assertEqual(b['outer_side'],'left' if i==0 else 'right')
                self.assertEqual(b['hardware'],'solid_wall_material')
                br,face=next((br,f) for br in sc.brushes for f in br.faces if f.material==b['material'])
                self.assertLess(abs(sum(x*y for x,y in zip(b['center'],face.normal))-face.distance),.01)
                n=face.normal;c=b['center']
                for off,hit in ((-.5,True),(.5,False)):
                    pt=tuple(x+off*d for x,d in zip(c,n));self.assertEqual(old.blocked(pt,(.02,.02,.02)),hit);self.assertEqual(new.blocked(pt,(.02,.02,.02)),hit)
        for band in sc.metadata['turn_wall_bands']:
            uv=lambda p:[sum(i*j for i,j in zip(v,p))+off for v,off in zip([band['uv_u'],band['uv_v']],band['uv_offset'])]
            v0,v1=uv(band['p0']),uv(band['p1'])
            self.assertAlmostEqual(v1[0]-v0[0],band['length']/band['pitch']);self.assertAlmostEqual(v1[1],v0[1])
    def test_transfer_not_interpolated(self):
        sc=self.course(True);self.assertTrue(all(b['center'][0]>9000 and b['upstream_eye'][0]>9000 for g in add_turn_guides(sc) for b in g['boards']))
if __name__=='__main__':unittest.main()
