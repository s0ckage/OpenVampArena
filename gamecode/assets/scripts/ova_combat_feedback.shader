ova/font/damagePlumOutlined
{
    nopicmip
    cull disable
    {
        clampmap gfx/openvamparena/ui/damage_digits.png
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen vertex
        alphaGen vertex
    }
}

ova/blood/flesh_spray_red
{
    cull disable
    surfaceparm trans
    surfaceparm nonsolid
    {
        clampmap gfx/ova_gore/blood/flesh_spray.tga
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen const ( 0.62 0.08 0.05 )
        alphaGen vertex
    }
}

ova/race/ghost
{
    surfaceparm trans
    surfaceparm nonsolid
    {
        map $whiteimage
        blendFunc blend
        rgbGen lightingDiffuse
        alphaGen entity
    }
}

ova/race/ghost_shot
{
    surfaceparm trans
    surfaceparm nonsolid
    {
        map $whiteimage
        blendFunc GL_SRC_ALPHA GL_ONE
        rgbGen const ( 0.38 0.68 0.83 )
        alphaGen entity
    }
}

ova/blood/compact_drop_red
{
    cull disable
    surfaceparm trans
    surfaceparm nonsolid
    {
        clampmap gfx/ova_gore/blood/compact_drop.tga
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen vertex
        alphaGen vertex
    }
}

openvamparena/marks/bulletOpacity
{
    nopicmip
    polygonOffset
    sort decal
    {
        map ova/source/images/marks/bullet/gfx/damage/bulletmult.tga
        blendFunc GL_DST_COLOR GL_ONE_MINUS_SRC_ALPHA
        rgbGen exactVertex
        alphaGen vertex
    }
    {
        map $whiteimage
        blendFunc GL_DST_COLOR GL_ONE
        rgbGen exactVertex
    }
}
