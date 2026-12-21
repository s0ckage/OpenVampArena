#ifndef OVA_MVP_LERP_TAG
#define OVA_MVP_LERP_TAG trap_R_LerpTag
#endif
/* Presentation only: a sprite is centered on its attachment, unlike an
 * original flash mesh which may extend forward from a recessed tag. Keep
 * the sprite center at least on the registered Rocket barrel's front plane.
 * No weapon-name/model exceptions, file access, allocation or registrations. */
static float OVA_MvpMuzzleAdvance(qhandle_t model,int weapon) {
    static qhandle_t previous;
    static float advance;
    orientation_t tag;vec3_t mins,maxs;
    if(weapon!=WP_ROCKET_LAUNCHER || !model)return 0;
    if(previous!=model) {
        previous=model;advance=0;
        if(OVA_MVP_LERP_TAG(&tag,model,0,0,1,"tag_flash")) {
            trap_R_ModelBounds(model,mins,maxs);
            if(maxs[0]>tag.origin[0])advance=maxs[0]-tag.origin[0];
        }
    }
    return advance;
}
static void OVA_MvpAlignMuzzle(refEntity_t *flash,const refEntity_t *gun,int weapon) {
    float advance=OVA_MvpMuzzleAdvance(gun->hModel,weapon);
    if(advance>0)VectorMA(flash->origin,advance,gun->axis[0],flash->origin);
}

#undef OVA_MVP_LERP_TAG
