/* Moving physical history is separate from transient slots. Settled shells
 * and round gibs leave physics and use cached visible BSP cluster buckets. */
#define OVA_PHYSICAL_TOTAL (OVA_PHYSICAL_WARMUP_CAPACITY+OVA_PHYSICAL_ROUND_CAPACITY)
#define OVA_CASING_VERTICES 52
#define OVA_CASING_INDICES 192
static localEntity_t ovaPhysical[OVA_PHYSICAL_TOTAL];
static localEntity_t ovaPhysicalLists[3];
static localEntity_t *ovaPhysicalFree[3];
static polyVert_t ovaCasingBaked[OVA_PHYSICAL_TOTAL][OVA_CASING_VERTICES];
typedef struct {
    int count,pattern;
    qhandle_t shader;
    vec3_t normal[OVA_CASING_VERTICES];
    vec3_t position[OVA_CASING_VERTICES];
    float uv[OVA_CASING_VERTICES][2];
} ovaCasingMesh_t;
static ovaCasingMesh_t ovaCasingMesh[2];
typedef struct {localEntity_t *head;int next,prev,viewCluster,visible;} ovaSleepingCluster_t;
static ovaSleepingCluster_t ovaSleepingClusters[OVA_CLUSTER_LIMIT+1];
static int ovaFirstSleepingCluster=-1;
static int ovaPhysicalCount[3],ovaPhysicalPeak[3],ovaSleepingCount,ovaSleepingGibs;
/* Fixed local Gore ceilings; cosmetic presentation tuning, not game rules.
 * Corpse poses remain independently bounded by MAX_CLIENTS. Casings/weapon FX
 * never enter these quotas or become eviction candidates. */
#define OVA_GORE_PRIMARY_CAPACITY 256
#define OVA_GORE_MINI_CAPACITY 512
#define OVA_GORE_STICKY_CAPACITY 32
static int ovaGoreStickyCount;
qboolean OVA_BeginGoreStick(localEntity_t *le) {
    if(le->ovaGoreSticky)return qtrue;
    if(ovaGoreStickyCount>=OVA_GORE_STICKY_CAPACITY)return qfalse;
    le->ovaGoreSticky=1;ovaGoreStickyCount++;return qtrue;
}
void OVA_EndGoreStick(localEntity_t *le) {
    if(!le->ovaGoreSticky)return;
    le->ovaGoreSticky=0;ovaGoreStickyCount--;
}
static unsigned int ovaPhysicalOverflow,ovaWarmPhysicalRecycles,ovaSleepingDraws;
/* Weapon events visit only registered gib fragments, in the same per-scope
 * spawn order as the physical history. Shells never enter this query list. */
static localEntity_t ovaGibLists[3];
static int ovaGibCount[3];
static unsigned int ovaGibRayQueries,ovaGibBlastQueries,ovaGibCandidateVisits;

static void OVA_RegisterPhysicalGib(localEntity_t *entity) {
    localEntity_t *head;
    if(entity->ovaGibPrev || !entity->ovaScope || entity->leType!=LE_FRAGMENT ||
       (!(entity->leFlags&LEF_OVA_GIB) || (entity->leFlags&LEF_OVA_RESIDUE)))return;
    head=&ovaGibLists[entity->ovaScope];
    entity->ovaGibNext=head->ovaGibNext;entity->ovaGibPrev=head;
    head->ovaGibNext->ovaGibPrev=entity;head->ovaGibNext=entity;
    ovaGibCount[entity->ovaScope]++;
}
static void OVA_UnregisterPhysicalGib(localEntity_t *entity) {
    if(!entity->ovaGibPrev)return;
    entity->ovaGibPrev->ovaGibNext=entity->ovaGibNext;
    entity->ovaGibNext->ovaGibPrev=entity->ovaGibPrev;
    entity->ovaGibPrev=entity->ovaGibNext=NULL;
    ovaGibCount[entity->ovaScope]--;
}

static void OVA_LoadCasingMesh(int model,const char *path) {
    static byte bytes[65536];
    fileHandle_t file;
    md3Header_t *header;
    md3Surface_t *surface;
    md3XyzNormal_t *xyz;
    md3St_t *uv;
    md3Shader_t *shader;
    int size,offset,vertices,triangles,i,indices[OVA_CASING_INDICES];
    int triOffset,xyzOffset,uvOffset,shaderOffset,end;
    char shaderName[MAX_QPATH];
    ovaCasingMesh_t *mesh=&ovaCasingMesh[model];
    memset(mesh,0,sizeof(*mesh));
    size=trap_FS_FOpenFile(path,&file,FS_READ);
    if(!file)return;
    if(size<(int)sizeof(md3Header_t) || size>(int)sizeof(bytes)){trap_FS_FCloseFile(file);return;}
    trap_FS_Read(bytes,size,file);trap_FS_FCloseFile(file);
    header=(md3Header_t*)bytes;
    if(LittleLong(header->ident)!=MD3_IDENT || LittleLong(header->version)!=MD3_VERSION || LittleLong(header->numSurfaces)!=1)return;
    offset=LittleLong(header->ofsSurfaces);
    if(offset<(int)sizeof(*header) || offset>size-(int)sizeof(md3Surface_t))return;
    surface=(md3Surface_t*)(bytes+offset);
    vertices=LittleLong(surface->numVerts);triangles=LittleLong(surface->numTriangles);
    end=LittleLong(surface->ofsEnd);
    triOffset=LittleLong(surface->ofsTriangles);xyzOffset=LittleLong(surface->ofsXyzNormals);
    uvOffset=LittleLong(surface->ofsSt);shaderOffset=LittleLong(surface->ofsShaders);
    if(vertices<3 || vertices>OVA_CASING_VERTICES || triangles<1 || triangles>OVA_CASING_INDICES/3 ||
        LittleLong(surface->numFrames)<1 || LittleLong(surface->numShaders)<1 || end<(int)sizeof(*surface) || end>size-offset)return;
    if(triOffset<(int)sizeof(*surface) || triOffset>end-triangles*12 ||
        xyzOffset<(int)sizeof(*surface) || xyzOffset>end-vertices*(int)sizeof(md3XyzNormal_t) ||
        uvOffset<(int)sizeof(*surface) || uvOffset>end-vertices*(int)sizeof(md3St_t) ||
        shaderOffset<(int)sizeof(*surface) || shaderOffset>end-(int)sizeof(md3Shader_t))return;
    for(i=0;i<triangles*3;i++) {
        indices[i]=LittleLong(((int*)((byte*)surface+triOffset))[i]);
        if(indices[i]<0 || indices[i]>=vertices)return;
    }
    mesh->pattern=trap_OVA_RegisterIndexPattern(vertices,triangles*3,indices);
    if(!mesh->pattern)return;
    xyz=(md3XyzNormal_t*)((byte*)surface+xyzOffset);uv=(md3St_t*)((byte*)surface+uvOffset);
    for(i=0;i<vertices;i++) {
        mesh->position[i][0]=LittleShort(xyz[i].xyz[0])*MD3_XYZ_SCALE;
        mesh->position[i][1]=LittleShort(xyz[i].xyz[1])*MD3_XYZ_SCALE;
        mesh->position[i][2]=LittleShort(xyz[i].xyz[2])*MD3_XYZ_SCALE;
        {
            int packed=LittleShort(xyz[i].normal)&65535;
            float lat=(float)(packed>>8)*(2.0f*M_PI/255.0f);
            float lng=(float)(packed&255)*(2.0f*M_PI/255.0f);
            VectorSet(mesh->normal[i],cos(lat)*sin(lng),sin(lat)*sin(lng),cos(lng));
        }
        mesh->uv[i][0]=LittleFloat(uv[i].st[0]);mesh->uv[i][1]=LittleFloat(uv[i].st[1]);
    }
    shader=(md3Shader_t*)((byte*)surface+shaderOffset);
    memcpy(shaderName,shader->name,sizeof(shaderName)-1);shaderName[sizeof(shaderName)-1]=0;
    Q_strcat(shaderName,sizeof(shaderName),"/settled");
    mesh->shader=trap_R_RegisterShader(shaderName);mesh->count=vertices;
}
static void OVA_InitPhysical(void) {
    int scope,i,start=0,capacity;
    memset(ovaPhysical,0,sizeof(ovaPhysical));
    memset(ovaPhysicalCount,0,sizeof(ovaPhysicalCount));memset(ovaPhysicalPeak,0,sizeof(ovaPhysicalPeak));
    memset(ovaGibLists,0,sizeof(ovaGibLists));memset(ovaGibCount,0,sizeof(ovaGibCount));
    ovaGibRayQueries=ovaGibBlastQueries=ovaGibCandidateVisits=0;
    memset(ovaSleepingClusters,0,sizeof(ovaSleepingClusters));ovaFirstSleepingCluster=-1;
    ovaSleepingCount=ovaSleepingGibs=0;ovaPhysicalOverflow=ovaWarmPhysicalRecycles=ovaSleepingDraws=0;
    for(scope=1;scope<=2;scope++) {
        capacity=scope==1?OVA_PHYSICAL_WARMUP_CAPACITY:OVA_PHYSICAL_ROUND_CAPACITY;
        ovaPhysicalLists[scope].ovaPhysicalNext=ovaPhysicalLists[scope].ovaPhysicalPrev=&ovaPhysicalLists[scope];
        ovaGibLists[scope].ovaGibNext=ovaGibLists[scope].ovaGibPrev=&ovaGibLists[scope];
        ovaPhysicalFree[scope]=&ovaPhysical[start];
        for(i=start;i<start+capacity;i++)ovaPhysical[i].next=i+1<start+capacity?&ovaPhysical[i+1]:NULL;
        start+=capacity;
    }
    ovaGoreStickyCount=0;
    OVA_InitCorpses();
    OVA_ResetGoreContacts();
    OVA_ResetGauntletGore();
    OVA_LoadCasingMesh(0,"models/openvamparena/shells/machinegun.md3");
    OVA_LoadCasingMesh(1,"models/openvamparena/shells/shotgun.md3");
    memset(&ovaVisualLifecycle,0,sizeof(ovaVisualLifecycle));
}
static void OVA_UnlinkSleeping(localEntity_t *entity) {
    ovaSleepingCluster_t *bucket=&ovaSleepingClusters[entity->ovaSleepCluster];
    if(entity->ovaSleepPrev)entity->ovaSleepPrev->ovaSleepNext=entity->ovaSleepNext;
    else bucket->head=entity->ovaSleepNext;
    if(entity->ovaSleepNext)entity->ovaSleepNext->ovaSleepPrev=entity->ovaSleepPrev;
    if(!bucket->head) {
        if(bucket->prev>=0)ovaSleepingClusters[bucket->prev].next=bucket->next;
        else ovaFirstSleepingCluster=bucket->next;
        if(bucket->next>=0)ovaSleepingClusters[bucket->next].prev=bucket->prev;
    }
    entity->ovaSleepPrev=entity->ovaSleepNext=NULL;
    entity->ovaSleeping=qfalse;ovaSleepingCount--;
    if(entity->leFlags&LEF_OVA_GIB)ovaSleepingGibs--;
}
static void OVA_WakePhysical(localEntity_t *entity) {
    if(!entity->ovaSleeping)return;
    OVA_UnlinkSleeping(entity);
    entity->next=cg_activeLocalEntities.next;entity->prev=&cg_activeLocalEntities;
    cg_activeLocalEntities.next->prev=entity;cg_activeLocalEntities.next=entity;
}
static void OVA_FreePhysical(localEntity_t *entity) {
    int scope=entity->ovaScope;
    OVA_EndGoreStick(entity);
    OVA_FreeCorpseSlot(entity);
    OVA_UnregisterPhysicalGib(entity);
    if(entity->ovaSleeping)OVA_UnlinkSleeping(entity);
    else {
        entity->prev->next=entity->next;entity->next->prev=entity->prev;
    }
    entity->ovaPhysicalPrev->ovaPhysicalNext=entity->ovaPhysicalNext;
    entity->ovaPhysicalNext->ovaPhysicalPrev=entity->ovaPhysicalPrev;
    entity->id=0;entity->prev=NULL;entity->ovaPhysicalPrev=NULL;
    entity->next=ovaPhysicalFree[scope];ovaPhysicalFree[scope]=entity;ovaPhysicalCount[scope]--;
}
void OVA_ClearPhysicalScope(int scope) {
    localEntity_t *head=&ovaPhysicalLists[scope];
    while(head->ovaPhysicalPrev!=head)OVA_FreePhysical(head->ovaPhysicalPrev);
    if(scope==OVA_SCOPE_ROUND)OVA_ResetCeilingBleed();
}
localEntity_t *OVA_AllocPhysical(void) {
    int scope=OVA_VisualSpawnScope(&ovaVisualLifecycle,0);
    localEntity_t *entity,*head=&ovaPhysicalLists[scope];
    if(!ovaPhysicalFree[scope]) {
        if(scope==OVA_SCOPE_ROUND) {
            ovaPhysicalOverflow++;
            if(!(ovaPhysicalOverflow&(ovaPhysicalOverflow-1)))CG_Printf("OVA ROUND PHYSICAL SAFETY LIMIT: %u rejected; existing history preserved\n",ovaPhysicalOverflow);
            return NULL;
        }
        ovaWarmPhysicalRecycles++;OVA_FreePhysical(head->ovaPhysicalPrev);
    }
    entity=ovaPhysicalFree[scope];ovaPhysicalFree[scope]=entity->next;
    memset(entity,0,sizeof(*entity));entity->ovaScope=scope;
    entity->ovaPhysicalSlot=(int)(entity-ovaPhysical);
    entity->ovaPhysicalNext=head->ovaPhysicalNext;entity->ovaPhysicalPrev=head;
    head->ovaPhysicalNext->ovaPhysicalPrev=entity;head->ovaPhysicalNext=entity;
    entity->next=cg_activeLocalEntities.next;entity->prev=&cg_activeLocalEntities;
    cg_activeLocalEntities.next->prev=entity;cg_activeLocalEntities.next=entity;
    /* Physical IDs occupy a separate stable range, never alias transient IDs. */
    entity->id=0x40000000+entity->ovaPhysicalSlot;
    ovaPhysicalCount[scope]++;ovaPhysicalPeak[scope]=MAX(ovaPhysicalPeak[scope],ovaPhysicalCount[scope]);
    return entity;
}
static localEntity_t *OVA_AllocGorePart(qboolean mini,qboolean recycle) {
    localEntity_t *le,*head,*oldest=NULL,*oldestTarget=NULL;
    int scope,count=0,limit=mini?OVA_GORE_MINI_CAPACITY:OVA_GORE_PRIMARY_CAPACITY;
    int target=OVA_VisualSpawnScope(&ovaVisualLifecycle,0);
    limit=MIN(limit,(int)OVA_GS(MAX_GIBS)*(mini?2:1));
    if(cg_gibQuantity.integer<2)limit/=cg_gibQuantity.integer==1?2:4;
    /* A split is already bounded by its fragment budget and this pool quota. */
    if(limit<=0)return NULL;
    /* Spawn-event-only registered-Gore traversal, bounded by the quotas. No
     * casing/particle/mark history or per-frame counter reconstruction. */
    for(scope=1;scope<=2;scope++) {
        head=&ovaGibLists[scope];
        for(le=head->ovaGibPrev;le!=head;le=le->ovaGibPrev) {
            if((le->leFlags&LEF_OVA_CORPSE) || (le->ovaGibSecondary!=0)!=mini)continue;
            count++;
            if(le->ovaScope==OVA_SCOPE_WARMUP && (!oldest || le->startTime<oldest->startTime))oldest=le;
            if(le->ovaScope==target && (!oldestTarget || le->startTime<oldestTarget->startTime))oldestTarget=le;
        }
    }
    if(!ovaPhysicalFree[target]) {
        if(!recycle || target==OVA_SCOPE_ROUND || !oldestTarget)return NULL; /* Preserve round history and casings. */
        OVA_FreePhysical(oldestTarget);
    } else if(count>=limit) {
        if(!recycle || !oldest)return NULL; /* No active-round eviction at the generation cap. */
        OVA_FreePhysical(oldest); /* Only obsolete warmup history is eligible. */
    }
    return OVA_AllocPhysical();
}
localEntity_t *OVA_AllocGorePhysical(qboolean mini) {
    return OVA_AllocGorePart(mini,qtrue);
}
static localEntity_t *OVA_AllocPhysicalNoRecycle(void) {
    int scope=OVA_VisualSpawnScope(&ovaVisualLifecycle,0);
    return ovaPhysicalFree[scope]?OVA_AllocPhysical():NULL;
}
void OVA_SetPhysicalLifetime(localEntity_t *entity) {
    entity->endTime=entity->ovaScope==OVA_SCOPE_ROUND?0x7fffffff:cg.time+OVA_WARMUP_HISTORY_MS;
    if(entity->ovaScope!=OVA_SCOPE_ROUND && (entity->leFlags&LEF_OVA_CORPSE))
        entity->endTime=cg.time+(int)OVA_GS(DURATION);
    /* Keep corpses and shell casings on their own timers. */
    if(entity->ovaScope==OVA_SCOPE_WARMUP) {
        if(entity->leFlags&LEF_OVA_CORPSE) {
            if(cgs.gametype==GT_ELIMINATION)entity->endTime=cg.time+OVA_ARENA_WARMUP_CORPSE_MS;
            if(cgs.gametype==GT_RACE)entity->endTime=cg.time+2000;
        } else if(entity->leFlags&LEF_OVA_GIB)entity->endTime=cg.time+OVA_ARENA_WARMUP_EFFECT_MS;
        else if(cgs.gametype==GT_RACE)entity->endTime=cg.time+2000;
    }
}
/* Render-only warmup retirement. Never move the collision hull. */
static float OVA_WarmupSinkOffset(localEntity_t *le) {
    int remaining=le->endTime-cg.time;
    float depth;
    if(le->ovaScope!=OVA_SCOPE_WARMUP || cgs.gametype==GT_RACE ||
       le->pos.trType!=TR_STATIONARY || remaining>=1000 ||
       !(le->leFlags&(LEF_OVA_GIB|LEF_OVA_CORPSE)))return 0;
    if(le->leFlags&LEF_OVA_CORPSE) {
        if(!OVA_CorpseGrounded(le))return 0;
        depth=48.0f;
    }else {
        if(!le->ovaContactValid || le->ovaContactNormal[2]<0.7f)return 0;
        depth=MAX(16.0f,le->ovaGibRadius*2.0f+2.0f);
    }
    return depth*(1.0f-MAX(0,remaining)/1000.0f);
}
static float OVA_GibFloorDrop(localEntity_t *le) {
    vec3_t p[4],verts[48],projection={0,0,-16.25f};
    markFragment_t fragments[12];
    int i,j,n;
    float nearest=32.0f;
    if(le->pos.trType!=TR_STATIONARY || !(le->leFlags&LEF_OVA_GIB) ||
       (le->leFlags&LEF_OVA_CORPSE) || le->ovaSupportEntity || le->ovaContactNormal[2]<.99f)return 0;
    if(le->ovaFloorCached && VectorCompare(le->ovaFloorAt,le->refEntity.origin))return le->ovaFloorDrop;
    le->ovaFloorCached=qtrue;VectorCopy(le->refEntity.origin,le->ovaFloorAt);le->ovaFloorDrop=0;
    if(OVA_VisibleFloorReach(le->ovaContactOrigin,le->ovaContactNormal)<=4)return 0;
    for(i=0;i<4;i++){
        VectorCopy(le->ovaContactOrigin,p[i]);
        p[i][0]+=(i==1 || i==2)?2.0f:-2.0f;p[i][1]+=i>=2?-2.0f:2.0f;
    }
    n=trap_CM_MarkFragments(4,(void *)p,projection,48,verts[0],12,fragments);
    for(i=0;i<n && i<12;i++){
        markFragment_t *f=&fragments[i];float lo=32,hi=-32;
        if(f->numPoints<3 || f->numPoints>48 || f->firstPoint<0 || f->firstPoint>48-f->numPoints)continue;
        for(j=0;j<f->numPoints;j++){
            float d=le->ovaContactOrigin[2]-verts[f->firstPoint+j][2];
            lo=MIN(lo,d);hi=MAX(hi,d);
        }
        if(lo>=-.25f && hi<=16.25f && hi-lo<=.25f)nearest=MIN(nearest,(lo+hi)*.5f);
    }
    if(nearest<32)le->ovaFloorDrop=MAX(0,nearest);
    return le->ovaFloorDrop;
}
static void OVA_DrawSupportedFragment(localEntity_t *le) {
    float drop=OVA_GibFloorDrop(le);
    if(le->ovaGoreState==GIB_STUCK_WALL || le->ovaGoreState==GIB_STUCK_CEILING) {
        /* Move only the visible mesh. The conservative swept hull stays
         * clear of the wall while sliding and immediately after release. */
        refEntity_t rendered=le->refEntity;
        VectorMA(rendered.origin,le->ovaGoreSeatOffset,le->ovaGoreSupport,rendered.origin);
        VectorCopy(rendered.origin,rendered.oldorigin);
        trap_R_AddRefEntityToScene(&rendered);
    }else if(drop>0){
        refEntity_t rendered=le->refEntity;
        rendered.origin[2]-=drop;rendered.oldorigin[2]-=drop;
        trap_R_AddRefEntityToScene(&rendered);
    }else trap_R_AddRefEntityToScene(&le->refEntity);
}
static qboolean OVA_DrawWarmupSinking(localEntity_t *le) {
    refEntity_t rendered;float offset=OVA_WarmupSinkOffset(le);
    if(offset<=0)return qfalse;
    if(le->leFlags&LEF_OVA_CORPSE)OVA_DrawCorpse(le);
    else {
        offset+=OVA_GibFloorDrop(le);
        rendered=le->refEntity;rendered.origin[2]-=offset;rendered.oldorigin[2]-=offset;
        trap_R_AddRefEntityToScene(&rendered);
    }
    return qtrue;
}
static void OVA_LinkSleeping(localEntity_t *entity,int cluster) {
    ovaSleepingCluster_t *bucket;
    entity->prev->next=entity->next;entity->next->prev=entity->prev;
    entity->prev=entity->next=NULL;entity->ovaSleeping=qtrue;
    if(cluster<0 || cluster>OVA_CLUSTER_LIMIT)cluster=0;
    bucket=&ovaSleepingClusters[cluster];
    if(!bucket->head) {
        bucket->prev=-1;bucket->next=ovaFirstSleepingCluster;
        if(ovaFirstSleepingCluster>=0)ovaSleepingClusters[ovaFirstSleepingCluster].prev=cluster;
        ovaFirstSleepingCluster=cluster;bucket->viewCluster=-999999;
    }
    entity->ovaSleepCluster=cluster;entity->ovaSleepPrev=NULL;entity->ovaSleepNext=bucket->head;
    if(bucket->head)bucket->head->ovaSleepPrev=entity;bucket->head=entity;ovaSleepingCount++;
    if(entity->leFlags&LEF_OVA_GIB)ovaSleepingGibs++;
}
static qboolean OVA_GoreRestModel(qhandle_t model) {
    int i;
    if(!model)return qfalse;
    if(model==cgs.media.gibSkull || model==cgs.media.gibAbdomen || model==cgs.media.gibArm ||
       model==cgs.media.gibFist || model==cgs.media.gibIntestine || model==cgs.media.gibLeg ||
       model==cgs.media.gibBrain || model==cgs.media.gibFoot || model==cgs.media.ovaGoreSkull)return qtrue;
    for(i=0;i<6;i++)if(model==cgs.media.ovaGoreMini[i])return qtrue;
    for(i=0;i<15;i++)if(model==cgs.media.ovaGoreContact[i][0] || model==cgs.media.ovaGoreContact[i][1])return qtrue;
    return qfalse;
}
static qboolean OVA_SleepGib(localEntity_t *entity) {
    vec3_t mins,maxs,worldMins,worldMaxs,corner;
    int i,j;
    if(entity->ovaScope!=OVA_SCOPE_ROUND || entity->leType!=LE_FRAGMENT ||
       !(entity->leFlags&LEF_OVA_GIB) || entity->pos.trType!=TR_STATIONARY)return qfalse;
    if(entity->ovaSupportEntity)return qfalse;
    if(entity->ovaSleeping)return qtrue;
    if(entity->leFlags&LEF_OVA_CORPSE) { OVA_LinkSleeping(entity,0);return qtrue; }
    /* R_ModelBounds reports frame-zero bounds. Other fixed frames cannot be
     * classified from those bounds, so keep their rendering conservative. */
    if((entity->refEntity.frame || entity->refEntity.oldframe) &&
       !(entity->refEntity.frame==31 && entity->refEntity.oldframe==31 &&
         OVA_GoreRestModel(entity->refEntity.hModel))) {
        OVA_LinkSleeping(entity,0);return qtrue;
    }
    /* The verified generated Gore models declare the same complete animation
     * envelope in every frame; frame31 can use this cached BSP classification.
     * Actual model bounds/axis include rotation and scaled secondary pieces.
     * A one-unit margin makes classification conservative at BSP boundaries. */
    trap_R_ModelBounds(entity->refEntity.hModel,mins,maxs);
    ClearBounds(worldMins,worldMaxs);
    for(i=0;i<8;i++) {
        VectorCopy(entity->refEntity.origin,corner);
        for(j=0;j<3;j++)VectorMA(corner,(i&(1<<j))?maxs[j]:mins[j],entity->refEntity.axis[j],corner);
        AddPointToBounds(corner,worldMins,worldMaxs);
    }
    for(j=0;j<3;j++){worldMins[j]-=1.0f;worldMaxs[j]+=1.0f;}
    OVA_LinkSleeping(entity,trap_OVA_BoxSingleCluster(worldMins,worldMaxs)+1);
    return qtrue;
}
static qboolean OVA_SleepCasing(localEntity_t *entity) {
    int i,j,model=entity->refEntity.hModel==cgs.media.shotgunBrassModel;
    ovaCasingMesh_t *mesh=&ovaCasingMesh[model];
    polyVert_t *vertex=ovaCasingBaked[entity->ovaPhysicalSlot];
    vec3_t ambient,directed,lightDirection,normal;
    float illumination;
    if(!entity->ovaScope || !(entity->leFlags&LEF_OVA_BRASS) || !mesh->count)return qfalse;
    if(entity->ovaSleeping)return qtrue;
    if(!trap_R_LightForPoint(entity->refEntity.origin,ambient,directed,lightDirection)) {
        VectorSet(ambient,160,160,160);VectorClear(directed);VectorClear(lightDirection);
    }
    for(i=0;i<mesh->count;i++) {
        VectorCopy(entity->refEntity.origin,vertex[i].xyz);
        for(j=0;j<3;j++)VectorMA(vertex[i].xyz,mesh->position[i][j],entity->refEntity.axis[j],vertex[i].xyz);
        vertex[i].st[0]=mesh->uv[i][0];vertex[i].st[1]=mesh->uv[i][1];
        VectorClear(normal);
        for(j=0;j<3;j++)VectorMA(normal,mesh->normal[i][j],entity->refEntity.axis[j],normal);
        illumination=MAX(0.0f,DotProduct(normal,lightDirection));
        for(j=0;j<3;j++)vertex[i].modulate[j]=(byte)MIN(255.0f,MAX(0.0f,ambient[j]+illumination*directed[j]));
        vertex[i].modulate[3]=255;
    }
    entity->ovaCasingModel=model;
    OVA_LinkSleeping(entity,trap_OVA_PointCluster(entity->refEntity.origin)+1);
    return qtrue;
}
/* Inspect only bounded Gore registries at10Hz, including offscreen sleeping
 * parts. Mixed casing/corpse lifetimes cannot use the old history FIFO. */
static int ovaGoreExpiryTime;
static void OVA_ExpireGore(void) {
    localEntity_t *le,*next,*head;
    if(cg.time>=ovaGoreExpiryTime && cg.time-ovaGoreExpiryTime<100)return;
    ovaGoreExpiryTime=cg.time;
    head=&ovaGibLists[OVA_SCOPE_WARMUP];
    for(le=head->ovaGibNext;le!=head;le=next) {
        next=le->ovaGibNext;
        if(cg.time>=le->endTime)OVA_FreePhysical(le);
    }
}
static void OVA_DrawSleepingPhysical(void) {
    int index,viewCluster=trap_OVA_PointCluster(cg.refdef.vieworg);
    localEntity_t *entity,*head;
    ovaSleepingCluster_t *bucket;
    ovaCasingMesh_t *mesh;
    OVA_ExpireGore();
    /* The warmup FIFO is ordered at spawn: remove only expired tails. */
    head=&ovaPhysicalLists[OVA_SCOPE_WARMUP];
    while(head->ovaPhysicalPrev!=head && cg.time>=head->ovaPhysicalPrev->endTime)
        OVA_FreePhysical(head->ovaPhysicalPrev);
    for(index=ovaFirstSleepingCluster;index>=0;index=bucket->next) {
        bucket=&ovaSleepingClusters[index];
        if(bucket->viewCluster!=viewCluster) {
            bucket->viewCluster=viewCluster;
            bucket->visible=index==0 || trap_OVA_ClusterVisible(viewCluster,index-1);
        }
        if(!bucket->visible)continue;
        for(entity=bucket->head;entity;entity=entity->ovaSleepNext) {
            if(entity->leFlags&LEF_OVA_CORPSE)OVA_DrawCorpse(entity);
            else if(entity->leFlags&LEF_OVA_GIB) {
                OVA_ApplyGibStyle(entity);
                if(!OVA_DrawWarmupSinking(entity))OVA_DrawSupportedFragment(entity);
            }
            else {
                mesh=&ovaCasingMesh[entity->ovaCasingModel];
                trap_OVA_AddIndexedPoly(mesh->shader,mesh->pattern,ovaCasingBaked[entity->ovaPhysicalSlot]);
            }
            ovaSleepingDraws++;
        }
    }
}
void OVA_PrintPhysicalStats(void) {
    int scope,restFrames=0,restSleeping=0;
    localEntity_t *entity,*head;
    /* Explicit diagnostic command only: no new traversal in frame simulation. */
    for(scope=1;scope<=2;scope++) {
        head=&ovaGibLists[scope];
        for(entity=head->ovaGibNext;entity!=head;entity=entity->ovaGibNext) {
            if(entity->refEntity.frame==31 && entity->refEntity.oldframe==31 &&
               OVA_GoreRestModel(entity->refEntity.hModel)) {
                restFrames++;if(entity->ovaSleeping)restSleeping++;
            }
            /* Explicit existing diagnostic command + existing debug switch
             * only. No new per-frame traversal/repair/clamp hides a scale bug.
             * Birth time distinguishes recycled pool IDs; keep model/pose and
             * actual axis lengths together for a genuine growth reproduction. */
            if(OVA_GS(DEBUG))CG_Printf("OVA GORE PART time=%i id=%i birth=%i end=%i model=%i state=%i scope=%i frame=%i/%i scale=%.6f/%.6f/%.6f origin=%.3f/%.3f/%.3f\n",
                cg.time,entity->id,entity->startTime,entity->endTime,entity->refEntity.hModel,
                entity->ovaGoreState,entity->ovaScope,entity->refEntity.oldframe,entity->refEntity.frame,
                VectorLength(entity->refEntity.axis[0]),VectorLength(entity->refEntity.axis[1]),VectorLength(entity->refEntity.axis[2]),
                entity->refEntity.origin[0],entity->refEntity.origin[1],entity->refEntity.origin[2]);
        }
    }
    CG_Printf("OVA PHYSICAL STATS warm=%i round=%i sleeping=%i peak=%i/%i overflow=%u warmRecycled=%u settledSubmissions=%u poolBytes=%u bakeBytes=%u\n",
        ovaPhysicalCount[1],ovaPhysicalCount[2],ovaSleepingCount,ovaPhysicalPeak[1],ovaPhysicalPeak[2],
        ovaPhysicalOverflow,ovaWarmPhysicalRecycles,ovaSleepingDraws,(unsigned)sizeof(ovaPhysical),(unsigned)sizeof(ovaCasingBaked));
    CG_Printf("OVA SLEEPING GIB STATS gibs=%i shells=%i\n",ovaSleepingGibs,ovaSleepingCount-ovaSleepingGibs);
    CG_Printf("OVA GORE FLOOR POSE rest=%i sleeping=%i\n",restFrames,restSleeping);
    CG_Printf("OVA GIB QUERY STATS warm=%i round=%i rayQueries=%u blastQueries=%u candidateVisits=%u linkBytes=%u\n",
        ovaGibCount[1],ovaGibCount[2],ovaGibRayQueries,ovaGibBlastQueries,ovaGibCandidateVisits,
        (unsigned)(OVA_PHYSICAL_TOTAL*2*sizeof(localEntity_t*)));
}
/* Explicit local developer workload; never runs from a normal render/HUD path. */
void OVA_DebugVisualSpawn(void) {
    int i,count;
    char value[32];
    vec3_t end,point;
    trace_t trace;
    localEntity_t *entity;
    trap_Cvar_VariableStringBuffer("sv_cheats",value,sizeof(value));
    if(!atoi(value)){CG_Printf("ova_visualstress requires a local devmap\n");return;}
    if(!Q_stricmp(CG_Argv(1),"gibsplit")) {
        OVA_DebugGibSplit(!Q_stricmp(CG_Argv(2),"small"));
        return;
    }
    count=atoi(CG_Argv(1));count=MAX(1,MIN(count,OVA_PHYSICAL_ROUND_CAPACITY));
    VectorMA(cg.refdef.vieworg,512,cg.refdef.viewaxis[0],end);
    CG_Trace(&trace,cg.refdef.vieworg,NULL,NULL,end,-1,CONTENTS_SOLID);
    for(i=0;i<count;i++) {
        if(trace.fraction<1)CG_ImpactMark(cgs.media.bulletMarkShader,trace.endpos,trace.plane.normal,
            i%360,1,1,1,1,qtrue,6,qfalse);
        entity=OVA_AllocPhysical();if(!entity)break;
        entity->leType=LE_FRAGMENT;entity->leFlags=LEF_TUMBLE|LEF_OVA_BRASS;
        entity->startTime=cg.time;OVA_SetPhysicalLifetime(entity);
        entity->refEntity.reType=RT_MODEL;
        entity->refEntity.hModel=(i&1)?cgs.media.shotgunBrassModel:cgs.media.machinegunBrassModel;
        AxisCopy(axisDefault,entity->refEntity.axis);
        VectorCopy(cg.refdef.vieworg,point);point[0]+=16+(i%32)*2;point[1]+=((i/32)%32-16)*2;
        VectorCopy(point,entity->refEntity.origin);VectorCopy(point,entity->pos.trBase);
        entity->pos.trType=TR_GRAVITY;entity->pos.trTime=cg.time;
        VectorSet(entity->pos.trDelta,10,0,30);
        entity->bounceFactor=(i&1)?0.3f:0.4f;
        entity->angles.trType=TR_LINEAR;entity->angles.trTime=cg.time;
        VectorSet(entity->angles.trDelta,180,180,0);
    }
    OVA_PrintVisualStats();
}
