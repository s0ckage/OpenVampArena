models/ova_gore/heart
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

models/ova_gore/lungs
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

models/ova_gore/hand
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

models/ova_gore/arm
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

models/ova_gore/leg
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

models/ova_gore/head
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

models/ova_gore/torso
{
 nopicmip
    {
        map textures/ova_gore/gibs/flesh_atlas.tga
        rgbGen lightingDiffuse
    }
}

gfx/ova_gore/blood/decal_01
{
    polygonOffset
    surfaceparm trans
    surfaceparm nonsolid
    {
        clampmap gfx/ova_gore/user_blood/neutral_01.tga
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen identity
        alphaGen vertex
    }
}

gfx/ova_gore/blood/decal_02
{
    polygonOffset
    surfaceparm trans
    surfaceparm nonsolid
    {
        clampmap gfx/ova_gore/user_blood/neutral_02.tga
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen identity
        alphaGen vertex
    }
}

gfx/ova_gore/blood/decal_drops
{
    polygonOffset
    surfaceparm trans
    surfaceparm nonsolid
    {
        clampmap gfx/ova_gore/user_blood/neutral_03.tga
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen identity
        alphaGen vertex
    }
}

gfx/ova_gore/blood/particle_01
{
    cull disable
    surfaceparm trans
    surfaceparm nonsolid
    {
        map gfx/ova_gore/blood/particle_01.tga
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen const ( 1 0.25 0.08 )
        alphaGen vertex
    }
}
