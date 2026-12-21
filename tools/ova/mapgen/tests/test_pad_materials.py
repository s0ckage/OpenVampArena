"""Physical-to-visual registration and supplied Q3 shader assets."""
import sys,math,json,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'src'))
import main,race
from race_graphics import texcoords,pixel,tail,write_graphics
from materials import write_assets
class PadRegistration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scene=race.generate(dict(main.RACE_DEFAULTS,seed=648462812,start_pad='on'),'pads','qa',json.loads((ROOT/'config/race_entities.json').read_text()))
    def test_direction_in_world_for_every_device(self):
        count=0
        for d in self.scene.metadata['race_devices']:
            if d['kind']=='teleport':continue
            count+=1;v=d['visual'];cx,cy,cz=v['center'];fx,fy=v['forward']
            u,t=texcoords(v,(cx,cy,cz));self.assertAlmostEqual(u,.5);self.assertAlmostEqual(t,.5)
            front=(cx+fx*v['length']/2,cy+fy*v['length']/2,cz)
            self.assertAlmostEqual(texcoords(v,front)[1],0);self.assertAlmostEqual(texcoords(v,front)[0],.5)
            self.assertGreater(d['velocity'][0]*fx+d['velocity'][1]*fy,0)
            poly=v['polygon']
            area=abs(sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(poly,poly[1:]+poly[:1])))/2
            self.assertGreater(area,6*42*36)
            trig=next(bs[0] for e,bs in self.scene.entities if e.get('target')==d['target'] and e['classname']=='trigger_push')
            ground={(round(x,4),round(y,4)) for x,y,z in trig.vertices}
            self.assertEqual(ground,{(round(x,4),round(y,4)) for x,y in poly})
            if d['kind']=='lift':self.assertEqual(len(poly),16)
        self.assertGreaterEqual(count,3)
    def test_forward_marks_black_yellow_and_hyper_runner(self):
        for kind in ('tactical','start','hyper','lift'):
            for band in [pixel(kind,x,y)[0] for x in range(4,128,12) for y in range(4,128,12)]:
                self.assertTrue(max(band)<50 or band[0]>band[2]*3)
        ys=[]
        for i in range(6):
            pixels=[y for y in range(128) if tail(115,y,i)!=(0,0,0)]
            self.assertTrue(pixels);ys.append(sum(pixels)/len(pixels))
        self.assertEqual(ys,sorted(ys,reverse=True))
    def test_canonical_tga_arrival_direction(self):
        from race_graphics import image
        from race_surface_art import turns
        with tempfile.TemporaryDirectory() as td:
            p=Path(td)/'chevrons.tga';image(p,lambda x,y:(x,y,127),16)
            raw=p.read_bytes()
            self.assertEqual(raw[17]&32,0)
            # ioquake3 R_LoadTGA unconditionally reads bottom row first.
            for x,y in [(0,0),(7,12),(2,15)]:
                i=18+3*((15-y)*16+x);self.assertEqual(tuple(raw[i:i+3][::-1]),(x,y,127))
        # The white arrowhead is further along the increasing U=course arclength
        # than either wing. Colour signals remain distinct without hue.
        def light_x(y):return [x for x in range(256) if min(turns(x,y,256))>190]
        self.assertGreater(max(light_x(128)),max(light_x(45))+45)
    def test_solid_bevel_keeps_top_extent(self):
        q=[b for b in self.scene.brushes if b.tag=='machined deck with eight-unit exposed bevel'];self.assertGreater(len(q),10)
        faces=[(b,f) for b in q for f in b.faces if f.material=='bevel_metal' and .55<f.normal[2]<.85]
        self.assertGreater(len(faces),20)
        for b,f in faces:
            vertices=[b.vertices[i] for i in f.ids];self.assertAlmostEqual(max(p[2] for p in vertices)-min(p[2] for p in vertices),8,delta=.02)
    def test_pulse_masks_and_only_hyper_animates_rails(self):
        with tempfile.TemporaryDirectory() as td:
            b=Path(td);write_assets(b,'qa','graphite',race_mode=True);write_graphics(self.scene,b)
            text=(b/'scripts/qa.shader').read_text()
            for d in self.scene.metadata['race_devices']:
                if d['kind']=='teleport':continue
                sh=text.split('textures/qa/'+d['visual']['material']+'\n{\n')[1].split('\n}\n')[0]
                self.assertIn('rgbGen wave sin',sh);self.assertIn('tcGen vector',sh)
                self.assertEqual('animMap 8' in sh,d['kind']=='hyper')
            self.assertEqual(len(list((b/'textures/qa').glob('speed_fx?.tga'))),6)
