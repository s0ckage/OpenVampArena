#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build lower-cost MD3 tiers without changing attachments or movement frames."""

from argparse import ArgumentParser
from contextlib import ExitStack
from hashlib import sha256
from pathlib import Path
import json
import os
import struct
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import zlib

from prepare_hq_models import (
    POINT_BYTES, index_base, load_model, read_entry,
    require, subset, write_entry,
)
from prepare_integrated_taunts import (
    ENTRY as ATLAS_ENTRY, HEADER as ATLAS_HEADER, MAX_ARCHIVE, MAX_GESTURE_MSEC, TAG_FLOATS, stock_fingerprint,
)
from prepare_oa_hq import INTEGRATED, player_models

from reduce_player_md3 import encode_model, reduce_surface


class Atlas:
    """Read and project the current OVAT streams onto retained MD3 vertices."""

    def __init__(self, stock, data, model):
        require(ATLAS_HEADER.size <= len(data) <= MAX_ARCHIVE, "Invalid OVAT length")
        self.data = data
        self.header = list(ATLAS_HEADER.unpack_from(data))
        magic, version, size, fingerprint, frames, samples, interval, surfaces, blocks, decoded = self.header[:10]
        self.counts = [surface[0][5] for surface in model.surfaces]
        require(version in (1, 2, 3, 4) and (magic,size,fingerprint,frames,surfaces)
                == (b"OVAT",len(stock),stock_fingerprint(stock),model.header[4],len(self.counts))
                and 3 <= samples <= 64 and 8 <= interval <= 200 and samples*interval <= MAX_GESTURE_MSEC,
                "OVAT must be bound to the primary body mesh")
        kinds = 4 if version in (1, 3) else 3
        require(0 < blocks <= frames*kinds and blocks % kinds == 0, "Invalid OVAT block count")
        self.samples = samples - 2
        self.pose_stride = TAG_FLOATS + POINT_BYTES * sum(self.counts)
        require(decoded == self.samples * self.pose_stride and decoded <= 512*1024,
                "Invalid OVAT decoded size")
        offset = ATLAS_HEADER.size + 4*surfaces
        require(offset <= len(data), "Truncated OVAT surfaces")
        require(tuple(self.counts)==struct.unpack_from(f"<{surfaces}I", data, ATLAS_HEADER.size),
                "OVAT surfaces differ from MD3")
        self.extra_cadence = b""
        self.offensive_samples = self.samples
        if version >= 3:
            require(offset + 8 <= len(data), "Missing OVAT Offensive cadence")
            self.extra_cadence = data[offset:offset+8]
            offensive_samples, offensive_interval = struct.unpack("<II", self.extra_cadence)
            require(3 <= offensive_samples <= 64 and 8 <= offensive_interval <= 200 and
                    offensive_samples * offensive_interval <= MAX_GESTURE_MSEC,
                    "Invalid OVAT Offensive cadence")
            self.offensive_samples = offensive_samples - 2
            offset += len(self.extra_cadence)
        require(self.offensive_samples * self.pose_stride <= 1024*1024, "OVAT Offensive pose exceeds limits")
        next_block = offset + blocks*ATLAS_ENTRY.size
        require(next_block <= len(data), "Truncated OVAT block index")
        self.index = [ATLAS_ENTRY.unpack_from(data, offset+i*ATLAS_ENTRY.size) for i in range(blocks)]
        prior_frame = -1
        for i, (frame,kind,begin,length) in enumerate(self.index):
            require(kind == i % kinds and frame < frames and
                    (frame == prior_frame if kind else frame > prior_frame) and begin==next_block
                    and 0<length<=len(data)-begin,"Invalid OVAT block")
            prior_frame = frame
            next_block+=length
        require(next_block==len(data),"Wrong OVAT size")

    def pose_samples(self, kind):
        return self.offensive_samples if kind == 0 else self.samples

    def decode(self, kind, offset, length):
        decoded = self.pose_samples(kind) * self.pose_stride
        codec=zlib.decompressobj(wbits=-15)
        raw=codec.decompress(self.data[offset:offset+length],decoded+1)
        require(len(raw)==decoded and codec.eof and not codec.unused_data, "Invalid OVAT pose payload")
        return raw

    def animated_vertices(self):
        # Imported atlases use per-vertex byte lanes of delta samples. Only
        # simplify triangles whose corners retain their stock positions in
        # every pose. This preserves the changed-face checks for all clips.
        changed=[set() for _ in self.counts]
        for _,kind,offset,length in self.index:
            block=self.decode(kind,offset,length)
            samples=self.pose_samples(kind)
            base=samples*TAG_FLOATS
            for count,locked in zip(self.counts,changed,strict=True):
                stride=count*samples
                for index in range(count):
                    if index in locked:
                        continue
                    start=base+index*samples
                    if any(block[start + lane*stride:start + lane*stride+samples].strip(b"\0")
                           for lane in range(6)):
                        locked.add(index)
                base+=stride*POINT_BYTES
        return changed

    def project(self, stock, mappings):
        counts=[len(vertices) for vertices,_ in mappings]
        header=list(self.header)
        header[2]=len(stock)
        header[3]=stock_fingerprint(stock)
        pose_stride = TAG_FLOATS + POINT_BYTES * sum(counts)
        header[9]=self.samples*pose_stride
        result=bytearray(ATLAS_HEADER.pack(*header)+struct.pack(f"<{len(counts)}I",*counts)+self.extra_cadence)
        start=len(result)
        result+=bytes(len(self.index)*ATLAS_ENTRY.size)
        for i,(frame,kind,offset,length) in enumerate(self.index):
            old=self.decode(kind,offset,length)
            samples=self.pose_samples(kind)
            base=samples*TAG_FLOATS
            block=bytearray(old[:base])
            for count,(vertices,_) in zip(self.counts,mappings,strict=True):
                stride=count*samples
                for lane in range(POINT_BYTES):
                    block.extend(subset(old,base+lane*stride,samples,vertices))
                base+=stride*POINT_BYTES
            require(len(block)==samples*pose_stride,"Projected OVAT block has wrong size")
            packed=zlib.compress(block,6,wbits=-15)
            ATLAS_ENTRY.pack_into(result,start+i*ATLAS_ENTRY.size,frame,kind,len(result),len(packed))
            result.extend(packed)
        require(len(result)<=MAX_ARCHIVE,"Projected OVAT exceeds bounds")
        return result


def prepare(assets, output, selected):
    require(output.suffix==".pk3" and not output.exists(),"Use a new PK3 output")
    summary={}
    with ExitStack() as stack:
        index = index_base(stack,assets,"openarena")
        stock_atlases = stack.enter_context(ZipFile(assets/"openvamparena/zzz_ova_integrated_taunts.pk3"))
        temp=Path(stack.enter_context(TemporaryDirectory(dir=output.parent)))
        pending=temp/output.name
        with ZipFile(pending,"x") as result:
            for name in selected:
                stem=f"models/players/{name}/"
                summary[name]={}
                for part in ("head","lower","upper"):
                    prefix=stem+part
                    primary_raw = read_entry(*index[prefix + ".md3"])
                    primary = load_model(primary_raw)
                    missing = []
                    for tier in (1, 2):
                        path = prefix + f"_{tier}.md3"
                        # Some stock OA tiers predate the primary animation table.
                        if path not in index or load_model(read_entry(*index[path])).header[4] != primary.header[4]:
                            missing.append(tier)
                    if not missing:
                        continue
                    raws=[primary_raw]
                    paths=[prefix]
                    if part=="upper" and name not in INTEGRATED:
                        paths.append(prefix+"_taunt")
                        raws.append(read_entry(*index[paths[-1]+".md3"]))
                    models=[primary, *map(load_model, raws[1:])]
                    if not any(surface[2] for surface in primary.surfaces):
                        continue
                    atlas=None
                    if part=="lower" and name in INTEGRATED:
                        member = stock_atlases.getinfo(prefix + ".ovat")
                        require(0 < member.file_size <= MAX_ARCHIVE, "Integrated pose archive exceeds bounds")
                        atlas = Atlas(raws[0], stock_atlases.read(member), primary)
                    locks=atlas.animated_vertices() if atlas else [set() for _ in primary.surfaces]
                    sizes=[len(surface[2]) for surface in primary.surfaces]
                    entries = {}
                    inputs = list(zip(zip(*(m.surfaces for m in models), strict=True), locks, strict=True))
                    coarse = [reduce_surface(surfaces, .52, locked) for surfaces, locked in inputs]
                    tiers = {2: coarse}
                    if 1 in missing:
                        # Fit the intermediate grade between stock and what the
                        # seam and pose constraints actually permit for grade 2.
                        tiers[1] = [reduce_surface(surfaces, (.5 + .5*len(low)/size if size else 1), locked)
                                    for (surfaces, locked), (_, low), size in zip(inputs, coarse, sizes, strict=True)]
                    for tier in missing:
                        mappings = tiers[tier]
                        counts=[len(faces) for _,faces in mappings]
                        require(sum(counts)<sum(sizes),f"{prefix}: no safe triangle reduction at tier {tier}")
                        require(tier==1 or 1 not in entries or sum(counts)<sum(entries[1]["triangles"]),
                                f"{prefix}: coarse levels have the same triangle count")
                        for path,model in zip(paths,models,strict=True):
                            raw=encode_model(model,mappings)
                            write_entry(result,"ova/player-lods/"+path+f"_{tier}.md3",raw)
                            if atlas:
                                write_entry(result,"ova/player-lods/"+path+f"_{tier}.ovat",atlas.project(raw,mappings))
                        entries[tier]={"triangles":counts,"retained_vertices":[len(v) for v,_ in mappings]}
                    summary[name][part]={"stock_triangles":sizes,"tiers":entries,
                                         "source_md3_sha256":[sha256(raw).hexdigest() for raw in raws]}
                    print(name,part,sum(sizes),[sum(record["triangles"]) for record in entries.values()],flush=True)
            write_entry(result,"ova/player-stock-lods.json",json.dumps(summary,indent=2).encode("utf8"))
        with ZipFile(pending) as verified:
            require(verified.testzip() is None,"Player LOD package CRC failure")
        os.link(pending,output)
    return summary


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument("assets",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--model",action="append",choices=player_models())
    args=parser.parse_args()
    prepare(args.assets,args.output,args.model or player_models())


if __name__=="__main__":
    main()
