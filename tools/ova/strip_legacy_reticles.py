# SPDX-License-Identifier: GPL-2.0-or-later

from pathlib import Path
import re,zipfile,os
def remove_legacy_sights(target,cfg):
    """Strip the old stock reticle media from an isolated, unpacked build only."""
    for rel in ('baseoa/ova00.pk3','openvamparena/ova10.pk3','openvamparena/ova11.pk3'):
        pak=target/rel
        if pak.is_symlink() or not pak.resolve().is_relative_to(target.resolve()):
            raise ValueError('Unexpected archive path')
        temp=pak.with_suffix('.reticle-build')
        with zipfile.ZipFile(pak) as src,zipfile.ZipFile(temp,'x') as dst:
            for member in src.infolist():
                n=member.filename.lower()
                if n.startswith('gfx/2d/crosshair') or n=='scripts/ratcrosshairs.shader':
                    continue
                data=src.read(member)
                if n=='ova_competitive.cfg':
                    data=cfg.read_bytes()
                if n=='scripts/iconsprites.shader':
                    data=re.sub(rb'(?ims)^gfx/2d/crosshair[^\r\n]*\s*\{.*?^\}\r?\n?',b'',data)
                    assert b'crosshair' not in data.lower()
                if n=='configs/ratmod_doc.cfg':
                    data=re.sub(rb'(?is)// crosshairs:.*?set cg_ch13size [0-9]+',b'// Pixel reticles are configured in Settings or in the launcher.',data)
                    data=re.sub(rb'(?im)^set cg_crosshair(?:Size|Health|Pulse)\b[^\n]*\n',b'',data)
                dst.writestr(member,data,compress_type=member.compress_type,compresslevel=6)
        with zipfile.ZipFile(temp) as z:
            assert not any('crosshair' in n.lower() for n in z.namelist())
            assert z.testzip() is None
        os.replace(temp,pak)
