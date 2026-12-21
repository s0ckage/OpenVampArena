models/ova/oa/nailgun/material
{
    {
        stage diffuseMap
        clampmap models/ova/oa/nailgun/albedo.png
        rgbGen lightingDiffuse
    }
    {
        stage normalMap
        clampmap models/ova/oa/nailgun/normal.png
    }
    {
        stage specularMap
        clampmap models/ova/oa/nailgun/specular.png
    }
    {
        stage pbrMap
        clampmap models/ova/oa/nailgun/pbr.png
    }
    {
        map models/weapons/nailgun/glow.tga
        blendfunc add
        rgbGen wave sin 0.25 0.75 0 0.25
    }
}
