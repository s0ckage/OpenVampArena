/* Actual admitted/clipped mark plus texture alpha and current lifecycle.
 * No traces or allocations. Source pixels/colors remain unchanged. */
#include "ova_rx09210_blood_alpha.inc"
#include "ova_blood_pool_alpha.inc"

/* Use the same decelerating wet front for drawing and edge admission. */
static int OVA_PoolDuration(void) {
    return cgs.gametype==GT_RACE ? 850 : 2400;
}
static float OVA_PoolSpread(int age) {
    float t=Com_Clamp(0,1,(float)age/OVA_PoolDuration());
    return .18f+.82f*t*(2.0f-t);
}
qboolean OVA_BloodSourceAlive(const markPoly_t *mark,unsigned int generation,float density) {
    float alpha;int age,remaining,lifetime,fade;
    if(!mark || !generation || mark->ovaGeneration!=generation || !mark->prevMark || !(mark->ovaFlags & OVA_MARK_BLOOD) ||
       mark->numVerts<3 || mark->numVerts>MAX_VERTS_ON_POLY || mark->ovaScope==OVA_SCOPE_TRANSIENT)return qfalse;
    age=cg.time-mark->time;if(age<0)return qfalse;
    alpha=mark->alpha;
    if(cgs.gametype==GT_RACE) {
        lifetime=cgs.gametype==GT_RACE?2000:MAX(1000,(int)OVA_GS(DECAL_MS));
        fade=cgs.gametype==GT_RACE?1000:MIN(2000,lifetime);
        remaining=lifetime-age;if(remaining<250)return qfalse;
        alpha*=MIN(fade,remaining)/(float)fade;
    }
    return density>=0 && density<=1 && density*alpha>=.50f;
}
static float OVA_BloodTextureDensity(const markPoly_t *mark,float u,float v) {
    int i;
    if(!(u>=0 && u<1 && v>=0 && v<1))return 0;
    /* Growing pools use the same UV transformation as CG_AddMarks. */
    if(mark->ovaFlags & OVA_MARK_POOL) {
        float fraction=OVA_PoolSpread(cg.time-mark->time);
        u=.5f+(u-.5f)/fraction;v=.5f+(v-.5f)/fraction;
        if(!(u>=0 && u<1 && v>=0 && v<1))return 0;
    }
    for(i=0;i<3;i++)if(mark->markShader && mark->markShader==ovaWetBloodMarks[i])
        return ovaRoundPoolAlphaMin[i][(int)(v*32)*32+(int)(u*32)]/255.0f;
    for(i=0;i<8;i++)if(mark->markShader && mark->markShader==ovaUserBloodMarks[i])
        return ovaBloodAlphaMin[i][(int)(v*32)*32+(int)(u*32)]/255.0f;
    return 0;
}
static qboolean OVA_BloodMarkUV(const markPoly_t *mark,const vec3_t point,float *s,float *t) {
    int j;vec3_t a,b,p,normal;float aa,ab,bb,ap,bp,denom,u,v;
    if(!mark || mark->numVerts<3 || mark->numVerts>MAX_VERTS_ON_POLY)return 0;
    VectorSubtract(point,mark->verts[0].xyz,p);
    for(j=1;j<mark->numVerts-1;j++) {
        VectorSubtract(mark->verts[j].xyz,mark->verts[0].xyz,a);
        VectorSubtract(mark->verts[j+1].xyz,mark->verts[0].xyz,b);
        CrossProduct(a,b,normal);
        if(VectorNormalize(normal)<.001f || fabs(DotProduct(normal,p))>.6f)continue;
        aa=DotProduct(a,a);ab=DotProduct(a,b);bb=DotProduct(b,b);
        ap=DotProduct(a,p);bp=DotProduct(b,p);denom=aa*bb-ab*ab;
        if(denom<=.000001f)continue;
        u=(bb*ap-ab*bp)/denom;v=(aa*bp-ab*ap)/denom;
        if(u<-.0001f || v<-.0001f || u+v>1.0001f)continue;
        *s=mark->verts[0].st[0]*(1-u-v)+mark->verts[j].st[0]*u+mark->verts[j+1].st[0]*v;
        *t=mark->verts[0].st[1]*(1-u-v)+mark->verts[j].st[1]*u+mark->verts[j+1].st[1]*v;
        return qtrue;
    }
    return qfalse;
}
static float OVA_BloodDensityAtPoint(const markPoly_t *mark,const vec3_t point) {
    float s,t;
    return OVA_BloodMarkUV(mark,point,&s,&t) ? OVA_BloodTextureDensity(mark,s,t) : 0;
}
qboolean OVA_FindDenseBloodSource(const markPoly_t *mark,unsigned int seed,vec3_t point,float *density) {
    vec3_t center,a,b,cross;float area=0,u,v;int i,j,k;
    if(!mark || !OVA_BloodSourceAlive(mark,mark->ovaGeneration,1))return qfalse;
    VectorClear(center);
    for(i=0;i<mark->numVerts;i++)VectorAdd(center,mark->verts[i].xyz,center);
    VectorScale(center,1.0f/mark->numVerts,center);
    for(i=1;i<mark->numVerts-1;i++) {
        VectorSubtract(mark->verts[i].xyz,mark->verts[0].xyz,a);
        VectorSubtract(mark->verts[i+1].xyz,mark->verts[0].xyz,b);
        CrossProduct(a,b,cross);area+=VectorLength(cross)*.5f;
    }
    if(area<4.0f)return qfalse;
    /* Finite candidate search inside convex clipped geometry, including its
     * centroid. Reject a weak fragment instead of using an unclipped origin. */
    for(i=0;i<33;i++) {
        /* Distinct seeds must choose distinct sources even when the centroid
         * is dense. Previously every wall rivulet/ceiling source picked that
         * first centroid and collapsed onto one line. Keep it as fallback. */
        if(i==32)VectorCopy(center,point);
        else {
            seed=seed*1664525u+1013904223u;j=(int)((seed>>16)%(unsigned int)mark->numVerts);k=(j+1)%mark->numVerts;
            u=.1f+.7f*((seed&255u)/255.0f);v=(1-u)*((seed>>8&255u)/255.0f);
            VectorScale(center,1-u-v,point);VectorMA(point,u,mark->verts[j].xyz,point);VectorMA(point,v,mark->verts[k].xyz,point);
        }
        *density=OVA_BloodDensityAtPoint(mark,point);
        if(OVA_BloodSourceAlive(mark,mark->ovaGeneration,*density))return qtrue;
    }
    return qfalse;
}
