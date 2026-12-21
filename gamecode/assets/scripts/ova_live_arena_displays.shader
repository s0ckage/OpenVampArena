openvamparena/arena_display_background
{
    cull none
    polygonOffset
    {
        map $whiteimage
        rgbGen const ( 0.035 0.055 0.075 )
    }
}

openvamparena/arena_display_glyphs
{
    nopicmip
    cull none
    {
        clampmap gfx/openvamparena/ui/ova_display_v2
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        rgbGen vertex
        alphaGen vertex
    }
}

openvamparena/arena_display_world
{
    nopicmip
    cull none
    {
        clampmap gfx/openvamparena/branding/sign_256x64.tga
        rgbGen identity
    }
}
