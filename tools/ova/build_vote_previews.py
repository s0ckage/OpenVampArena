#!/usr/bin/env python3
"""Build compact vote previews for the existing map-only HTTP manifest."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import zipfile

from PIL import Image, ImageOps

MAP_NAME = re.compile(r"^[a-zA-Z0-9_+\-]{1,31}$")
MAX_SOURCE = 8 * 1024 * 1024
MAX_JPEG = 64 * 1024
IMAGE_EXTENSIONS = (".jpg", ".jpeg", ".png", ".tga")


def thumbnail(data):
    with Image.open(io.BytesIO(data)) as source:
        if max(source.size) > 4096:
            return None
        image = ImageOps.contain(source.convert("RGB"), (256, 192))
        buffer = io.BytesIO()
        image.save(buffer, "JPEG", quality=78, optimize=True)
        result = buffer.getvalue()
        return result if len(result) <= MAX_JPEG else None


def build(manifest, output):
    entries = json.loads(manifest.read_text(encoding="utf-8"))
    previews = output / "previews"
    previews.mkdir(parents=True)
    seen = set()
    for url, entry in list(entries.items()):
        if not re.fullmatch(r"/(?:baseoa|openvamparena)/map_[^/]+\.pk3", url, re.I):
            continue
        path = Path(entry["path"])
        if path.name.lower().startswith("map_qlstock_") or path.stat().st_size != entry["bytes"]:
            continue
        with path.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != entry["sha256"]:
                raise ValueError(f"Map digest differs from HTTP manifest: {path.name}")
        with zipfile.ZipFile(path) as pak:
            names = {x.filename.casefold(): x for x in pak.infolist()}
            for item in names:
                if not item.startswith("maps/") or not item.endswith(".bsp"):
                    continue
                name = item[len("maps/"):-len(".bsp")]
                if not MAP_NAME.fullmatch(name) or name in seen:
                    continue
                # Prefer a compact image authored for this map. Include only
                # assets already delivered by this exact public map package.
                image = next((names[key] for root in ("levelshots/ova/", "levelshots/")
                    for ext in IMAGE_EXTENSIONS if (key := root + name + ext) in names), None)
                if image is None or image.file_size > MAX_SOURCE:
                    continue
                raw = thumbnail(pak.read(image))
                if raw is None:
                    continue
                file = previews / (name + ".jpg")
                file.write_bytes(raw)
                entries["/previews/" + file.name] = {
                    "path": str(file.resolve()),
                    "bytes": len(raw),
                    "sha256": hashlib.sha256(raw).hexdigest(),
                }
                seen.add(name)
    (output / "manifest.json").write_text(json.dumps(entries, sort_keys=True, indent=2) + "\n", encoding="utf-8")
    return len(seen)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    print(f"{build(args.manifest, args.output)} vote previews")

