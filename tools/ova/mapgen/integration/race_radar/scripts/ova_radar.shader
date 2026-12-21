// Register using trap_R_RegisterShader (NOT a 2D/nopicmip HUD shader).
ova_radar/digits
{
    cull none
    nomipmaps
    {
        map $whiteimage
        rgbGen vertex
        blendFunc GL_ONE GL_ONE
        depthFunc lequal
    }
}
