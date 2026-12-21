"""Build a local SSR material catalogue from installed maps and shaders."""

import argparse
import json
import re
import struct
from pathlib import Path
from zipfile import ZipFile


TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"[^"\n]*"|[{}]|[^\s{}]+', re.S)
MATERIAL_WORDS = re.compile(r'[a-z]+')
WET_BLOOD = {
    'gfx/ova_gore/blood/decal_01',
    'gfx/ova_gore/blood/decal_02',
    'gfx/ova_gore/blood/decal_drops',
}


def shader_definitions(data):
    name = None
    depth = 0
    body = []
    for match in TOKEN.finditer(data):
        token = match.group().lower().strip('"')
        if token.startswith(('//', '/*')):
            continue
        if token == '{':
            depth += 1
        elif token == '}':
            depth -= 1
            if depth == 0 and name:
                yield name, tuple(body)
                body.clear()
                name = None
        elif depth:
            body.append(token)
        else:
            name = token


def bsp_materials(stream, size):
    header = stream.read(24)
    if len(header) != 24 or header[:4] != b'IBSP':
        raise ValueError('Expected an IBSP map')
    version, _, _, start, length = struct.unpack_from('<5i', header, 4)
    if version not in (46, 47) or start < 24 or length < 0 or length % 72 or start + length > size:
        raise ValueError('Invalid IBSP shader table')
    stream.seek(start)
    for _ in range(length // 72):
        row = stream.read(72)
        if len(row) != 72:
            raise ValueError('Truncated IBSP shader table')
        yield row[:64].split(b'\0', 1)[0].decode('ascii', 'replace').lower()


PROFILE_PATH = Path(__file__).resolve().parents[2] / "code/renderercommon/ova_ssr_materials.def"
PROFILE = re.compile(
    r'OVA_SSR_PROFILE\((\w+), ([0-9.]+)f, ([0-9.]+)f, ([0-9.]+)f, "([^"]*)"\)'
)


def classify(name, definition, profiles, overrides):
    parameters = {value for key, value in zip(definition, definition[1:]) if key == 'surfaceparm'}
    diffuse = next((value for key, value in zip(definition, definition[1:])
                    if key in ('map', 'clampmap') and value.startswith('textures/')), '')
    words = set(MATERIAL_WORDS.findall(' '.join((name, diffuse))))
    if name in WET_BLOOD:
        return {'class': 'wet_decal', 'evidence': 'authored wet stencil response'}
    if 'skyparms' in definition or parameters & {'sky', 'nodraw', 'fog'} or words & {'sky', 'skies', 'clip', 'nodraw', 'caulk'}:
        return {'class': 'excluded', 'evidence': 'sky, fog or utility surface'}
    if parameters & {'water', 'slime', 'trans'}:
        return {'class': 'translucent', 'evidence': 'transparent material is outside opaque receiver capture'}

    category, roughness, reflectivity, metallic, _ = profiles[-1]
    evidence = 'conservative fallback'
    for profile in profiles[:-1]:
        markers = set(profile[-1].split()) & words
        if markers:
            category, roughness, reflectivity, metallic, _ = profile
            evidence = 'shader or diffuse texture markers: ' + ', '.join(sorted(markers))
            break
    if name in overrides:
        category, roughness, reflectivity, metallic, _ = next(row for row in profiles if row[0] == overrides[name])
        evidence = 'inspected stock OA texture or authored detail stage'
    if category == 'unknown' and 'metalsteps' in parameters:
        category, roughness, reflectivity, metallic, _ = next(row for row in profiles if row[0] == 'metal')
        evidence = 'authored metalsteps surface flag'
    return {
        'class': category, 'roughness': float(roughness), 'reflectivity': float(reflectivity),
        'metallic': float(metallic), 'evidence': evidence,
        'prefers_authored': sorted(set(definition) & {'pbrmap', 'roughness', 'gloss', 'specularmap',
                                                      'specularscale', 'specularreflectance'}),
    }


def build(packages):
    shaders, maps = {}, {}
    profiles = PROFILE.findall(PROFILE_PATH.read_text(encoding="ascii"))
    if not profiles or profiles[-1][0] != "unknown":
        raise ValueError("Missing SSR material fallback profile")
    overrides = {name: profile for profile, name in re.findall(
        r'OVA_SSR_OVERRIDE\((\w+), "([^"]*)"\)',
        PROFILE_PATH.with_name('ova_ssr_material_overrides.def').read_text(encoding="ascii"),
    )}
    for path in packages:
        with ZipFile(path) as package:
            for item in package.infolist():
                name = item.filename.lower()
                if name.startswith('scripts/') and name.endswith('.shader') and item.file_size <= 8 * 1024**2:
                    shaders.update(shader_definitions(package.read(item).decode('utf8', 'replace')))
                elif name.startswith('maps/') and name.endswith('.bsp') and item.file_size <= 128 * 1024**2:
                    with package.open(item) as stream:
                        maps[name] = sorted(set(bsp_materials(stream, item.file_size)))
    material_rows = {}
    for name in sorted(set().union(WET_BLOOD, *maps.values())):
        material_rows[name] = classify(name, shaders.get(name, ()), profiles, overrides)
    return {'format': 2, 'materials': material_rows, 'maps': maps}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('packages', type=Path, nargs='+', help='PK3s in ascending override order')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.write_text(json.dumps(build(args.packages), indent=2, sort_keys=True) + '\n', encoding='utf8')


if __name__ == '__main__':
    main()
