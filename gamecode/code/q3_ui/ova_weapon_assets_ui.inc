/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ova_beta092_weapon_sound.h"
#include "../qcommon/ova_weapon_assets.h"

#define WEAPON_ASSET_ROWS (2 * OVA_WEAPON_SOUND_COUNT)
enum {
    WEAPON_ASSET_BACK = WEAPON_ASSET_ROWS,
    WEAPON_ASSET_ACCEPT,
    WEAPON_ASSET_MODELS,
    WEAPON_ASSET_SOUNDS
};

typedef struct {
    menulist_s list;
    const char *cvar;
    int values[5];
    const char *labels[5];
    int count;
    int original;
} weaponAssetRow_t;

static struct {
    menuframework_s menu;
    menutext_s title, back, accept, sections[2];
    weaponAssetRow_t models[OVA_WEAPON_MODEL_COUNT], sounds[OVA_WEAPON_SOUND_COUNT];
    qboolean showSounds;
    int previewIndex, previewChoice;
    qhandle_t model,barrel;
    vec3_t midpoint;
    orientation_t barrelTag;
    float radius;
} weaponAssets;

static void OVA_WeaponAssetOption(weaponAssetRow_t *row, int value, const char *label) {
    row->values[row->count] = value;
    row->labels[row->count++] = label;
}

static qboolean OVA_WeaponAssetChanges(weaponAssetRow_t *rows, int count, qboolean save) {
    qboolean changed = qfalse;
    int i;
    for (i = 0; i < count; ++i) {
        weaponAssetRow_t *row = &rows[i];
        int selected = row->list.curvalue;
        if (selected == row->original) continue;
        changed = qtrue;
        if (save) {
            trap_Cvar_SetValue(row->cvar, row->values[selected]);
            row->original = selected;
        }
    }
    return changed;
}

static void OVA_WeaponAssetPage(qboolean sounds) {
    menucommon_s *rows[OVA_WEAPON_SOUND_COUNT];
    int i, count = sounds ? OVA_WEAPON_SOUND_COUNT : OVA_WEAPON_MODEL_COUNT;
    weaponAssets.showSounds = sounds;
    for (i = 0; i < OVA_WEAPON_MODEL_COUNT; ++i) {
        menucommon_s *item = &weaponAssets.models[i].list.generic;
        item->flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT |
            (sounds ? (QMF_HIDDEN | QMF_INACTIVE) : 0);
        if (!sounds) rows[i] = item;
    }
    for (i = 0; i < OVA_WEAPON_SOUND_COUNT; ++i) {
        menucommon_s *item = &weaponAssets.sounds[i].list.generic;
        item->flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT |
            (sounds ? 0 : (QMF_HIDDEN | QMF_INACTIVE));
        if (sounds) rows[i] = item;
    }
    weaponAssets.sections[0].generic.flags &= ~QMF_HIGHLIGHT;
    weaponAssets.sections[1].generic.flags &= ~QMF_HIGHLIGHT;
    weaponAssets.sections[sounds].generic.flags |= QMF_HIGHLIGHT;
    weaponAssets.menu.scrollRight=sounds ? 303 : 317;
    UI_OVAScrollConfigure(&weaponAssets.menu, rows, count, 169, 389, sounds ? 24 : 27);
}

static qboolean OVA_WeaponAssetPending(void) {
    return OVA_WeaponAssetChanges(weaponAssets.models, OVA_WEAPON_MODEL_COUNT, qfalse)
        || OVA_WeaponAssetChanges(weaponAssets.sounds, OVA_WEAPON_SOUND_COUNT, qfalse);
}

static void OVA_WeaponAssetApply(void) {
    OVA_WeaponAssetChanges(weaponAssets.models, OVA_WEAPON_MODEL_COUNT, qtrue);
    OVA_WeaponAssetChanges(weaponAssets.sounds, OVA_WEAPON_SOUND_COUNT, qtrue);
}

static void OVA_WeaponAssetLeave(qboolean keep) {
    if (keep) OVA_WeaponAssetApply();
    UI_PopMenu();
}

static void OVA_WeaponAssetBack(void) {
    if (OVA_WeaponAssetPending()) UI_ConfirmMenu("Keep changes?", 0, OVA_WeaponAssetLeave);
    else UI_PopMenu();
}

static sfxHandle_t OVA_WeaponAssetKey(int key) {
    if (key == K_ESCAPE || key == K_MOUSE2 || key == K_MOUSE4) {
        OVA_WeaponAssetBack();
        return menu_null_sound;
    }
    return Menu_DefaultKey(&weaponAssets.menu, key);
}

void trap_R_ModelBounds(clipHandle_t model,vec3_t mins,vec3_t maxs);

/* The pending row controls the preview. Never make a temporary Cvar change. */
static void OVA_PreviewWeapon(int slot) {
    int i;
    const weaponAssetRow_t *row=slot<OVA_WEAPON_MODEL_COUNT ? &weaponAssets.models[slot] : NULL;
    int choice=row ? row->values[row->list.curvalue] : OVA_WEAPON_MODEL_AUTO;
    float x=323,y=169,w=264,h=214;
    vec4_t plate={.079f,.079f,.091f,1};
    vec3_t angles,lo,hi;
    refdef_t scene;
    refEntity_t gun;
    UI_FillRect(x,y,w,h,plate);
    if(slot!=weaponAssets.previewIndex || choice!=weaponAssets.previewChoice) {
        const gitem_t *item;
        char path[MAX_QPATH],stem[MAX_QPATH];
        weaponAssets.previewChoice=choice;
        weaponAssets.previewIndex=slot;
        weaponAssets.model=weaponAssets.barrel=0;
        for(item=bg_itemlist+1;item->classname;++item)
            if(item->giType==IT_WEAPON && item->giTag==slot+WP_GAUNTLET)break;
        if(!item->classname)return;
        weaponAssets.model=OVA_ResolveWeaponModel(item,path,choice);
        if(!weaponAssets.model)return;
        trap_R_ModelBounds(weaponAssets.model,lo,hi);
        COM_StripExtension(path,stem,sizeof(stem));
        Com_sprintf(path,sizeof(path),"%s_barrel.md3",stem);
        if(trap_FS_FOpenFile(path,NULL,FS_READ)>0)weaponAssets.barrel=trap_R_RegisterModel(path);
        if(weaponAssets.barrel) {
            orientation_t *tag=&weaponAssets.barrelTag;
            vec3_t b0,b1,corner;
            int j,k;
            if(!trap_CM_LerpTag(tag,weaponAssets.model,0,0,0,"tag_barrel"))weaponAssets.barrel=0;
            else {
                trap_R_ModelBounds(weaponAssets.barrel,b0,b1);
                for(j=0;j<8;j++) {
                    VectorCopy(tag->origin,corner);
                    for(k=0;k<3;k++)VectorMA(corner,(j&(1<<k))?b1[k]:b0[k],tag->axis[k],corner);
                    AddPointToBounds(corner,lo,hi);
                }
            }
        }
        VectorAdd(lo,hi,weaponAssets.midpoint);
        VectorScale(weaponAssets.midpoint,.5f,weaponAssets.midpoint);
        VectorSubtract(hi,lo,angles);
        weaponAssets.radius=Com_Clamp(1,512,VectorLength(angles)*.5f);
    }
    if(!weaponAssets.model)return;
    memset(&scene,0,sizeof(scene));memset(&gun,0,sizeof(gun));
    UI_AdjustFrom640(&x,&y,&w,&h);
    if(w<2 || h<2)return;
    scene.x=x;scene.y=y;scene.width=w;scene.height=h;
    scene.fov_x=36;scene.fov_y=atan2(h*tan(DEG2RAD(18)),w)*360/M_PI;
    scene.rdflags=RDF_NOWORLDMODEL;scene.time=uis.realtime;AxisClear(scene.viewaxis);
    gun.hModel=weaponAssets.model;gun.renderfx=RF_NOSHADOW;
    VectorSet(angles,0,90+(uis.realtime%7000)*(360.f/7000),0);
    if(slot==0 && weaponAssets.barrel) {
        /* On the OVA saw the blade axis is local Z, on the other
         * gauntlets it is close to local Y. Keep the cutting disc upright. */
        if(fabs(weaponAssets.barrelTag.axis[0][2])>.7f)angles[ROLL]=90;
        angles[PITCH]=-4;
    }
    AnglesToAxis(angles,gun.axis);
    VectorSet(gun.origin,weaponAssets.radius*(slot==0 ? 4.9f : 4.1f),0,
        .054f*weaponAssets.radius*sin((uis.realtime%2400)*(2*M_PI/2400)));
    for(i=0;i<3;i++)VectorMA(gun.origin,-weaponAssets.midpoint[i],gun.axis[i],gun.origin);
    VectorCopy(gun.origin,gun.oldorigin);
    trap_R_ClearScene();
    trap_R_AddRefEntityToScene(&gun);
    if(weaponAssets.barrel) {
        refEntity_t barrel;
        orientation_t *tag=&weaponAssets.barrelTag;
        vec3_t axes[3],spin[3];
        memset(&barrel,0,sizeof(barrel));barrel.hModel=weaponAssets.barrel;
        barrel.renderfx=gun.renderfx;VectorCopy(gun.origin,barrel.origin);
        for(i=0;i<3;i++)VectorMA(barrel.origin,tag->origin[i],gun.axis[i],barrel.origin);
        VectorCopy(barrel.origin,barrel.oldorigin);
        MatrixMultiply(tag->axis,gun.axis,axes);
        VectorSet(angles,0,0,slot==0 ? (uis.realtime%2200)*(360.f/2200) : 0);
        AnglesToAxis(angles,spin);MatrixMultiply(spin,axes,barrel.axis);
        barrel.nonNormalizedAxes=VectorLengthSquared(barrel.axis[0])>1.01f;
        trap_R_AddRefEntityToScene(&barrel);
    }
    VectorSet(angles,0,-32,60);
    trap_R_AddLightToScene(angles,140,1,.95f,.88f);
    VectorSet(angles,110,35,18);
    trap_R_AddLightToScene(angles,95,.62f,.76f,1);
    trap_R_RenderScene(&scene);
}

static void OVA_PreviewShot(int slot, int choice) {
    char path[MAX_QPATH];
    const char *leaf=ovaWeaponSoundClips[slot];
    int attempt;
    if(!choice)choice=OVA_WeaponQLActive()?2:1;
    for(attempt=0;attempt<2;attempt++) {
        const char *base=choice==2?"ova/ql/sound/weapons/":choice==3?"sound/openvamparena/weapons/":"sound/weapons/";
        const char *clip=slot==WP_GRAPPLING_HOOK-WP_GAUNTLET && choice!=2?"grapple/grapfire":leaf;
        Com_sprintf(path,sizeof(path),"%s%s.wav",base,clip);
        if(trap_FS_FOpenFile(path,NULL,FS_READ)<=0)Com_sprintf(path,sizeof(path),"%s%s.ogg",base,clip);
        if(trap_FS_FOpenFile(path,NULL,FS_READ)>0) {
            sfxHandle_t sample=trap_S_RegisterSound(path,qfalse);
            if(sample)trap_S_StartLocalSound(sample,CHAN_LOCAL_SOUND);
            return;
        }
        if(choice==1)return;
        choice=1;
    }
}

static void OVA_WeaponAssetEvent(void *ptr, int event) {
    int id = ((menucommon_s *)ptr)->id;
    if (event != QM_ACTIVATED) return;
    if(weaponAssets.showSounds && id>=OVA_WEAPON_MODEL_COUNT &&
       id<OVA_WEAPON_MODEL_COUNT+OVA_WEAPON_SOUND_COUNT) {
        weaponAssetRow_t *row=(weaponAssetRow_t*)ptr;
        OVA_PreviewShot(id-OVA_WEAPON_MODEL_COUNT,row->values[row->list.curvalue]);
        return;
    }
    switch (id) {
        case WEAPON_ASSET_BACK:
            OVA_WeaponAssetBack();
            break;
        case WEAPON_ASSET_ACCEPT:
            OVA_WeaponAssetApply();
            break;
        case WEAPON_ASSET_MODELS:
        case WEAPON_ASSET_SOUNDS:
            OVA_WeaponAssetPage(id == WEAPON_ASSET_SOUNDS);
            break;
    }
}

static void OVA_WeaponAssetsDraw(void) {
    const menucommon_s *item;
    UI_OVASetAccept(&weaponAssets.accept.generic, OVA_WeaponAssetPending());
    Menu_Draw(&weaponAssets.menu);
    item=Menu_ItemAtCursor(&weaponAssets.menu);
    {
        int slot=weaponAssets.previewIndex;
        if(item && item->type==MTYPE_SPINCONTROL)
            slot=item->id-(weaponAssets.showSounds?OVA_WEAPON_MODEL_COUNT:0);
        if(slot<0 || slot>=OVA_WEAPON_SOUND_COUNT || (!weaponAssets.showSounds && slot>=OVA_WEAPON_MODEL_COUNT))slot=0;
        OVA_PreviewWeapon(slot);
    }
    if(item && item->type==MTYPE_SPINCONTROL) {
        const weaponAssetRow_t *row=(const weaponAssetRow_t *)item;
        char range[32];
        int i, length=0;
        range[0]='\0';
        for(i=0;i<row->count;i++) {
            Com_sprintf(range+length,sizeof(range)-length,"%s%d",i?" / ":"",row->values[i]);
            length=strlen(range);
        }
        UI_OVADrawSettingHelp(item,weaponAssets.showSounds ?
            "Choose weapon sounds. Auto follows the loaded assets." :
            "Choose the weapon model. Auto follows the loaded assets.",row->cvar,range);
    }
}

static void OVA_WeaponAssetRow(weaponAssetRow_t *row, const char *label, const char *cvar, int id) {
    int saved, j;
    row->cvar = cvar;
    trap_Cvar_Register(NULL, cvar, "0", CVAR_ARCHIVE);
    saved = (int)Com_Clamp(0, OVA_WEAPON_MODEL_QL, trap_Cvar_VariableValue(cvar));
    for (j = 0; j < row->count; ++j) {
        if (row->values[j] == saved) row->original = j;
    }
    row->list.generic.type = MTYPE_SPINCONTROL;
    row->list.generic.flags = QMF_PULSEIFFOCUS | QMF_SMALLFONT;
    row->list.generic.name = label;
    row->list.generic.id = id;
    row->list.generic.x = OVA_UI_ARROW_LEFT;
    row->list.generic.y = 174;
    row->list.generic.callback = OVA_WeaponAssetEvent;
    row->list.itemnames = row->labels;
    row->list.curvalue = row->original;
    Menu_AddItem(&weaponAssets.menu, &row->list);
}

static void OVA_WeaponAssetButton(menutext_s *item, char *label, int id, int x) {
    item->generic.type = MTYPE_PTEXT;
    item->generic.flags = QMF_PULSEIFFOCUS;
    item->generic.id = id;
    item->generic.x = x;
    item->generic.y = OVA_UI_ACTION_Y;
    item->generic.callback = OVA_WeaponAssetEvent;
    item->string = label;
    item->style = UI_CENTER | UI_SMALLFONT;
    item->color = color_white;
    Menu_AddItem(&weaponAssets.menu, item);
}

void UI_WeaponAssetsMenu(void) {
    static const char *const labels[] = {
        "GAUNTLET", "MACHINEGUN", "SHOTGUN", "GRENADE LAUNCHER", "ROCKET LAUNCHER",
        "LIGHTNING GUN", "RAILGUN", "PLASMA GUN", "BFG", "GRAPPLE", "NAILGUN",
        "PROX LAUNCHER", "CHAINGUN"
    };
    const gitem_t *item;
    qboolean ql = OVA_WeaponQLActive();
    char path[MAX_QPATH];
    int i;
    memset(&weaponAssets, 0, sizeof(weaponAssets));
    weaponAssets.previewIndex=-1;
    weaponAssets.menu.fullscreen = qtrue;
    weaponAssets.menu.wrapAround = qtrue;
    weaponAssets.menu.draw = OVA_WeaponAssetsDraw;
    weaponAssets.menu.key = OVA_WeaponAssetKey;
    weaponAssets.title.generic.type = MTYPE_BTEXT;
    weaponAssets.title.generic.flags = QMF_INACTIVE;
    weaponAssets.title.generic.x = 320;
    weaponAssets.title.generic.y = 20;
    weaponAssets.title.string = "WEAPON ASSETS";
    weaponAssets.title.style = UI_CENTER;
    weaponAssets.title.color = color_white;
    Menu_AddItem(&weaponAssets.menu, &weaponAssets.title);
    UI_OVAInitSectionTab(&weaponAssets.sections[0], 0, 2, "MODELS", OVA_WeaponAssetEvent, WEAPON_ASSET_MODELS);
    UI_OVAInitSectionTab(&weaponAssets.sections[1], 1, 2, "SOUNDS", OVA_WeaponAssetEvent, WEAPON_ASSET_SOUNDS);
    Menu_AddItem(&weaponAssets.menu, &weaponAssets.sections[0]);
    Menu_AddItem(&weaponAssets.menu, &weaponAssets.sections[1]);

    for (item = bg_itemlist + 1; item->classname; ++item) {
        weaponAssetRow_t *row;
        if (item->giType != IT_WEAPON || item->giTag < WP_GAUNTLET || item->giTag > WP_PLASMAGUN) continue;
        i = item->giTag - WP_GAUNTLET;
        row = &weaponAssets.models[i];
        OVA_WeaponAssetOption(row, OVA_WEAPON_MODEL_AUTO, "AUTO");
        OVA_WeaponAssetOption(row, OVA_WEAPON_MODEL_CLASSIC, "OPENARENA");
        OVA_NewWeaponPath(item, path);
        if (trap_FS_FOpenFile(path, NULL, FS_READ) > 0) {
            OVA_WeaponAssetOption(row, OVA_WEAPON_MODEL_NEW, "OPENVAMPARENA");
        }
        if (ql) {
            Com_sprintf(path, sizeof(path), "ova/ql/%s", item->world_model[0]);
            if (trap_FS_FOpenFile(path, NULL, FS_READ) > 0) {
                OVA_WeaponAssetOption(row, OVA_WEAPON_MODEL_QL, "QUAKE LIVE");
            }
        }
    }
    for (i = 0; i < OVA_WEAPON_MODEL_COUNT; ++i) {
        OVA_WeaponAssetRow(&weaponAssets.models[i], labels[i], ovaWeaponModelCvars[i], i);
    }
    for (i = 0; i < OVA_WEAPON_SOUND_COUNT; ++i) {
        weaponAssetRow_t *row = &weaponAssets.sounds[i];
        OVA_WeaponAssetOption(row, 0, "AUTO");
        OVA_WeaponAssetOption(row, 1, "OPENARENA");
        Com_sprintf(path, sizeof(path), "sound/openvamparena/weapons/%s.wav", ovaWeaponSoundClips[i]);
        if (trap_FS_FOpenFile(path, NULL, FS_READ) <= 0)
            Com_sprintf(path, sizeof(path), "sound/openvamparena/weapons/%s.ogg", ovaWeaponSoundClips[i]);
        if (trap_FS_FOpenFile(path, NULL, FS_READ) > 0)
            OVA_WeaponAssetOption(row, 3, "OPENVAMPARENA");
        if (ql) {
            Com_sprintf(path, sizeof(path), "ova/ql/sound/weapons/%s.ogg", ovaWeaponSoundClips[i]);
            if (trap_FS_FOpenFile(path, NULL, FS_READ) <= 0) {
                Com_sprintf(path, sizeof(path), "ova/ql/sound/weapons/%s.wav", ovaWeaponSoundClips[i]);
            }
            if (trap_FS_FOpenFile(path, NULL, FS_READ) > 0) {
                OVA_WeaponAssetOption(row, 2, "QUAKE LIVE");
            }
        }
        OVA_WeaponAssetRow(row, labels[i], ovaWeaponSoundNames[i], OVA_WEAPON_MODEL_COUNT + i);
    }
    OVA_WeaponAssetButton(&weaponAssets.back, "BACK", WEAPON_ASSET_BACK, 240);
    OVA_WeaponAssetButton(&weaponAssets.accept, "APPLY", WEAPON_ASSET_ACCEPT, 400);
    OVA_WeaponAssetPage(qfalse);
    UI_PushMenu(&weaponAssets.menu);
}
