"""Regression: the real map picker resolves an extensionless levelshot with the BSP basename."""
import io,struct,sys,unittest,zipfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'src'))
from levelshot import build_levelshot,validate_levelshot,W,H
from geometry import Scene,box
class MenuImageTests(unittest.TestCase):
 def miniature(self,other=False):
  s=Scene('elimination','fixture','arena');s.add(box(-64,128,-64,64,-16,0,'floor','merged ground floor'))
  if other:s.add(box(32,128,64,256,-16,0,'floor','merged ground floor'))
  return s
 def test_floor_shape_changes_ui_art(self):
  a=build_levelshot(self.miniature());b=build_levelshot(self.miniature(True))
  self.assertNotEqual(a,b);self.assertEqual(struct.unpack_from('<HHBB',a,12),(W,H,24,0))
 def test_reject_missing_wrong_map_art(self):
  a=build_levelshot(self.miniature());buf=io.BytesIO()
  with zipfile.ZipFile(buf,'w') as z:z.writestr('levelshots/map_a.tga',a)
  with zipfile.ZipFile(buf,'r') as z:
   validate_levelshot(z,'map_a')
   with self.assertRaises(RuntimeError):validate_levelshot(z,'map_b')
