#ifndef TR_UI_IMAGE_H
#define TR_UI_IMAGE_H

/* First use determines the image flags in the shared image cache. Keep UI
 * textures independent of whether a shader script or the UI registers first. */
static qboolean R_IsUITexture( const char *name ) {
    return !Q_stricmpn( name, "gfx/2d/", sizeof("gfx/2d/") - 1 ) ||
        !Q_stricmpn( name, "gfx/openvamparena/ui/", sizeof("gfx/openvamparena/ui/") - 1 ) ||
        !Q_stricmpn( name, "ui/", sizeof("ui/") - 1 ) ||
        !Q_stricmpn( name, "menu/", sizeof("menu/") - 1 ) ||
        !Q_stricmpn( name, "levelshots/", sizeof("levelshots/") - 1 );
}

/* A mask may be registered as an ordinary image before its decal shader.
 * Keep the original top level in either order. Distance mipmapping stays on. */
static qboolean R_IsMarkImage( const char *name ) {
#define MARK_PREFIX(path) if (!Q_stricmpn(name, path, sizeof(path)-1)) return qtrue
    MARK_PREFIX("gfx/damage/");
    MARK_PREFIX("gfx/ova_gore/");
    MARK_PREFIX("models/ova_gore/");
    MARK_PREFIX("gfx/marks/");
    MARK_PREFIX("gfx/decals/");
    MARK_PREFIX("gfx/fx/decals/");
    MARK_PREFIX("decals/");
    MARK_PREFIX("marks/");
    MARK_PREFIX("models/weaphits/");
    MARK_PREFIX("models/powerups/shield/juiced-");
    MARK_PREFIX("models/powerups/shield/impact");
    MARK_PREFIX("sprites/multwake");
    MARK_PREFIX("ova/source/images/marks/");
    MARK_PREFIX("gfx/openvamparena/fx/impact");
    MARK_PREFIX("models/ova/weapons/gauntlet_stain_");
#undef MARK_PREFIX
    return qfalse;
}

/* Classify image paths before the renderer caches their upload flags. */
static qboolean R_KeepOVATextureDetail( const char *name, qboolean neatWeapons ) {
    const char *modelName = !Q_stricmpn(name,"ova/ql/",sizeof("ova/ql/")-1)
        ? name+sizeof("ova/ql/")-1 : name;
    return R_IsUITexture(name) || R_IsMarkImage(modelName) ||
        !Q_stricmpn(modelName,"models/players/",sizeof("models/players/")-1) ||
        (neatWeapons && (!Q_stricmpn(modelName,"models/ova/hq/",sizeof("models/ova/hq/")-1) ||
                         !Q_stricmpn(modelName,"models/ova/weapons/",sizeof("models/ova/weapons/")-1) ||
                         (!Q_stricmpn(modelName,"models/ova/oa/",sizeof("models/ova/oa/")-1) &&
                           Q_stricmpn(modelName,"models/ova/oa/brightskins/",sizeof("models/ova/oa/brightskins/")-1)) ||
                         !Q_stricmpn(modelName,"models/weapons2/",sizeof("models/weapons2/")-1) ||
                         !Q_stricmpn(modelName,"models/weapons/",sizeof("models/weapons/")-1)));
}

#endif
