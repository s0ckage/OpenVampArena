# SPDX-License-Identifier: GPL-2.0-or-later
"""Package a qualified 45-frame SMarine transfer for an integrated OpenArena body."""
from argparse import ArgumentParser
from contextlib import ExitStack
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import json
import os

from audit_md3_motion import audit
from prepare_hq_models import load_model, read_entry, require, write_entry
from prepare_taunt_model import surface_sections
from reduce_player_md3 import encode_model
from update_integrated_taunts import replace_gesture


def retained_vertices(source, target):
    """Recover the original reducer's ordered subset from complete native trajectories and UVs."""
    def signatures(surface):
        _, _, uv, points, _ = surface_sections(surface)
        count = surface[0][5]
        for i in range(count):
            yield uv[8*i:8*i+8] + b''.join(points[j:j+8] for j in range(i*8,len(points),8*count))

    mapping = []
    for full, reduced in zip(source.surfaces,target.surfaces,strict=True):
        available = iter(enumerate(signatures(full)))
        vertices = []
        for key in signatures(reduced):
            index = next((i for i, candidate in available if candidate == key), None)
            require(index is not None, "Reduced body is not a native ordered vertex subset")
            vertices.append(index)
        mapping.append((vertices,reduced[2]))
    return mapping


def assemble(model, assets, poses, hq, output):
    receipt = json.loads((poses/'RESULT.json').read_bytes())
    detail = json.loads((hq/'RESULT.json').read_bytes())
    for source in (receipt,detail):
        require(source['model']==model and source['mechanical_status']=='PASS','Unqualified body poses')
    require(detail['author_receipt_sha256']==sha256((poses/'RESULT.json').read_bytes()).hexdigest(),
            'HQ and original receipt differ')
    prefix = f'models/players/{model}/lower'
    with ExitStack() as stack:
        index = {}
        for directory in ('baseoa','openvamparena'):
            for path in sorted((assets/directory).glob('*.pk3')):
                if path.name == f'zzzz_ova_{model}_offensive.pk3':
                    continue
                archive = stack.enter_context(ZipFile(path))
                for name in archive.namelist():
                    if prefix in name and name.endswith(('.md3','.ovat')):
                        index[name] = archive,archive.getinfo(name)
        def read(name):
            return read_entry(*index[name])
        primary_data = read(prefix+'.md3')
        require(receipt['stock_sha256']==sha256(primary_data).hexdigest(),'Original body mismatch')
        primary = load_model(primary_data)
        tempdir = Path(stack.enter_context(TemporaryDirectory(dir=output.parent)))
        candidate = tempdir/output.name
        with ZipFile(candidate,'x') as out:
            for name in sorted(index):
                if not name.endswith('.ovat'):
                    continue
                stem = name[:-5]
                suffix = stem.split(prefix)[1]
                stock_data = read(stem+'.md3')
                stock = load_model(stock_data)
                mapping = None
                if name.startswith('ova/player-lods/'):
                    mapping = retained_vertices(primary,stock)
                    require(encode_model(primary,mapping)==stock_data,'Reduced stock identity mismatch')
                replacements = {}
                for frame,row in receipt['poses'].items():
                    require(row['frames']==45 and row['frame_msec']==50,'Wrong SMarine timing')
                    if suffix=='_hq':
                        item = detail['poses'][frame]
                        data = (hq/item['file']).read_bytes()
                    else:
                        native = '' if mapping else suffix
                        item = row['variants'][native]
                        data = (poses/f'frame-{int(frame):03d}-offensive{native}.md3').read_bytes()
                    require(sha256(data).hexdigest()==item['sha256'] and
                            item['audit']['mechanical_deformation']=='PASS','Pose hash or audit mismatch')
                    if mapping:
                        data = encode_model(load_model(data),mapping)
                        require(audit(stock,load_model(data),0,stock.header[4])['mechanical_deformation']=='PASS',
                                f'Invalid reduced {name} gait {frame}')
                    replacements[int(frame)] = data
                data, report = replace_gesture(stock_data,read(name),replacements,cadence=(45,50))
                write_entry(out,name,data)
                print(name,len(report['replaced_frames']),report['unchanged_compressed_blocks'],len(data),flush=True)
        with ZipFile(candidate) as out:
            require(len(out.namelist())==4 and out.testzip() is None,'Incomplete body package')
        os.link(candidate,output)


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('model',choices=('angelyss','neko'))
    for name in ('assets','poses','hq','output'):
        parser.add_argument(name,type=Path)
    assemble(**vars(parser.parse_args()))

