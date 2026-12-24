#include "../qcommon/ova_taunt_pose.h"
#define OVA_MVP_POSE_TYPES_ONLY
#include "ova_beta090_mvp_pose.h"
#undef OVA_MVP_POSE_TYPES_ONLY
#include "ova_mvp_taunt_selection.h"
/* MVP presentation uses already registered player parts, native animation.cfg
 * and native tag attachment. No model registration, filesystem work, world
 * entities, gameplay simulation or client statistics in the draw path. */
static void OVA_MvpAnimation(refEntity_t *part,const animation_t *anim,int elapsed) {
    int frame,next,count=anim->numFrames,loop,step=MAX(1,anim->frameLerp);
    float fraction;
    if(count<1){part->frame=part->oldframe=0;return;}
    loop=MAX(0,MIN(count,anim->loopFrames));
    elapsed=MAX(0,elapsed);frame=elapsed/step;fraction=(elapsed%step)/(float)step;
    if(frame>=count)frame=loop>0?count-loop+(frame-count)%loop:count-1;
    next=frame+1;
    if(next>=count)next=loop>0?count-loop:count-1;
    if(anim->reversed){frame=count-1-frame;next=count-1-next;}
    part->oldframe=anim->firstFrame+frame;part->frame=anim->firstFrame+next;
    part->backlerp=1-fraction;
}
static void OVA_MvpPoseAngles(vec3_t axis[3],int yawA,int yawB,int pitchA,int pitchB,float fraction) {
    vec3_t angle={0,0,0};
    angle[YAW]=LerpAngle(yawA*360.0f/256,yawB*360.0f/256,fraction);
    angle[PITCH]=LerpAngle(pitchA*360.0f/256,pitchB*360.0f/256,fraction);
    AnglesToAxis(angle,axis);
}
static void OVA_MvpTauntTorso(refEntity_t *torso,const clientInfo_t *ci,int anim,int elapsed,int weapon) {
    int offset=0;
    if(OVA_TAUNT_IS_ANIM(anim)) {
        if(!ci->ovaTauntTorsoModel) anim=ci->ovaIntegratedTauntModel ?
            (weapon==WP_GAUNTLET?TORSO_STAND2:TORSO_STAND) : TORSO_GESTURE;
        else {
            torso->hModel=ci->ovaTauntTorsoModel;
            if(weapon==WP_GAUNTLET)offset=ci->ovaTauntGauntletOffset;
        }
    }
    BG_SampleTaunt(&ci->animations[anim],elapsed,anim==TORSO_OVA_DANCE,offset,
        &torso->oldframe,&torso->frame,&torso->backlerp);
}

/* Integrated torsos live in the lower mesh. A recorded gesture can end
 * before its last authored sample (4 s recording, up to 4.9 s animation).
 * Ease the sampled phase back to the neutral endpoint at both cuts. */
static int OVA_MvpIntegratedPhase(const ovaMvpAnimations_t *ids,int elapsed,int anim,int phase,int duration) {
    int first=elapsed/OVA_MVP_POSE_STEP, last=first+1;
    float ramp;
    while(first>0 && OVA_MvpTauntId(ids,first-1)==anim) --first;
    while(last<OVA_MVP_POSE_FRAMES && last*OVA_MVP_POSE_STEP<OVA_MVP_RECORD_MS &&
          OVA_MvpTauntId(ids,last)==anim) ++last;
    ramp=Com_Clamp(0,1,MIN(elapsed-first*OVA_MVP_POSE_STEP,last*OVA_MVP_POSE_STEP-elapsed)/250.0f);
    /* Pick one endpoint per continuous gesture, even when the phase
     * crosses the midpoint during the release interval. */
    ramp=ramp*ramp*(3-2*ramp);
    if (last*OVA_MVP_POSE_STEP-elapsed<250 &&
        phase+last*OVA_MVP_POSE_STEP-elapsed>duration/2)
        return duration-1-(int)((duration-1-phase)*ramp);
    return (int)(phase*ramp);
}
static int OVA_MvpRecordedPose(refEntity_t *legs,refEntity_t *torso,refEntity_t *head,
    const clientInfo_t *ci,const ovaMvpPose_t *pose,const ovaMvpAnimations_t *ids,int elapsed,int weapon,int *renderTaunt,int *tauntPhase) {
    ovaMvpPoseFrame_t a,b;int sample,taunt;float fraction;
    elapsed=MAX(0,MIN(4999,elapsed));sample=elapsed/OVA_MVP_POSE_STEP;
    OVA_MvpPoseUnpack(&a,pose->frames[sample]);
    OVA_MvpPoseUnpack(&b,pose->frames[MIN(sample+1,OVA_MVP_POSE_FRAMES-1)]);
    fraction=(elapsed%OVA_MVP_POSE_STEP)/(float)OVA_MVP_POSE_STEP;
    legs->oldframe=a.legsFrame;legs->frame=b.legsFrame;legs->backlerp=1-fraction;
    taunt=OVA_MvpTauntId(ids,sample);
    if(taunt) {
        if(taunt==TORSO_OVA_OFFENSIVE && elapsed<OVA_MVP_RECORD_MS) {
            int phase=MIN(OVA_MvpTauntDuration(taunt)-1,a.torsoFrame*OVA_MVP_TAUNT_PHASE_STEP+elapsed%OVA_MVP_POSE_STEP);
            if(ci->ovaIntegratedTauntModel)
                phase=OVA_MvpIntegratedPhase(ids,elapsed,taunt,phase,OVA_MvpTauntDuration(taunt));
            OVA_MvpTauntTorso(torso,ci,taunt,phase,weapon?weapon:a.weapon);
            *renderTaunt=taunt;*tauntPhase=phase;
        } else OVA_MvpAnimation(torso,&ci->animations[TORSO_STAND],elapsed);
    } else {
        torso->oldframe=a.torsoFrame;
        torso->frame=OVA_MvpTauntId(ids,MIN(sample+1,OVA_MVP_POSE_FRAMES-1))?a.torsoFrame:b.torsoFrame;
        torso->backlerp=1-fraction;
    }
    OVA_MvpPoseAngles(legs->axis,a.legsYaw,b.legsYaw,0,0,fraction);
    OVA_MvpPoseAngles(torso->axis,a.torsoYaw,b.torsoYaw,a.torsoPitch,b.torsoPitch,fraction);
    OVA_MvpPoseAngles(head->axis,a.headYaw,b.headYaw,a.headPitch,b.headPitch,fraction);
    legs->origin[2]+=a.jump+(b.jump-a.jump)*fraction;
    return a.weapon;
}
/* Fit registered geometry, not a guessed common model size. Cache the
 * complete assembled body envelope once per presentation; color-only changes
 * never register models or add render submissions. The camera stays fixed
 * throughout the clip, including the recorded jump envelope. */
#include "ova_rx096_mvp_framing.h"
static void OVA_MvpFitModel(refEntity_t *legs,refEntity_t *torso,refEntity_t *head,
    refdef_t *view,const ovaMvpPose_t *pose,const clientInfo_t *ci,int id,int start) {
    static ovaMvpFraming_t frame;static int previousId=-1;static const ovaMvpPose_t *previousPose;
    float jump=legs->origin[2];
    if(previousId!=id || previousPose!=pose){frame.valid=qfalse;previousId=id;previousPose=pose;}
    OVA_MvpFrameParts(&frame,legs,torso,head,view,start,1,jump,
        ci->ovaTauntLowerModel?ci->ovaTauntLowerModel:ci->legsModel,
        ci->ovaTauntTorsoModel?ci->ovaTauntTorsoModel:ci->torsoModel);
}
#include "ova_beta092_mvp_muzzle.inc"
#include "ova_rx096_mvp_playback.inc"
static qboolean OVA_DrawMvpModel(float x,float y,float w,float h,int id,int start) {
    clientInfo_t *ci;refdef_t view;refEntity_t legs,torso,head,gun,barrel;
    const ovaMvpPose_t *pose;const ovaMvpEvents_t *events;const ovaMvpAnimations_t *ids;
    vec3_t angles={0,180,0},light={60,-30,80};int elapsed,taunt,duration,sequence,weapon=WP_MACHINEGUN,renderTaunt=0,tauntPhase=0;
    if(!cg.snap || id<0 || id>=MAX_CLIENTS)return qfalse;ci=CG_OVAMvpAppearance(id);if(!ci)return qfalse;
    if(!ci->infoValid || ci->deferred || !ci->legsModel || !ci->torsoModel || !ci->headModel)return qfalse;
    elapsed=MAX(0,MIN(MAX(OVA_ROUND_MVP_MS,OVA_MATCH_MVP_MS),cg.time-start));
    memset(&view,0,sizeof(view));memset(&legs,0,sizeof(legs));
    memset(&torso,0,sizeof(torso));memset(&head,0,sizeof(head));
    legs.hModel=ci->legsModel;legs.customSkin=ci->legsSkin;
    torso.hModel=ci->torsoModel;torso.customSkin=ci->torsoSkin;
    head.hModel=ci->headModel;head.customSkin=ci->headSkin;
    legs.renderfx=torso.renderfx=head.renderfx=RF_NOSHADOW|RF_MINLIGHT;
    CG_OVAMvpPartColor(id,MCIDX_LEGS,legs.shaderRGBA);
    CG_OVAMvpPartColor(id,MCIDX_TORSO,torso.shaderRGBA);
    CG_OVAMvpPartColor(id,MCIDX_HEAD,head.shaderRGBA);
    AnglesToAxis(angles,legs.axis);AxisClear(torso.axis);AxisClear(head.axis);
    pose=CG_OVAMvpPoseForPlayer(id,start,ci->modelName,&ids);
    if (pose && !OVA_MvpCanPresentClip(ids)) pose=NULL;
    events=pose?CG_OVAMvpEventsForPlayer(id,start,ci->modelName):NULL;
    /* Fit the complete body and recorded jump envelope to the physical
     * viewport. A fixed distance with a narrowing vertical FOV cut off feet
     * at widescreen aspect ratios. Keep this camera fixed for the whole clip. */
    CG_AdjustFrom640(&x,&y,&w,&h);if(w<=0 || h<=0)return qfalse;
    view.x=x;view.y=y;view.width=w;view.height=h;view.time=cg.time;
    view.rdflags=RDF_NOWORLDMODEL;AxisClear(view.viewaxis);view.fov_x=40;
    view.fov_y=atan2(tan(view.fov_x*M_PI/360)*h,w)*360/M_PI;
    VectorClear(legs.origin);
    OVA_MvpAnimation(&legs,&ci->animations[LEGS_IDLE],elapsed);
    sequence=pose ? elapsed : MAX(0,elapsed-OVA_MVP_PLAYBACK_LEAD_MS);
    taunt=OVA_MvpFallbackTaunt(start,id);
    duration=taunt==TORSO_GESTURE?ci->animations[taunt].numFrames*MAX(1,ci->animations[taunt].frameLerp):OVA_MvpTauntDuration(taunt);
    if(pose){
        ovaMvpPoseFrame_t initial;
        if(events){
            OVA_MvpPoseUnpack(&initial,pose->frames[0]);
            weapon=OVA_MvpEventWeaponAt(events,sequence,initial.weapon);
            OVA_MvpRecordedPose(&legs,&torso,&head,ci,pose,ids,sequence,weapon,&renderTaunt,&tauntPhase);
            OVA_MvpRecordedAudio(events,ci,id,start,sequence,initial.weapon);
        } else weapon=OVA_MvpRecordedPose(&legs,&torso,&head,ci,pose,ids,sequence,0,&renderTaunt,&tauntPhase);
    } else if(elapsed>=OVA_MVP_PLAYBACK_LEAD_MS && sequence<duration){
        OVA_MvpTauntTorso(&torso,ci,taunt,sequence,weapon);
        renderTaunt=taunt;tauntPhase=sequence;
    } else OVA_MvpAnimation(&torso,&ci->animations[TORSO_STAND],elapsed);
    if ((!pose || OVA_MvpDanceLowerAllowed(pose,ids,&ci->animations[LEGS_IDLE],sequence)) &&
        OVA_TauntIdleFrames(&ci->animations[LEGS_IDLE], &legs) && fabs(legs.origin[2]) < .01f)
        OVA_ApplyLowerTaunt(&legs, &torso, ci->ovaTauntTorsoModel, ci->ovaTauntLowerModel,
                &ci->animations[TORSO_OVA_DANCE], ci->ovaTauntGauntletOffset);
    OVA_RestoreIntegratedDanceAttachments(&torso,&legs,ci->ovaIntegratedTauntModel,
        renderTaunt,ci->legsModel,ci->torsoModel,ci->ovaTauntTorsoModel,ci->ovaTauntLowerModel,
        &ci->animations[weapon==WP_GAUNTLET?TORSO_STAND2:TORSO_STAND]);
    if (!OVA_ApplyIntegratedTaunt(&legs,&torso,renderTaunt,tauntPhase,BG_TauntDuration(renderTaunt),
        ci->legsModel,ci->ovaTauntLowerModel,ci->ovaIntegratedTauntModel?trap_OVA_IntegratedTauntTag:0))
        CG_PositionRotatedEntityOnTag(&torso,&legs,legs.hModel,"tag_torso");
    CG_PositionRotatedEntityOnTag(&head,&torso,torso.hModel,"tag_head");

    OVA_MvpFitModel(&legs,&torso,&head,&view,pose,ci,id,start);
    /* A saved MVP clip can use a weapon the current map has not registered. */
    if (weapon > WP_NONE && weapon < WP_NUM_WEAPONS && !cg_weapons[weapon].registered)
        CG_RegisterWeapon(weapon);
    trap_R_ClearScene();trap_R_AddRefEntityToScene(&legs);trap_R_AddRefEntityToScene(&torso);trap_R_AddRefEntityToScene(&head);
    if(weapon>WP_NONE && weapon<WP_NUM_WEAPONS && cg_weapons[weapon].weaponModel) {
        memset(&gun,0,sizeof(gun));AxisClear(gun.axis);gun.hModel=cg_weapons[weapon].weaponModel;
        gun.renderfx=RF_NOSHADOW|RF_MINLIGHT;memset(gun.shaderRGBA,255,4);
        CG_PositionWorldWeaponOnTag(&gun,&torso);trap_R_AddRefEntityToScene(&gun);
        if(events)OVA_MvpRecordedMuzzle(events,&gun,weapon,id,sequence);
        else if(pose)OVA_MvpMuzzle(ci,&torso,&gun,weapon,id,sequence);
        if(cg_weapons[weapon].barrelModel) {
            vec3_t spin = {0, 0, 0};
            memset(&barrel,0,sizeof(barrel));
            if (events) {
                ovaMvpPoseFrame_t initial;
                OVA_MvpPoseUnpack(&initial,pose->frames[0]);
                /* Like the live weapon, spin around tag_barrel's local X. */
                spin[ROLL] = OVA_MvpBarrelAt(events,sequence,initial.weapon,weapon);
            }
            AnglesToAxis(spin,barrel.axis);
            barrel.hModel=cg_weapons[weapon].barrelModel;
            barrel.renderfx=gun.renderfx;memcpy(barrel.shaderRGBA,gun.shaderRGBA,4);
            CG_PositionRotatedEntityOnTag(&barrel,&gun,cg_weapons[weapon].weaponModel,"tag_barrel");
            trap_R_AddRefEntityToScene(&barrel);
        }
    }
    trap_R_AddLightToScene(light,220,1,1,1);trap_R_RenderScene(&view);
    return qtrue;
}
/* One card for round/match: first eight frozen fields have the same existing
 * meaning. The portrait/name ownership guard rejects a recycled client slot. */
/* Existing server-frozen fields only. Shared original-font/header primitives;
 * no world entities, model/weapon registration, request or selection here. */
static const char *OVA_MvpWeaponName(int weapon) {
    static const char *names[]={"-","GAUNTLET","MACHINEGUN","SHOTGUN","GRENADE","ROCKET","LIGHTNING","RAILGUN","PLASMA","BFG","GRAPPLE","NAILGUN","PROX MINE","CHAINGUN"};
    return weapon>0 && weapon<(int)(sizeof(names)/sizeof(names[0]))?names[weapon]:"-";
}
static void OVA_DrawMvpCard(int id,const char *name,const ovaPreparedName_t *display,const int *m,int start,const char *title) {
    char text[96];
    qboolean match=!strcmp(title,"MATCH MVP"),model=qfalse;
    vec4_t plate={.012f,.012f,.016f,.82f},wine={.298f,.027f,.082f,.94f};
    vec4_t muted={.714f,.714f,.737f,1};
    const float nameShift = -18.0f * ( 1.0f - OVA_PanelEntrance( start ) );
    OVA_PanelHeader( title, start, match ? OVA_PANEL_MATCH : OVA_PANEL_ROUND );
    OVA_HudRect(53,106,174,286,plate);
    /* Preserve the frozen identity guard and current own-appearance cache. */
    if(id>=0 && id<MAX_CLIENTS && cgs.clientinfo[id].infoValid) {
        if (!strcmp(cgs.clientinfo[id].ovaPlainName,name)) {
            model = OVA_DrawMvpModel(OVA_HudX(55),108,170*OVA_HudWidthScale(),238,id,start);
        }
    }
    if(!model)OVA_ScoreText(140,202,"MODEL UNAVAILABLE",muted,11,158,1);
    OVA_HudRect(61 + nameShift,350,158,29,wine);
    {
        const float cell = 7 * OVA_HudWidthScale();
        const int limit = 150 / 7;
        int effects=OL_NameEffects();
        int width=effects?display->width:display->counts[OVA_NAME_STATIC_SLOT];
        float left=OVA_HudX(140+nameShift)-MIN(limit,width)*cell*.5f;
        if(effects)CG_DrawPreparedName(left,358,display,ovaWhite,cell,14,limit);
        else CG_DrawStaticName(left,358,display,ovaWhite,cell,14,limit);
    }
    OVA_ScoreText(255,122,"TOTAL DMG",muted,12,164,0);
    Com_sprintf(text,sizeof(text),"%i",m[1]);OVA_ScoreText(255,146,text,ovaWhite,36,match?154:220,0);
    OVA_ScoreText(571,122,"KILLS",muted,12,96,2);
    Com_sprintf(text,sizeof(text),"%i",m[0]);OVA_ScoreText(571,146,text,ovaWhite,36,96,2);
    if(match) {
        OVA_ScoreText(438,124,"ROUND MVPS",muted,11,96,1);
        Com_sprintf(text,sizeof(text),"%i",m[8]);OVA_ScoreText(438,150,text,ovaWhite,26,96,1);
    }
}
