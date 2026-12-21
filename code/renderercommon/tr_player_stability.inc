/* Validated little-endian MD3 streams, before conversion to renderer buffers.
 * No changes to disk, frame numbers, tags, UVs, skins or collision. */
static int OVA_NearPose(const md3XyzNormal_t *a, const md3XyzNormal_t *b) {
    int k;
    for(k=0;k<3;k++) if(abs(LittleShort(a->xyz[k])-LittleShort(b->xyz[k]))>64) return 0;
    return 1;
}

static float OVA_NormalDot(short na, short nb) {
    static float wave[256];
    static int ready;
    unsigned a=(unsigned short)LittleShort(na), b=(unsigned short)LittleShort(nb);
    if(!ready) {
        int i;
        for(i=0;i<256;i++)wave[i]=sinf(i*(2*M_PI/256));
        ready=1;
    }
    return wave[(a+64)&255]*wave[(b+64)&255]+
        wave[a&255]*wave[b&255]*wave[((a>>8)-(b>>8)+64)&255];
}

/* Remove isolated shading flips, including at the last frame before a pose
 * cut. Require two nearby poses agreeing to within about 11 degrees. */
static int OVA_StableNormals(md3XyzNormal_t *v,int n,int frames) {
    int f,i,fixed=0;
    for(f=0;f<frames;++f) for(i=0;i<n;++i) {
        md3XyzNormal_t *p=v+f*n+i;
        const md3XyzNormal_t *a=f>0?p-n:NULL,*b=f+1<frames?p+n:NULL;
        if(a && !OVA_NearPose(p,a))a=NULL;
        if(b && !OVA_NearPose(p,b))b=NULL;
        if(!a && !b)continue;
        if(!b && f>1 && OVA_NearPose(p-n,p-2*n))b=p-2*n;
        if(!a && f+2<frames && OVA_NearPose(p+n,p+2*n))a=p+2*n;
        if(!a || !b || OVA_NormalDot(p->normal,a->normal)>.87f ||
           OVA_NormalDot(p->normal,b->normal)>.87f || OVA_NormalDot(a->normal,b->normal)<.98f)continue;
        p->normal=(f>0 && a==p-n)?a->normal:b->normal;
        ++fixed;
    }
    return fixed;
}

/* Generated curvature used an angle cutoff per pose. A moving edge could
 * jump between curved and straight. Identify generated midpoints from the
 * original endpoint indices and UVs and lock only discontinuous edges. */
static int OVA_StableEdges(md3Surface_t *s,md3XyzNormal_t *v,int base,int n,int frames) {
    const md3Triangle_t *tri=(const md3Triangle_t*)((byte*)s+LittleLong(s->ofsTriangles));
    const md3St_t *uv=(const md3St_t*)((byte*)s+LittleLong(s->ofsSt));
    typedef struct {int count, index[8];} neighbors_t;
    neighbors_t *adj;
    int i,j,k,f,fixes=0;
    if(base<=0 || n<=base)return 0;
    adj=ri.Malloc((n-base)*sizeof(*adj));
    memset(adj,0,(n-base)*sizeof(*adj));
    for(i=0;i<LittleLong(s->numTriangles);i++) for(j=0;j<3;j++) {
        int a=LittleLong(tri[i].indexes[j]), b=LittleLong(tri[i].indexes[(j+1)%3]);
        neighbors_t *list;
        if(a<b){int tmp=a;a=b;b=tmp;}
        if(a<base || b>=base)continue;
        list=adj+a-base;
        for(k=0;k<list->count && list->index[k]!=b;k++){}
        if(k==list->count && k<8) list->index[list->count++]=b;
    }
    for(i=base;i<n;i++) {
        neighbors_t *list=adj+i-base;
        int u,w,a=-1,b=-1,pairs=0,unstable=0;
        for(u=0;u<list->count;u++) for(w=0;w<u;w++) {
            int l=list->index[u],r=list->index[w];
            for(k=0;k<2;k++) if(fabs(LittleFloat(uv[l].st[k])+LittleFloat(uv[r].st[k])
                -2*LittleFloat(uv[i].st[k]))>0.00001f)break;
            if(k==2){a=l;b=r;pairs++;}
        }
        if(pairs!=1)continue;
        for(f=1;f<frames && !unstable;f++) {
            md3XyzNormal_t *p=v+f*n;
            int flatNow=1,flatPrev=1,jump=0;
            if(!OVA_NearPose(p+a,p+a-n) || !OVA_NearPose(p+b,p+b-n))continue;
            for(k=0;k<3;k++) {
                int now=2*LittleShort(p[i].xyz[k])-LittleShort(p[a].xyz[k])-LittleShort(p[b].xyz[k]);
                int prev=2*LittleShort(p[i-n].xyz[k])-LittleShort(p[a-n].xyz[k])-LittleShort(p[b-n].xyz[k]);
                if(abs(now)>1)flatNow=0;
                if(abs(prev)>1)flatPrev=0;
                if(abs(now-prev)>=12)jump=1;
            }
            unstable=jump && (flatNow || flatPrev);
        }
        if(!unstable)continue;
        for(f=0;f<frames;f++) {
            md3XyzNormal_t *p=v+f*n;
            for(k=0;k<3;k++)p[i].xyz[k]=LittleShort((LittleShort(p[a].xyz[k])+LittleShort(p[b].xyz[k]))/2);
        }
        fixes++;
    }
    ri.Free(adj);
    return fixes;
}

static void R_StabilizePlayer(const char *name,md3Header_t *model,const md3Header_t *stock) {
    const int frames=LittleLong(model->numFrames);
    md3Surface_t *s;
    const md3Surface_t *base=NULL;
    int i,edges=0,normals=0;
    if(frames<3 || (!R_IsOAPlayerMD3(name) && Q_stricmpn(name,"ova/ql/models/players/",sizeof("ova/ql/models/players/")-1)))return;
    if(stock && stock->numSurfaces==model->numSurfaces)
        base=(const md3Surface_t*)((const byte*)stock+LittleLong(stock->ofsSurfaces));
    s=(md3Surface_t*)((byte*)model+LittleLong(model->ofsSurfaces));
    for(i=0;i<LittleLong(model->numSurfaces);++i) {
        md3XyzNormal_t *v=(md3XyzNormal_t*)((byte*)s+LittleLong(s->ofsXyzNormals));
        int n=LittleLong(s->numVerts);
        if(base) {
            if(!Q_stricmp(s->name,base->name))
                edges+=OVA_StableEdges(s,v,LittleLong(base->numVerts),n,frames);
            base=(const md3Surface_t*)((const byte*)base+LittleLong(base->ofsEnd));
        }
        normals+=OVA_StableNormals(v,n,frames);
        s=(md3Surface_t*)((byte*)s+LittleLong(s->ofsEnd));
    }
    if(normals || edges)ri.Printf(PRINT_DEVELOPER,"OVA player %s: stabilized %d normals, %d HQ edges\n",name,normals,edges);
}
