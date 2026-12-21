ova/weapon/rocket_fireball
{
    nopicmip
    cull disable
    surfaceparm trans
    {
        clampmap gfx/openvamparena/weapon/rocket_fireball.tga
        blendFunc blend
        rgbGen identity
        alphaGen vertex
        tcMod stretch sin 1 0.06 0 7
    }
}

ova/weapon/thin_missile_trail
{
    nopicmip
    cull disable
    surfaceparm trans
    {
        clampmap gfx/misc/smokepuff3.tga
        blendFunc blend
        rgbGen vertex
        alphaGen vertex
    }
}
