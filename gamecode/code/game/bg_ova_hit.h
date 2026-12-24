/* SPDX-License-Identifier: GPL-2.0-or-later
 * OVA weapon traces. Intersect the horizontal disk interval with the
 * vertical slab, then test the head separately. Coordinates are relative
 * to the existing (possibly rewound) player origin. No entity mutations.
 */
static void OVA_PlayerShot(trace_t *hit, const vec3_t start, const vec3_t end,
                           const vec3_t origin, const vec3_t lo, const vec3_t hi) {
    vec3_t p,v,nearest;
    float radius=hi[0], head=radius*0.7f, in=0, out=1, a,b,h,t,d2;
    int surface=0,i;
    memset(hit,0,sizeof(*hit));
    hit->fraction=1;
    VectorCopy(end,hit->endpos);
    VectorSubtract(start,origin,p);
    VectorSubtract(end,start,v);
    /* Match the existing entity broad phase on client and server. */
    for(i=0;i<3;i++)
        if ((p[i]<lo[i]-2 && end[i]-origin[i]<lo[i]-2) ||
            (p[i]>hi[i]+2 && end[i]-origin[i]>hi[i]+2)) return;
    if(v[2]!=0) {
        a=(lo[2]-p[2])/v[2]; b=(hi[2]-p[2])/v[2];
        if(a>b){t=a;a=b;b=t;}
        if(a>in){in=a;surface=1;}
        if(b<out)out=b;
    } else if(p[2]<lo[2] || p[2]>hi[2]) out=-1;
    a=v[0]*v[0]+v[1]*v[1];
    if(a>0) {
        t=-(v[0]*p[0]+v[1]*p[1])/a;
        b=p[0]+v[0]*t; h=p[1]+v[1]*t;
        d2=radius*radius-b*b-h*h;
        if(d2>0) {
            h=sqrt(d2/a);
            if(t-h>in){in=t-h;surface=0;}
            if(t+h<out)out=t+h;
        } else out=-1;
    } else if(p[0]*p[0]+p[1]*p[1]>=radius*radius) out=-1;
    if(in<=out && in<1) {
        hit->fraction=in;
        hit->startsolid=in==0;
        hit->allsolid=in==0 && out==1;
    }
    p[2]-=hi[2];
    a=DotProduct(v,v);
    t=a>0 ? -DotProduct(v,p)/a : 0;
    VectorMA(p,t,v,nearest);
    d2=head*head-DotProduct(nearest,nearest);
    if(d2>0) {
        h=a>0 ? sqrt(d2/a) : 1;
        if(t+h>=0 && t-h<hit->fraction) {
            hit->fraction=t>h ? t-h : 0;
            surface=2;
            if(hit->fraction==0)hit->startsolid=qtrue;
            if(hit->startsolid && t+h>=1)hit->allsolid=qtrue;
        }
    }
    if(hit->fraction>=1)return;
    hit->contents=CONTENTS_BODY;
    VectorMA(start,hit->fraction,v,hit->endpos);
    VectorSubtract(hit->endpos,origin,hit->plane.normal);
    if(surface==1) VectorSet(hit->plane.normal,0,0,v[2]>0?-1:1);
    else {
        hit->plane.normal[2]=surface==2 ? hit->plane.normal[2]-hi[2] : 0;
        VectorNormalize(hit->plane.normal);
    }
    hit->plane.dist=DotProduct(hit->plane.normal,hit->endpos);
}

/* Quake Zero uses the smaller horizontal/vertical projectile half-extent
 * for the swept radius. Point shots take the unmodified player bounds. */
static void OVA_WeaponHull(trace_t *hit, const vec3_t start, const vec3_t end,
                           const vec3_t origin, const vec3_t lo, const vec3_t hi,
                           const vec3_t mins, const vec3_t maxs) {
    vec3_t lower, upper, center;
    float radius, height;
    int i;
    if (!mins || !maxs || (mins[0]==0 && mins[1]==0 && mins[2]==0 && maxs[0]==0 && maxs[1]==0 && maxs[2]==0)) {
        OVA_PlayerShot(hit,start,end,origin,lo,hi);
        return;
    }
    radius=(maxs[0]-mins[0])*.5f;
    height=(maxs[2]-mins[2])*.5f;
    if (height<radius) radius=height;
    for(i=0;i<3;i++) {
        center[i]=origin[i]-.5f*(mins[i]+maxs[i]);
        lower[i]=lo[i]-(i==2?0:radius);
        upper[i]=hi[i]+(i==2?0:radius);
    }
    OVA_PlayerShot(hit,start,end,center,lower,upper);
}
