#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage SteamPipe depots and optional upload scripts from verified client packages."""
import argparse
import json
from pathlib import Path, PurePosixPath
import re
import tempfile

from verify_release import checked_path, hash_member, manifest_files, unique_fields

PLATFORMS = ('windows', 'linux')
CLIENTS = {'windows': 'openvamparena.x64.exe', 'linux': 'bin/openvamparena.x64'}
THIRD_PARTY_RUNTIME = re.compile(r'^(?:steam_api(?:64)?\.dll|steamclient(?:64)?\.dll|'
                                 r'libsteam_(?:api|client)\.so|steamclient\.so|'
                                 r'(?:vcruntime|msvcp|concrt)140(?:_\w+)?\.dll)$',
                                 re.IGNORECASE)


def verify_public_build(platform, metadata, entries):
    if metadata.get('localQuakeLiveImport') is not False:
        raise ValueError(f'{platform} requires a client built without the local Quake Live provider')
    for name in entries:
        if THIRD_PARTY_RUNTIME.fullmatch(PurePosixPath(name).name):
            raise ValueError(f'{platform} contains a separately licensed runtime: {name}')


def inventory(platform, manifest, receipt):
    source, entries = manifest_files(manifest)
    verified = json.loads(receipt.read_text(encoding='utf-8-sig'))
    if verified.get('schema') != 1 or verified.get('source') != source:
        raise ValueError(f'{platform} receipt does not match the manifest source')
    if not re.fullmatch(r'[0-9a-f]{64}', verified.get('sha256', '')):
        raise ValueError(f'{platform} receipt is missing the independently verified archive hash')
    files = verified.get('files', {})
    for entry in files.values():
        seen = {}
        for member in entry.get('members', ()):
            checked_path(member['path'], seen)
    if entries.keys() != files.keys() or any(
        (item['sha256'], item['bytes']) != (files[name].get('sha256'), files[name].get('bytes'))
        for name, item in entries.items()
    ):
        raise ValueError(f'{platform} receipt does not cover the declared files')
    if CLIENTS[platform] not in files or 'BUILD-INFO.json' not in files:
        raise ValueError(f'{platform} requires a standalone client package with build metadata')
    if any(k.startswith('openvamparena/map_') and k.endswith('.pk3') for k in files):
        raise ValueError('Additional maps must not be bundled')
    return source, entries, verified['sha256']


def partition(windows, linux):
    overlap = windows.keys() & linux.keys()
    shared = {name for name in overlap if all(
        windows[name].get(field) == linux[name].get(field)
        for field in ('bytes', 'sha256', 'executable')
    )}
    return {'shared': sorted(shared), 'windows': sorted(windows.keys() - shared), 'linux': sorted(linux.keys() - shared)}


def verify_distribution_rights(path, source, groups, files):
    with path.open(encoding='utf-8-sig') as stream:
        review = json.load(stream, object_pairs_hook=unique_fields)
    if not isinstance(review, dict) or review.get('schema') != 1 or review.get('source') != source:
        raise ValueError('Steam rights inventory must identify the exact source commit')
    approved = review.get('depots')
    if not isinstance(approved, dict) or approved.keys() != groups.keys():
        raise ValueError('Steam rights inventory must cover the selected depot groups')
    for group, names in groups.items():
        records = approved[group]
        if not isinstance(records, dict) or set(names) != records.keys():
            raise ValueError(f'Steam rights inventory must cover every file in the {group} depot')
        platform = 'windows' if group == 'shared' else group
        for name in names:
            item = records[name]
            if (not isinstance(item, dict) or item.get('status') != 'approved'
                    or item.get('sha256') != files[platform][name]['sha256']
                    or any(not isinstance(item.get(field), str) or not item[field].strip()
                           for field in ('license', 'evidence'))):
                raise ValueError(f'Steam distribution rights unverified for {group}/{name}')


def app_id(value):
    if not re.fullmatch(r'[1-9][0-9]{0,9}', value) or int(value) > 4294967295:
        raise argparse.ArgumentTypeError('an assigned numeric Valve ID is required')
    return value


def app_script(app, depots, version, source, upload):
    preview = 0 if upload else 1
    rows = ['"AppBuild"', '{', f'    "AppID" "{app}"',
            f'    "Desc" "OpenVampArena {version} {source}"',
            '    "ContentRoot" "content"', '    "BuildOutput" "builder-output"',
            f'    "Preview" "{preview}"', '    "Depots"', '    {']
    rows.extend(f'        "{depot}" "depot_build_{depot}.vdf"' for depot in depots.values())
    return '\n'.join([*rows, '    }', '}', ''])


def depot_script(depot, content):
    root = content.as_posix()
    if any(char in root for char in '"\r\n'):
        raise ValueError('The depot folder cannot be represented in a VDF file')
    return '\n'.join([
        '"DepotBuild"', '{', f'    "DepotID" "{depot}"',
        f'    "ContentRoot" "{root}"', '    "FileMapping"', '    {',
        '        "LocalPath" "*"', '        "DepotPath" "."', '        "Recursive" "1"',
        '    }', '}', '',
    ])


def make_depots(output, source, groups, roots, files, hashes, app=None, depots=None, upload=False):
    output = output.resolve()
    if output.exists():
        raise FileExistsError(output)
    if (app is None) != (depots is None):
        raise ValueError('SteamPipe scripts require both an app ID and depot IDs')
    if upload and not depots:
        raise ValueError('A build upload needs assigned Steam App and depot IDs')
    releases = []
    for platform in PLATFORMS:
        with (roots[platform] / 'BUILD-INFO.json').open('rb') as stream:
            entry = files[platform]['BUILD-INFO.json']
            if hash_member(stream, entry['bytes']) != entry['sha256']:
                raise ValueError(f'{platform} build metadata differs from verification')
            stream.seek(0)
            metadata = json.load(stream)
        version = metadata.get('version', '')
        if metadata.get('sourceCommit') != source or not re.fullmatch(r'[0-9]+(?:\.[0-9]+){3}', version):
            raise ValueError(f'{platform} build contains inconsistent version metadata')
        if upload:
            verify_public_build(platform, metadata, files[platform])
        releases.append(version)
    if releases[0] != releases[1]:
        raise ValueError('The two client packages disagree about their product version')
    if depots and len(set(depots.values())) != len(depots):
        raise ValueError('Each SteamPipe depot needs its own Valve-assigned depot ID')
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.ova-steampipe-', dir=output.parent) as tmp:
        stage = Path(tmp) / 'preview'
        stage.mkdir()
        for group, names in groups.items():
            platform = 'windows' if group == 'shared' else group
            root = roots[platform].resolve(strict=True)
            (stage / 'content' / group).mkdir(parents=True)
            for name in names:
                original = (root / name).resolve(strict=True)
                if not original.is_relative_to(root) or not original.is_file():
                    raise ValueError(f'Staged file escapes {platform}: {name}')
                target = stage / 'content' / group / name
                target.parent.mkdir(parents=True, exist_ok=True)
                entry = files[platform][name]
                with original.open('rb') as incoming, target.open('xb') as outgoing:
                    if hash_member(incoming, entry['bytes'], outgoing) != entry['sha256']:
                        raise ValueError(f'{platform} staged file differs from verification: {name}')
                target.chmod(0o755 if entry.get('executable') else 0o644)
            if depots:
                (stage / f'depot_build_{depots[group]}.vdf').write_text(
                    depot_script(depots[group], output / 'content' / group), encoding='utf-8', newline='\n')
        if depots:
            (stage / f'app_build_{app}.vdf').write_text(
                app_script(app, depots, releases[0], source, upload), encoding='ascii', newline='\n')
        (stage / 'partition.json').write_text(json.dumps(groups, indent=2) + '\n', encoding='utf-8')
        provenance = {'source': source, 'version': releases[0], 'archives': hashes,
                      'appId': app, 'depotIds': depots, 'uploadScript': upload}
        (stage / 'steam-build.json').write_text(json.dumps(provenance, indent=2) + '\n', encoding='utf-8')
        stage.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for platform in PLATFORMS:
        parser.add_argument(f'--{platform}-manifest', required=True, type=Path)
        parser.add_argument(f'--{platform}-receipt', required=True, type=Path)
        parser.add_argument(f'--{platform}-stage', type=Path)
        parser.add_argument(f'--{platform}-depot', type=app_id)
    parser.add_argument('--shared-depot', type=app_id)
    parser.add_argument('--app-id', type=app_id)
    parser.add_argument('--output', type=Path, help='stage verified depot content locally')
    parser.add_argument('--rights-manifest', type=Path, help='Reviewed Steam distribution rights for every depot file')
    parser.add_argument('--upload-script', action='store_true',
                        help='emit a SteamCMD upload VDF without assigning it to a live branch')
    args = parser.parse_args()
    inputs = {platform: inventory(platform, getattr(args, f'{platform}_manifest'),
                                  getattr(args, f'{platform}_receipt')) for platform in PLATFORMS}
    source, windows, windows_hash = inputs['windows']
    linux_source, linux, linux_hash = inputs['linux']
    if source != linux_source:
        parser.error('the platform packages must identify the same source commit')
    groups = partition(windows, linux)
    ids = (args.app_id, args.shared_depot, args.windows_depot, args.linux_depot)
    if (any(ids) or args.upload_script) and (not args.output or not all(ids)):
        parser.error('VDF generation requires an output directory and all four assigned IDs')
    if args.upload_script and not args.rights_manifest:
        parser.error('upload requires a reviewed Steam distribution rights manifest')
    if args.rights_manifest:
        try:
            verify_distribution_rights(args.rights_manifest, source, groups, {'windows': windows, 'linux': linux})
        except (OSError, ValueError) as error:
            parser.error(str(error))
    if args.output:
        if not (args.windows_stage and args.linux_stage):
            parser.error('offline staging requires both client staging roots')
        depots = dict(zip(('shared', *PLATFORMS), ids[1:])) if all(ids) else None
        make_depots(args.output, source, groups,
                    {'windows': args.windows_stage, 'linux': args.linux_stage},
                    {'windows': windows, 'linux': linux},
                    {'windows': windows_hash, 'linux': linux_hash},
                    args.app_id, depots, args.upload_script)
    print(json.dumps({'source': source, 'depots': {group: len(names) for group, names in groups.items()}}, indent=2))


if __name__ == '__main__':
    main()
