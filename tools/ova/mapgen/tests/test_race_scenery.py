"""Real first-hit traces in small convex source scenes; no q3map2 claim."""
from pathlib import Path
import sys,unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'src'))
from geometry import Scene,box
from race import Node,sweep
from race_scenery import add_scenery,trace,CLIP,OUTER
def fixture(foreign=False,opening=True):
    a=Node(0,0,0,0,320,0,-1);b=Node(0,640,0,0,320,640,0);sc=Scene('race','bay','bay')
    sc.metadata.update(centerline=[vars(a),vars(b)],discontinuity_after=[])
    sc.add(sweep(a,b,160,192,160,192,0,144,'edge','wall',tag='outdoor parapet'))
    sc.add(sweep(a,b,160,192,160,192,144,512,'sky','sky',tag='high sky window' if opening else 'closed wall'))
    sc.add(sweep(a,b,-192,192,-192,192,512,544,'caulk','wall','sky',tag='local sky cap'))
    sc.add(sweep(a,b,-160,160,-160,160,-32,0,'floor','wall',tag='running deck'))
    if foreign:sc.add(box(320,480,100,530,0,1600,'wall','remote portal chamber'))
    sc.seal();return sc
class Scenery(unittest.TestCase):
    def test_real_view_and_exact_clip(self):
        sc=fixture();orig=next(b for b in sc.brushes if b.tag=='high sky window');arr=add_scenery(sc);self.assertEqual(len(arr),1)
        d=arr[0];a,b=d['view_eye'],d['view_target'];obj,hit=trace(sc.brushes,a,b);self.assertEqual(obj.tag,d['first_visible_brush'])
        cp,_=trace(sc.brushes,a,b,'player');self.assertEqual(cp.planes,orig.planes);self.assertTrue(all(f.material==CLIP for f in cp.faces))
        self.assertLess(d['footprint'][0][0],min(v[0] for v in obj.vertices))
        self.assertEqual(sum(b.tag in OUTER for b in sc.brushes),6)
        self.assertGreater(sc.metadata['outer_bounds'][1][0],max(v[0] for v in obj.vertices))
        # Put the old sky wall back: the same view now fails by first contact.
        self.assertEqual(trace(sc.brushes+[orig],a,b)[0].tag,'high sky window')
    def test_remote_course_rejection(self):
        sc=fixture(foreign=True);self.assertEqual(add_scenery(sc),[]);self.assertTrue(any(b.tag=='high sky window' for b in sc.brushes))
    def test_closed_sections_unchanged(self):
        sc=fixture(opening=False);before=sc.text();self.assertEqual(add_scenery(sc),[]);self.assertEqual(sc.text(),before)
if __name__=='__main__':unittest.main()
