# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage current splash art without shipping old images or their contact masks."""
from hashlib import sha256
import json
from pathlib import Path
from copy import copy
from zipfile import ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / 'gamecode/assets'
NEUTRAL = {f'gfx/ova_gore/user_blood/neutral_{i:02}.tga' for i in range(1, 9)}
DEPOSIT = {f'gfx/ova_gore/user_blood/wet_{i:02}.tga' for i in range(1, 9)}
DEPOSIT.update(f'gfx/ova_gore/user_blood/{prefix}{kind}{i}.tga'
               for i in range(3) for kind in ('blade', 'muzzle') for prefix in ('', 'wet_'))
DEPOSIT.update({'scripts/ova_user_blood.shader', 'scripts/weapon_blood.shader'})
CONTACT = {f'gfx/ova_gore/contact/stain_{i:02}.tga' for i in range(1, 9)}
LEGACY = {f'gfx/ova_gore/user_blood/decal_{i:02}.tga' for i in range(1, 9)}
LEGACY.update({'licenses/ova_gore/USER_BLOOD_SOURCE.json',
               'licenses/ova_gore/BLOOD_TONE_DERIVATION.json'})
RECORD = 'licenses/ova_gore/PROCEDURAL_MASKS.json'


def encode(obj):
    return (json.dumps(obj, indent=2, ensure_ascii=False) + '\n').encode()


def stage_media(source, target, *, core, omitted=()):
    """Rebuild a reviewed core or gamecode ZIP. Preserve unrelated member data."""
    required = NEUTRAL if core else NEUTRAL | CONTACT
    if not required.issubset(source.namelist()):
        raise ValueError('Missing splash or contact surfaces')
    required = required | DEPOSIT
    origins = json.loads((ROOT / 'tools/ova/release_asset_origins.json').read_bytes())
    files = {}
    target.comment = source.comment
    for member in source.infolist():
        name = member.filename
        if name in omitted or name in LEGACY or name == RECORD:
            continue
        if name in required:
            data = (ART / name).read_bytes()
            digest = sha256(data).hexdigest()
            if digest != origins['gamecode_assets'][name]['sha256']:
                raise ValueError(f'Unexpected asset {name}')
            files[name] = digest
        else:
            data = source.read(member)
        if core and name == 'default.cfg':
            data = data.replace(b'set cg_drawTeamOverlay 4\n', b'')
        if name == 'scripts/ova_gore.shader':
            data = data.replace(b'user_blood/decal_', b'user_blood/neutral_')
        if name == 'licenses/ova_runtime_asset_policy.json':
            policy = json.loads(data)
            policy['required'] = sorted((set(policy['required']) - LEGACY) | NEUTRAL | DEPOSIT | {RECORD})
            policy['removedGenerated'] = [row for row in policy['removedGenerated']
                                          if 'user_blood/decal_' not in row['path']]
            data = encode(policy)
        target.writestr(copy(member), data)
    for name in sorted(required - files.keys()):
        data = (ART / name).read_bytes()
        digest = sha256(data).hexdigest()
        if digest != origins['gamecode_assets'][name]['sha256']:
            raise ValueError(f'Unexpected asset {name}')
        target.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED, compresslevel=6)
        files[name] = digest
    if core:
        target.writestr(ZipInfo(RECORD), encode({
            'version': 1,
            'origin': 'Seeded mathematical shapes generated without source images.',
            'generator': 'tools/ova/procedural_blood.py',
            'generatorSha256': sha256((ROOT / 'tools/ova/procedural_blood.py').read_bytes().replace(b'\r\n', b'\n')).hexdigest(),
            'contactGenerator': 'tools/assets/build_blood_contact.py',
            'files': files,
            'contactMasksInGamecode': {name: origins['gamecode_assets'][name]['sha256']
                                       for name in sorted(CONTACT)}
        }))
