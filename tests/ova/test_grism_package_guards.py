# SPDX-License-Identifier: GPL-2.0-or-later
"""Packaging rejection guards; actual authoring/runtime QA is separate."""
from pathlib import Path
import ast,hashlib,json,shutil,subprocess,sys,tempfile,unittest

class GrismPackageGuards(unittest.TestCase):
    def setUp(self):
        self.temp=Path(tempfile.gettempdir()).resolve()
        self.root=Path(tempfile.mkdtemp(prefix='ova-grism-package-')).resolve()
        self.assertTrue(self.root.is_relative_to(self.temp))
        self.source=Path(__file__).resolve().parents[2]
        self.generator=self.source/'tools/ova/author_grism_cabbage.py'
        self.script=self.source/'tools/ova/package_grism_cabbage.py'
        tree=ast.parse(self.generator.read_text())
        stock=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='STOCK_MESH_SHA256' for t in n.targets))
        self.authored=self.root/'authored';self.primary=self.authored/'primary';self.primary.mkdir(parents=True)
        self.output=self.root/'archive.pk3'
        self.report={'provider':'OpenArena','model':'sarge','lod':'primary',
            'rig_sha256':'c377d401990d3d6ce51b0a45426dd3e728a1d99e6c58d002b64ec77eca98c78d',
            'generator_sha256':hashlib.sha256(self.generator.read_bytes()).hexdigest(),
            'source_meshes_sha256':{p:stock['models/players/sarge/'+p+'.md3'] for p in ('upper','lower')},
            'source_rig_unchanged':True,'lower_audit':{'mechanical_deformation':'PASS'},
            'upper_audits':{str(bank):{clip:{'mechanical_deformation':'PASS'} for clip in ('offensive','dance')} for bank in (0,1)},
            'sole_error_units':{'R':0,'L':0},'limb_length_max_error':0}
    def tearDown(self):
        self.assertTrue(self.root.resolve().is_relative_to(self.temp))
        self.assertTrue(self.root.name.startswith('ova-grism-package-'))
        shutil.rmtree(self.root)
    def invoke(self):
        (self.primary/'AUTHORING.json').write_text(json.dumps(self.report))
        return subprocess.run([sys.executable,'-I','-B',str(self.script),str(self.authored),str(self.output)],capture_output=True,text=True)
    def rejected(self,result,message):
        self.assertNotEqual(result.returncode,0);self.assertIn(message,result.stderr);self.assertFalse(self.output.exists())
    def test_ql_provider_cannot_be_declared_free_oa(self):
        self.report['provider']='QuakeLive';self.rejected(self.invoke(),'Only original free OA')
    def test_failed_mesh_audit_blocks_archive(self):
        self.report['upper_audits']['1']['dance']['mechanical_deformation']='FAIL'
        self.rejected(self.invoke(),'Failed source deformation audit')
    def test_nonfinite_limb_proof_is_rejected(self):
        self.report['limb_length_max_error']=float('nan');self.rejected(self.invoke(),'Invalid fixed-limb proof')
    def test_altered_md3_is_rejected_before_publication(self):
        self.report['files']={'upper_offensive_0.md3':'0'*64}
        model=self.primary/'upper_offensive_0.md3';model.write_bytes(b'Altered untrusted model')
        self.rejected(self.invoke(),'Authored input integrity failed');self.assertEqual(model.read_bytes(),b'Altered untrusted model')
    def test_existing_output_is_preserved(self):
        self.output.write_bytes(b'Protected previous build')
        result=self.invoke();self.assertNotEqual(result.returncode,0);self.assertIn('fresh output',result.stderr)
        self.assertEqual(self.output.read_bytes(),b'Protected previous build')

if __name__=='__main__':unittest.main()
