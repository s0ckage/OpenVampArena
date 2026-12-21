#define OVA_MVP_EVENTS_TYPES_ONLY
#include "ova_rx096_mvp_events.h"
#undef OVA_MVP_EVENTS_TYPES_ONLY
/* Bounded presentation-only playback. All handles already belong to the
 * registered own-appearance/weapon/media caches. No IO/registration here. */
static void OVA_MvpRecordedAudio(const ovaMvpEvents_t *events,const clientInfo_t *ci,int id,int start,int elapsed,int initialWeapon){
    static struct {const ovaMvpEvents_t *clip;int id,start,last,loop;} clock;
    int old,frame,event,at,weapon,loopWas;unsigned int word;qboolean playedStart=qfalse;
    if(!events || !ci)return;
    if(clock.clip!=events || clock.id!=id || clock.start!=start){clock.clip=events;clock.id=id;clock.start=start;clock.last=-1;clock.loop=0;}
    if(trap_Key_GetCatcher()&KEYCATCH_UI){clock.last=elapsed;clock.loop=0;return;}
    if(elapsed<0 || elapsed>=OVA_MVP_RECORD_MS){clock.last=elapsed;clock.loop=0;return;}
    weapon=OVA_MvpEventWeaponAt(events,elapsed,initialWeapon);loopWas=clock.loop;
    /* A recorded loadout can include weapons absent on the current map. */
    if(weapon>WP_NONE && weapon<=WP_PLASMAGUN && !cg_weapons[weapon].registered)
        CG_RegisterWeapon(weapon);
    /* Refresh loop ownership on both stereo draws; dedupe one-shot events only. */
    if(weapon>WP_NONE && weapon<=WP_PLASMAGUN && OVA_MvpEventFiringAt(events,elapsed,weapon) && cg_weapons[weapon].firingSound){
        CG_LoopActorSound(ENTITYNUM_NONE,cg.refdef.vieworg,vec3_origin,cg_weapons[weapon].firingSound,id);clock.loop=weapon;
    }else clock.loop=0;
    if(clock.last==elapsed)return;old=clock.last;if(elapsed<old || elapsed-old>100)old=elapsed-1;
    for(frame=MAX(0,(old+1)/50);frame<=elapsed/50;frame++)for(event=0;event<6;event++){
        sfxHandle_t sound=0;int channel=CHAN_BODY;at=OVA_MvpEventTime(events,frame,event);
        if(at<0 || at<=old || at>elapsed)continue;word=OVA_MvpEventWord(events,frame);
        switch(event){
        case OVA_MVP_EVENT_FIRE:weapon=word>>28;channel=CHAN_WEAPON;
            if(weapon<=WP_NONE || weapon>WP_PLASMAGUN)break;
            if(!cg_weapons[weapon].registered)CG_RegisterWeapon(weapon);
            if(weapon!=WP_LIGHTNING && weapon!=WP_GAUNTLET)sound=cg_weapons[weapon].flashSound[0];
            else if(loopWas!=weapon && !playedStart){sound=cg_weapons[weapon].flashSound[0];playedStart=qtrue;}break;
        case OVA_MVP_EVENT_JUMP:sound=CG_OVAMvpCustomSound(id,"*jump1.wav");channel=CHAN_VOICE;break;
        case OVA_MVP_EVENT_TAUNT:sound=CG_OVAMvpCustomSound(id,"*taunt.wav");channel=CHAN_VOICE;break;
        case OVA_MVP_EVENT_STEP:{int foot=ci->footsteps;if(foot<0 || foot>=FOOTSTEP_TOTAL)foot=FOOTSTEP_NORMAL;sound=cgs.media.footsteps[foot][frame&3];break;}
        case OVA_MVP_EVENT_SWITCH:sound=cgs.media.selectSound;break;
        case OVA_MVP_EVENT_USE:weapon=(word>>24)&3;sound=weapon==HI_MEDKIT?cgs.media.medkitSound:weapon==HI_TELEPORTER?cgs.media.teleOutSound:cgs.media.useNothingSound;break;
        }
        if(sound){CG_StartAppearanceSound(sound,channel,ci);if(cg_debugEvents.integer)CG_Printf("OVA_MVP_AUDIO owner=%i start=%i time=%i type=%i sound=%i\n",id,start,at,event,sound);}
    }
    clock.last=elapsed;
}
static void OVA_MvpRecordedMuzzle(const ovaMvpEvents_t *events,const refEntity_t *gun,int weapon,int owner,int elapsed) {
    int at;
    if(!events || elapsed<0 || elapsed>=OVA_MVP_RECORD_MS || weapon<=WP_GAUNTLET || weapon>WP_PLASMAGUN)return;
    at=OVA_MvpEventLatest(events,elapsed,OVA_MVP_EVENT_FIRE);
    if(at<0 || elapsed-at>=50 || (int)(OVA_MvpEventWord(events,at/50)>>28)!=weapon)return;
    OVA_MvpMuzzleSprite(gun,weapon,owner,elapsed);
}
