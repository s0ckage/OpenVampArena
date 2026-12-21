// Gib-only shade ramp. Keep the original bright mask value and the single opaque stage.
// Reuse the player's binary environment mask and existing one-stage tone path.
models/ova_gore/flesh_twotone_readable
{
 nopicmip
 nomipmaps
 cull disable
 surfaceparm nodlight
 { clampmap gfx/ova_gore/flesh_twotone_mask.tga
   tcGen environment
   rgbGen entityDarkTone }
}
