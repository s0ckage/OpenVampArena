// OVA teammate V. Preserve the supplied black mask and its screen blend.
// Keep the full image at load, then filter its minification at draw time.
gfx/openvamparena/hud/teammate_poi
{
    nopicmip
    cull none
    {
        clampmap gfx/openvamparena/hud/ova_poi.png
        blendFunc GL_ONE GL_ONE_MINUS_SRC_COLOR
        rgbGen const ( 0.5 0.5 0.5 )
    }
}
