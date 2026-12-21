// First-person color pass over the existing weapon depth shell.
openvamparena/viewweaponTranslucent
{
    sort 17
    {
        map $whiteimage
        blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
        depthFunc equal
        rgbGen lightingDiffuse
        alphaGen const 0.20
    }
}
