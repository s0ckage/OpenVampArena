# SPDX-License-Identifier: MIT
"""Regression checks without a display, local game or user profile."""
from pathlib import Path
import tempfile
import unittest
from zipfile import ZipFile
from desktop_editor import Assets, Config, sources


class DesktopProfileTests(unittest.TestCase):
    def test_standalone_graphics_and_tip_timeout(self):
        import inspect, desktop_editor
        self.assertIn("if parent.winfo_viewable():win.transient(parent)",
                      inspect.getsource(desktop_editor.graphics_editor))
        self.assertIn("widget.after(4000,hide)",inspect.getsource(desktop_editor.tip))
        self.assertIn("widget.after(7000,expire)",inspect.getsource(desktop_editor.guide_hover))

    def test_editor_preserves_bom_and_routes_grouped_edits(self):
        from tempfile import TemporaryDirectory
        from desktop_editor import Config
        with TemporaryDirectory() as folder:
            hardware,rep,imported=[Path(folder)/name for name in ('qzconfig.cfg','repconfig.cfg','oq-import.cfg')]
            hardware.write_bytes(b'\xef\xbb\xbfseta cl_renderer "vulkan"\r\n// keep \xff\r\nseta sensitivity "3"\r\n')
            imported.write_bytes(b'seta sensitivity "5"\n')
            files=[hardware,rep,imported]
            cfg=Config(files)
            self.assertEqual(cfg.get("cl_renderer"),"vulkan")
            self.assertEqual(cfg.get("sensitivity"),"5")
            cfg.save({"cl_renderer":"opengl2","cg_drawGun":"2","sensitivity":"4"},refresh=True)
            self.assertEqual(hardware.read_bytes(),b'\xef\xbb\xbfseta cl_renderer "opengl2"\r\n// keep \xff\r\nseta sensitivity "3"\r\n')
            self.assertEqual(rep.read_bytes(),b'seta cg_drawGun "2"\n')
            self.assertEqual(imported.read_bytes(),b'seta sensitivity "4"\n')
            self.assertEqual(cfg.values,Config(files).values)
            cfg.save({"cg_drawGun":"1"},refresh=True)
            self.assertEqual(rep.read_bytes(),b'seta cg_drawGun "1"\n')
            imported.write_bytes(b'// outside edit')
            with self.assertRaises(ValueError):cfg.save({"cl_renderer":"vulkan"})
            self.assertEqual(Config(files).get("cl_renderer"),"opengl2")

    def test_preserve_existing_settings_and_reject_stale_save(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / 'ova-profile.cfg'
            prefix = b'// \xff\r\nbind x "+attack"\r\n'
            path.write_bytes(prefix + b'seta model "test"\r\n')
            cfg = Config([path])
            cfg.save({'model': 'new/blue', 'name': '^1Player'})
            self.assertTrue(path.read_bytes().startswith(prefix))
            self.assertEqual(Config([path]).get('model'), 'new/blue')
            self.assertRaises(ValueError, cfg.save, {'name': 'stale'})
            self.assertRaises(ValueError, Config([path]).save, {'name': 'player;quit'})

    def test_only_selected_provider(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            (root / 'baseq3').mkdir()
            with ZipFile(root / 'baseq3/pak00.pk3', 'w') as pk:
                pk.writestr('models/weapons2/rocketl/rocketl.md3', b'')
                pk.writestr('sound/weapons/rocket/rocklf1a.wav', b'')
            for selected in (False, True):
                choices, sounds = sources(Assets(root, root if selected else None, True), 4)
                self.assertEqual(3 in choices, selected)
                self.assertEqual(2 in sounds, selected)


    def test_scripts_and_crosshair_have_separate_storage(self):
        from desktop_editor import aim_profiles, aim_encode
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'ova-profile.cfg'
            cfg = Config([path])
            script = 'cg_gunX 1; sensitivity 3'
            cfg.save({'cg_weaponConfig_rl':script, 'cg_aimProfile5':aim_encode({'Gap':5})})
            cfg = Config([path])
            values, _ = aim_profiles(cfg, True, 14)
            self.assertEqual(set(values), {0,5})
            self.assertEqual(values[5]['Gap'],5)
            self.assertEqual(cfg.get('cg_weaponConfig_rl'),script)
            self.assertFalse(cfg.get('cg_weaponConfig_mg'))
            for bad in ('x\nquit', 'vstr x"'):
                self.assertRaises(ValueError, cfg.save, {'cg_weaponConfig_rl':bad})

    def test_import_demo_and_chat(self):
        from desktop_editor import prepare_demo, save_bindings, keymap
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / 'one + two;quit.dm_68'
            source.write_bytes(b'example recording')
            dest = prepare_demo(source,root)
            self.assertRegex(dest,r'^import-[a-f0-9]{24}\.dm_68$')
            self.assertEqual(dest,prepare_demo(source,root))
            self.assertEqual((root/'demos'/dest).read_bytes(),source.read_bytes())
            cfg = Config([root/'ova-profile.cfg'])
            binds = {'F4':'say_team ^1Go ^7\u2605'}
            save_bindings(cfg,{},binds)
            self.assertEqual(keymap(cfg),binds)
            self.assertRaises(ValueError,save_bindings,cfg,binds,{'F4':'say text;quit'})


class HudFileTests(unittest.TestCase):
    def test_match_and_race_survive_removing_export(self):
        from desktop_editor import ova_layout, save_ova_hud, load_ova_hud
        config=Config([])
        layouts={m:ova_layout(config,m) for m in ('Match','Race')}
        layouts['Race'][0][0]['y']-=18
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'test.ovahud'
            save_ova_hud(path,config,{'cg_hudStatOrder':'3012'},layouts)
            loaded,options=load_ova_hud(path)
        self.assertEqual(options['cg_hudStatOrder'],'3012')
        for key in layouts:self.assertEqual(layouts[key][1](),loaded[key][1]())

    def test_hud_list_is_data(self):
        from desktop_editor import oq_references
        self.assertEqual(oq_references('{ loadMenu { "hud/main.menu" "hud/timer.menu" } }'),
                         ['hud/main.menu','hud/timer.menu'])
        for ref in ('../menu.menu','C:/autoexec.cfg','hud/../../bad.menu','hud/other.txt'):
            with self.assertRaises(ValueError):oq_references('{ loadMenu { "'+ref+'" } }')

if __name__ == '__main__':
    unittest.main()
