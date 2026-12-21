# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline Blender preview material reuse without changing face assignments."""


def reuse_materials(mesh,materials):
    replacement=tuple(materials)
    if len(replacement)!=len(mesh.materials) or any(m is None for m in replacement):
        raise ValueError('Preview material slot layout changed')
    indices=tuple(p.material_index for p in mesh.polygons)
    if any(not 0<=i<len(replacement) for i in indices):
        raise ValueError('Preview face references an absent material')
    # Blender clears polygon indices together with the material collection.
    # Restore the original per-face assignment after reusing the same slots.
    mesh.materials.clear()
    for material in replacement:mesh.materials.append(material)
    for polygon,index in zip(mesh.polygons,indices):polygon.material_index=index
    if tuple(p.material_index for p in mesh.polygons)!=indices:
        raise ValueError('Preview face material restoration failed')