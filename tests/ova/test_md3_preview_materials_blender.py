# SPDX-License-Identifier: GPL-2.0-or-later
import bpy,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/ova'))
from md3_preview_materials import reuse_materials


class PreviewMaterialTests(unittest.TestCase):
    def setUp(self):
        self.mesh=bpy.data.meshes.new('Two actual material faces')
        self.mesh.from_pydata([(0,0,0),(1,0,0),(0,1,0),(1,1,0)],[],[(0,1,2),(1,3,2)])
        self.old=[bpy.data.materials.new('Original '+str(i)) for i in range(2)]
        self.new=[bpy.data.materials.new('Reused '+str(i)) for i in range(2)]
        for m in self.old:self.mesh.materials.append(m)
        self.mesh.polygons[0].material_index=1;self.mesh.polygons[1].material_index=0
    def tearDown(self):
        bpy.data.meshes.remove(self.mesh)
        for m in self.old+self.new:bpy.data.materials.remove(m)
    def test_actual_blender_clear_resets_indices_and_reuse_restores_them(self):
        self.mesh.materials.clear()
        self.assertEqual([p.material_index for p in self.mesh.polygons],[0,0])
        for m in self.old:self.mesh.materials.append(m)
        self.mesh.polygons[0].material_index=1
        reuse_materials(self.mesh,self.new)
        self.assertEqual([p.material_index for p in self.mesh.polygons],[1,0])
        self.assertEqual(list(self.mesh.materials),self.new)
    def test_repeated_palette_reuse_retains_face_slots(self):
        for _ in range(4):
            reuse_materials(self.mesh,self.new);reuse_materials(self.mesh,self.old)
            self.assertEqual([p.material_index for p in self.mesh.polygons],[1,0])
    def test_layout_mismatch_rejected_before_any_mutation(self):
        with self.assertRaisesRegex(ValueError,'layout'):reuse_materials(self.mesh,self.new[:1])
        self.assertEqual(list(self.mesh.materials),self.old)
        self.assertEqual([p.material_index for p in self.mesh.polygons],[1,0])
    def test_none_material_rejected_without_mutation(self):
        with self.assertRaisesRegex(ValueError,'layout'):reuse_materials(self.mesh,[self.new[0],None])
        self.assertEqual(list(self.mesh.materials),self.old)

result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(PreviewMaterialTests))
if not result.wasSuccessful():raise RuntimeError('Preview material regression failed')