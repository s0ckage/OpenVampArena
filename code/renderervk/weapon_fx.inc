// SPDX-License-Identifier: GPL-2.0-or-later
// One bounded record per visible effect. The ordinary sprite/beam renderer
// remains the fallback for auxiliary views, disabled effects and overflow.
typedef struct {
    vec4_t startRadius, endType, tint, lensDepth, clock, right, forward, up;
} weaponPush_t;
static weaponPush_t weaponDraws[32];
static unsigned weaponCount;

void vk_begin_weapon_effects(void) {
    weaponCount=0;
}

static void VK_WeaponViewPoint(const viewParms_t *v, const vec3_t p, vec3_t dst) {
    vec3_t d;
    VectorSubtract(p,v->or.origin,d);
    VectorSet(dst,-DotProduct(d,v->or.axis[1]),DotProduct(d,v->or.axis[2]),DotProduct(d,v->or.axis[0]));
}

qboolean vk_queue_weapon_effect(int kind) {
    const viewParms_t *v=&backEnd.viewParms;
    const refEntity_t *e=&backEnd.currentEntity->e;
    const qboolean bolt=kind==5 || kind==6, plume=kind==7;
    weaponPush_t *d;
    int k;
    if (!r_weaponEffects->integer || !vk.sceneEffects.weaponPipeline || vk.renderPassIndex!=RENDER_PASS_MAIN ||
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
    if (backEnd.bloomMaskPass || backEnd.ssrReceiverPass) return qtrue;
    if (weaponCount>=ARRAY_LEN(weaponDraws)) return qfalse;
    d=&weaponDraws[weaponCount];
    VK_WeaponViewPoint(v,e->origin,d->startRadius);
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
    if (d->tint[3]<=0) return qtrue;
    d->lensDepth[0]=v->projectionMatrix[0];
    d->lensDepth[1]=v->projectionMatrix[5];
    d->lensDepth[2]=v->projectionMatrix[10];
    d->lensDepth[3]=v->projectionMatrix[14];
    // Use the replay clock and the existing animation start, including its
    // per-event skew. No wall clock or integration over previous frames.
    d->clock[0]=(bolt || plume) ? (backEnd.refdef.time & 65535)*.001f :
        Com_Clamp(0.f,1.f,(float)backEnd.refdef.floatTime*(kind&1?1.f:4.f/3.f));
    d->clock[1]=bolt ? (float)kind : e->rotation;
    d->clock[2]=bolt && r_dynamiclight->integer ?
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
        qvkCmdDraw(commands,4,d->endType[3]>3.5f ? 8 : d->endType[3]>=2.f ? 51 : 20,0,0);
    }
    weaponCount=0;
}
