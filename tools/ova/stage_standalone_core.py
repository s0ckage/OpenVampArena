#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the audited standalone core from the identified OA/OVA archive."""

from argparse import ArgumentParser
from hashlib import file_digest
import json
from pathlib import Path
import tempfile
from zipfile import ZipFile

from verify_release import checked_path
from gore_resources import stage_media


SOURCE_SHA256 = 'c046ecf35f7a28ad4ee4c78240b08ef4702fd6192e8da806c1933fa276c9d4f6'
OMITTED = frozenset((
    'sound/openvamparena/MainMenuIntro.ogg',
    'vm/cgame.qvm',
    'vm/qagame.qvm',
    'vm/ui.qvm',
))


def digest(path):
    with path.open('rb') as stream:
        return file_digest(stream, 'sha256').hexdigest()


def stage_core(original, output):
    if output.exists():
        raise FileExistsError(output)
    with original.open('rb') as stream:
        if file_digest(stream, 'sha256').hexdigest() != SOURCE_SHA256:
            raise ValueError('Unreviewed OpenVampArena core archive')
        with ZipFile(stream) as source:
            seen = {}
            for member in source.infolist():
                checked_path(member.filename, seen)
            if not OMITTED.issubset(source.namelist()):
                raise ValueError('Reviewed entries are missing from the original core archive')

            with tempfile.TemporaryDirectory(prefix='.ova-core-', dir=output.parent) as temporary:
                candidate = Path(temporary) / output.name
                with ZipFile(candidate, 'x') as target:
                    stage_media(source, target, core=True, omitted=OMITTED)
                with ZipFile(candidate) as target:
                    if target.testzip() is not None:
                        raise ValueError('Staged core archive failed CRC verification')
                sha256 = digest(candidate)
                # Linking publishes a complete archive without replacing a file.
                output.hardlink_to(candidate)
    return {'source_sha256': SOURCE_SHA256, 'sha256': sha256, 'omitted': sorted(OMITTED)}


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('original', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    print(json.dumps(stage_core(args.original, args.output), indent=2))
