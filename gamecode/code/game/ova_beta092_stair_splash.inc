/* Rocket-only low-riser diffraction. Ordinary CanDamage and radial falloff
 * remain the first path. This verifies an actual nearby tread and two clear
 * segments around its top; it never turns on damage-through-walls. */
static qboolean OVA_RocketStairExposure(gentity_t *target,const vec3_t origin,float radius) {
    trace_t face,top,path;vec3_t middle,above,below,edge,delta,nearest;
    float rise;int i;
    if(!target->client || radius<=0)return qfalse;
    VectorAdd(target->r.absmin,target->r.absmax,middle);VectorScale(middle,.5f,middle);
    if(middle[2]<=origin[2])return qfalse;
    trap_Trace(&face,origin,NULL,NULL,middle,ENTITYNUM_NONE,MASK_SOLID);
    if(face.startsolid || face.allsolid || face.fraction>=1 || face.entityNum!=ENTITYNUM_WORLD ||
       fabs(face.plane.normal[2])>.2f)return qfalse;
    VectorSubtract(face.endpos,origin,delta);if(VectorLengthSquared(delta)>16)return qfalse;
    /* Probe just behind the struck vertical face, at most one normal 18-unit
     * step up. A taller wall/ceiling has no reachable upward-facing tread. */
    VectorMA(face.endpos,-1,face.plane.normal,above);VectorCopy(above,below);
    above[2]+=18.25f;below[2]-=.25f;
    trap_Trace(&top,above,NULL,NULL,below,ENTITYNUM_NONE,MASK_SOLID);
    rise=top.endpos[2]-origin[2];
    if(top.startsolid || top.allsolid || top.fraction>=1 || top.entityNum!=ENTITYNUM_WORLD ||
       top.plane.normal[2]<.7f || rise<=0 || rise>18)return qfalse;
    VectorMA(top.endpos,1.5f,face.plane.normal,edge);edge[2]+=.5f;
    trap_Trace(&path,origin,NULL,NULL,edge,ENTITYNUM_NONE,MASK_SOLID);
    if(path.startsolid || path.allsolid || path.fraction<1)return qfalse;
    for(i=0;i<3;i++)nearest[i]=MAX(target->r.absmin[i],MIN(target->r.absmax[i],edge[i]));
    VectorSubtract(edge,origin,delta);VectorSubtract(nearest,edge,above);
    if(VectorLength(delta)+VectorLength(above)>=radius)return qfalse;
    trap_Trace(&path,edge,NULL,NULL,middle,ENTITYNUM_NONE,MASK_SOLID);
    return !path.startsolid && !path.allsolid &&
        (path.fraction==1 || path.entityNum==target->s.number);
}
