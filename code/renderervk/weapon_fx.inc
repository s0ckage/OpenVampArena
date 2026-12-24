// SPDX-License-Identifier: GPL-2.0-or-later
// One bounded record per visible effect. The ordinary sprite/beam renderer
// remains the fallback for auxiliary views, disabled effects and overflow.
typedef struct {
    vec4_t startRadius, endType, tint, lensDepth, clock, right, forward, up;
} weaponPush_t;
static weaponPush_t weaponDraws[32];
static unsigned weaponCount;
/* Additive surfaces have no opaque depth intersection. Describe up to
   six emitters in bounded lamp pairs for the existing SSR pass. */
typedef struct { vec4_t a,b; } weaponReflection_t;
static weaponReflection_t weaponReflections[6];
static unsigned weaponReflectionCount;

void vk_begin_weapon_effects(void) {
    weaponCount=0;
    weaponReflectionCount=0;
}

static void VK_WeaponViewPoint(const viewParms_t *v, const vec3_t p, vec3_t dst) {
    vec3_t d;
    VectorSubtract(p,v->or.origin,d);
    VectorSet(dst,-DotProduct(d,v->or.axis[1]),DotProduct(d,v->or.axis[2]),DotProduct(d,v->or.axis[0]));
}

static void VK_WeaponReflection(const weaponPush_t *d,int kind) {
    weaponReflection_t *r;
    float tint[3],radius;
    int k;
    unsigned i;
    if (((!r_vkScreenSpaceReflections->integer || !r_screenSpaceReflectionStrength->integer) &&
         (r_dynamiclight->integer!=2 || (kind!=5 && kind!=6 && kind!=8))) ||
        d->tint[3]<=0.f ||
        (d->startRadius[2]<=0.f && d->endType[2]<=0.f)) return;
    radius=kind==7?9.f:kind==8?d->startRadius[3]:.42f*d->startRadius[3];
    if (kind==7) radius=Com_Clamp(1.f,12.f,.55f*d->startRadius[3]);
    if (kind==9 && d->startRadius[3]<2.f) return; /* small brass glints */
    if (radius<=0.f) return;
    if (kind==7) VectorSet(tint,1.f,.37f,.09f);
    else VectorCopy(d->tint,tint);
    for (k=0;k<3;++k) tint[k]=(float)(int)(255.f*Com_Clamp(0.f,1.f,tint[k]*d->tint[3])+.5f);
    if (tint[0]+tint[1]+tint[2]<=0.f) return;
    for (i=0;i<weaponReflectionCount;++i) {
        r=&weaponReflections[i];
        if (VectorCompare(d->startRadius,r->a) &&
            VectorCompare(kind>=8 ? d->startRadius : d->endType,r->b)) return;
    }
    if (weaponReflectionCount==ARRAY_LEN(weaponReflections)) {
        if (kind!=5 && kind!=6) return;
        for (i=0;i<weaponReflectionCount;++i)
            if (VectorCompare(weaponReflections[i].a,weaponReflections[i].b)) break;
        if (i==weaponReflectionCount) return;
    } else ++weaponReflectionCount;
    r=&weaponReflections[i];
    VectorCopy(d->startRadius,r->a);
    if (kind>=8) VectorCopy(r->a,r->b);
    else VectorCopy(d->endType,r->b);
    r->a[3]=tint[0]+256.f*tint[1]+65536.f*tint[2];
    r->b[3]=-Com_Clamp(.5f,24.f,radius);
    // Encode direct light separately from tint and radius. One step is
    // 32 units so the low five integer bits still hold the whole radius.
    if ((kind==5 || kind==6 || kind==8) && r_dynamiclight->integer==2) {
        float gain=Com_Clamp(0.f,100.f,ri.Cvar_VariableIntegerValue("cg_weaponLight"));
        if (kind==8) gain*=.72f;
        if (kind==6) gain*=.76f+.18f*sinf((backEnd.refdef.time&65535)*.07190535f)
                                +.06f*sinf((backEnd.refdef.time&65535)*.1438107f);
        r->b[3]-=32.f*(int)(gain+.5f);
    }
}

static void VK_PackWeaponReflections(vec4_t *lamps) {
    unsigned i;
    for (i=0;i<weaponReflectionCount;++i) {
        const int j=VK_SCENE_LAMPS-2-2*(int)i;
        if (j<4 && lamps[j][1]>0.f) break; /* retain the eight nearest lamp candidates */
        Com_Memcpy(lamps+j,&weaponReflections[i],sizeof(weaponReflection_t));
    }
}

qboolean vk_queue_weapon_effect(int kind) {
    const viewParms_t *v=&backEnd.viewParms;
    const refEntity_t *e=&backEnd.currentEntity->e;
    const qboolean bolt=kind==5 || kind==6, plume=kind==7;
    weaponPush_t *d;
    int k;
    if ((!r_weaponEffects->integer && (r_dynamiclight->integer!=2 || (!bolt && kind!=8))) ||
        !vk.sceneEffects.weaponPipeline || vk.renderPassIndex!=RENDER_PASS_MAIN ||
        (backEnd.refdef.rdflags & (RDF_NOWORLDMODEL|RDF_OVA_ARENA_REPLAY)) || backEnd.refdef.switchRenderPass ||
        v->portalView!=PV_NONE || v->stereoFrame!=STEREO_CENTER || backEnd.isHyperspace ||
        v->viewportX || v->viewportY || v->viewportWidth!=glConfig.vidWidth || v->viewportHeight!=glConfig.vidHeight ||
        !(v->projectionMatrix[0]>0 && v->projectionMatrix[5]>0 && v->zFar>r_znear->value) ||
        r_fullbright->integer || r_lightmap->integer || r_debugSort->integer ||
        (vk.framePostEffects & (VK_POST_DEPTH_OF_FIELD|VK_POST_MOTION_BLUR|VK_POST_REFLECTIONS|VK_POST_SSAO|
          VK_POST_DEPTH_HAZE|VK_POST_SUN_RAYS|VK_POST_CONTACT_SHADOWS|VK_POST_LENS_FLARE)) ||
        !((r_vkSSAO->integer && r_ssaoStrength->integer) ||
          (r_vkScreenSpaceReflections->integer && r_screenSpaceReflectionStrength->integer) ||
          (r_vkDepthOfField->integer && r_depthOfFieldStrength->integer) ||
          (r_vkSunRays->integer && r_sunRayStrength->integer)) ||
        (bolt ? e->reType!=(kind==5?RT_RAIL_CORE:RT_LIGHTNING) : e->reType!=RT_SPRITE) ||
        !(e->radius>0 && e->radius<=512)) return qfalse;
    if (plume) {
        // Older cgame versions have no nozzle vector.
        vec3_t tail;
        VectorSubtract(e->oldorigin,e->origin,tail);
        if (fabsf(DotProduct(tail,tail)-e->radius*e->radius)>.03f*e->radius*e->radius) return qfalse;
    }
    if (kind==10 && weaponCount>=16) return qfalse; /* leave room for primary weapons */
    if (backEnd.bloomMaskPass || backEnd.ssrReceiverPass) return kind!=9 && r_weaponEffects->integer!=0;
    if (weaponCount>=ARRAY_LEN(weaponDraws)) return qfalse;
    d=&weaponDraws[weaponCount];
    VK_WeaponViewPoint(v,(kind==1 || kind==3)?e->oldorigin:e->origin,d->startRadius);
    VK_WeaponViewPoint(v,e->oldorigin,d->endType);
    d->startRadius[3]=e->radius;
    d->endType[3]=plume ? 4.f : bolt ? (kind==5?2.f:3.f) : (float)((kind-1)&1);
    for(k=0;k<3;++k) d->tint[k]=e->shader.rgba[k]/255.f;
    if (kind==6 && tess.shader->stages[0]) {
        const image_t *base=tess.shader->stages[0]->bundle[0].image[0];
        if (base && base->boltTint.rgba[3])
            for(k=0;k<3;++k) d->tint[k]=base->boltTint.rgba[k]/255.f;
    }
    d->tint[3]=plume ? e->shader.rgba[3]/255.f : bolt ? e->shader.rgba[3]/(kind==5?96.f:255.f) :
        (kind>2 ? e->shader.rgba[3]/127.f : 1.f);
    if (kind==8) {
        d->tint[3]=1.f; /* plasma opacity is premultiplied by cgame */
        d->endType[3]=5.f;
    }
    if (kind==10) {
        d->tint[3]=e->shader.rgba[3]/255.f;
        d->endType[3]=6.f;
    }
    if (kind==9) {
        if (!(e->renderfx & (RF_FIRST_PERSON|RF_DEPTHHACK))) {
            d->tint[3]=e->shader.rgba[3]/255.f;
            VK_WeaponReflection(d,kind);
        }
        return qfalse;
    }
    if (d->tint[3]<=0) return r_weaponEffects->integer!=0;
    if (kind==5 && e->rotation==6.f) kind=6;
    if (bolt || plume || kind==8) VK_WeaponReflection(d,kind);
    if (!r_weaponEffects->integer) return qfalse;
    d->lensDepth[0]=v->projectionMatrix[0];
    d->lensDepth[1]=v->projectionMatrix[5];
    d->lensDepth[2]=v->projectionMatrix[10];
    d->lensDepth[3]=v->projectionMatrix[14];
    // Use the replay clock and the existing animation start, including its
    // per-event skew. No wall clock or integration over previous frames.
    d->clock[0]=(bolt || plume || kind==8) ? (backEnd.refdef.time & 65535)*.001f :
        Com_Clamp(0.f,1.f,(float)backEnd.refdef.floatTime*(kind&1?1.f:4.f/3.f));
    if (kind<=4 && d->clock[0]<.66f) {
        weaponPush_t hot=*d;
        VectorSet(hot.tint,1.f,.43f,.11f);
        hot.tint[3]*=1.f-d->clock[0]/.66f;
        hot.startRadius[3]*=.56f;
        VK_WeaponReflection(&hot,9);
    }
    if (kind==10) d->clock[0]=Com_Clamp(0,1,(float)backEnd.refdef.floatTime);
    d->clock[1]=bolt ? (float)kind : e->rotation;
    d->clock[2]=bolt && r_dynamiclight->integer==2 ?
        .01f*Com_Clamp(0.f,100.f,ri.Cvar_VariableIntegerValue("cg_weaponLight")) : 0.f;
    d->clock[3]=r_znear->value;
    for(k=0;k<3;++k) {
        d->right[k]=-v->or.axis[1][k];
        d->forward[k]=v->or.axis[0][k];
        d->up[k]=v->or.axis[2][k];
    }
    ++weaponCount;
    return qtrue;
}

static void VK_DrawWeapons(VkCommandBuffer commands, const VkDescriptorSet *inputs) {
    unsigned i;
    qvkCmdBindPipeline(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,vk.sceneEffects.weaponPipeline);
    qvkCmdBindDescriptorSets(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,vk.sceneEffects.layout,0,2,inputs,0,NULL);
    for(i=0;i<weaponCount;++i) {
        const weaponPush_t *d=weaponDraws+i;
        qvkCmdPushConstants(commands,vk.sceneEffects.layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                            0,sizeof(*d),d);
        qvkCmdDraw(commands,4,d->endType[3]>4.5f ? 1 : d->endType[3]>3.5f ? 8 : d->endType[3]>=2.f ? 51 : 20,0,0);
    }
    weaponCount=0;
    weaponReflectionCount=0;
}
