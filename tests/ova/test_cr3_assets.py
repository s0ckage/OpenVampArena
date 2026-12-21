#!/usr/bin/env python3
"""Exercise the actual asset transformer on small generated inputs."""
import hashlib
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from prepare_cr3_assets import prepare, MASK, ALPHA

class MaterialPatchTests(unittest.TestCase):
    def source(self, path, invalid=False, unsafe=False):
        header=struct.pack("<BBBHHBHHHHBB",0,0,2,0,0,0,0,0,2,1,32,8)
        pixels=bytes((0,0,0,255,255,255,255,255))
        if invalid:pixels=bytes((3,3,3,255))+pixels[4:]
        with ZipFile(path,"w") as z:
            z.writestr(MASK,header+pixels)
            z.writestr("scripts/ova_player_outline.shader","deformVertexes wave 100 sin 0.3 0 0 0")
            if unsafe:z.writestr("../bad",b"test")
    def test_mask_alpha_and_two_real_colours(self):
        with TemporaryDirectory() as tmp:
            src=Path(tmp)/"in.pk3";a=Path(tmp)/"a.pk3";b=Path(tmp)/"b.pk3"
            self.source(src);before=src.read_bytes();prepare(src,a);prepare(src,b)
            self.assertEqual(before,src.read_bytes());self.assertEqual(a.read_bytes(),b.read_bytes())
            with ZipFile(a) as z:
                alpha=z.read(ALPHA)[18:]
                self.assertEqual(alpha,bytes((255,255,255,0,255,255,255,255)))
                shader=z.read("scripts/ova_player_twotone.shader")
                self.assertIn(b"rgbGen entity\n",shader);self.assertIn(b"rgbGen entityDarkTone",shader)
                self.assertIn(b"blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA",shader)
    def test_invalid_mask_is_rejected_before_output(self):
        with TemporaryDirectory() as tmp:
            src=Path(tmp)/"in.pk3";out=Path(tmp)/"out.pk3";self.source(src,invalid=True)
            with self.assertRaises(ValueError):prepare(src,out)
            self.assertFalse(out.exists())
    def test_unsafe_input_is_not_repackaged(self):
        with TemporaryDirectory() as tmp:
            src=Path(tmp)/"in.pk3";out=Path(tmp)/"out.pk3";self.source(src,unsafe=True)
            with self.assertRaises(ValueError):prepare(src,out)
            self.assertFalse(out.exists())
if __name__=="__main__":unittest.main()
