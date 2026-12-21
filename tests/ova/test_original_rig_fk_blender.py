# SPDX-License-Identifier: GPL-2.0-or-later
"""Actual temporary Blender rig and hidden-collection restoration guards."""
from pathlib import Path
import sys,unittest,math
import bpy
from mathutils import Matrix,Vector
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/ova'))
from oa_integrated_rig import temporary_fk_pose,evaluated_source_meshes
from author_oa_integrated_taunts import bind_surface
sys.path.insert(0,str(Path(__file__).resolve().parent))
from test_audit_md3_motion import fixture


class OriginalRigFkTests(unittest.TestCase):
    def setUp(self):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.object.armature_add();self.rig=bpy.context.object
        bpy.ops.object.mode_set(mode='EDIT');root=self.rig.data.edit_bones[0];root.name='root';root.head=(0,0,0);root.tail=(0,0,2)
        child=self.rig.data.edit_bones.new('child');child.head=(0,0,2);child.tail=(1,0,3);child.parent=root;child.inherit_scale='NONE'
        bpy.ops.object.mode_set(mode='OBJECT')
        empty=bpy.data.objects.new('ConstraintTarget',None);bpy.context.scene.collection.objects.link(empty);empty.rotation_euler=(.1,.2,.3)
        constraint=self.rig.pose.bones['child'].constraints.new('COPY_ROTATION');constraint.target=empty;constraint.influence=.25
        mesh=bpy.data.meshes.new('OriginalSkin');mesh.from_pydata([(1,0,1),(0,1,2),(0,0,3)],[],[(0,1,2)]);mesh.update()
        self.obj=bpy.data.objects.new('OriginalSkin',mesh);bpy.context.scene.collection.objects.link(self.obj)
        group=self.obj.vertex_groups.new(name='root');group.add([0,1,2],1.,'REPLACE')
        modifier=self.obj.modifiers.new('OriginalArmature','ARMATURE');modifier.object=self.rig
        bpy.context.view_layer.update()

    def points(self):
        obj=self.obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        return [(obj.matrix_world@v.co).copy() for v in obj.data.vertices]

    def assertMatrix(self,a,b):self.assertLess(max(abs(a[r][c]-b[r][c]) for r in range(4) for c in range(4)),1e-5)

    def test_original_armature_skins_rest_mesh_with_parent_consistent_fk(self):
        before=self.points();basis={b.name:b.matrix_basis.copy() for b in self.rig.pose.bones}
        delta=Matrix.Translation(Vector((.5,.2,0)))@Matrix.Rotation(math.radians(45),4,'Z')
        with temporary_fk_pose(self.rig) as apply:
            apply({b.name:delta for b in self.rig.pose.bones})
            for old,new in zip(before,self.points()):self.assertLess((new-delta@old).length,1e-5)
            self.assertLess(apply.statistics['max_requested_bone_matrix_error'],1e-5)
            self.assertTrue(self.rig.pose.bones['child'].constraints[0].mute)
        for b in self.rig.pose.bones:self.assertMatrix(b.matrix_basis,basis[b.name])
        self.assertFalse(self.rig.pose.bones['child'].constraints[0].mute)
        for a,b in zip(before,self.points()):self.assertLess((a-b).length,1e-5)

    def test_failure_restores_pose_and_constraint_state(self):
        before={b.name:b.matrix_basis.copy() for b in self.rig.pose.bones}
        with self.assertRaisesRegex(RuntimeError,'deliberate export failure'):
            with temporary_fk_pose(self.rig) as apply:
                apply({b.name:Matrix.Translation(Vector((1,2,3))) for b in self.rig.pose.bones})
                raise RuntimeError('deliberate export failure')
        for b in self.rig.pose.bones:self.assertMatrix(b.matrix_basis,before[b.name])
        self.assertFalse(self.rig.pose.bones['child'].constraints[0].mute)

    def test_uv_identity_prevents_nearest_vertex_from_stealing_a_neighbour_joint(self):
        points=((0,0,0),(.04,0,0),(0,1,0));mesh=bpy.data.meshes.new('UVIdentity')
        mesh.from_pydata(points,[],[(0,1,2)]);mesh.update();layer=mesh.uv_layers.new(name='OriginalUV')
        for loop,uv in zip(mesh.loops,((0,1),(1,1),(0,0))):layer.data[loop.index].uv=uv
        obj=bpy.data.objects.new('UVIdentity',mesh);bpy.context.scene.collection.objects.link(obj)
        native=((.03125,0,0),(.046875,0,0),(0,1,0));model=fixture([native,native])
        source=[(Vector(p),Vector((0,0,1))) for p in points]
        old=bind_surface(model.surfaces[0],0,source,set(),.04)
        correct=bind_surface(model.surfaces[0],0,source,set(),.04,uv_source=obj)
        self.assertEqual(old[1][0][2],1);self.assertEqual(correct[1][0][2],0)
        self.assertEqual(correct[1][1][2],1)

    def test_hidden_original_lod_is_temporarily_evaluated_and_links_restored(self):
        root=bpy.context.scene.collection;hidden=bpy.data.collections.new('OriginalHiddenLOD');root.children.link(hidden)
        root.objects.unlink(self.obj);hidden.objects.link(self.obj);hidden.hide_viewport=True;bpy.context.view_layer.update()
        self.assertFalse(self.obj.visible_get());before=tuple(self.obj.users_collection)
        with self.assertRaisesRegex(RuntimeError,'deliberate export failure'):
            with evaluated_source_meshes((self.obj.name,)):
                self.assertTrue(self.obj.visible_get());raise RuntimeError('deliberate export failure')
        self.assertEqual(tuple(self.obj.users_collection),before);self.assertTrue(hidden.hide_viewport);self.assertFalse(self.obj.visible_get())


result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(OriginalRigFkTests))
if not result.wasSuccessful():raise RuntimeError('Original rig/LOD restoration regression failed')
