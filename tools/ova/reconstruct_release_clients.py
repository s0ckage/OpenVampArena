#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild hashed client archives from published bases and a private release delta."""
import gzip
import hashlib
import http.client
import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import shutil
import sys
import tarfile
import tempfile
import urllib.parse
import urllib.request

from pack_corresponding_source import ART_PROVENANCE, complete_art_package

API = 'https://api.github.com/repos/' + os.environ['GITHUB_REPOSITORY']
TOKEN = os.environ['GH_TOKEN']
BUNDLE = 'ova-client-rebuild.tar.gz'
BLOCK = 1024 * 1024


def call(path, accept='application/vnd.github+json'):
    req = urllib.request.Request(API + path, headers={'Accept': accept, 'User-Agent': 'OVA build'})
    req.add_unredirected_header('Authorization', 'Bearer ' + TOKEN)
    return urllib.request.urlopen(req, timeout=90)


def api(path):
    with call(path) as reply:
        return json.load(reply)


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(BLOCK), b''):
            h.update(block)
    return h.hexdigest()


def download(asset, dest, expected=None):
    with call(f'/releases/assets/{asset["id"]}', 'application/octet-stream') as source, dest.open('xb') as target:
        shutil.copyfileobj(source, target, BLOCK)
    actual = digest(dest)
    if asset.get('digest') != 'sha256:' + actual or (expected and expected != actual):
        raise ValueError('Unexpected download digest for ' + asset['name'])


def rebuild_windows(base, delta, target):
    with tarfile.open(delta) as patch, base.open('rb') as old, target.open('xb') as result:
        recipe = json.load(patch.extractfile('recipe.json'))
        with patch.extractfile('changes') as new:
            for flag, offset, remaining in recipe['pieces']:
                source = new if flag else old
                source.seek(offset)
                while remaining:
                    block = source.read(min(remaining, BLOCK))
                    if not block:
                        raise ValueError('Incomplete Windows ZIP delta')
                    result.write(block)
                    remaining -= len(block)


def rebuild_linux(base, delta, target):
    with tarfile.open(delta) as patch, tarfile.open(base) as old, target.open('xb') as result:
        recipe = json.load(patch.extractfile('recipe.json'))
        with gzip.GzipFile(filename='', fileobj=result, mode='wb', mtime=0, compresslevel=9) as compressed:
            with tarfile.open(fileobj=compressed, mode='w', format=tarfile.PAX_FORMAT) as packed:
                changed = set(recipe['changed'])
                for name, meta in sorted(recipe['files'].items()):
                    item = tarfile.TarInfo(name)
                    item.size = meta['bytes']
                    item.mode = 0o755 if meta.get('executable') else 0o644
                    data = patch.extractfile('delta/' + name) if name in changed else old.extractfile(name)
                    with data:
                        packed.addfile(item, data)


def upload(release, path, expected):
    asset = next((a for a in api(f'/releases/{release["id"]}')['assets'] if a['name'] == path.name), None)
    if asset:
        if asset.get('digest') == 'sha256:' + expected:
            return
        raise ValueError('The output name already has a different asset: ' + path.name)
    url = urllib.parse.urlsplit(release['upload_url'].split('{')[0])
    if url.hostname != 'uploads.github.com':
        raise ValueError('Unrecognised upload host')
    connection = http.client.HTTPSConnection(url.hostname, timeout=180, blocksize=BLOCK)
    try:
        with path.open('rb') as body:
            target = url.path + '?' + urllib.parse.urlencode({'name': path.name})
            connection.request('POST', target, body, headers={'Authorization': 'Bearer ' + TOKEN,
                'User-Agent': 'OVA build', 'Content-Type': 'application/octet-stream',
                'Content-Length': str(path.stat().st_size)})
        reply = connection.getresponse()
        if reply.status != 201 or json.load(reply).get('digest') != 'sha256:' + expected:
            raise RuntimeError('Upload failed for ' + path.name)
    finally:
        connection.close()


def rebuild_source(release, inputs, root, record, commit):
    name = f'OpenVampArena-0.9.8.6-{commit[:8]}-Source.tar.gz'
    if record['name'] != name or os.environ['GITHUB_SHA'] != commit:
        raise ValueError('Source package and checked-out commit differ')
    catalog = json.loads(Path(ART_PROVENANCE).read_text(encoding='utf-8'))
    base = root / 'source-compact.tar.gz'
    with inputs.extractfile(base.name) as incoming, base.open('xb') as out:
        shutil.copyfileobj(incoming, out, BLOCK)
    if digest(base) != record['baseSha256']:
        raise ValueError('Unexpected compact source digest')

    originals = root / 'openarena-originals'
    originals.mkdir()

    def fetch(name):
        item = catalog[name]
        url = urllib.parse.urlsplit(item['url'])
        if (url.scheme, url.netloc, Path(url.path).name) != ('https', 'deb.debian.org', name):
            raise ValueError('Unexpected upstream source URL')
        destination = originals / name
        with urllib.request.urlopen(url.geturl(), timeout=120) as request, destination.open('xb') as file:
            shutil.copyfileobj(request, file, BLOCK)

    with ThreadPoolExecutor(max_workers=4) as workers:
        list(workers.map(fetch, catalog))
    target = root / name
    complete_art_package(base, catalog, originals, target)
    if digest(target) != record['sha256']:
        raise ValueError('Source reconstruction digest differs from local verification')
    upload(release, target, record['sha256'])
    print(target.name, record['sha256'], flush=True)


def main():
    release_id = sys.argv[1]
    if not re.fullmatch(r'[1-9]\d*', release_id) or not api('')['private']:
        raise ValueError('A private repository and a draft release ID are required')
    release = api('/releases/' + release_id)
    if not release['draft'] or not release['prerelease']:
        raise ValueError('Upload is limited to a draft prerelease')
    assets = {a['name']: a for a in release['assets']}
    with tempfile.TemporaryDirectory(prefix='ova-clients-') as staging:
        root = Path(staging)
        bundle = root / BUNDLE
        download(assets[BUNDLE], bundle)
        with tarfile.open(bundle) as inputs:
            meta = json.load(inputs.extractfile('receipt.json'))
            if release['target_commitish'] != meta['commit'] or not re.fullmatch(r'v[\d.]+-test-[0-9a-f]{8}', meta['baseTag']):
                raise ValueError('Draft and reconstruction receipt refer to different builds')
            base = api('/releases/tags/' + meta['baseTag'])
            previous = {a['name']: a for a in base['assets']}
            for platform, method in (('windows', rebuild_windows), ('linux', rebuild_linux)):
                rec = meta[platform]
                old, out = root / rec['base'], root / rec['target']
                pattern = r'OpenVampArena-[\d.]+-[0-9a-f]{8}-(Windows-x64-Testclient\.zip|Linux-x64-Client\.tar\.gz)'
                if not all(re.fullmatch(pattern, rec[name]) for name in ('base', 'target')):
                    raise ValueError('Invalid input or output archive name')
                delta = root / (platform + '.tar.gz')
                download(previous[old.name], old, rec['baseSha256'])
                with inputs.extractfile(delta.name) as body, delta.open('xb') as output:
                    shutil.copyfileobj(body, output, BLOCK)
                method(old, delta, out)
                if digest(out) != rec['targetSha256']:
                    raise ValueError('Reconstruction digest mismatch for ' + out.name)
                upload(release, out, rec['targetSha256'])
                print(out.name, rec['targetSha256'], flush=True)
            if 'sourcePackage' in meta:
                rebuild_source(release, inputs, root, meta['sourcePackage'], meta['commit'])


if __name__ == '__main__':
    main()
