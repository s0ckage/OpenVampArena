/* Existing renderer CVARs, staged in the ordinary Graphics/Apply transaction.
 * Disabled dependencies keep their saved values; opening never writes CVARs. */
typedef struct {const char *name,*cvar,*help;int page,restart,min,max;float step;menulist_s item;int initial;const char *names[24];char labels[23][16];menuslider_s slider;} ovaEffectOption_t;
enum {
    OVA_NEAT_SKY, OVA_FAST_SKY, OVA_NEAT_WEAPONS, OVA_WEAPON_ENHANCEMENT, OVA_HDR, OVA_POSTPROCESS,
    OVA_BLOOM, OVA_BLOOM_STRENGTH, OVA_DEPTH_OF_FIELD,
    OVA_MOTION_BLUR, OVA_COLOR_GRADE, OVA_ADAPTIVE_SHARPENING, OVA_TONE_MAPPING,
    OVA_AUTO_EXPOSURE, OVA_NORMAL_MAPPING, OVA_SPECULAR_MAPPING, OVA_DELUXE_MAPPING,
    OVA_PARALLAX, OVA_PARALLAX_OFFSET, OVA_PARALLAX_SHADOWS, OVA_PARALLAX_DEPTH,
    OVA_PBR, OVA_MATERIAL_AO, OVA_EMISSIVE_MAPPING, OVA_SURFACE_REFLECTIONS,
    OVA_SCREEN_SPACE_REFLECTIONS, OVA_SUN_RAYS,
    OVA_DOF_STRENGTH, OVA_MOTION_STRENGTH, OVA_SSR_STRENGTH, OVA_HAZE_STRENGTH,
    OVA_SUN_STRENGTH, OVA_CINEMA_STRENGTH, OVA_SHARPEN_STRENGTH, OVA_FLARE_STRENGTH, OVA_SSAO_STRENGTH,
    OVA_FLOAT_LIGHTMAP, OVA_IMAGE_UPSAMPLE, OVA_UPSAMPLE_TYPE, OVA_UPSAMPLE_LIMIT, OVA_NATIVE_SUN_SHADOWS, OVA_DEPTH_PREPASS,
    OVA_CONTACT_SHADOWS, OVA_CONTACT_SHADOW_STRENGTH, OVA_VULKAN_FLOAT_HDR
};
static ovaEffectOption_t ovaEffectOptions[]={
 {"NEAT SKY:","r_neatsky","Keep sky textures sharp when texture quality is reduced.",1,1,0,1,1},
 {"FAST SKY:","r_fastsky","Replace the textured sky with a flat color.",1,0,0,1,1},
 {"KEEP WEAPON TEXTURES SHARP:","r_neatWeapons","Keep weapon textures sharp at lower world texture quality.",1,1,0,1,1},
 {"ENHANCED WEAPONS:","r_weaponEnhancement","Use HQ weapons at detail -2 or -3. Player HQ requires -3.",1,1,0,1,1},
 {"HDR:","r_hdr","Preserve detail in bright areas before effects and exposure.",2,1,0,1,1},
 {"POSTPROCESS:","r_postProcess","Enable the effects that are applied to the finished 3D view.",2,0,0,1,1},
 {"BLOOM:","r_bloom","Add a glow around very bright areas.",2,0,0,1,1},
 {"BLOOM STRENGTH:","r_bloomStrength","Set how strongly bright areas glow.",2,0,0,7,.05f},
 {"DISTANCE EFFECT:","r_depthOfField","DOF blurs distant detail. Depth Haze adds dark haze and a lighter blur.",2,0,0,2,1},
 {"MOTION BLUR:","r_motionBlur","Soften distant details as the camera turns.",2,0,0,1,1},
 {"COLOR GRADING:","r_colorGrade","Change the color and contrast of the scene.",2,0,0,4,1},
 {"ADAPTIVE SHARPENING:","r_adaptiveSharpening","Make fine details clearer and limit sharpening at hard edges.",2,0,0,1,1},
 {"TONEMAPPING:","r_toneMap","Keep bright areas readable without washing out dark areas.",2,0,0,1,1},
 {"AUTO EXPOSURE:","r_autoExposure","Adapt brightness gradually as you move between light and dark areas.",2,0,0,1,1},
 {"NORMAL MAPPING:","r_normalMapping","Use texture detail to make light react to small bumps.",3,1,0,1,1},
 {"MATERIAL HIGHLIGHTS:","r_specularMapping","Use the material maps for gloss, roughness and reflected light.",3,1,0,1,1},
 {"DIRECTIONAL LIGHTMAPS:","r_deluxeMapping","Use the baked direction of light to shade textured surfaces.",3,1,0,1,1},
 {"PARALLAX:","r_parallaxMapping","Give height-mapped textures apparent depth as you move past them.",3,1,0,1,1},
 {"PARALLAX OFFSET:","r_parallaxMapOffset","Move the apparent height of a surface up or down.",3,1,-10,10,.01f},
 {"PARALLAX SHADOWS:","r_parallaxMapShadows","Add small shadows to the grooves of height-mapped surfaces.",3,1,0,1,1},
 {"PARALLAX DEPTH:","r_baseParallax","Increase or reduce the apparent depth of raised texture details.",3,1,0,100,.001f},
 {"PBR:","r_pbr","Use material data to make metal and rough surfaces react to light.",4,1,0,1,1},
 {"MATERIAL OCCLUSION:","r_materialAO","Darken crevices described by a material texture.",4,1,0,1,1},
 {"EMISSIVE MAPPING:","r_emissiveMapping","Let parts of a material remain bright even in shadow.",4,1,0,1,1},
 {"REFLECTION PROBES:","r_cubeMapping","Use nearby environment maps to reflect off shiny materials.",4,1,0,1,1},
 {"SCREEN REFLECTIONS:","r_screenSpaceReflections","Reflect visible scene details on reflective surfaces.",4,0,0,1,1},
 {"SUN RAYS:","r_drawSunRays","Draw shafts of light when the map sun is visible.",4,1,0,1,1},
 {"FAR DOF STRENGTH:","r_depthOfFieldStrength","Adjust distant blur. 50 is standard, 100 doubles the blur radius.",2,0,0,100,1},
 {"MOTION BLUR STRENGTH:","r_motionBlurStrength","Set how much distant detail softens when turning.",2,0,0,100,1},
 {"SSR STRENGTH:","r_screenSpaceReflectionStrength","Set how strong visible screen-space reflections appear.",4,0,0,100,1},
 {"DEPTH HAZE STRENGTH:","r_depthHazeStrength","Control how much distant scenery darkens and softens.",2,0,0,100,1},
 {"SUN RAY STRENGTH:","r_sunRayStrength","Set how bright the shafts of sunlight appear.",4,0,0,100,1},
 {"COLOR GRADE STRENGTH:","r_cinemaStrength","Blend the selected Cinema or Technicolor look with the original.",2,0,0,100,1},
 {"SHARPENING STRENGTH:","r_sharpenStrength","Set how much fine texture detail is sharpened.",2,0,0,100,1},
 {"LENS FLARE STRENGTH:","r_flareStrength","Set how bright the coronas around lights appear.",4,0,0,100,1},
 {"SSAO STRENGTH:","r_ssaoStrength","Set how dark nearby surfaces appear where they almost touch.",2,0,0,100,1},
 {"FLOAT LIGHTMAP:","r_floatLightmap","Keep more brightness detail in the map lighting.",4,1,0,1,1},
 {"IMAGE UPSAMPLE:","r_imageUpsample","Enlarge low-resolution textures before showing them.",4,1,0,2,1},
 {"UPSAMPLE TYPE:","r_imageUpsampleType","Choose how enlarged textures are smoothed.",4,1,0,2,1},
 {"UPSAMPLE LIMIT:","r_imageUpsampleMaxSize","Limit the size of enlarged textures to control video memory use.",4,1,1,4,512},
 {"SUN SHADOWS:","r_sunShadows","Cast shadows in the direction of sunlight on supported maps.",4,1,0,1,1},
 {"DEPTH PREPASS:","r_depthPrepass","Find the nearest surfaces first for lighting and shadow effects.",4,0,0,1,1},
 {"CONTACT SHADOWS:","r_vkContactShadows","Add short shadows where surfaces are close in sunlight.",4,1,0,1,1},
 {"CONTACT SHADOW STRENGTH:","r_vkContactShadowStrength","Set the darkness of short sunlight shadows.",4,0,0,100,1},
 {"FLOAT HDR:","r_hdr","Preserve bright detail for bloom and tone mapping.",2,1,0,1,1}
};
#define OVA_EFFECT_COUNT (sizeof(ovaEffectOptions)/sizeof(ovaEffectOptions[0]))
static qboolean ovaEffectsGL1, ovaEffectsGL2, ovaEffectsVulkan;
enum { OVA_DISTANCE_OFF, OVA_DISTANCE_DOF, OVA_DISTANCE_HAZE };
static void OVA_VideoCatalogLayout(void);
static const int ovaStrengthToggles[] = {
    OVA_DEPTH_OF_FIELD, OVA_MOTION_BLUR, OVA_SCREEN_SPACE_REFLECTIONS, OVA_DEPTH_OF_FIELD,
    OVA_SUN_RAYS, OVA_COLOR_GRADE, OVA_ADAPTIVE_SHARPENING
};

static int OVA_EffectStrengthToggle(int i) {
    if (i == OVA_PARALLAX_DEPTH) return OVA_PARALLAX;
    if (i == OVA_BLOOM_STRENGTH) return OVA_BLOOM;
    if (i == OVA_CONTACT_SHADOW_STRENGTH) return OVA_CONTACT_SHADOWS;
    if (i == OVA_FLARE_STRENGTH || i == OVA_SSAO_STRENGTH) return i;
    return i >= OVA_DOF_STRENGTH && i <= OVA_SHARPEN_STRENGTH ? ovaStrengthToggles[i - OVA_DOF_STRENGTH] : -1;
}

static menucommon_s *OVA_EffectItem(int i) {
    ovaEffectOption_t *o = &ovaEffectOptions[i];
    return OVA_EffectStrengthToggle(i) >= 0 ? &o->slider.generic : &o->item.generic;
}

static int OVA_EffectIndex(int i) {
    ovaEffectOption_t *o = &ovaEffectOptions[i];
    return OVA_EffectStrengthToggle(i) >= 0 ? (int)o->slider.curvalue : o->item.curvalue;
}

static void OVA_SetEffectIndex(int i, int value) {
    ovaEffectOption_t *o = &ovaEffectOptions[i];
    if (OVA_EffectStrengthToggle(i) >= 0)
        o->slider.curvalue = value;
    else
        o->item.curvalue = value;
}

static qboolean OVA_ShowUnsupportedEffect(int i) {
    return (i >= OVA_DEPTH_OF_FIELD && i <= OVA_ADAPTIVE_SHARPENING) ||
        i == OVA_TONE_MAPPING || i == OVA_SPECULAR_MAPPING || i == OVA_PBR ||
        i == OVA_SURFACE_REFLECTIONS || i == OVA_SCREEN_SPACE_REFLECTIONS;
}

static float OVA_EffectStaged(const char *name) {
    int i;for(i=0;i<OVA_EFFECT_COUNT;i++)if(ovaEffectOptions[i].cvar && !Q_stricmp(name,ovaEffectOptions[i].cvar))
        return (OVA_EffectIndex(i)+ovaEffectOptions[i].min)*ovaEffectOptions[i].step;
    return trap_Cvar_VariableValue(name);
}
static qboolean OVA_EffectSupported(int i) {
    if(!ovaEffectOptions[i].cvar)return qfalse;
    if(i==OVA_VULKAN_FLOAT_HDR)return ovaEffectsVulkan;
    if(i==OVA_CONTACT_SHADOWS || i==OVA_CONTACT_SHADOW_STRENGTH)return ovaEffectsVulkan;
    if(i==OVA_MATERIAL_AO)return ovaEffectsGL2 || ovaEffectsVulkan;
    if(i==OVA_EMISSIVE_MAPPING)return ovaEffectsGL2 || ovaEffectsVulkan;
    if(i==OVA_SURFACE_REFLECTIONS)return ovaEffectsGL2 || ovaEffectsVulkan;
    if(i==OVA_NORMAL_MAPPING || i==OVA_SPECULAR_MAPPING || i==OVA_DELUXE_MAPPING || i==OVA_PBR ||
       i==OVA_PARALLAX || i==OVA_PARALLAX_DEPTH)return ovaEffectsGL2 || ovaEffectsVulkan;
    if(i==OVA_NEAT_SKY)return !ovaEffectsGL2;
    if(i==OVA_FLARE_STRENGTH)return ovaEffectsGL1 || ovaEffectsGL2 || ovaEffectsVulkan;
    return ovaEffectsGL2 || i==OVA_FAST_SKY || i==OVA_NEAT_WEAPONS || i==OVA_WEAPON_ENHANCEMENT ||
        (ovaEffectsGL1 && (i==OVA_HDR || (i>=OVA_BLOOM && i<=OVA_BLOOM_STRENGTH))) ||
        (ovaEffectsVulkan && (i==OVA_HDR || (i>=OVA_BLOOM && i<=OVA_BLOOM_STRENGTH) ||
            (i>=OVA_DEPTH_OF_FIELD && i<=OVA_TONE_MAPPING) ||
            (i>=OVA_SCREEN_SPACE_REFLECTIONS && i<=OVA_SSAO_STRENGTH)));
}

static const char *OVA_VulkanDepthBlocked(const char *ready) {
    if(!OVA_EffectStaged("r_fbo"))return "REQUIRES OFFSCREEN FRAMEBUFFER";
    if(trap_Cvar_VariableValue("r_vkDepthEffectsMemoryLimited"))
        return "TEMPORARILY UNAVAILABLE: LOW GRAPHICS MEMORY";
    if(trap_Cvar_VariableValue("r_fbo") &&
       !trap_Cvar_VariableValue(ready))
        return "DEPTH SAMPLING UNAVAILABLE";
    return NULL;
}

static const char *OVA_EffectBlocked(int i) {
    const char *name=ovaEffectOptions[i].cvar;
    const int toggle = OVA_EffectStrengthToggle(i);
    if (i == OVA_FLARE_STRENGTH)
        return s_graphicsoptions.flares.curvalue ? NULL : "ENABLE LENS FLARES FIRST";
    if (i == OVA_SSAO_STRENGTH) {
        if (ovaEffectsVulkan) {
            const char *blocked = OVA_VulkanDepthBlocked("r_vkSSAOReady");
            if (blocked) return blocked;
        } else if (!OVA_EffectStaged("r_postProcess") || !OVA_EffectStaged("r_depthPrepass"))
            return "REQUIRES POSTPROCESS AND DEPTH PREPASS";
        return s_graphicsoptions.ssao.curvalue ? NULL : "ENABLE SSAO FIRST";
    }
    if (toggle >= 0) {
        const char *blocked = OVA_EffectBlocked(toggle);
        if (blocked) return blocked;
        if (i == OVA_DOF_STRENGTH || i == OVA_HAZE_STRENGTH)
            return OVA_EffectIndex(toggle) == (i == OVA_DOF_STRENGTH ? OVA_DISTANCE_DOF : OVA_DISTANCE_HAZE) ?
                NULL : "SELECT THE DISTANCE EFFECT FIRST";
        if (i == OVA_CINEMA_STRENGTH)
            return OVA_EffectIndex(toggle) >= 3 ? NULL : "SELECT CINEMA OR TECHNICOLOR FIRST";
        return OVA_EffectIndex(toggle) ? NULL : "ENABLE THE EFFECT FIRST";
    }
    if(i==OVA_CONTACT_SHADOWS)return OVA_VulkanDepthBlocked("r_vkDepthOfFieldReady");
    if(i==OVA_VULKAN_FLOAT_HDR)
        return OVA_EffectStaged("r_fbo") ? NULL : "REQUIRES OFFSCREEN FRAMEBUFFER";
    if(i==OVA_DELUXE_MAPPING && !OVA_EffectStaged("r_normalMapping")) {
        if(ovaEffectsVulkan)return "VULKAN REQUIRES NORMAL MAPPING";
        if(ovaEffectsGL2 && !OVA_EffectStaged("r_specularMapping"))return "REQUIRES NORMAL OR SPECULAR MAPPING";
    }
    if(i==OVA_PARALLAX && !OVA_EffectStaged("r_normalMapping"))return "REQUIRES NORMAL MAPPING";
    if(i==OVA_MATERIAL_AO && ovaEffectsGL2 && !OVA_EffectStaged("r_pbr"))return "REQUIRES PBR";
    if(i==OVA_SURFACE_REFLECTIONS && ovaEffectsVulkan && !OVA_EffectStaged("r_pbr"))return "REQUIRES PBR";
    if(i<=OVA_WEAPON_ENHANCEMENT)return NULL;
    if(!ovaEffectsGL2) {
        if(ovaEffectsGL1 && i>=OVA_BLOOM && i<=OVA_BLOOM_STRENGTH) {
            if(!OVA_EffectStaged("r_fbo"))return "REQUIRES OFFSCREEN FRAMEBUFFER";
            if(trap_Cvar_VariableValue("r_fbo") && !trap_Cvar_VariableValue("r_gl1BloomReady"))
                return "BLOOM UNAVAILABLE IN THIS FRAMEBUFFER";

        }
        if(ovaEffectsVulkan && ((i>=OVA_BLOOM && i<=OVA_BLOOM_STRENGTH) ||
           i==OVA_COLOR_GRADE || i==OVA_ADAPTIVE_SHARPENING || i==OVA_TONE_MAPPING)) {
            if(!OVA_EffectStaged("r_fbo"))return "REQUIRES OFFSCREEN FRAMEBUFFER";
            if(trap_Cvar_VariableValue("r_fbo") && !trap_Cvar_VariableValue("r_vkPostEffectsReady"))
                return "POST EFFECTS UNAVAILABLE IN THIS FRAMEBUFFER";
            if(i>=OVA_BLOOM && i<=OVA_BLOOM_STRENGTH && trap_Cvar_VariableValue("r_vkBloomMemoryLimited"))
                return "TEMPORARILY UNAVAILABLE: LOW GRAPHICS MEMORY";
            if(i>OVA_BLOOM && i<=OVA_BLOOM_STRENGTH && !OVA_EffectStaged("r_bloom"))return "REQUIRES BLOOM";
        }
        if(ovaEffectsVulkan && (i==OVA_DEPTH_OF_FIELD || i==OVA_MOTION_BLUR || i==OVA_SCREEN_SPACE_REFLECTIONS || i==OVA_SUN_RAYS)) {
            const char *ready=(i==OVA_DEPTH_OF_FIELD || i==OVA_SUN_RAYS)?"r_vkDepthOfFieldReady":
                i==OVA_MOTION_BLUR?"r_vkMotionBlurReady":"r_vkReflectionsReady";
            return OVA_VulkanDepthBlocked(ready);
        }
        return NULL;
    }
    if((!Q_stricmp(name,"r_parallaxMapping") || !Q_stricmp(name,"r_parallaxMapShadows") ||
        !Q_stricmp(name,"r_parallaxMapOffset") || !Q_stricmp(name,"r_baseParallax")) &&
        !OVA_EffectStaged("r_normalMapping"))return "REQUIRES NORMAL MAPPING";
    if(!Q_stricmp(name,"r_floatLightmap") && !OVA_EffectStaged("r_hdr"))return "REQUIRES HDR";
    if((!Q_stricmp(name,"r_imageUpsampleType") || !Q_stricmp(name,"r_imageUpsampleMaxSize")) &&
        !OVA_EffectStaged("r_imageUpsample"))return "REQUIRES IMAGE UPSAMPLE";
    if(!Q_stricmp(name,"r_bloom") || !Q_stricmp(name,"r_bloomStrength") || !Q_stricmp(name,"r_bloomThreshold") ||
       !Q_stricmp(name,"r_toneMap") || !Q_stricmp(name,"r_autoExposure")) {
        if(!OVA_EffectStaged("r_hdr") || !OVA_EffectStaged("r_postProcess"))return "REQUIRES HDR + POSTPROCESS";
        if(i>=OVA_BLOOM && i<=OVA_BLOOM_STRENGTH) {
            if(trap_Cvar_VariableValue("r_hdr") && !trap_Cvar_VariableValue("r_gl2BloomReady"))
                return "HDR BLOOM UNAVAILABLE IN THIS FRAMEBUFFER";

        }
        if(!Q_stricmp(name,"r_autoExposure") && !OVA_EffectStaged("r_toneMap"))return "REQUIRES TONEMAPPING";
    }
    if((!Q_stricmp(name,"r_parallaxMapShadows") || !Q_stricmp(name,"r_parallaxMapOffset") || !Q_stricmp(name,"r_baseParallax")) &&
        !OVA_EffectStaged("r_parallaxMapping"))return "REQUIRES PARALLAX";
    if((i>=OVA_DEPTH_OF_FIELD && i<=OVA_ADAPTIVE_SHARPENING) || i==OVA_SCREEN_SPACE_REFLECTIONS) {
        if(!OVA_EffectStaged("r_hdr") || !OVA_EffectStaged("r_postProcess"))return "REQUIRES HDR + POSTPROCESS";
        if(trap_Cvar_VariableValue("r_hdr") && !trap_Cvar_VariableValue("r_gl2PostEffectsReady"))
            return "POST EFFECTS UNAVAILABLE IN THIS FRAMEBUFFER";
    }
    if(!Q_stricmp(name,"r_drawSunRays") && !OVA_EffectStaged("r_postProcess"))return "REQUIRES POSTPROCESS";
    return NULL;
}
static void OVA_EffectsAvailability(void) {
    int i;char active[16];
    trap_Cvar_VariableStringBuffer("cl_rendererActive",active,sizeof(active));
    ovaEffectsGL1=!Q_stricmp(active,"opengl");
    ovaEffectsGL2=!Q_stricmp(active,"opengl2");
    ovaEffectsVulkan=!Q_stricmp(active,"vulkan");
    for(i=0;i<OVA_EFFECT_COUNT;i++) {
        menucommon_s *item = OVA_EffectItem(i);
        item->flags &= ~QMF_GRAYED;
        if (!OVA_EffectSupported(i) || (OVA_EffectBlocked(i) &&
            !(ovaEffectOptions[i].initial && OVA_EffectStrengthToggle(i)<0 &&
              ovaEffectOptions[i].min==0 && ovaEffectOptions[i].max==1)))
            item->flags |= QMF_GRAYED;
    }
    s_graphicsoptions.ssao.generic.flags&=~QMF_GRAYED;
    if(ovaEffectsVulkan ? OVA_VulkanDepthBlocked("r_vkSSAOReady") != NULL :
       (!ovaEffectsGL2 || !OVA_EffectStaged("r_postProcess") || !OVA_EffectStaged("r_depthPrepass")))
        s_graphicsoptions.ssao.generic.flags|=QMF_GRAYED;
}
static void OVA_EffectChanged(void *ptr,int event) {
    int i;
    if (event != QM_ACTIVATED) return;
    /* Old presets stored disabled effects with zero intensity. Revive only
     * the newly selected effect, leaving intentional slider edits alone. */
    for(i=0;i<OVA_EFFECT_COUNT;i++) {
        int parent=OVA_EffectStrengthToggle(i);
        char value[32];
        if(parent<0 || parent==i || ptr!=OVA_EffectItem(parent) ||
           !OVA_EffectSupported(i) || OVA_EffectIndex(i) || ovaEffectOptions[i].initial ||
           OVA_EffectBlocked(i))continue;
        if(trap_OVA_GetEngineValue(value,sizeof(value),va("ova.cvar.default.%s",ovaEffectOptions[i].cvar)))
            OVA_SetEffectIndex(i,(int)Com_Clamp(0,ovaEffectOptions[i].max,atof(value)/ovaEffectOptions[i].step+.5f));
    }
    OVA_EffectsAvailability();
    if (ptr == OVA_EffectItem(OVA_DEPTH_OF_FIELD)) OVA_VideoCatalogLayout();
}
static void OVA_EffectsInit(void) {
    int i,j,index;char renderer[16];qboolean usesOffscreenBloom;
    trap_Cvar_VariableStringBuffer("cl_rendererActive",renderer,sizeof(renderer));
    ovaEffectsGL1=!Q_stricmp(renderer,"opengl");
    ovaEffectsGL2=!Q_stricmp(renderer,"opengl2");
    ovaEffectsVulkan=!Q_stricmp(renderer,"vulkan");
    usesOffscreenBloom=ovaEffectsGL1 || ovaEffectsVulkan;
    ovaEffectOptions[OVA_BLOOM].restart=ovaEffectsVulkan;
    ovaEffectOptions[OVA_DEPTH_OF_FIELD].restart=ovaEffectsVulkan;
    ovaEffectOptions[OVA_DEPTH_OF_FIELD].cvar=ovaEffectsVulkan?"r_vkDepthOfField":"r_depthOfField";

    ovaEffectOptions[OVA_MOTION_BLUR].restart=ovaEffectsVulkan;
    ovaEffectOptions[OVA_MOTION_BLUR].cvar=ovaEffectsVulkan?"r_vkMotionBlur":"r_motionBlur";

    ovaEffectOptions[OVA_SCREEN_SPACE_REFLECTIONS].restart=ovaEffectsVulkan;
    ovaEffectOptions[OVA_SCREEN_SPACE_REFLECTIONS].cvar=ovaEffectsVulkan?"r_vkScreenSpaceReflections":"r_screenSpaceReflections";

    ovaEffectOptions[OVA_SUN_RAYS].cvar=ovaEffectsVulkan?"r_vkSunRays":"r_drawSunRays";
    if(ovaEffectsVulkan)
        ovaEffectOptions[OVA_SUN_RAYS].help="Draw shafts around the sun or bright lights in the scene.";
    ovaEffectOptions[OVA_HDR].name=usesOffscreenBloom?"OFFSCREEN FRAMEBUFFER:":"HDR:";
    ovaEffectOptions[OVA_HDR].cvar=usesOffscreenBloom?"r_fbo":"r_hdr";
    ovaEffectOptions[OVA_HDR].help=usesOffscreenBloom?"Enable the rendering buffer used by graphics effects.":
        "Preserve detail in bright areas before effects and exposure.";

    ovaEffectOptions[OVA_BLOOM_STRENGTH].cvar=usesOffscreenBloom?"r_bloom_intensity":"r_bloomStrength";
    ovaEffectOptions[OVA_BLOOM_STRENGTH].min=0;
    ovaEffectOptions[OVA_BLOOM_STRENGTH].max=100;
    ovaEffectOptions[OVA_BLOOM_STRENGTH].step=usesOffscreenBloom?.005f:.0035f;
    ovaEffectOptions[OVA_TONE_MAPPING].cvar=ovaEffectsVulkan?"r_vkToneMap":"r_toneMap";

    for(i=0;i<OVA_EFFECT_COUNT;i++) {
        ovaEffectOption_t *o=&ovaEffectOptions[i];
        if (OVA_EffectStrengthToggle(i) >= 0) {
            memset(&o->slider, 0, sizeof(o->slider));
            o->slider.minvalue = 0;
            o->slider.maxvalue = o->max-o->min;
            o->initial = o->slider.curvalue = (int)Com_Clamp(0, o->slider.maxvalue, trap_Cvar_VariableValue(o->cvar) / o->step - o->min + .5f);
            o->slider.generic.type = MTYPE_SLIDER;
            o->slider.generic.name = o->name;
            o->slider.generic.x = 380;
            o->slider.generic.flags = QMF_SMALLFONT | QMF_PULSEIFFOCUS;
            o->slider.generic.flags |= QMF_OVA_PERCENT_BAR;
            o->slider.generic.callback = OVA_EffectChanged;
            continue;
        }
        memset(&o->item,0,sizeof(o->item));
        for(j=0;j<=o->max-o->min;j++) {
            if(o->min==0 && o->max==1 && o->step==1)o->names[j]=j?"On":"Off";
            else {
                int length;
                if(o->step>=1)Com_sprintf(o->labels[j],sizeof(o->labels[j]),"%d",(int)((j+o->min)*o->step));
                else {
                    Com_sprintf(o->labels[j],sizeof(o->labels[j]),"%.2f",(j+o->min)*o->step);
                    length=strlen(o->labels[j]);
                    while(length>0 && o->labels[j][length-1]=='0')o->labels[j][--length]=0;
                    if(length>0 && o->labels[j][length-1]=='.')o->labels[j][--length]=0;
                }
                o->names[j]=o->labels[j];
            }
        }
        o->names[j]=NULL;
        index=o->cvar ? (int)(trap_Cvar_VariableValue(o->cvar)/o->step-o->min+.5f) : 0;
        if(index<0)index=0;if(index>o->max-o->min)index=o->max-o->min;
        if (i == OVA_DEPTH_OF_FIELD) {
            o->names[0] = "Off";
            o->names[1] = "DOF";
            o->names[2] = "Depth Haze";
            index = index ? OVA_DISTANCE_DOF :
                trap_Cvar_VariableValue(ovaEffectsVulkan ? "r_vkDepthHaze" : "r_depthHaze") ?
                OVA_DISTANCE_HAZE : OVA_DISTANCE_OFF;
        }
        if (i == OVA_COLOR_GRADE) {
            o->names[0] = "Off";
            o->names[1] = "Warm";
            o->names[2] = "Cool";
            o->names[3] = "Cinema";
            o->names[4] = "Technicolor";
        }
        if (!OVA_EffectSupported(i) && OVA_ShowUnsupportedEffect(i)) {
            if((i>=OVA_DEPTH_OF_FIELD && i<=OVA_TONE_MAPPING) || i==OVA_SCREEN_SPACE_REFLECTIONS)
                o->names[0] = "VULKAN / OPENGL 2";
            else
                o->names[0] = "OPENGL 2 ONLY";
            o->names[1] = NULL;
            index = 0;
        }
        o->initial=o->item.curvalue=index;o->item.itemnames=o->names;
        o->item.generic.type=MTYPE_SPINCONTROL;o->item.generic.name=o->name;o->item.generic.x=380;
        o->item.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;o->item.generic.callback=OVA_EffectChanged;
    }
    Menu_AddItem(&s_graphicsoptions.menu, OVA_EffectItem(OVA_FLARE_STRENGTH));
    Menu_AddItem(&s_graphicsoptions.menu, OVA_EffectItem(OVA_SSAO_STRENGTH));
    for (i = 0; i < OVA_EFFECT_COUNT; ++i) {
        if (OVA_EffectStrengthToggle(i) >= 0) continue;
        Menu_AddItem(&s_graphicsoptions.menu, OVA_EffectItem(i));
        for (j = 0; j < OVA_EFFECT_COUNT; ++j)
            if (OVA_EffectStrengthToggle(j) == i)
                Menu_AddItem(&s_graphicsoptions.menu, OVA_EffectItem(j));
    }
    OVA_EffectsAvailability();
}
static qboolean OVA_EffectsChanged(void) {
    int i;
    for(i=0;i<OVA_EFFECT_COUNT;i++)if(ovaEffectOptions[i].initial!=OVA_EffectIndex(i))return qtrue;
    return qfalse;
}
static qboolean OVA_EffectsApply(void) {
    int i;qboolean restart=qfalse;
    /* Evaluate all dependencies before updating any stored initial values. */
    for(i=0;i<OVA_EFFECT_COUNT;i++) {
        ovaEffectOption_t *o=&ovaEffectOptions[i];int value=OVA_EffectIndex(i);
        if(!OVA_EffectSupported(i) || value==o->initial || value<0 || value>o->max-o->min)continue;
        if(value && i != OVA_DOF_STRENGTH && i != OVA_HAZE_STRENGTH && OVA_EffectBlocked(i)) {
            OVA_SetEffectIndex(i, o->initial);
            continue;
        }
        if (i == OVA_DEPTH_OF_FIELD) {
            trap_Cvar_SetValue("r_vkDepthOfField", value == OVA_DISTANCE_DOF);
            trap_Cvar_SetValue("r_depthOfField", value == OVA_DISTANCE_DOF);
            trap_Cvar_SetValue("r_vkDepthHaze", value == OVA_DISTANCE_HAZE);
            trap_Cvar_SetValue("r_depthHaze", value == OVA_DISTANCE_HAZE);
        } else {
            if (i == OVA_BLOOM && value && ovaEffectsVulkan)
                trap_Cvar_SetValue("r_enablePostProcess", 1);
            trap_Cvar_SetValue(o->cvar,(value+o->min)*o->step);
        }
        o->initial=value;
        if(o->restart)restart=qtrue;
    }
    return restart;
}
static qboolean OVA_EffectHovered(const menucommon_s *item) {
    return !(item->flags & (QMF_HIDDEN|QMF_INACTIVE)) && UI_OVAScrollVisible((menucommon_s *)item) &&
        ((uis.cursorx >= item->left && uis.cursorx <= item->right &&
          uis.cursory >= item->top && uis.cursory <= item->bottom) ||
         Menu_ItemAtCursor(&s_graphicsoptions.menu)==item);
}

static const char *OVA_EffectTooltip(void) {
    const menucommon_s *ssao=&s_graphicsoptions.ssao.generic;
    int i;
    if(ovaEffectsVulkan && OVA_EffectHovered(ssao)) {
        const char *blocked=OVA_VulkanDepthBlocked("r_vkSSAOReady");
        if(blocked)return blocked;
        if(trap_Cvar_VariableValue("r_vkSSAO")) {
            if(trap_Cvar_VariableValue("r_vkSSAOActive"))return "SSAO active in the last world frame";
            return "SSAO ready for a supported world view";
        }
    }
    if(ovaEffectsGL2 && OVA_EffectHovered(ssao)) {
        if(!OVA_EffectStaged("r_postProcess") && !OVA_EffectStaged("r_depthPrepass"))
            return "Requires r_postProcess 1 and r_depthPrepass 1";
        if(!OVA_EffectStaged("r_postProcess"))return "Requires r_postProcess 1";
        if(!OVA_EffectStaged("r_depthPrepass"))return "Requires r_depthPrepass 1";
        if(trap_Cvar_VariableValue("r_ssao")) {
            if(!trap_Cvar_VariableValue("r_ssaoFramebufferReady"))
                return "SSAO framebuffer unavailable";
            if(trap_Cvar_VariableValue("r_gl2SsaoActive"))
                return "SSAO active in the last world frame";
            return "SSAO ready for a supported world view";
        }
    }
    for(i=0;i<OVA_EFFECT_COUNT;i++) {
        if(OVA_EffectSupported(i) && OVA_EffectHovered(OVA_EffectItem(i))) {
            const char *blocked = OVA_EffectBlocked(i);
            if(blocked) return blocked;
            if(i==OVA_VULKAN_FLOAT_HDR) {
                if(OVA_EffectIndex(i) != ovaEffectOptions[i].initial)
                    return "Apply to restart video with this setting";
                if(trap_Cvar_VariableValue("r_vkFloatHDRActive")) return "Float HDR is active";
                if(trap_Cvar_VariableValue("r_hdr")) return "Float HDR unavailable. Using the compatible framebuffer";
            }
            if(ovaEffectsGL1 && i == OVA_BLOOM && trap_Cvar_VariableValue("r_bloom")) {
                if(!trap_Cvar_VariableValue("r_bloom_intensity")) return "Bloom strength is zero";
                if(trap_Cvar_VariableValue("r_gl1BloomActive")) return "Bloom active in the last world frame";
                return "Bloom ready for a world frame";
            }
            if(ovaEffectsGL2 && i == OVA_BLOOM && trap_Cvar_VariableValue("r_bloom")) {
                if(!trap_Cvar_VariableValue("r_bloomStrength")) return "Bloom strength is zero";
                if(trap_Cvar_VariableValue("r_gl2BloomActive")) return "HDR bloom active in the last world frame";
                return "HDR bloom ready for a world frame";
            }
            if(ovaEffectsVulkan && i == OVA_BLOOM && trap_Cvar_VariableValue("r_bloom")) {
                if(!trap_Cvar_VariableValue("r_bloom_intensity")) return "Bloom strength is zero";
                if(trap_Cvar_VariableValue("r_vkBloomActive")) return "Bloom active in the last frame";
                return "Bloom ready for a world frame";
            }
            if(ovaEffectsVulkan && i>=OVA_COLOR_GRADE && i<=OVA_TONE_MAPPING &&
               trap_Cvar_VariableValue(ovaEffectOptions[i].cvar)) {
                static const char *const active[]={
                    "r_vkColorGradeActive", "r_vkSharpeningActive", "r_vkToneMapActive"
                };
                if(trap_Cvar_VariableValue(active[i-OVA_COLOR_GRADE]))
                    return "Active in the last frame";
                return "Ready for a world view";
            }
            if(i==OVA_DEPTH_OF_FIELD) {
                int mode=OVA_EffectIndex(i);
                if(mode!=ovaEffectOptions[i].initial)
                    return "Apply to switch the distance effect.";
                if(mode==OVA_DISTANCE_DOF) {
                    if(!OVA_EffectIndex(OVA_DOF_STRENGTH))return "DOF strength is zero.";
                    if(trap_Cvar_VariableValue(ovaEffectsVulkan?"r_vkDepthOfFieldActive":"r_gl2DepthOfFieldActive"))
                        return "DOF is active. Blur grows with distance.";
                    return "DOF is selected. It needs a view of the map.";
                }
                if(mode==OVA_DISTANCE_HAZE) {
                    if(!OVA_EffectIndex(OVA_HAZE_STRENGTH))return "Depth Haze strength is zero.";
                    if(trap_Cvar_VariableValue(ovaEffectsVulkan?"r_vkDepthHazeActive":"r_gl2DepthHazeActive"))
                        return "Depth Haze is active. Distant surfaces darken and soften.";
                    return "Depth Haze is selected. It needs a view of the map.";
                }
            }
            if(ovaEffectsVulkan && i==OVA_MOTION_BLUR && trap_Cvar_VariableValue("r_vkMotionBlur")) {
                if(trap_Cvar_VariableValue("r_vkMotionBlurActive"))return "Motion blur active in the last frame";
                return "Ready for continuous camera movement";
            }
            if(i==OVA_SCREEN_SPACE_REFLECTIONS || i==OVA_SSR_STRENGTH) {
                if(OVA_EffectIndex(OVA_SCREEN_SPACE_REFLECTIONS)!=ovaEffectOptions[OVA_SCREEN_SPACE_REFLECTIONS].initial ||
                   OVA_EffectIndex(OVA_SSR_STRENGTH)!=ovaEffectOptions[OVA_SSR_STRENGTH].initial)
                    return "Apply to use the new SSR settings";
                if(!OVA_EffectIndex(OVA_SCREEN_SPACE_REFLECTIONS))return "SSR off";
                if(!OVA_EffectIndex(OVA_SSR_STRENGTH))return "SSR strength is zero";
                if(trap_Cvar_VariableValue(ovaEffectsVulkan?"r_vkReflectionsActive":"r_gl2ReflectionsActive"))
                    return "SSR pass active. Visible reflections depend on the surface and camera";
                return "SSR enabled. A supported world view is needed";
            }
            if(ovaEffectsVulkan && i==OVA_SUN_RAYS && trap_Cvar_VariableValue("r_vkSunRays")) {
                if(!trap_Cvar_VariableValue("r_sunRayStrength"))return "Sun ray strength is zero";
                if(trap_Cvar_VariableValue("r_vkSunRaysActive"))return "Sun-ray pass active in the last world frame";
                return "Shafts appear near bright lights in a supported world view";
            }
            if(i==OVA_CONTACT_SHADOWS && trap_Cvar_VariableValue("r_vkContactShadows")) {
                if(trap_Cvar_VariableValue("r_vkContactShadowsActive"))return "Contact shadows active in the last world frame";
                return "Darken nearby surfaces where scene geometry meets";
            }
            if(ovaEffectsGL2 && i>=OVA_DEPTH_OF_FIELD && i<=OVA_TONE_MAPPING &&
               trap_Cvar_VariableValue(ovaEffectOptions[i].cvar)) {
                static const char *const active[]={
                    "r_gl2DepthOfFieldActive", "r_gl2MotionBlurActive", "r_gl2ColorGradeActive",
                    "r_gl2SharpeningActive", "r_gl2ToneMapActive"
                };
                if(trap_Cvar_VariableValue(active[i-OVA_DEPTH_OF_FIELD]))
                    return "Active in the last world frame";
                if(i==OVA_MOTION_BLUR)return "Ready for continuous camera movement";
                return "Ready for a supported world view";
            }
            if(i==OVA_DELUXE_MAPPING) {
                if(OVA_EffectIndex(i) != ovaEffectOptions[i].initial)
                    return "Apply to restart video with this setting";
                if(ovaEffectsVulkan) {
                    if(trap_Cvar_VariableValue("r_vkWorldBakedDirectionActive"))
                        return "Authored light directions used in the last world frame";
                    return "Requires authored BSP directions and material normals";
                }
                return "Uses map directions or a lightgrid approximation";
            }
            if(ovaEffectsVulkan && i==OVA_PARALLAX) {
                if(ovaEffectOptions[i].item.curvalue != ovaEffectOptions[i].initial)
                    return "Apply to restart video with this setting";
                if(!trap_Cvar_VariableValue("r_parallaxMapping"))return "Parallax is off";
                if(trap_Cvar_VariableValue("r_vkWorldParallaxActive"))
                    return "Parallax material used on a lightmapped world surface";
                if(trap_Cvar_VariableValue("r_vkParallaxActive"))
                    return "Parallax material used in the last world frame";
                return "On for opaque diffuse models with authored height maps";
            }
            if(ovaEffectsVulkan && i==OVA_PBR) {
                if(ovaEffectOptions[i].item.curvalue != ovaEffectOptions[i].initial)
                    return "Apply to change the PBR setting.";
                if(!trap_Cvar_VariableValue("r_pbr"))return "PBR is disabled in the renderer.";
                if(trap_Cvar_VariableValue("r_vkWorldPbrActive"))
                    return "The last world frame used PBR on map surfaces.";
                if(trap_Cvar_VariableValue("r_vkPbrActive"))
                    return "The last world frame used PBR on a model.";
                return "PBR is enabled. The last world frame had no PBR map drawn.";
            }
            if(ovaEffectsVulkan && i==OVA_MATERIAL_AO && trap_Cvar_VariableValue("r_materialAO"))
                return trap_Cvar_VariableValue("r_vkWorldMaterialAOActive") || trap_Cvar_VariableValue("r_vkMaterialAOActive") ?
                    "The last world frame used material occlusion." :
                    "Material occlusion is enabled. It needs an occlusion map on the surface.";
            if(ovaEffectsVulkan && i==OVA_SURFACE_REFLECTIONS &&
               (trap_Cvar_VariableValue("r_vkWorldProbeActive") || trap_Cvar_VariableValue("r_vkModelProbeActive") ||
                trap_Cvar_VariableValue("r_vkViewProbeActive")))
                return "Authored probe used in the last world frame";
            if(i==OVA_MATERIAL_AO || i==OVA_EMISSIVE_MAPPING) {
                if(ovaEffectOptions[i].item.curvalue != ovaEffectOptions[i].initial)
                    return "Apply to restart video with this setting";
                if(i==OVA_MATERIAL_AO && ovaEffectsVulkan &&
                   (trap_Cvar_VariableValue("r_vkMaterialAOActive") || trap_Cvar_VariableValue("r_vkWorldMaterialAOActive")))
                    return "Material occlusion used in the last world frame";
            }
            if(ovaEffectsVulkan && (i==OVA_NORMAL_MAPPING || i==OVA_SPECULAR_MAPPING)) {
                if(ovaEffectOptions[i].item.curvalue != ovaEffectOptions[i].initial)
                    return "Apply to restart video with this setting";
                if(!trap_Cvar_VariableValue(ovaEffectOptions[i].cvar))
                    return "Material mapping is off";
                if(i==OVA_NORMAL_MAPPING && trap_Cvar_VariableValue("r_vkWorldNormalMapActive"))
                    return "Normal map used in a world dynamic-light pass";
                if(i==OVA_SPECULAR_MAPPING && trap_Cvar_VariableValue("r_vkWorldSpecularMapActive"))
                    return "Specular map used in a world dynamic-light pass";
                if(trap_Cvar_VariableValue(i==OVA_NORMAL_MAPPING?"r_vkNormalMapActive":"r_vkSpecularMapActive"))
                    return "Material maps used in the last world frame";
                return "On for eligible world and model material stages";
            }
            if(ovaEffectsGL2 && i==OVA_SPECULAR_MAPPING) {
                if(ovaEffectOptions[i].item.curvalue != ovaEffectOptions[i].initial)
                    return "Apply to restart video with this setting";
                if(!trap_Cvar_VariableValue("r_specularMapping"))return "Material specular mapping is off";
                if(trap_Cvar_VariableValue("r_gl2SpecularMapActive"))
                    return "Material specular maps used in the last world frame";
                return "On. No material specular map used in the last world frame";
            }
            if(ovaEffectsGL2 && i==OVA_SCREEN_SPACE_REFLECTIONS &&
               trap_Cvar_VariableValue("r_screenSpaceReflections")) {
                if(trap_Cvar_VariableValue("r_gl2ReflectionsActive"))
                    return "Floor reflections active in the last world frame";
                return "Floor reflections ready for a supported world view";
            }
        }
    }
    return NULL;
}
