# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare 1024-pixel OpenArena Brightskin runtime textures from verified 2K bakes."""
from argparse import ArgumentParser
from hashlib import file_digest, sha256
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile
import json

from PIL import Image, ImageChops


SURFACES = {
    "arachna": dict(head=("h_head", "h_ears", "h_hair"), upper=("u_body", "u_jewelry", "u_ears", "u_hair"),
                   lower=("l_spider",)),
    "gargoyle": dict(head=("h_head",), upper=("u_torso", "u_membrane", "u_wings"), lower=("l_legs",)),
    "penguin": dict(head=("h_head",), upper=("u_torso",), lower=("l_legs",)),
    "skelebot": dict(head=("h_head",), upper=("u_arms", "u_torso"), lower=("l_legs",)),
    "assassin": dict(head=("h_head",), upper=("u_torso",), lower=("l_legs",)),
    "liz": dict(head=("h_head",), upper=("u_torso",), lower=("l_legs",)),
    "tony": dict(head=("h_head",), upper=("u_body",), lower=("l_lower",)),
    "smarine": dict(head=("h_head",), upper=("u_torso",), lower=("l_legs",)),
    "beret": dict(head=("h_hat", "h_face"), upper=("u_body", "u_vest"), lower=("l_lower", "l_belt")),
    "kyonshi": dict(head=("h_face", "h_hat", "h_eyes", "h_hair"), upper=("u_sleeve", "u_torso", "u_hands"),
                    lower=("l_dress", "l_lower", "l_legs")),
    "sergei": dict(head=("h_face", "h_hairs"), upper=("u_torso",), lower=("l_legs",)),
    "merman": dict(head=("h_head", "h_fins"), upper=("u_torso", "u_brac", "u_fins"), lower=("l_legs", "l_fins")),
    "ayumi": dict(head=("h_hair", "h_face", "h_eyes"), upper=("u_torso",), lower=("l_legs", "l_skirt", "l_boots")),
    "neko": dict(head=("hair", "body"), upper=(), lower=("skirt", "hair", "hands", "body")),
}
ALPHA = {
    ("arachna", "u_jewelry"): ("models/players/arachna/jewelry.tga", "alphaFunc GE128"),
    ("gargoyle", "u_membrane"): ("models/players/gargoyle/wings.tga", "blendFunc blend"),
    ("assassin", "l_legs"): ("models/players/assassin/lower.tga", "alphaFunc GE128"),
    ("sergei", "h_hairs"): ("models/players/sergei/hairs.tga", "alphaFunc GE128"),
    ("merman", "h_fins"): ("models/players/merman/fins.tga", "blendFunc blend"),
    ("merman", "u_fins"): ("models/players/merman/fins.tga", "blendFunc blend"),
    ("merman", "l_fins"): ("models/players/merman/fins.tga", "blendFunc blend"),
}
STOCK_SURFACES = {
    ("ayumi", "lower"): ("l_jet,models/players/ayumi/jettest",),
    ("ayumi", "head"): ("h_neko,nothing",),
    ("neko", "lower"): ("claws,models/players/neko/claw.tga",),
}
TWO_SIDED = {"h_hair", "u_hair"}
MODEL_TWO_SIDED = {
    "ayumi": {"u_torso", "l_skirt"},
    "kyonshi": {"u_sleeve", "l_dress"},
    "merman": {"u_brac"},
    "neko": {"hair", "skirt"},
}


def runtime(source, texture, alpha):
    with Image.open(source) as image:
        red, green, blue, opacity = image.convert("RGBA").split()
        if (image.size != (2048, 2048) or opacity.getextrema() != (255, 255) or
                ImageChops.difference(red, green).getbbox() or ImageChops.difference(red, blue).getbbox()):
            raise ValueError(f"Not an opaque grayscale 2K master: {source}")
        output = image.convert("RGB").resize((1024, 1024), Image.Resampling.LANCZOS)
    if alpha is not None:
        with Image.open(BytesIO(alpha)) as mask:
            channel = mask.convert("RGBA").getchannel("A")
            if channel.getextrema() != (0, 255):
                raise ValueError(f"Missing source transparency for {texture}")
            output.putalpha(channel.resize(output.size, Image.Resampling.BILINEAR))
    output.save(texture, optimize=True)
    return dict(grayRange=red.getextrema(), grayLevels=sum(bool(n) for n in red.histogram()))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("masters", type=Path)
    parser.add_argument("stock_package", type=Path)
    parser.add_argument("assets", type=Path)
    args = parser.parse_args()
    receipt = json.loads((args.masters / "receipt.json").read_text(encoding="utf8"))
    model = receipt["model"]
    groups = SURFACES[model]
    with args.stock_package.open("rb") as stream:
        if receipt["packageSha256"] != file_digest(stream, "sha256").hexdigest():
            raise ValueError("The mask package must match the bake source archive")
    prefix = f"models/ova/oa/brightskins/{model}"
    directory = args.assets / prefix
    directory.mkdir(parents=True, exist_ok=False)
    shaders, proof = [], {}
    with ZipFile(args.stock_package) as stock:
        for part, surfaces in groups.items():
            if not surfaces:
                continue  # The attachment-only part retains its existing Brightskin handle.
            skin = list(STOCK_SURFACES.get((model, part), ()))
            for surface in surfaces:
                source_name = part if len(surfaces) == 1 else f"{part}_{surface}"
                source = args.masters / (source_name + ".png")
                if sha256(source.read_bytes()).hexdigest() != receipt["images"][source_name]["sha256"]:
                    raise ValueError(f"Master checksum mismatch: {source}")
                name = f"{prefix}/{source_name}"
                alpha_path, mode = ALPHA.get((model, surface), (None, None))
                alpha = stock.read(alpha_path) if alpha_path else None
                proof[source_name] = runtime(source, args.assets / (name + ".png"), alpha)
                if alpha is not None:
                    proof[source_name]["alphaSourceSha256"] = sha256(alpha).hexdigest()
                two_sided = (mode or surface in TWO_SIDED or surface in MODEL_TWO_SIDED.get(model, ())
                             or model in ("assassin", "tony", "sergei"))
                culling = "    cull disable\n" if two_sided else ""
                blend = f"        {mode}\n" if mode else ""
                shaders.append(
                    f"{name}_bright\n{{\n    nopicmip\n{culling}    {{\n        map {name}.png\n"
                    f"        rgbGen entity\n{blend}    }}\n}}\n")
                skin.append(f"{surface},{name}_bright")
            (directory / (part + ".skin")).write_text("\n".join(skin) + "\n", encoding="ascii", newline="\n")
    shader = args.assets / "scripts" / f"ova_oa_{model}_brightskin.shader"
    shader.write_text("\n".join(shaders), encoding="ascii", newline="\n")
    (args.masters / "decode-proof.json").write_text(json.dumps(proof, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
