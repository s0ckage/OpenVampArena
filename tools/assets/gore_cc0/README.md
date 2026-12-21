# OpenVampArena effect sources

This directory preserves the source images, authoring recipes and material source for effects in the 0.9.8.6 media archive. The [verification receipt](../../../docs/ova/gore-source-verification-0.9.8.6.json) records the exact runtime bytes and source hashes.

The animated meshes and synthesized sounds carry the OVA public-domain dedication recorded in their embedded source notices. The separate legacy atlas originates from Paul Wortmann's `gibs_1.zip` under CC0 1.0. The source bundle includes that archive under `third-party/reviewed-media/`. [Gib originals](https://opengameart.org/content/3d-dungeon-debris-gibs) · [CC0 1.0](../../../docs/ova/third-party-notices/CC0-1.0-Universal.txt)

The three OVA texture assets derived from image generation use the saved original outputs in this directory. The generation receipts also retain their design inputs and the initial flesh image used for the revised texture. The OVA authorisation and applicable terms for the outputs are recorded in the [licence inventory](../../../docs/ova/license-clearance-0.9.8.6.md).

Use Python 3.11 or later and Pillow to reproduce the checked results. All commands write to scratch directories.

```sh
python tools/assets/gore_cc0/generate_animated_gore.py /tmp/ova-gore-meshes
python tools/assets/gore_cc0/generate_wet_sounds.py /tmp/ova-gore-audio
python tools/assets/gore_cc0/reproduce_flesh_textures.py /path/to/gibs_1.zip /tmp/ova-gore-textures
```

Use the two final TGA files from the third command. It applies the release's channel multipliers and retains the alpha of both source images. The archived `ova_gore.shader` is byte-identical to its runtime counterpart.
