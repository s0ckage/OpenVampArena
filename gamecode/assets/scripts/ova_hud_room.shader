textures/ova_hud_room/floor
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.28 0.34 0.39 )
    }
}

textures/ova_hud_room/wall
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.32 0.37 0.40 )
    }
}

textures/ova_hud_room/ceiling
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.21 0.26 0.31 )
    }
}

textures/ova_hud_room/step
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.46 0.50 0.54 )
    }
}

textures/ova_hud_room/trim
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.42 0.48 0.51 )
    }
}

textures/ova_hud_room/recess
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.18 0.23 0.29 )
    }
}

textures/ova_hud_room/light
{
    qer_editorimage textures/common/white.tga
    surfaceparm nolightmap
    surfaceparm nodlight
    {
        map $whiteimage
        rgbGen const ( 0.38 0.47 0.52 )
    }
}

textures/ova_hud_room/stripe
{
    qer_editorimage textures/common/white.tga
    {
        map $lightmap
        rgbGen identity
    }
    {
        map $whiteimage
        blendFunc filter
        rgbGen const ( 0.35 0.40 0.43 )
    }
}
