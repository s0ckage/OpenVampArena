#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Package OVA source and verified source inputs for OpenArena code and assets."""

from argparse import ArgumentParser
from copy import copy
import gzip
from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import tarfile
import tempfile
from urllib.parse import urlparse

from build_openal_soft_windows import SOURCE_SHA256 as OPENAL_SOURCE_SHA256
from verify_source_archive import verify_git_tar


ROOT = Path(__file__).resolve().parents[2]
PROVENANCE = 'docs/ova/openarena-qvm-release-provenance.json'
ART_PROVENANCE = 'docs/ova/openarena-art-source-provenance.json'
MEDIA_PROVENANCE = 'docs/ova/release-media-source-provenance.json'
VERSION_HEADER = 'code/qcommon/q_shared.h'
VERSION_PATTERN = r'\d+\.\d+\.\d+(?:\.\d+)?'
BUILD_PRODUCTS = {'.a', '.dll', '.exe', '.o', '.obj', '.pdb', '.qvm', '.so'}
SITE_FILES = {'admin.dat', 'admin.log', 'qkey', 'q3config.cfg'}


def sha256_stream(stream):
    digest = sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b''):
        digest.update(block)
    return digest.hexdigest()


def source_prefix(repository, commit):
    header = subprocess.check_output(['git', '-C', str(repository), 'show', f'{commit}:{VERSION_HEADER}'])
    match = re.search(fr'^#define\s+PRODUCT_VERSION\s+"v?({VERSION_PATTERN})"\s*$',
                      header.decode('utf-8'), flags=re.MULTILINE)
    if not match:
        raise ValueError(f'Unable to read the OpenVampArena version from commit {commit}')
    return f'OpenVampArena-{match[1]}/'


def vendor_sources(repository, commit, inputs, target, prefix):
    catalog = subprocess.check_output(['git', '-C', str(repository), 'show', f'{commit}:{PROVENANCE}'])
    for version, record in json.loads(catalog).items():
        name = PurePosixPath(urlparse(record['source_url']).path).name
        with (inputs / name).open('rb') as stream:
            if sha256_stream(stream) != record['source_sha256']:
                raise ValueError(f'OpenArena {version} source differs from the reviewed input')
            stream.seek(0)
            with tarfile.open(fileobj=stream, mode='r:bz2') as source:
                for member in source:
                    path = PurePosixPath(member.name)
                    if path.is_absolute() or '..' in path.parts or '\\' in member.name:
                        raise ValueError(f'Invalid OpenArena source path {member.name!r}')
                    if not member.isfile():
                        if member.isdir():
                            continue
                        raise ValueError(f'Unexpected OpenArena source member {member.name!r}')
                    if (path.name.lower() in SITE_FILES or path.suffix.lower() in BUILD_PRODUCTS
                            or any(part.startswith('build-') for part in path.parts)):
                        continue
                    entry = copy(member)
                    entry.name = f'{prefix}third-party/openarena-gamecode/{version}/{path}'
                    entry.pax_headers = {}
                    entry.uid = entry.gid = entry.mtime = 0
                    entry.uname = entry.gname = ''
                    with source.extractfile(member) as data:
                        target.addfile(entry, data)


def add_source_inputs(catalog, inputs, target, subdirectory, prefix, *, suffix=''):
    for name, record in sorted(catalog.items()):
        if (PurePosixPath(name).name != name or '\\' in name or name in ('.', '..')
                or not name or not name.endswith(suffix)):
            raise ValueError(f'Invalid source input name {name!r}')
        path = inputs / name
        with path.open('rb') as stream:
            if path.stat().st_size != record['bytes'] or sha256_stream(stream) != record['sha256']:
                raise ValueError(f'Source archive differs from the reviewed input: {name}')
            stream.seek(0)
            entry = tarfile.TarInfo(f'{prefix}third-party/{subdirectory}/{name}')
            entry.size = record['bytes']
            target.addfile(entry, stream)


def openarena_art_sources(repository, commit, inputs, target, prefix):
    catalog = subprocess.check_output(['git', '-C', str(repository), 'show', f'{commit}:{ART_PROVENANCE}'])
    add_source_inputs(json.loads(catalog), inputs, target, 'openarena-assets', prefix, suffix='.orig.tar.bz2')


def copy_members(source, target):
    for member in source:
        if member.isfile():
            with source.extractfile(member) as data:
                target.addfile(member, data)
        else:
            target.addfile(member)


def complete_art_package(base, catalog, art_inputs, output):
    """Append the pinned upstream originals to a verified compact source bundle."""
    with tarfile.open(base) as source:
        marker = rf'(OpenVampArena-{VERSION_PATTERN}/){re.escape(VERSION_HEADER)}'
        roots = [match[1] for name in source.getnames() if (match := re.fullmatch(marker, name))]
        if len(roots) != 1:
            raise ValueError('The compact source bundle must have one versioned OpenVampArena root')
        with output.open('xb') as stream, gzip.GzipFile(filename='', fileobj=stream, mode='wb', mtime=0) as compressed:
            with tarfile.open(fileobj=compressed, mode='w', format=tarfile.PAX_FORMAT) as target:
                copy_members(source, target)
                add_source_inputs(catalog, art_inputs, target, 'openarena-assets', roots[0], suffix='.orig.tar.bz2')


def package(repository, commit, inputs, output, *, art_inputs=None, media_inputs=None, openal_source=None,
            asset_policy=None, exclusions=frozenset()):
    prefix = source_prefix(repository, commit)
    with tempfile.TemporaryDirectory(prefix='.ova-source-', dir=output.parent) as temp:
        base = Path(temp) / 'git.tar'
        candidate = Path(temp) / 'source.tar.gz'
        subprocess.run(['git', '-C', str(repository), 'archive', '--format=tar', f'--prefix={prefix}',
                        '-o', str(base), commit], check=True)
        proof = verify_git_tar(base, repository, commit, prefix, exclusions, asset_policy) if asset_policy else None
        with candidate.open('wb') as stream, gzip.GzipFile(filename='', fileobj=stream, mode='wb', mtime=0) as compressed:
            with tarfile.open(fileobj=compressed, mode='w', format=tarfile.PAX_FORMAT) as target, tarfile.open(base) as source:
                copy_members(source, target)
                vendor_sources(repository, commit, inputs, target, prefix)
                if media_inputs is not None:
                    catalog = subprocess.check_output(['git', '-C', str(repository), 'show', f'{commit}:{MEDIA_PROVENANCE}'])
                    add_source_inputs(json.loads(catalog), media_inputs, target, 'reviewed-media', prefix)
                if art_inputs is not None:
                    openarena_art_sources(repository, commit, art_inputs, target, prefix)
                if openal_source is not None:
                    catalog = {openal_source.name: {"bytes": openal_source.stat().st_size,
                                                   "sha256": OPENAL_SOURCE_SHA256}}
                    add_source_inputs(catalog, openal_source.parent, target, 'openal-soft', prefix, suffix='.zip')
        output.hardlink_to(candidate)
    return proof


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('commit')
    parser.add_argument('openarena_sources', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--openarena-art-sources', type=Path,
                        help='Include the verified Debian original source archives for the OpenArena assets')
    parser.add_argument('--reviewed-media-sources', type=Path,
                        help='Include the verified original archives of other redistribution-reviewed media')
    parser.add_argument('--openal-source', type=Path,
                        help='Include the pinned original OpenAL Soft source archive')
    args = parser.parse_args()
    package(ROOT, args.commit, args.openarena_sources, args.output, art_inputs=args.openarena_art_sources,
            media_inputs=args.reviewed_media_sources, openal_source=args.openal_source)
