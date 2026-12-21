/* One-pass blood sprite and shared blood admission.
 * Underwater blood disperses; never creates an airborne falling drip/model.
 * Inputs are read-only, all ordinary dry blood remains in its existing path. */
qboolean OVA_WaterBloodCloud(const vec3_t origin,const vec3_t velocity,float radius) {
    localEntity_t *cloud;vec3_t drift,delta,end;float speed;
    if(!cg_gore.integer || !cg_blood.integer || OVA_GS(PARTICLES)<=0 ||
       !(CG_PointContents(origin,-1)&CONTENTS_WATER) || !cgs.media.bloodExplosionShader)return qfalse;
    VectorSubtract(origin,cg.refdef.vieworg,delta);
    if(VectorLengthSquared(delta)>OVA_GS(LOD)*OVA_GS(LOD) || !OVA_AdmitBlood())return qfalse;
    VectorScale(velocity,0.06f,drift);drift[2]+=4.0f;
    speed=VectorLength(drift);if(speed>25.0f)VectorScale(drift,25.0f/speed,drift);
    VectorMA(origin,1.72f,drift,end);
    if (!(CG_PointContents(end,-1)&CONTENTS_WATER))
        VectorClear(drift);
    cloud=CG_SmokePuff(origin,drift,Com_Clamp(3.0f,20.0f,radius),
        .66f,.075f,.12f,.32f,1720,cg.time,0,LEF_OVA_WATER_BLOOD,cgs.media.bloodExplosionShader);
    if(!cloud)return qfalse;
    OVA_TagBlood(cloud);cloud->leType=LE_MOVE_SCALE_FADE;cloud->pos.trType=TR_LINEAR;
    VectorCopy(drift,cloud->pos.trDelta);cloud->leMarkType=LEMT_NONE;
    cloud->leBounceSoundType=LEBS_NONE;
    return qtrue;
}
