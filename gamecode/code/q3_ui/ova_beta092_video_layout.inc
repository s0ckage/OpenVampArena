/* One continuous list per real category, using the existing Apply transaction. */
static menulist_s ovaRenderer,ovaPreset;
static const char *ovaPresetNames[]={"Competitive","Visibility","Normal","Balanced","High","Cinema","Custom",NULL};
static const int ovaPresetIds[]={1,4,3,5,6,2,0};
static int OVA_PresetIndex(int id) {
    int row;
    for(row=0;row<7;row++)if(ovaPresetIds[row]==id)return row;
    return 6;
}
static int ovaInitialPreset;
static int ovaInitialRenderer;
static qboolean ovaVideoRestartPending;
static const char *ovaRendererNames[] = { "OPENGL 1", "OPENGL 2", "VULKAN", NULL };
static const char *ovaRendererValues[] = { "opengl", "opengl2", "vulkan" };

static int OVA_RendererIndex( const char *value ) {
    int i;
    for (i = 0; i < 3; ++i) {
        if (!Q_stricmp(value, ovaRendererValues[i])) {
            return i;
        }
    }
    return 0;
}

static qboolean OVA_RendererChanged( void ) {
    return ovaRenderer.curvalue != ovaInitialRenderer;
}

static qboolean OVA_RendererApply( void ) {
    if (!OVA_RendererChanged() || ovaRenderer.curvalue < 0 || ovaRenderer.curvalue >= 3) {
        return qfalse;
    }
    trap_Cvar_Set("cl_renderer", ovaRendererValues[ovaRenderer.curvalue]);
    return qtrue;
}

static void OVA_RendererSelectorInit( void ) {
    char preferred[16];
    trap_Cvar_VariableStringBuffer("cl_renderer", preferred, sizeof(preferred));

    memset(&ovaRenderer, 0, sizeof(ovaRenderer));
    ovaInitialRenderer = OVA_RendererIndex(preferred);
    ovaRenderer.curvalue = ovaInitialRenderer;
    ovaRenderer.itemnames = ovaRendererNames;
    ovaRenderer.generic.type = MTYPE_SPINCONTROL;
    ovaRenderer.generic.name = "RENDERER:";
    ovaRenderer.generic.flags = QMF_SMALLFONT | QMF_PULSEIFFOCUS;
    ovaRenderer.generic.x = OVA_UI_ARROW_LEFT;
    ovaRenderer.generic.y = 131;
    Menu_AddItem(&s_graphicsoptions.menu, &ovaRenderer);
    memset(&ovaPreset,0,sizeof(ovaPreset));
    ovaPreset.generic.type=MTYPE_SPINCONTROL;
    ovaPreset.generic.name="GRAPHICS PROFILE:";
    ovaPreset.generic.flags=QMF_SMALLFONT|QMF_PULSEIFFOCUS;
    ovaPreset.generic.x=OVA_UI_ARROW_LEFT;
    ovaPreset.generic.y=131;
    ovaPreset.itemnames=ovaPresetNames;
    ovaInitialPreset=ovaPreset.curvalue=OVA_PresetIndex((int)trap_Cvar_VariableValue("ova_graphicsPreset"));
    Menu_AddItem(&s_graphicsoptions.menu,&ovaPreset);
}
#include "ova_rx09210_effects_ui.inc"
enum {
    OVA_GRAPHICS_QUALITY, OVA_GRAPHICS_MATERIALS, OVA_GRAPHICS_LIGHTING,
    OVA_GRAPHICS_POST, OVA_GRAPHICS_MOTION, OVA_GRAPHICS_PERFORMANCE, OVA_GRAPHICS_SECTIONS
};
static int ovaGraphicsSection;
static menutext_s ovaGraphicsTabs[OVA_GRAPHICS_SECTIONS];
static const char *const ovaGraphicsNames[] = {
    "QUALITY", "MATERIALS", "LIGHTING", "IMAGE", "FOCUS", "PERFORMANCE"
};
static sfxHandle_t OVA_VideoKey(int key);

static int OVA_EffectSection(int effect) {
    switch(effect) {
    case OVA_NEAT_WEAPONS: case OVA_WEAPON_ENHANCEMENT:
        return OVA_GRAPHICS_MATERIALS;
    case OVA_NEAT_SKY: case OVA_FAST_SKY:
    case OVA_IMAGE_UPSAMPLE: case OVA_UPSAMPLE_TYPE: case OVA_UPSAMPLE_LIMIT:
        return OVA_GRAPHICS_QUALITY;
    case OVA_FLOAT_LIGHTMAP: case OVA_SCREEN_SPACE_REFLECTIONS: case OVA_SUN_RAYS:
    case OVA_NATIVE_SUN_SHADOWS: case OVA_CONTACT_SHADOWS:
        return OVA_GRAPHICS_LIGHTING;
    case OVA_DEPTH_OF_FIELD: case OVA_MOTION_BLUR:
        return OVA_GRAPHICS_MOTION;
    case OVA_DEPTH_PREPASS:
        return OVA_GRAPHICS_PERFORMANCE;
    default:
        return ovaEffectOptions[effect].page==2?OVA_GRAPHICS_POST:OVA_GRAPHICS_MATERIALS;
    }
}

static void OVA_SectionRow(menucommon_s *item, qboolean show, menucommon_s **rows, int *count) {
    if(show) {
        item->flags&=~(QMF_HIDDEN|QMF_INACTIVE);
        rows[(*count)++]=item;
    } else item->flags|=QMF_HIDDEN|QMF_INACTIVE;
}

static void OVA_VideoCatalogLayout(void) {
    static const int effectOrder[] = {
        OVA_NEAT_SKY, OVA_FAST_SKY, OVA_NEAT_WEAPONS, OVA_WEAPON_ENHANCEMENT,
        OVA_IMAGE_UPSAMPLE, OVA_UPSAMPLE_TYPE, OVA_UPSAMPLE_LIMIT,
        OVA_PBR, OVA_MATERIAL_AO, OVA_NORMAL_MAPPING, OVA_SPECULAR_MAPPING,
        OVA_DELUXE_MAPPING, OVA_PARALLAX, OVA_PARALLAX_OFFSET, OVA_PARALLAX_SHADOWS,
        OVA_EMISSIVE_MAPPING, OVA_FLOAT_LIGHTMAP, OVA_SURFACE_REFLECTIONS,
        OVA_SCREEN_SPACE_REFLECTIONS, OVA_NATIVE_SUN_SHADOWS, OVA_CONTACT_SHADOWS, OVA_SUN_RAYS,
        OVA_HDR, OVA_VULKAN_FLOAT_HDR, OVA_POSTPROCESS, OVA_TONE_MAPPING, OVA_AUTO_EXPOSURE,
        OVA_BLOOM, OVA_COLOR_GRADE, OVA_ADAPTIVE_SHARPENING,
        OVA_DEPTH_OF_FIELD, OVA_MOTION_BLUR, OVA_DEPTH_PREPASS
    };
    menucommon_s *rows[MAX_MENUITEMS];
    int i,j,count=0;
#define DISPLAY(field) OVA_SectionRow(&s_graphicsoptions.field.generic,qtrue,rows,&count)
#define GRAPHICS(field,section) OVA_SectionRow(&s_graphicsoptions.field.generic,ovaGraphicsSection==(section),rows,&count)
    if(ovaDisplayPage) {
        DISPLAY(ratio);DISPLAY(mode);DISPLAY(refresh);DISPLAY(fs);DISPLAY(brightness);
        DISPLAY(screensize);DISPLAY(fov);DISPLAY(consoleHeight);DISPLAY(consoleOpacity);DISPLAY(consoleScale);
    } else {
        OVA_SectionRow(&ovaPreset.generic,ovaGraphicsSection==OVA_GRAPHICS_QUALITY,rows,&count);
        OVA_SectionRow(&ovaRenderer.generic,ovaGraphicsSection==OVA_GRAPHICS_PERFORMANCE,rows,&count);
        GRAPHICS(tq,OVA_GRAPHICS_QUALITY);GRAPHICS(geometry,OVA_GRAPHICS_QUALITY);
        GRAPHICS(texturebits,OVA_GRAPHICS_QUALITY);GRAPHICS(filter,OVA_GRAPHICS_QUALITY);
        GRAPHICS(aniso,OVA_GRAPHICS_QUALITY);GRAPHICS(aa,OVA_GRAPHICS_QUALITY);
        GRAPHICS(lighting,OVA_GRAPHICS_LIGHTING);GRAPHICS(flares,OVA_GRAPHICS_LIGHTING);
        OVA_SectionRow(OVA_EffectItem(OVA_FLARE_STRENGTH),ovaGraphicsSection==OVA_GRAPHICS_LIGHTING,rows,&count);
        GRAPHICS(ssao,OVA_GRAPHICS_LIGHTING);
        OVA_SectionRow(OVA_EffectItem(OVA_SSAO_STRENGTH),
            ovaGraphicsSection==OVA_GRAPHICS_LIGHTING && OVA_EffectSupported(OVA_SSAO_STRENGTH),rows,&count);
        GRAPHICS(arenaDisplays,OVA_GRAPHICS_QUALITY);
        GRAPHICS(arenaHighlights,OVA_GRAPHICS_QUALITY);
        GRAPHICS(trail,OVA_GRAPHICS_MOTION);GRAPHICS(trailOpacity,OVA_GRAPHICS_MOTION);
        GRAPHICS(fps,OVA_GRAPHICS_PERFORMANCE);GRAPHICS(frameWait,OVA_GRAPHICS_PERFORMANCE);
        if(ovaPrioritySupported)GRAPHICS(processPriority,OVA_GRAPHICS_PERFORMANCE);
        GRAPHICS(lowLatency,OVA_GRAPHICS_PERFORMANCE);GRAPHICS(latencyStatus,OVA_GRAPHICS_PERFORMANCE);
        for(i=0;i<(int)(sizeof(effectOrder)/sizeof(effectOrder[0]));i++) {
            const int effect=effectOrder[i];
            const qboolean active=OVA_EffectSection(effect)==ovaGraphicsSection;
            OVA_SectionRow(OVA_EffectItem(effect),active &&
                (OVA_EffectSupported(effect) || OVA_ShowUnsupportedEffect(effect)),rows,&count);
            for(j=0;j<OVA_EFFECT_COUNT;j++)
                if(OVA_EffectStrengthToggle(j)==effect) {
                    int mode=OVA_EffectIndex(OVA_DEPTH_OF_FIELD);
                    qboolean show=j==OVA_DOF_STRENGTH ? mode==OVA_DISTANCE_DOF :
                        j==OVA_HAZE_STRENGTH ? mode==OVA_DISTANCE_HAZE : qtrue;
                    OVA_SectionRow(OVA_EffectItem(j),active && show && OVA_EffectSupported(j),rows,&count);
                }
        }
        GRAPHICS(greyscale,OVA_GRAPHICS_POST);
    }
#undef GRAPHICS
#undef DISPLAY
    s_graphicsoptions.menu.scrollSplit=0;
    if(!ovaDisplayPage) {
        int split=(count+1)/2;
        if(ovaGraphicsSection==OVA_GRAPHICS_QUALITY)split=7;
        else if(ovaGraphicsSection==OVA_GRAPHICS_LIGHTING)split=5;
        else if(ovaGraphicsSection==OVA_GRAPHICS_MOTION)split=2;
        for(i=0;i<OVA_EFFECT_COUNT && split<count;i++)
            if(rows[split]==OVA_EffectItem(i) && OVA_EffectStrengthToggle(i)>=0) {split++;break;}
        if(split<count)s_graphicsoptions.menu.scrollSplit=split;
    }
    UI_OVAScrollConfigure(&s_graphicsoptions.menu,rows,count,174,395,OVA_DENSE_STEP);
}

static void OVA_GraphicsTabEvent(void *ptr,int event) {
    const menutext_s *tab=ptr;
    if(event!=QM_ACTIVATED || ovaGraphicsSection==tab->generic.id)return;
    ovaGraphicsSection=tab->generic.id;
    {
        int i;
        for(i=0;i<OVA_GRAPHICS_SECTIONS;i++) {
            ovaGraphicsTabs[i].generic.flags&=~QMF_HIGHLIGHT;
            if(i==ovaGraphicsSection)ovaGraphicsTabs[i].generic.flags|=QMF_HIGHLIGHT;
        }
    }
    OVA_VideoCatalogLayout();
}

static void OVA_VideoCatalogInit(void) {
    int i;
    if(!ovaDisplayPage) {
        memset(ovaGraphicsTabs,0,sizeof(ovaGraphicsTabs));
        for(i=0;i<OVA_GRAPHICS_SECTIONS;i++) {
            menutext_s *tab=&ovaGraphicsTabs[i];
            UI_OVAInitSectionTab(tab,i,OVA_GRAPHICS_SECTIONS,ovaGraphicsNames[i],OVA_GraphicsTabEvent,i);
            if(i==ovaGraphicsSection)tab->generic.flags|=QMF_HIGHLIGHT;
            Menu_AddItem(&s_graphicsoptions.menu,tab);
        }
        OVA_EffectsInit();
    }
    s_graphicsoptions.menu.key=OVA_VideoKey;
    OVA_VideoCatalogLayout();
}
static const char *OVA_LowLatencyReason(void);
static const char *OVA_AntialiasingStatus(void);
static void OVA_VideoCatalogFooter(void) {
    const menucommon_s *item=Menu_ItemAtCursor(&s_graphicsoptions.menu);
    const char *tooltip=NULL;
    char range[48];
    int i;
    qboolean effectsRestart=qfalse;
    static const struct {
        const menucommon_s *item;
        const char *description,*cvar,*range;
    } entries[]={
#define HELP(field,desc,cvar,range) {&s_graphicsoptions.field.generic,desc,cvar,range}
        HELP(ratio,"Filter the available display resolutions.","r_customwidth / r_customheight","aspect ratios"),
        HELP(mode,"Choose the desktop or a specific resolution.","r_mode / r_customwidth / r_customheight","detected modes"),
        HELP(refresh,"Choose the fullscreen refresh rate.","r_displayRefresh","0 = Auto, supported Hz"),
        HELP(fs,"Choose how the game uses the screen.","r_fullscreen","windowed / fullscreen"),
        HELP(brightness,"Make the game image lighter or darker.","r_gamma","0.5 to 2"),
        HELP(screensize,"Set how much screen area the game view uses.","cg_viewsize","30 to 100"),
        HELP(fov,"Set the horizontal field of view.","cg_fov",NULL),
        HELP(consoleHeight,"Set the height of the console.","con_height","0.1 to 1"),
        HELP(consoleScale,"Adjust the console font size.","con_scale","1.125 to 8"),
        HELP(consoleOpacity,"Set the opacity of the console background.","con_opacity","0 to 1"),
        HELP(tq,"Reduce texture detail. Above 2, smooth baked shadows within each surface.","r_picmip",NULL),
        HELP(geometry,"-3 HQ players, -2 HQ weapons, -1 original high detail weapons.","r_lodbias",NULL),
        HELP(lighting,"Choose baked lightmaps or vertex lighting.","r_vertexLight","0 or 1"),
        HELP(texturebits,"Choose the bit depth of textures.","r_texturebits","0 / 16 / 32"),
        HELP(filter,"Set how textures are filtered at a distance.","r_textureMode","bilinear / trilinear"),
        HELP(aniso,"Keep textures sharp when viewed at an angle.","r_ext_max_anisotropy","Off / 2x / 4x / 6x / 8x / 16x"),
        HELP(flares,"Add halos around bright lights.","r_flares","0 or 1"),
        HELP(fps,"Limit how many frames the client renders per second.","com_maxfps","30 to 1000 / 0 unlimited"),
        HELP(frameWait,"Choose how the CPU waits between frames.","com_busyWait",NULL),
        HELP(processPriority,"Choose the game's OS scheduling priority.","com_priority",NULL),
        HELP(lowLatency,"Auto selects Reflex, Anti-Lag 2 or native pacing.","r_lowLatency",NULL),
        HELP(arenaHighlights,"Play match highlights on arena screens.","cg_ovaArenaHighlights","0 or 1"),
        HELP(arenaDisplays,"Live screens show scores. Shoot a screen to change its page for yourself.","cg_ovaArenaDisplays",NULL),
        HELP(trail,"Choose the trail for rockets and grenades.","cg_ovaMissileTrail","0 to 3"),
        HELP(greyscale,"Remove color from the map or the entire view.","r_greyscale / r_mapGreyScale","0 to 1 each")
#undef HELP
    };
    if(item==&ovaPreset.generic)UI_OVADrawSettingHelp(item,"Apply a launcher graphics profile. Custom keeps current settings.","ova_graphicsPreset",NULL);
    else if(item==&ovaRenderer.generic)
        UI_OVADrawSettingHelp(item,"Choose the graphics backend.","cl_renderer","Vulkan / OpenGL 2 / OpenGL 1");
    else if(item==&s_graphicsoptions.ssao.generic)
        UI_OVADrawSettingHelp(item,"Darken corners and contacts between surfaces.",ovaSSAOCvar,"0 or 1");
    else if(item==&s_graphicsoptions.aa.generic)
        UI_OVADrawSettingHelp(item,"Smooth jagged edges.",ovaEffectsGL2?
            "r_ext_framebuffer_multisample":"r_ext_multisample","Off / 2x / 4x / 8x");
    else if(item==&s_graphicsoptions.trailOpacity.generic) {
        int index=s_graphicsoptions.trail.curvalue==3;
        UI_OVADrawSettingHelp(item,"Set the trail opacity. Zero hides the trail.",ovaTrailOpacityCvars[index],"0 to 100%");
    } else for(i=0;i<(int)(sizeof(entries)/sizeof(entries[0]));i++)if(item==entries[i].item) {
        UI_OVADrawSettingHelp(item,entries[i].description,entries[i].cvar,entries[i].range);
        break;
    }
    if(!ovaDisplayPage) {
        for(i=0;i<OVA_EFFECT_COUNT;i++) {
            const ovaEffectOption_t *option=&ovaEffectOptions[i];
            if(option->restart && option->initial!=OVA_EffectIndex(i))effectsRestart=qtrue;
            if(item!=OVA_EffectItem(i))continue;
            if(i==OVA_DEPTH_OF_FIELD) {
                UI_OVADrawSettingHelp(item,"Choose distance blur or dark haze.",ovaEffectsVulkan?
                    "r_vkDepthOfField / r_vkDepthHaze":"r_depthOfField / r_depthHaze","Off / DOF / Haze");
                continue;
            }
            Com_sprintf(range,sizeof(range),"%g to %g",option->min*option->step,option->max*option->step);
            UI_OVADrawSettingHelp(item,option->help,option->cvar,range);
        }
        tooltip=OVA_LowLatencyReason();
        if(!tooltip)tooltip=OVA_EffectTooltip();
        if(!tooltip)tooltip=OVA_AntialiasingStatus();
    }
    if(!tooltip && (ovaVideoRestartPending || effectsRestart || (!ovaDisplayPage && OVA_RendererChanged())))
        tooltip="Apply restarts the renderer.";
    if(tooltip)UI_DrawSmallText(OVA_UI_CONTENT_LEFT,410,tooltip,text_color_normal);
}
