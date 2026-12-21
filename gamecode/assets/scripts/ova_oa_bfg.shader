models/ova/oa/bfg/material
{
    cull none
    {
        stage diffuseMap
        clampmap models/ova/oa/bfg/albedo.png
        rgbGen lightingDiffuse
    }
    {
        stage normalMap
        clampmap models/ova/oa/bfg/normal.png
    }
    {
        stage specularMap
        clampmap models/ova/oa/bfg/specular.png
    }
    {
        stage pbrMap
        clampmap models/ova/oa/bfg/pbr.png
    }
}

models/ova/oa/bfg/barrel_material
{
    cull none
    {
        stage diffuseMap
        clampmap models/ova/oa/bfg/barrel_albedo.png
        rgbGen lightingDiffuse
    }
    {
        stage normalMap
        clampmap models/ova/oa/bfg/barrel_normal.png
    }
    {
        stage specularMap
        clampmap models/ova/oa/bfg/barrel_specular.png
    }
    {
        stage pbrMap
        clampmap models/ova/oa/bfg/barrel_pbr.png
    }
}
