#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write a path-only catalogue from an installed Quake Live PK3."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
from struct import Struct
from zipfile import ZipFile

from audit_map_resources import BSP_HEADER, BSP_SHADER, BSP_SURFACE, PakIndex, cstring, read_bsp, shader_index

AD_LUMP = Struct('<II')
AD_RECORD = Struct('<i15f64s')
BSP_MODEL = Struct('<6f4i')
MD3_HEADER = Struct('<4si64s9i')
MD3_SURFACE = Struct('<4s64s10i')
MD3_SHADER = Struct('<64si')
CANDIDATE = re.compile(r'(?:banner|billboard|advert|sponsor|logo|/flag/|quakelive|quake_live|quake-logo)', re.I)
APPROVED = {
    'models/mapobjects/flag/banner_strgg': 'existing decorative cloth remap',
    'models/mapobjects/flag/banner02': 'existing decorative cloth remap',
    'textures/proto2/ql_logo': 'remap decorative logo and both glow images',
    'textures/ql/flat_logo': 'remap decorative logo decal',
    'textures/ct_cure/item_marker': 'retain functional item marker',
    'textures/tp_ctf/pu_spawn': 'retain functional power-up marker',
    **dict.fromkeys(('textures/ct_1997_ctf/banner_01_blue_s', 'textures/ctf2/blue_banner02',
                     'textures/ctf2/blue_banner02_nonsolid', 'textures/ctf2/red_banner02',
                     'textures/ctf2/red_banner02_nonsolid', 'textures/desctf5/des_banner_blue',
                     'textures/desctf5/des_banner_red'),
                    'retain CTF team colour marking'),
    **dict.fromkeys(('textures/base_wall/main_q3abanner', 'textures/base_wall/protobanner',
                     'textures/base_wall/protobanner_nonsolid', 'textures/base_wall/protobanner_ow',
                     'textures/base_wall/protobanner_still', 'textures/ct_1997/banner_01',
                     'textures/ct_1997/banner_01_still', 'textures/ct_1997/banner_02',
                     'textures/ct_ragnarok/curse_banner', 'textures/se_gothic/repent_banner_01'),
                    'remap decorative image stages'),
}


def ad_surfaces(data):
    if data[:8] != b'IBSP\x2f\0\0\0':
        return Counter(), 0
    offset, size = AD_LUMP.unpack_from(data, BSP_HEADER.size)
    if offset + size > len(data) or size % AD_RECORD.size or size and offset < BSP_HEADER.size + AD_LUMP.size:
        raise ValueError('Invalid BSP47 advertisement lump')
    _, _, *table = BSP_HEADER.unpack_from(data)
    lumps = [memoryview(data)[o:o + n] for o, n in zip(table[::2], table[1::2])]
    shaders = [cstring(record[0]) for record in BSP_SHADER.iter_unpack(lumps[1])]
    models = list(BSP_MODEL.iter_unpack(lumps[7]))
    surfaces = list(BSP_SURFACE.iter_unpack(lumps[13]))
    names = Counter()
    records = 0
    for record in AD_RECORD.iter_unpack(memoryview(data)[offset:offset + size]):
        records += 1
        model = cstring(record[-1])
        if not model.startswith('*') or not model[1:].isdigit() or int(model[1:]) >= len(models):
            continue
        start, count = models[int(model[1:])][6:8]
        names.update(set(shaders[surface[0]] for surface in surfaces[start:start + count]
                         if 0 <= surface[0] < len(shaders)))
    return names, records


def model_shaders(data):
    if len(data) < MD3_HEADER.size or data[:8] != b'IDP3\x0f\0\0\0':
        return set()
    fields = MD3_HEADER.unpack_from(data)
    count, offset = fields[6], fields[-2]
    materials = set()
    for _ in range(count):
        if offset < MD3_HEADER.size or offset + MD3_SURFACE.size > len(data):
            raise ValueError('Invalid MD3 surface header')
        surface = MD3_SURFACE.unpack_from(data, offset)
        num_shaders, start, end = surface[4], surface[8], surface[-1]
        if surface[0] != b'IDP3' or min(num_shaders, start) < 0 or end < MD3_SURFACE.size or (
            offset + end > len(data) or start + num_shaders * MD3_SHADER.size > end
        ):
            raise ValueError('Invalid MD3 surface shader range')
        materials.update(cstring(row[0]) for row in MD3_SHADER.iter_unpack(
            memoryview(data)[offset + start:offset + start + num_shaders * MD3_SHADER.size]))
        offset += end
    return materials - {''}


def catalogue(archive):
    index = PakIndex([archive])
    definitions, parse_errors = shader_index(index)
    candidates = defaultdict(set)
    ad_maps, problems = {}, {}
    model_cache = {}
    maps = [path for path in sorted(index.paths) if re.fullmatch(r'maps/[^/]+\.bsp', path)]
    for path in maps:
        name = Path(path).stem
        data = index.entry(path).read()
        try:
            used, dependencies, _, _ = read_bsp(data)
            advertisements, count = ad_surfaces(data)
            if count:
                ad_maps[name] = {'boards': count, 'model_shaders': dict(sorted(advertisements.items()))}
            for kind, asset in dependencies:
                if kind != 'model':
                    continue
                if CANDIDATE.search(asset):
                    candidates[asset].add(name)
                if asset.casefold().endswith('.md3') and (model := index.entry(asset)) is not None:
                    if asset not in model_cache:
                        model_cache[asset] = model_shaders(model.read())
                    used.update(model_cache[asset])
            for shader in used:
                rows = definitions.get(shader.casefold(), ())
                images = [value for kind, value in rows[0][1] if kind == 'image'] if rows else []
                if CANDIDATE.search(shader) or any(CANDIDATE.search(image) for image in images):
                    candidates[shader].add(name)
        except ValueError as exc:
            problems[name] = str(exc)
    materials = {}
    for shader, names in sorted(candidates.items()):
        rows = definitions.get(shader.casefold(), ())
        materials[shader] = {
            'maps': sorted(names),
            'image_stages': sorted({value for kind, value in rows[0][1] if kind == 'image'}) if rows else [],
            'decision': APPROVED.get(shader.casefold(), 'review; no automatic replacement'),
        }
    return {'maps_scanned': len(maps), 'bsp47_advertisements': ad_maps,
            'candidate_materials': materials, 'map_parse_errors': problems, 'shader_parse_errors': parse_errors}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pk3', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    with ZipFile(args.pk3) as archive:
        report = catalogue(archive)
    args.output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
