// Powerup surface overlays adapted from the OpenArena and OVA materials.
// Match model depth without inflating UV seams or hard edges.

openvamparena/powerups/battleWeapon
{
    {
        depthFunc equal
        map textures/oafx/suitshell
        blendfunc gl_src_alpha gl_one
        tcMod rotate 75
        tcGen environment
        alphaGen wave sin 0.5 0 0 0
    }
    {
        depthFunc equal
        map gfx/fx/spec/skin.tga
        blendfunc gl_src_alpha gl_one
        rgbGen const ( 1.0 0.65490 0.25882 )
        tcMod scroll 0.5 0.5
        tcGen environment
        alphaGen lightingSpecular
        detail
    }
}

openvamparena/powerups/quadWeapon
{
    {
        depthFunc equal
        map textures/oafx/quadmultshell
        blendfunc gl_src_alpha gl_one
        tcMod scroll 2 1
        alphaGen wave sin 0.5 0 0 0
        tcGen environment
    }
    {
        depthFunc equal
        map gfx/fx/spec/spots.tga
        blendfunc gl_src_alpha gl_one
        rgbGen const ( 0.30196 0.76470 1.0 )
        tcMod scroll 2 1
        tcGen environment
        alphaGen lightingSpecular
        detail
    }
}

openvamparena/powerups/battleSuit
{
    {
        depthFunc equal
        map textures/oafx/suitshell
        blendfunc gl_src_alpha gl_one
        tcMod rotate 75
        tcGen environment
        alphaGen wave sin 0.6 0 0 0
    }
    {
        depthFunc equal
        map gfx/fx/spec/skin.tga
        blendfunc gl_src_alpha gl_one
        rgbGen const ( 1.0 0.65490 0.25882 )
        tcMod scroll 0.5 0.5
        tcGen environment
        alphaGen lightingSpecular
        detail
    }
}

openvamparena/powerups/quad
{
    {
        depthFunc equal
        map textures/oafx/quadmultshell
        blendfunc gl_src_alpha gl_one
        tcMod scroll 2 1
        tcGen environment
    }
    {
        depthFunc equal
        map gfx/fx/spec/spots.tga
        blendfunc gl_src_alpha gl_one
        rgbGen const ( 0.30196 0.76470 1.0 )
        tcMod scroll 2 1
        tcGen environment
        alphaGen lightingSpecular
        detail
    }
}

openvamparena/powerups/quadTint
{
    {
        depthFunc equal
        map textures/oafx/quadshell_grey_bright.tga
        rgbGen entity
        blendfunc gl_src_alpha gl_one
        tcMod scroll 2 1
        tcGen environment
        alphaGen entity
    }
}

openvamparena/powerups/quadSpots
{
    {
        depthFunc equal
        map textures/oafx/quadshell_spots.tga
        blendfunc gl_src_alpha gl_one
        tcMod scroll 2 1
        alphaGen wave sin 0.6 0 0 0
        tcGen environment
    }
    {
        depthFunc equal
        map gfx/fx/spec/spots.tga
        blendfunc gl_src_alpha gl_one
        rgbGen const ( 0.30196 0.76470 1.0 )
        tcMod scroll 2 1
        tcGen environment
        alphaGen lightingSpecular
        detail
    }
}

openvamparena/powerups/regeneration
{
    {
        depthFunc equal
        map textures/oafx/regenshell.tga
        blendfunc gl_src_alpha gl_one
        tcMod rotate 75
        tcGen environment
        alphaGen wave sin 0.85 0 0 0
    }
    {
        depthFunc equal
        map gfx/fx/spec/skin.tga
        blendfunc gl_src_alpha gl_one
        rgbGen const ( 1 0.50196 0.50196 )
        tcMod scroll 0.5 0.5
        tcGen environment
        alphaGen lightingSpecular
        detail
    }
}
