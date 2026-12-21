# SPDX-License-Identifier: GPL-2.0-or-later
"""Actual rest-skin/UV/native-endpoint guards with an independent tiny MD3."""
from pathlib import Path
import sys,unittest
import bpy
from mathutils import Matrix,Vector
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools/ova'))
sys.path.insert(0,str(Path(__file__).resolve().parent))
from source_armature_clip import register_source_pose,bake_armature_clip
from oa_integrated_rig import evaluated_source_meshes
from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections
from author_oa_taunt_model import VERTEX,TAG
from test_audit_md3_motion import fixture


class SourceArmatureClipTests(unittest.TestCase):
    def setUp(self):
        bpy.ops.wm.read_factory_settings(use_empty=True);bpy.ops.object.armature_add();self.rig=bpy.context.object
        bpy.ops.object.mode_set(mode='EDIT');bone=self.rig.data.edit_bones[0];bone.name='root';bone.head=(0,0,0);bone.tail=(0,0,1)
        bpy.ops.object.mode_set(mode='OBJECT');self.rest=((0,0,0),(3,0,0),(0,4,0));mesh=bpy.data.meshes.new('Skin');mesh.from_pydata(self.rest,[],[(0,1,2)]);mesh.update();uv=mesh.uv_layers.new()
        for loop,value in zip(mesh.loops,((0,1),(1,1),(0,0))):uv.data[loop.index].uv=value
        self.obj=bpy.data.objects.new('Skin',mesh);bpy.context.scene.collection.objects.link(self.obj)
        group=self.obj.vertex_groups.new(name='root');group.add([0,1,2],1,'REPLACE');modifier=self.obj.modifiers.new('OriginalArmature','ARMATURE');modifier.object=self.rig
        tag=bpy.data.objects.new('tag_torso',None);bpy.context.scene.collection.objects.link(tag);tag.parent=self.rig;tag.parent_type='BONE';tag.parent_bone='root'
        bpy.context.view_layer.update();self.stock=fixture([self.rest,self.rest]);self.identity={'root':Matrix.Identity(4)}

    def test_actual_skin_translation_and_tags_keep_native_endpoints(self):
        delta={'root':Matrix.Translation(Vector((2,1,0)))}
        raw,receipt=bake_armature_clip(self.stock,0,('Skin',),self.rig,[self.identity,delta,self.identity],name='offensive',frame_msec=90)
        actual=load_model(raw);stream=surface_sections(actual.surfaces[0])[3];base=surface_sections(self.stock.surfaces[0])[3][:24]
        self.assertEqual(stream[:24],base);self.assertEqual(stream[-24:],base)
        points=[tuple(v/64 for v in p[:3]) for p in VERTEX.iter_unpack(stream[24:48])]
        self.assertEqual(points,[(x+2,y+1,z) for x,y,z in self.rest])
        self.assertEqual(actual.tags[:TAG.size],self.stock.tags[:TAG.size]);self.assertEqual(actual.tags[-TAG.size:],self.stock.tags[:TAG.size])
        self.assertEqual(TAG.unpack(actual.tags[TAG.size:2*TAG.size])[1:4],(2.,1.,0.))
        self.assertTrue(receipt['original_vertex_normal_tag_endpoints'])

    def test_registration_rejects_a_deforming_fit(self):
        self.obj.data.vertices[1].co.x+=1;bpy.context.view_layer.update()
        with self.assertRaisesRegex(ValueError,'differs by'):register_source_pose(self.stock,0,('Skin',))

    def test_nonrigid_second_pose_restores_after_a_successful_first_pose(self):
        before=self.rig.pose.bones['root'].matrix_basis.copy();delta={'root':Matrix.Translation(Vector((2,1,0)))}
        stretch={'root':Matrix.Diagonal((2.,1.,1.,1.))}
        with self.assertRaisesRegex(ValueError,'Non-rigid transform'):
            bake_armature_clip(self.stock,0,('Skin',),self.rig,[self.identity,delta,stretch,self.identity],name='offensive',frame_msec=90)
        after=self.rig.pose.bones['root'].matrix_basis
        self.assertLess(max(abs(before[r][c]-after[r][c]) for r in range(4) for c in range(4)),1e-6)
        actual=self.obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        self.assertEqual([tuple(v.co) for v in actual.data.vertices],list(self.rest))

    def test_whole_hidden_author_graph_evaluates_real_skin_and_restores_links(self):
        root=bpy.context.scene.collection;hidden=bpy.data.collections.new('OriginalHiddenUpperRig');root.children.link(hidden)
        objects=(self.rig,self.obj,bpy.data.objects['tag_torso']);before={o.name:tuple(o.users_collection) for o in objects}
        for obj in objects:
            for collection in tuple(obj.users_collection):collection.objects.unlink(obj)
            hidden.objects.link(obj)
        original={o.name:tuple(o.users_collection) for o in objects};hidden.hide_viewport=True;bpy.context.view_layer.update()
        self.assertTrue(all(not obj.visible_get() for obj in objects))
        with evaluated_source_meshes(tuple(obj.name for obj in objects)):
            delta={'root':Matrix.Translation(Vector((2,1,0)))}
            raw,_=bake_armature_clip(self.stock,0,('Skin',),self.rig,[self.identity,delta,self.identity],name='offensive',frame_msec=90)
            stream=surface_sections(load_model(raw).surfaces[0])[3]
            self.assertEqual([tuple(v/64 for v in p[:3]) for p in VERTEX.iter_unpack(stream[24:48])],[(x+2,y+1,z) for x,y,z in self.rest])
            self.assertTrue(all(obj.visible_get() for obj in objects))
        for obj in objects:self.assertEqual(tuple(obj.users_collection),original[obj.name])
        self.assertTrue(hidden.hide_viewport);self.assertTrue(all(not obj.visible_get() for obj in objects))

    def test_real_empty_surface_is_retained_without_fake_uv_or_vertices(self):
        from prepare_hq_models import SURFACE
        mesh=bpy.data.meshes.new('OriginalEmpty');empty=bpy.data.objects.new('OriginalEmpty',mesh)
        bpy.context.scene.collection.objects.link(empty);bpy.context.view_layer.update()
        fields=(b'IDP3',b'empty',0,2,0,0,0,*([SURFACE.size]*5))
        header=list(self.stock.header);header[6]=2;header[11]+=SURFACE.size
        stock=type(self.stock)(tuple(header),self.stock.frames,self.stock.tags,[self.stock.surfaces[0],(fields,SURFACE.pack(*fields),[])])
        for refine in (False,True):
            raw,_=bake_armature_clip(stock,0,('Skin','OriginalEmpty'),self.rig,
                [self.identity,{'root':Matrix.Translation(Vector((2,1,0)))},self.identity],
                name='offensive',frame_msec=90,refine_uv=refine)
            actual=load_model(raw);self.assertEqual(len(actual.surfaces),2)
            self.assertEqual(actual.surfaces[1][0][5:7],(0,0))
            self.assertEqual(surface_sections(actual.surfaces[1])[3],b'')
        self.assertIsNone(mesh.uv_layers.active)

    def test_evaluated_parent_option_preserves_exact_skin_and_endpoint_bytes(self):
        delta={'root':Matrix.Translation(Vector((2,1,0)))}
        args=(self.stock,0,('Skin',),self.rig,[self.identity,delta,self.identity])
        old,_=bake_armature_clip(*args,name='offensive',frame_msec=90)
        current,_=bake_armature_clip(*args,name='offensive',frame_msec=90,stable_fk=True)
        self.assertEqual(old,current)

    def test_evaluated_parent_option_restores_after_invalid_pose(self):
        before=self.rig.pose.bones['root'].matrix_basis.copy()
        with self.assertRaisesRegex(ValueError,'Non-rigid transform'):
            bake_armature_clip(self.stock,0,('Skin',),self.rig,
                [self.identity,{'root':Matrix.Diagonal((2.,1.,1.,1.))},self.identity],
                name='offensive',frame_msec=90,stable_fk=True)
        actual=self.rig.pose.bones['root'].matrix_basis
        self.assertLess(max(abs(before[r][c]-actual[r][c]) for r in range(4) for c in range(4)),1e-6)

    def test_opt_in_rigid_refinement_keeps_exact_unambiguous_clip(self):
        delta={'root':Matrix.Translation(Vector((2,1,0)))}
        args=(self.stock,0,('Skin',),self.rig,[self.identity,delta,self.identity])
        old,_=bake_armature_clip(*args,name='offensive',frame_msec=90)
        new,receipt=bake_armature_clip(*args,name='offensive',frame_msec=90,refine_uv=True)
        self.assertEqual(old,new)
        self.assertEqual(receipt['full_uv_refinement']['observations'],3)
        self.assertFalse(receipt['full_uv_refinement']['adopted'])

    def test_opt_in_refinement_does_not_admit_stretched_original(self):
        self.obj.data.vertices[1].co.x+=1;bpy.context.view_layer.update()
        with self.assertRaisesRegex(ValueError,'differs by'):
            register_source_pose(self.stock,0,('Skin',),refine_uv=True)

    def test_clip_cannot_exceed_authoritative_offensive_timer(self):
        with self.assertRaisesRegex(ValueError,'timing'):
            bake_armature_clip(self.stock,0,('Skin',),self.rig,[self.identity]*160,name='offensive',frame_msec=25)


    def test_long_reference_preview_is_explicit_and_does_not_change_gameplay_timer(self):
        for count in (80,90):
            poses=[self.identity]*count
            with self.assertRaisesRegex(ValueError,'timing'):
                bake_armature_clip(self.stock,0,('Skin',),self.rig,poses,name='offensive',frame_msec=50)
            raw,receipt=bake_armature_clip(self.stock,0,('Skin',),self.rig,poses,
                name='offensive',frame_msec=50,reference_preview=True)
            self.assertEqual(load_model(raw).header[4],count)
            self.assertIn('existing gameplay Offensive timer unchanged',receipt['reference_only'])
        with self.assertRaisesRegex(ValueError,'timing'):
            bake_armature_clip(self.stock,0,('Skin',),self.rig,[self.identity]*91,
                name='offensive',frame_msec=50,reference_preview=True)


result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(SourceArmatureClipTests))
if not result.wasSuccessful():raise RuntimeError('Source Armature MD3 regression failed')
