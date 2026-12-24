# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline test authority. No remote requests and no operator keys."""
import hashlib
import json
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import patch
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
import release
import update_client as trust


class ReleaseTests(unittest.TestCase):
    def test_startup_version(self):
        from pathlib import Path
        root = Path(__file__).resolve().parents[3]
        version = release.VERSION
        self.assertIn('#define RATMOD_VERSION "OpenVampArena '+version+'"',
                      (root/'gamecode/code/qcommon/q_shared.h').read_text())
        self.assertIn('#define VERSION "'+version+'"', (Path(__file__).parent/'launcher.c').read_text())
        self.assertIn('"'+version+'"', (root/'code/qcommon/q_shared.h').read_text())
        menu=(root/'gamecode/code/q3_ui/ui_menu.c').read_text()
        self.assertIn("uis.realtime-ovaIntroStart>=6000",menu)
        self.assertIn("introClock>0 &&",menu)
        self.assertIn('ovaIntroStart>=1200 && !trap_Cvar_VariableValue("com_minimized")',menu)

    def test_distribution_filenames(self):
        for platform, ext in (("Windows", ".zip"), ("Linux", ".tar.gz")):
            stem = f"{release.PROJECT}-v{release.VERSION}-{platform}-x64"
            self.assertEqual(release.archive_name(platform, "Update"), stem + ext)
            self.assertEqual(release.archive_name(platform, "Dedicated"), stem + "-Dedicated" + ext)

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.work = Path(folder.name)
        self.owner = Ed25519PrivateKey.generate()
        anchor = patch.object(trust,"PUBLIC_KEY",self.owner.public_key().public_bytes_raw())
        anchor.start()
        self.addCleanup(anchor.stop)
        self.addCleanup(setattr,trust,"WINDOWS",trust.WINDOWS)

    def test_audio_notice(self):
        def notice(arg):
            return json.dumps({"sources": [{"member": "s.ogg", "output": "fx/a.wav",
                                          "conversion": [arg, "-ac", "1", "a.wav"]}]}).encode()
        release.check_audio_notice(notice("s.ogg"))
        path = self.work / "DRIP_SOUND_SOURCE.json"
        path.write_bytes(notice(r"X:\build\s.ogg"))
        with self.assertRaisesRegex(ValueError, "Nonportable"):
            release.check_audio_inputs(self.work)
        path.write_bytes(notice("s.ogg"))
        pack = self.work / "openvamparena/ova10.pk3"
        pack.parent.mkdir()
        with release.zipfile.ZipFile(pack, "w") as z:
            z.writestr("licenses/ova_gore/DRIP_SOUND_SOURCE.json", notice("/tmp/s.ogg"))
        with self.assertRaisesRegex(ValueError, "Nonportable"):
            release.check_audio_inputs(self.work)

    def test_initial_policy_renewal(self):
        with patch.object(release, "VERSION", release.BASELINE):
            stamp = int(time.time())
            data = dict(type="release-policy-v1", repo=release.REPO, project=release.PROJECT,
                        platform="Windows", issued=stamp-5, expires=stamp+60, sequence=5,
                        version=list(trust.VERSION), key="", release="", revoked=["a"*64])
            def renew(prev):
                return release.make_policy(self.owner, "Windows",
                        release.policy_metadata(self.work, "Windows"), prev)
            before = json.loads(release.raw_sign(self.owner, data))
            after = json.loads(renew(before))
            trust.verify_ed25519(after, trust.PUBLIC_KEY)
            self.assertEqual(after["sequence"], 6)
            for name in ("version", "revoked", "release", "key"):
                self.assertEqual(after[name], before[name])
            for override in ({"version":[99, 1]}, {"key":"b"*64}, {"release":"c"*64},
                             {"project":"Other"}, {"platform":"Linux"}):
                with self.assertRaises(ValueError):
                    renew(json.loads(release.raw_sign(self.owner, dict(data, **override))))
            with self.assertRaises(ValueError):
                renew(dict(before, sequence=100))
            with self.assertRaises(ValueError):
                renew(None)

    def test_private_material(self):
        for name in ("runtime/owner.ED25519", "runtime/.env.local", "runtime/recovery.dpapi",
                     "bin/key.p12", "runtime/copy.ZIP.AGE", "runtime/.git/config",
                     "runtime/.ssh/config", "sub/host.ppk", "bin/test.pdb", "bin/old.key"):
            with self.subTest(name=name), tempfile.TemporaryDirectory(dir=self.work) as folder:
                root = Path(folder).resolve()
                target = root/name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(b"fixture")
                with self.assertRaisesRegex(ValueError, "Unexpected release content"):
                    release.prepared(root, "Windows")
        self.assertFalse(release.private_path("LICENSES/credits.txt"))

    def test_renew_revoke(self):
        for platform in release.PLATFORMS:
            sign,pub=release.authorization(self.owner,platform,trust.VERSION)
            now=int(time.time())
            index=sign(dict(type="client-release-v2",repo=trust.REPO,project=trust.PROJECT,
                            platform=platform,version=list(trust.VERSION),issued=now,expires=now+500))
            approval=json.loads(release.make_policy(self.owner,platform,index))
            renewed=json.loads(release.make_policy(self.owner,platform,index,approval))
            revoked=json.loads(release.make_policy(self.owner,platform,None,renewed,pub))
            self.assertEqual(revoked["sequence"],3)
            self.assertIn(pub,revoked["revoked"])
            with self.assertRaises(ValueError):
                release.make_policy(self.owner,platform,index,revoked)
            with self.assertRaises(ValueError):
                release.make_policy(self.owner,platform,index,dict(approval,sequence=42))

    @unittest.skipUnless(trust.OVA,"No Dedicated package")
    def test_stage(self):
        import server_update
        for platform in release.PLATFORMS:
            win=platform=="Windows"
            trust.WINDOWS=win
            base=self.work/platform
            live=base/"live"
            new=base/"new"
            stage=base/"staging"
            target=base/"signed"
            (live/"runtime").mkdir(parents=True)
            (live/server_update.BUILD).write_text(json.dumps(dict(role="Dedicated",platform=platform,version="0.9.9")))
            (live/"private.cfg").write_bytes(b"unchanged")
            pack = base/"ova11.pk3"
            modules = {name: name.encode()+b"\0OpenVampArena "+release.VERSION.encode()+b"\0" for name in ("ui", "cgame", "qagame")}
            with release.zipfile.ZipFile(pack, "w") as archive:
                for name, data in modules.items():
                    archive.writestr("vm/"+name+".qvm", data)
            build=dict(sourceCommit="e"*40,version=release.VERSION,platform=platform,role="Dedicated",
                       channel="release", qvmSha256={k: hashlib.sha256(v).hexdigest() for k,v in modules.items()})
            files={server_update.BUILD:json.dumps(build).encode(),"install-server.py":b"# fixture",
                    "openvamparena/ova11.pk3":pack.read_bytes(),
                    "openvamparena/vm/ova_startup.qvm":modules["ui"],
                    "bin/openvamparena.ded.x64"+(".exe" if win else ""):b"fixture"}
            payload = {name:(data,0o644) for name,data in files.items()}
            release.check_game_modules(payload)
            with patch.object(release, "VERSION", "0.0.0"):
                bad = dict(payload)
                bad[server_update.BUILD] = (json.dumps(dict(build,version="0.0.0")).encode(),0o644)
                with self.assertRaisesRegex(ValueError, "embedded game version"):
                    release.check_game_modules(bad)
            payload["openvamparena/vm/ova_startup.qvm"] = (b"older UI",0o644)
            with self.assertRaisesRegex(ValueError, "Startup UI"):
                release.check_game_modules(payload)
            meta=dict(schema=1,source=build["sourceCommit"],platform=platform.lower(),files={})
            for name,b in files.items():
                path=stage/name
                path.parent.mkdir(parents=True,exist_ok=True)
                path.write_bytes(b)
                meta["files"][name]=dict(bytes=len(b),sha256=hashlib.sha256(b).hexdigest(),
                                         executable=name.startswith("bin/") and not win)
            (stage/server_update.INVENTORY).write_text(json.dumps(meta))
            private = "runtime/operator.dpapi"
            (stage/private).write_bytes(b"test")
            meta["files"][private] = dict(bytes=4, sha256=hashlib.sha256(b"test").hexdigest(), executable=False)
            (stage/server_update.INVENTORY).write_text(json.dumps(meta))
            with self.assertRaisesRegex(ValueError, "Unexpected private file"):
                release.package(stage,target,platform,self.owner,True)
            self.assertFalse(target.exists())
            (stage/private).unlink()
            del meta["files"][private]
            (stage/server_update.INVENTORY).write_text(json.dumps(meta))
            release.package(stage,target,platform,self.owner,True)
            art=next(target.glob("*Dedicated.*gz" if not win else "*Dedicated.zip"))
            side=art.with_name(trust.SUMS)
            sig=side.read_bytes()
            original=art.read_bytes()
            for key,change in (("platform","Other"),("name","Other"),("project","Other"),("expires",1)):
                record=json.loads(trust.release_record(sig,art.name))
                record.pop("signature")
                record[key]=change
                side.write_bytes(release.checksum_entry(art.name,trust.sha(art),release.raw_sign(self.owner,record)))
                with self.assertRaises(ValueError):
                    server_update.stage(live,art,new)
                self.assertFalse(new.exists())
            side.write_bytes(sig)
            art.write_bytes(original[:-1]+bytes([original[-1]^1]))
            with self.assertRaises(ValueError):
                server_update.stage(live,art,new)
            art.write_bytes(original)
            bodies = {"/assets/1":original, "/assets/2":sig}
            candidates = [dict(id=i, state="uploaded", name=path.name, size=path.stat().st_size,
                               digest="sha256:"+trust.sha(path)) for i,path in enumerate((art, side), 1)]
            row = dict(draft=False, prerelease=False, immutable=True,
                       tag_name="v"+release.VERSION, assets=candidates)

            def request(route, output, limit, **kwargs):
                data = json.dumps([row]).encode() if route=="?per_page=50" else bodies[route]
                self.assertLessEqual(len(data), limit)
                output.write(data)

            with patch.object(trust, "request", request):
                for key, bad in (("draft",True),("prerelease",True),("immutable",False),
                                 ("tag_name","v0.0.0")):
                    with patch.dict(row, {key:bad}):
                        self.assertIsNone(server_update.latest(live))
                self.assertEqual(server_update.latest(live), release.VERSION)
                with patch.dict(candidates[0], digest="sha256:"+"0"*64):
                    with self.assertRaises(ValueError):
                        server_update.latest(live, new)
                with patch.dict(bodies, {"/assets/1":original[::-1]}):
                    with self.assertRaises(ValueError):
                        server_update.latest(live, new)
                self.assertFalse(new.exists())
                self.assertEqual(server_update.latest(live, new), release.VERSION)
                self.assertIsNone(server_update.latest(new))
            self.assertEqual(server_update.stage(live,art,base/"offline"),release.VERSION)
            self.assertEqual((live/"private.cfg").read_bytes(),b"unchanged")
            self.assertFalse((new/"private.cfg").exists())
            with self.assertRaises(ValueError):
                server_update.stage(new,art,base/"repeat")


if __name__=="__main__":
    unittest.main()

