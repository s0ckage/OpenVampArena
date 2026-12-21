# SPDX-License-Identifier: GPL-2.0-or-later
"""Negative packaging controls; no game assets or fabricated positive proof."""
from pathlib import Path
import ast,hashlib,json,shutil,subprocess,sys,tempfile,unittest


class BeretPackageGuards(unittest.TestCase):
    def setUp(self):
        self.temp=Path(tempfile.gettempdir()).resolve()
        self.root=Path(tempfile.mkdtemp(prefix='ova-beret-package-')).resolve()
        self.assertTrue(self.root.is_relative_to(self.temp))
        self.source=Path(__file__).resolve().parents[2]
        tools=self.source/'tools/ova';self.generator=tools/'author_beret_articulated.py'
        self.script=tools/'package_beret_articulated.py'
        tree=ast.parse(self.generator.read_text())
        stock=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='STOCK_MESH_SHA256' for t in n.targets))
        names=('author_beret_taunts.py','rigged_md3.py','rigid_motion.py','md3_blender_rig.py','author_oa_taunt_model.py','prepare_hq_models.py','prepare_taunt_model.py','audit_md3_motion.py')
        self.authored=self.root/'authored';self.authored.mkdir();self.output=self.root/'archive.pk3'
        self.report={'provider':'OpenArena','model':'beret',
            'source_rig_sha256':'1f4097acc9b5e3db023755b18e622d9df2b5e0642b8d44707e56cd77ad79ed41',
            'source_unchanged':True,'generator_sha256':hashlib.sha256(self.generator.read_bytes()).hexdigest(),
            'source_mesh_sha256':stock,'generator_inputs_sha256':{n:hashlib.sha256((tools/n).read_bytes()).hexdigest() for n in names},
            'audits':{n:{'mechanical_deformation':'PASS'} for n in ('lower_dance.md3','upper_offensive.md3','upper_dance.md3')},
            'limb_length_max_error':0,'sole_errors':{'L':0,'R':0}}
    def tearDown(self):
        self.assertTrue(self.root.resolve().is_relative_to(self.temp))
        self.assertTrue(self.root.name.startswith('ova-beret-package-'))
        shutil.rmtree(self.root)
    def invoke(self):
        (self.authored/'AUTHORING.json').write_text(json.dumps(self.report))
        return subprocess.run([sys.executable,'-I','-B',str(self.script),str(self.authored),str(self.output)],capture_output=True,text=True)
    def rejected(self,result,message):
        self.assertNotEqual(result.returncode,0);self.assertIn(message,result.stderr);self.assertFalse(self.output.exists())
    def test_proprietary_provider_cannot_be_declared_free(self):
        self.report['provider']='QuakeLive';self.rejected(self.invoke(),'Only original free OA')
    def test_stale_dependency_blocks_reuse(self):
        self.report['generator_inputs_sha256']['md3_blender_rig.py']='0'*64;self.rejected(self.invoke(),'Stale authoring dependency')
    def test_failed_deformation_blocks_archive(self):
        self.report['audits']['upper_dance.md3']['mechanical_deformation']='FAIL';self.rejected(self.invoke(),'Failed source deformation audit')
    def test_nonfinite_foot_proof_is_rejected(self):
        self.report['sole_errors']['R']=float('nan');self.rejected(self.invoke(),'Failed actual sole contact check')
    def test_altered_md3_is_rejected_before_publication(self):
        self.report['files']={'upper_offensive.md3':'0'*64};model=self.authored/'upper_offensive.md3';model.write_bytes(b'Altered untrusted model')
        self.rejected(self.invoke(),'Authored input integrity failed');self.assertEqual(model.read_bytes(),b'Altered untrusted model')
    def test_previous_output_cannot_be_overwritten(self):
        self.output.write_bytes(b'Protected previous build');result=self.invoke();self.assertNotEqual(result.returncode,0);self.assertIn('fresh output',result.stderr);self.assertEqual(self.output.read_bytes(),b'Protected previous build')


if __name__=='__main__':unittest.main()
