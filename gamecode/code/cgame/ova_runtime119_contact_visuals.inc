/* Visual contacts reuse the already computed beam trace. Damage/fire interval
 * and impact audio stay on their original event paths. No asset registration
 * or extra world trace in a render frame. */
#define OVA_LG_CONTACT_MS 25
#define OVA_BULLET_MARK_RADIUS 8.0f
#define OVA_LG_MARK_RADIUS (1.5f * OVA_BULLET_MARK_RADIUS)
#define OVA_LG_CONTACT_RADIUS 1.25f
#define OVA_PLASMA_MARK_RADIUS 16.0f

typedef struct {
    int time, roundId, active, valid;
    vec3_t origin, normal;
} ovaContactState_t;
static ovaContactState_t ovaLightningContacts[MAX_CLIENTS];

static void OVA_LightningWallContact(int owner,const vec3_t origin,const vec3_t normal) {
    ovaContactState_t *state;byte color[4];qboolean sameScope;
    if(owner<0 || owner>=MAX_CLIENTS || !cg_addMarks.integer)return;
    state=&ovaLightningContacts[owner];
    sameScope=state->valid && state->roundId==ovaVisualLifecycle.roundId &&
        state->active==ovaVisualLifecycle.active && cg.time>=state->time;
    if(sameScope && cg.time-state->time<OVA_LG_CONTACT_MS)return;
    OVA_OwnerColor(owner,color);
    CG_EnergyContactMark((color[0] || color[1] || color[2])?cgs.media.ovaSoftEnergyContactShader:cgs.media.ovaPlasmaMarkShader,
        origin,normal,0,color[0]/255.0f,color[1]/255.0f,color[2]/255.0f,
        (cg_modernWeaponEffects.integer?3.75f:2.5f)*CG_RaceActorVisualScale(owner),OVA_OPACITY_LIGHTNING);
    state->time=cg.time;state->roundId=ovaVisualLifecycle.roundId;
    state->active=ovaVisualLifecycle.active;state->valid=qtrue;
}

static void OVA_LightningBeamContact(centity_t *cent, const trace_t *trace) {
    if (!(cent->currentState.eFlags & EF_FIRING) || trace->fraction >= 1.0f ||
        trace->startsolid || trace->allsolid || (trace->surfaceFlags & SURF_NOIMPACT) ||
        (trace->contents & CONTENTS_BODY)) return;
    OVA_LightningWallContact(cent->currentState.clientNum, trace->endpos, trace->plane.normal);
}

static void OVA_EnergyWallContact(int weapon,int owner,const vec3_t origin,const vec3_t normal) {
    byte color[4];float radius;qhandle_t shader;
    if(weapon!=WP_RAILGUN && weapon!=WP_PLASMAGUN)return;
    OVA_OwnerColor(owner,color);
    radius=(weapon==WP_RAILGUN?8.0f:OVA_PLASMA_MARK_RADIUS)*CG_RaceActorVisualScale(owner);
    if(cg_modernWeaponEffects.integer) radius*=1.18f;
    shader=weapon==WP_RAILGUN?cgs.media.ovaSoftEnergyContactShader:cgs.media.ovaPlasmaContactShader;
    if(!color[0] && !color[1] && !color[2])shader=cgs.media.ovaPlasmaMarkShader;
    CG_EnergyContactMark(shader,origin,normal,random()*360,color[0]/255.0f,color[1]/255.0f,
        color[2]/255.0f,radius,weapon==WP_RAILGUN?OVA_OPACITY_RAIL:OVA_OPACITY_PLASMA);
}
