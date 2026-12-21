/* Registration-time routing. File existence is checked before RegisterSound:
 * OpenAL can return a default-sound handle for a missing file. No per-frame scan.
 * QL candidates are isolated from the OA VFS namespace by provider preparation. */
#include "ova_beta092_weapon_sound.h"
vmCvar_t ovaWeaponSoundSources[OVA_WEAPON_SOUND_COUNT];
#define OVA_SOUND_ROUTE_SLOTS 256
#define OVA_PROVIDER_SOUND_SLOTS 512
typedef struct {
    sfxHandle_t key, oa, ql, ova;
    int weapon;
    qboolean weaponSound;
} ovaSoundRoute_t;
static ovaSoundRoute_t ovaSoundRoutes[OVA_SOUND_ROUTE_SLOTS];
static qboolean ovaSoundQL;
static struct {
    char key[MAX_QPATH];
    sfxHandle_t sound;
    qboolean compressed;
} ovaProviderSounds[OVA_PROVIDER_SOUND_SLOTS];
static unsigned int ovaProviderSoundNext;

static void OVA_ResetAssetSounds(void) {
    char mode[16];
    trap_Cvar_VariableStringBuffer("ova_assetMode", mode, sizeof(mode));
    ovaSoundQL = !Q_stricmp(mode, "ql");
    memset(ovaSoundRoutes, 0, sizeof(ovaSoundRoutes));
    memset(ovaProviderSounds, 0, sizeof(ovaProviderSounds));
    ovaProviderSoundNext = 0;
}

static ovaSoundRoute_t *OVA_SoundRoute(sfxHandle_t sound) {
    unsigned int slot = (unsigned int)sound & (OVA_SOUND_ROUTE_SLOTS - 1);
    unsigned int probe;
    for (probe = 0; probe < OVA_SOUND_ROUTE_SLOTS; ++probe) {
        ovaSoundRoute_t *route = &ovaSoundRoutes[slot];
        if (!route->key || route->key == sound) return route;
        slot = (slot + 1) & (OVA_SOUND_ROUTE_SLOTS - 1);
    }
    return NULL;
}

/* Resolve using the actor identified by the game event. The output channel
 * and emitter remain those of the original event, including world impacts. */
static sfxHandle_t OVA_ActorSound(sfxHandle_t sound, qboolean qlActor) {
    ovaSoundRoute_t *route;
    int choice;
    if (!ovaSoundQL || !sound) return sound;
    route = OVA_SoundRoute(sound);
    if (!route || !route->key) return sound;
    choice = route->weapon >= 0 ? ovaWeaponSoundSources[route->weapon].integer : 0;
    if (route->weaponSound) {
        if (choice == 1) return route->oa;
        if (choice == 3) return route->ova ? route->ova : route->oa;
        return route->ql ? route->ql : route->oa;
    }
    if (qlActor && route->ql) return route->ql;
    return route->oa;
}

static sfxHandle_t OVA_TryProviderSoundMode(const char *logical, qboolean compressed, qboolean portable,int choice) {
    char mode[16], path[MAX_QPATH], key[MAX_QPATH], debug[16];
    const char *mapped=logical;
    sfxHandle_t sound=0;
    int length,i,slot;
    trap_Cvar_VariableStringBuffer("ova_assetMode",mode,sizeof(mode));
    if(portable || choice==1)Q_strncpyz(mode,"oa",sizeof(mode));
    else if(choice==2 && Q_stricmp(mode,"ql"))return 0;
    if(!Q_stricmp(mode,"ql")) {
        if(!Q_stricmp(logical,"sound/weapons/grapple/grapfire.wav"))mapped="sound/weapons/grapple/grfire.wav";
        else if(!Q_stricmp(logical,"sound/weapons/grapple/grappull.wav"))mapped="sound/weapons/grapple/grpull.wav";
        else if(!Q_stricmp(logical,"sound/weapons/grapple/graphit.wav"))mapped="sound/weapons/grapple/grhit.wav";
    }
    if(choice==3 && !Q_stricmpn(logical,"sound/weapons/",14))
        Com_sprintf(path,sizeof(path),"sound/openvamparena/weapons/%s",logical+14);
    else
        Com_sprintf(path,sizeof(path),"%s%s",!Q_stricmp(mode,"ql")?"ova/ql/":"",mapped);
    Q_strncpyz(key,path,sizeof(key));
    for(i=0;i<OVA_PROVIDER_SOUND_SLOTS;i++)if(ovaProviderSounds[i].key[0] && ovaProviderSounds[i].compressed==compressed && !strcmp(ovaProviderSounds[i].key,key))return ovaProviderSounds[i].sound;
    if(trap_FS_FOpenFile(path,NULL,FS_READ)<=0) {
        length=strlen(path);
        if(length<4 || Q_stricmp(path+length-4,".wav"))goto remember;
        Q_strncpyz(path+length-4,".ogg",sizeof(path)-(length-4));
        if(trap_FS_FOpenFile(path,NULL,FS_READ)<=0)goto remember;
    }
    trap_Cvar_VariableStringBuffer("developer",debug,sizeof(debug));
    if(atoi(debug))Com_Printf("OVA ASSET %s provider=%s path=%s fallback=%s\n",logical,mode,path,mapped==logical?"none":"explicit QL grapple event name");
    sound=trap_S_RegisterSound(path,compressed);
    if(!sound) {
        if(atoi(debug))Com_Printf("OVA ASSET sound registration failed: %s (provider=%s)\n",path,mode);
        return 0;
    }
remember:
    if(!sound) {
        trap_Cvar_VariableStringBuffer("developer",debug,sizeof(debug));
        if(atoi(debug))Com_Printf("OVA ASSET missing %s provider=%s; omitted\n",logical,mode);
    }
    slot=ovaProviderSoundNext++%OVA_PROVIDER_SOUND_SLOTS;
    Q_strncpyz(ovaProviderSounds[slot].key,key,sizeof(ovaProviderSounds[slot].key));
    ovaProviderSounds[slot].sound=sound;ovaProviderSounds[slot].compressed=compressed;
    return sound;
}

static sfxHandle_t OVA_TryProviderSound(const char *name,qboolean compressed,qboolean portable) {
    return OVA_TryProviderSoundMode(name,compressed,portable,0);
}
sfxHandle_t OVA_RegisterSelectedSound(const char *name, qboolean compressed) {
    int weapon = -1;
    qboolean attributed = !Q_stricmpn(name, "sound/player/", 13);
    sfxHandle_t oa, ql, ova=0, key;
    int choice;
    if (!Q_stricmpn(name, "sound/weapons/", 14)) {
        int i;
        attributed = qtrue;
        for (i = 0; i < OVA_WEAPON_SOUND_COUNT; ++i) {
            if (!Q_stricmpn(name + 14, ovaWeaponSoundFolders[i], strlen(ovaWeaponSoundFolders[i]))) {
                weapon = i;
                break;
            }
        }
    }
    if (!attributed) {
        key = OVA_TryProviderSound(name, compressed, qfalse);
        if (!key && (!Q_stricmp(name, "sound/world/telein.wav") ||
                     !Q_stricmp(name, "sound/world/teleout.wav")))
            key = OVA_TryProviderSound(name, compressed, qtrue);
        return key;
    }

    oa = OVA_TryProviderSoundMode(name, compressed, qfalse, 1);
    choice = weapon >= 0 ? ovaWeaponSoundSources[weapon].integer : 0;
    if(choice==3)ova=OVA_TryProviderSoundMode(name, compressed, qfalse, 3);
    if (!ovaSoundQL) return ova ? ova : oa;
    ql = OVA_TryProviderSoundMode(name, compressed, qfalse, 2);
    /* Some weapon events use the registration handle directly. Give those
     * callers the selected provider too, regardless of the actor model. */
    if (choice==3) key=ova ? ova : oa;
    else if (!Q_stricmpn(name, "sound/weapons/", 14) && ql && choice!=1) key=ql;
    else key = oa ? oa : ql;
    if (key) {
        ovaSoundRoute_t *route = OVA_SoundRoute(key);
        if (route) {
            route->key = key;
            route->oa = oa;
            route->ql = ql;
            route->ova = ova;
            route->weapon = weapon;
            route->weaponSound = !Q_stricmpn(name, "sound/weapons/", 14);
        }
    }
    return key;
}

#include "../qcommon/ova_rx097_character_profile.h"

sfxHandle_t OVA_RegisterPlayerSound(const char *model,const char *event) {
    char logical[MAX_QPATH];
    const char *name = OVA_CharacterStem(model);
    const char *fallback = OVA_CharacterOAFallback(model);
    sfxHandle_t sound;
    if (OVA_ExplicitQLCharacter(model)) {
        Com_sprintf(logical,sizeof(logical),"sound/player/%s/%s",name,event);
        sound = OVA_TryProviderSoundMode(logical,qfalse,qfalse,2);
        if (sound) return sound;
        name = fallback;
    }
    Com_sprintf(logical,sizeof(logical),"sound/player/%s/%s",name,event);
    sound = OVA_TryProviderSoundMode(logical,qfalse,qtrue,1);
    if (sound || !Q_stricmp(name,"sarge")) return sound;
    Com_sprintf(logical,sizeof(logical),"sound/player/sarge/%s",event);
    return OVA_TryProviderSoundMode(logical,qfalse,qtrue,1);
}
