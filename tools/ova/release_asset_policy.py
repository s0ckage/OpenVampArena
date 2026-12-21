#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bind public release assets to independently reviewed origins and byte hashes."""

import json
from pathlib import Path, PurePosixPath
import re


DEFAULT_CATALOG = Path(__file__).with_name("release_asset_origins.json")
GAMECODE_PACKAGE = "openvamparena/pak_ova_gamecode.pk3"
GAMECODE_MODULES = frozenset(("vm/cgame.qvm", "vm/qagame.qvm", "vm/ui.qvm"))
SHA256 = re.compile(r"[0-9a-f]{64}")
MEDIA_SUFFIXES = frozenset(".ase .blend .bsp .dds .flac .gif .icns .ico .iqm .jpeg .jpg .md3 .md4 .mp3 .ogg .otf .pcx .pk3 .png .roq .skin .tga .ttf .wav .webp .bmp .zip".split())
MEDIA_MAGIC = (b"IDP3", b"IBSP", b"INTERQUAKEMODEL", b"OggS", b"DDS ", b"\x89PNG\r\n\x1a\n",
               b"\xff\xd8\xff", b"RIFF", b"fLaC", b"GIF87a", b"GIF89a")


class AssetPolicy:
    def __init__(self, assets, gamecode):
        self.assets = assets
        self.gamecode = gamecode
        if GAMECODE_MODULES & self.gamecode.keys():
            raise ValueError("Individual QVMs cannot have static asset approvals")

    @classmethod
    def from_file(cls, path=DEFAULT_CATALOG):
        from verify_release import checked_path, unique_fields

        with path.open(encoding="utf-8") as stream:
            data = json.load(stream, object_pairs_hook=unique_fields)
        if not isinstance(data, dict) or data.get("schema") != 1:
            raise ValueError("Expected schema-1 independent asset catalog")
        groups = []
        for key in ("assets", "gamecode_assets"):
            rows = data.get(key)
            if not isinstance(rows, dict) or not rows:
                raise ValueError(f"Missing asset catalog group: {key}")
            seen = {}
            for name, record in rows.items():
                checked_path(name, seen)
                if (not isinstance(record, dict) or
                        not isinstance(record.get("sha256"), str) or
                        not SHA256.fullmatch(record["sha256"]) or
                        not all(isinstance(record.get(k), str) and record[k].strip()
                                for k in ("origin", "terms"))):
                    raise ValueError(f"Invalid asset provenance: {name!r}")
                shared = record.get("shared_stock", {})
                if not isinstance(shared, dict) or shared and (key != "assets" or not name.endswith(".pk3")):
                    raise ValueError(f"Invalid shared content catalog: {name!r}")
                for member, digest in shared.items():
                    checked_path(member, {})
                    if not isinstance(digest, str) or not SHA256.fullmatch(digest):
                        raise ValueError(f"Invalid shared content hash: {name!r}!/{member}")
            groups.append(rows)
        return cls(*groups)

    @staticmethod
    def check(records, name, digest):
        record = records.get(name)
        if not record or record["sha256"] != digest:
            raise ValueError(f"Missing independent asset approval for {name!r} ({digest})")
        return {"origin": record["origin"], "terms": record["terms"]}

    def file(self, path, digest, prefix=b""):
        suffix = PurePosixPath(path).suffix.lower()
        if suffix in MEDIA_SUFFIXES or prefix.startswith(MEDIA_MAGIC) or path in self.assets:
            return self.check(self.assets, path, digest)
        return None

    def shared_stock(self, path, approvals):
        if not approvals:
            return
        reviewed = self.assets.get(path, {}).get("shared_stock", {})
        if any(reviewed.get(name) != item["sha256"] for name, item in approvals.items()):
            raise ValueError(f"Unreviewed stock overlap approval for {path!r}")

    def generated_gamecode(self, files):
        if files.keys() != GAMECODE_MODULES | self.gamecode.keys():
            raise ValueError("Unexpected or missing resource in the generated gamecode package")
        for path in self.gamecode:
            record = files[path]
            record["asset_origin"] = self.check(self.gamecode, path, record["sha256"])
