
from tempfile import TemporaryDirectory
import unittest
import desktop_editor as de
from pathlib import Path

class NamedSettings(unittest.TestCase):
    def setUp(self):
        temp=TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.file=Path(temp.name)/'ova-profile.cfg'
        self.file.write_text('bind q "+moveup"\nseta cg_drawCrosshair "5"\nseta sensitivity "4"\n')
    def book(self):
        cfg=de.Config([self.file])
        before=de.keymap(cfg)
        return de.BindBook(cfg,before.copy()),before
    def test_restore(self):
        for kind,text in [('script','alias +myrail "weapon 7; +attack"\nalias -myrail "-attack"\n+myrail'),
                          ('script','set mysetting "weapon 7; cg_fov 103"\nvstr mysetting'),
                          ('say_team','^2Hello')]:
            b,pre=self.book()
            item=dict(enabled=True,key='Q',kind=kind,body=text)
            self.assertFalse(de.check_script(item,b.cfg,de.guide_entries()))
            b.update('Rail','Rail',item)
            b.save(pre)
            b,pre=self.book()
            self.assertEqual(pre['Q'],de.script_parts(item)[1])
            b.update('Rail','Rail',dict(item,enabled=False))
            b.save(pre)
            b,pre=self.book()
            self.assertEqual(pre['Q'],'+moveup')
            self.assertNotIn('mysetting',self.file.read_text())
            self.assertNotIn('alias +myrail',self.file.read_text())
    def test_manual_override_and_conflict(self):
        b,pre=self.book()
        entry=dict(key='Q',kind='say',body='Ready',enabled=True)
        b.update(None,'alpha',entry)
        with self.assertRaises(ValueError):b.update(None,'beta',entry)
        b.save(pre)
        self.file.write_text(self.file.read_text().replace('say Ready','+attack'))
        b,pre=self.book()
        b.update('alpha','',None)
        b.save(pre)
        self.assertEqual(self.book()[1]['Q'],'+attack')
    def test_guard(self):
        b,_=self.book()
        for kind,text in [('script','alias again "again"\nagain'),('script','set n "vstr n"\nvstr n'),('say','test;quit')]:
            with self.assertRaises(ValueError):de.check_script(dict(kind=kind,body=text),b.cfg,{})
        self.assertTrue(de.check_script(dict(kind='script',body='cg_unknown 4'),b.cfg,{}))
    def test_guide_and_profiles(self):
        guide=de.guide_entries()
        self.assertFalse(set(de.SCOPED_KEYS[True])-{k.lower() for k in guide})
        for key in ('exec','alias','exportuserconfig','bind','vstr'):
            group,desc,_=guide[key]
            self.assertEqual(group,'Console')
            self.assertIn('\nDE  ',desc)
        for name in ('..','aux','NUL','folder/keys','two words','k'*44):
            with self.assertRaises(ValueError):de.named_path(self.file.parent,name,'.gfx')

    def test_languages(self):
        for name,(_,desc,_) in de.guide_entries().items():
            lines=desc.splitlines()
            self.assertEqual(len(lines),5,name)
            for i,lang in enumerate(('en','de','fr','it','es')):
                expected=lines[i][4:] if i else lines[0]
                self.assertTrue(expected.strip(),name)
                self.assertNotIn('<unk>',expected,name)
                self.assertEqual(de.guide_description(desc,lang),expected,name)
        for key in ('Cvar Guide','Scripts','HUD profiles','My graphics profiles','Turn off','File'):
            self.assertTrue(all(de.LOCAL_TEXT[key]),key)
            self.assertEqual(len(de.LOCAL_TEXT[key]),4)

    def test_graphics(self):
        for client in (True,False):
            for backend in ('VK','GL1','GL2'):
                cfg=de.Config([self.file])
                for preset in de.PRESET_COLUMNS:
                    values=de.graphics_values(cfg,client,backend,preset)
                    edits=de.graphics_edits(client,backend,values)
                    cfg.save(edits)
                    cfg=de.Config([self.file])
                    self.assertEqual(de.graphics_values(cfg,client,backend,'Custom'),values)
                    self.assertEqual(cfg.get('cg_drawCrosshair'),'5')
                    self.assertEqual(cfg.get('sensitivity'),'4')
                for key in ('name','cg_fov','cg_drawCrosshair','sensitivity'):
                    with self.assertRaises(ValueError):de.graphics_edits(client,backend,{key:'1'})

if __name__=='__main__':unittest.main()
