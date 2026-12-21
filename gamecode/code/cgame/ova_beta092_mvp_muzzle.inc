#include "../qcommon/ova_0974_mvp_muzzle_alignment.h"
/* One cached sprite renderer for legacy animation and verified event clips. */
static void OVA_MvpMuzzleSprite(const refEntity_t *gun,int weapon,int owner,int elapsed) {
    refEntity_t flash;
    memset(&flash,0,sizeof(flash));AxisClear(flash.axis);
    flash.reType=RT_SPRITE;flash.renderfx=RF_NOSHADOW|RF_MINLIGHT;
    flash.customShader=cgs.media.ovaMvpFlashShader;
    flash.radius=7+((elapsed/50+owner)&3);
    flash.shaderRGBA[0]=255;flash.shaderRGBA[1]=190;flash.shaderRGBA[2]=105;flash.shaderRGBA[3]=160;
    if(weapon==WP_LIGHTNING || weapon==WP_PLASMAGUN) {
        flash.customShader=cgs.media.ovaMvpOwnerFlashShader;
        CG_OVAMvpPartColor(owner,MCIDX_TORSO,flash.shaderRGBA);flash.shaderRGBA[3]=160;
        if(weapon==WP_LIGHTNING)flash.radius*=.5f;
    }
    if(!flash.customShader)return;
    CG_PositionRotatedEntityOnTag(&flash,gun,gun->hModel,"tag_flash");
    OVA_MvpAlignMuzzle(&flash,gun,weapon);
    trap_R_AddRefEntityToScene(&flash);
}
/* Replay-only presentation. The saved pose already contains native attack
 * frames; old recordings work without changing their900-byte protocol/file.
 * No live cg_muzzleFlash gate, CVAR write, shot event, sound or world effect. */
static void OVA_MvpMuzzle(const clientInfo_t *ci,const refEntity_t *torso,
                          const refEntity_t *gun,int weapon,int owner,int elapsed) {
    const animation_t *attack=&ci->animations[TORSO_ATTACK];
    float frame,phase;int first;
    if(weapon<=WP_GAUNTLET || weapon>=WP_NUM_WEAPONS || weapon==WP_GRAPPLING_HOOK ||
       attack->numFrames<1)return;
    first=attack->firstFrame;
    if(torso->oldframe<first || torso->oldframe>=first+attack->numFrames ||
       torso->frame<first || torso->frame>=first+attack->numFrames)return;
    frame=torso->oldframe+(torso->frame-torso->oldframe)*(1-torso->backlerp)-first;
    if(attack->reversed)frame=attack->numFrames-1-frame;
    phase=frame*MAX(1,attack->frameLerp);
    if(weapon!=WP_LIGHTNING && phase>60)return;
    OVA_MvpMuzzleSprite(gun,weapon,owner,elapsed);
}
