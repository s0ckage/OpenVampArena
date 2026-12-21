ova/player/fullbrightV2
{
    nopicmip
    surfaceparm nodlight
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/contourV2
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 0.35 0 0 0
    {
        map $whiteimage
        rgbGen const ( 0 0 0 )
    }
}

ova/player/darkToneV2
{
    nomipmaps
    nopicmip
    surfaceparm nodlight
    {
        map $whiteimage
        rgbGen entity
    }
    {
        clampmap gfx/openvamparena/models/two_tone_alpha.tga
        tcGen environment
        alphaFunc GE128
        depthFunc equal
        rgbGen entityDarkTone
    }
}

ova/player/brightToneV2
{
    nomipmaps
    nopicmip
    surfaceparm nodlight
    {
        map $whiteimage
        rgbGen entity
    }
    {
        clampmap gfx/openvamparena/models/two_tone_alpha.tga
        tcGen environment
        alphaFunc GE128
        depthFunc equal
        rgbGen entityBrightTone
    }
}

// Flat depth-tested silhouette used only in the isolated menu preview.
ova/player/previewOutline
{
    nopicmip
    surfaceparm nodlight
    cull none
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline0
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 0.25 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline1
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 0.35 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline2
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 0.5 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline3
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 0.7 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline4
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 1 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline5
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 1.4 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline6
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 2 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline7
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 2.8 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline8
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 4 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

ova/player/qOutline9
{
    nopicmip
    surfaceparm nodlight
    cull back
    deformVertexes wave 100 sin 5.6 0 0 0
    {
        map $whiteimage
        rgbGen entity
    }
}

// Multiply the attached wet film by the actual title. Black gaps stay black.
ova/title/letterMask
{
    nopicmip
    nomipmaps
    {
        clampmap gfx/openvamparena/start.png
        blendFunc filter
        rgbGen identity
    }
}
