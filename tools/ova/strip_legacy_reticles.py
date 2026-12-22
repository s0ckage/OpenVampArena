# SPDX-License-Identifier: GPL-2.0-or-later

from pathlib import Path
import re,zipfile,os
def competitive_settings(data):
    """Leave both desaturation controls to the player, including in the legacy script."""
    return re.sub(rb'(?im)^[ \t]*seta?[ \t]+r_(?:map)?greyscale[ \t]+[^\r\n]*\r?\n?', b'', data)

def rail_recharge_shader(data):
    """Backfill the recharge stage in existing exports without touching the housing."""
    pattern = rb'(models/ova/weapons/railgun_cyan_emitter\s*\{\s*\{\s*clampmap\s+models/ova/weapons/railgun_baked\.tga\s+rgbGen\s+)(?:identity|entity)\b'
    updated, count = re.subn(pattern, rb'\1entity', data)
    if count != 1:
        raise ValueError('Missing or ambiguous OVA rail emitter')
    return updated

def remove_legacy_sights(target,cfg):
    """Strip the old stock reticle media from an isolated, unpacked build only."""
    settings = competitive_settings(cfg.read_bytes())
    loose = target/'openvamparena/ova_competitive.cfg'
    if loose.is_symlink() or not loose.resolve().is_relative_to(target.resolve()):
        raise ValueError('Unexpected configuration path')
    loose.write_bytes(settings)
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
                    data=settings
                if n=='scripts/ova_weapon_models.shader':
                    data=rail_recharge_shader(data)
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
