/* Reuse the Q3 status-head angle state; only the portrait moves, never viewheight. */
static void OVA_OwnPortraitAngles(vec3_t angles) {
    float frac;
    if(cg.headEndTime<=cg.headStartTime || cg.time<cg.headStartTime) {
        cg.headStartYaw=cg.headEndYaw=180;
        cg.headStartPitch=cg.headEndPitch=0;
        cg.headStartTime=cg.headEndTime=cg.time;
    }
    if(cg.damageTime>0 && cg.time>=cg.damageTime && cg.time-cg.damageTime<DAMAGE_TIME && cg.headStartTime<cg.damageTime) {
        cg.headStartYaw=180+cg.damageX*45;
        cg.headStartPitch=0;
        cg.headStartTime=cg.time;
        cg.headEndTime=cg.time+100+random()*2000;
        cg.headEndYaw=180+20*cos(crandom()*M_PI);
        cg.headEndPitch=5*cos(crandom()*M_PI);
    } else if(cg.time>=cg.headEndTime) {
        cg.headStartYaw=cg.headEndYaw;cg.headStartPitch=cg.headEndPitch;
        cg.headStartTime=cg.time;cg.headEndTime=cg.time+100+random()*2000;
        cg.headEndYaw=180+20*cos(crandom()*M_PI);
        cg.headEndPitch=5*cos(crandom()*M_PI);
    }
    frac=(cg.time-cg.headStartTime)/(float)(cg.headEndTime-cg.headStartTime);
    if(frac<0)frac=0;if(frac>1)frac=1;
    frac=frac*frac*(3-2*frac);
    angles[YAW]=cg.headStartYaw+(cg.headEndYaw-cg.headStartYaw)*frac;
    angles[PITCH]=cg.headStartPitch+(cg.headEndPitch-cg.headStartPitch)*frac;
}

/* Shared classical head viewport: selected cached model, no body, no world,
 * no relation-color override and no asset registration in a drawing frame. */
static void OVA_RenderPlayerPortrait(float x,float y,float w,float h,int clientNum,qboolean own,int viewFlags) {
    refdef_t view;refEntity_t head;vec3_t angles={0,180,0};clientInfo_t *ci;
    /* Dead state is represented by the scoreboard row; do not paint a
     * rectangular panel over the transparent cached head viewport. */
    float portraitScale=1.0f;
    if(clientNum<0 || clientNum>=MAX_CLIENTS)return;
    ci=&cgs.clientinfo[clientNum];if(!ci->infoValid || !ci->ovaPortraitModel)return;
    CG_AdjustFrom640(&x,&y,&w,&h);
    /* Square physical viewport also on widescreen; never stretch the head. */
    if(w>h){x+=(w-h)*.5f;w=h;}else{y+=(h-w)*.5f;h=w;}
    memset(&view,0,sizeof(view));memset(&head,0,sizeof(head));
    if(own) {
        if(cg_hudHeadAnimation.integer)OVA_OwnPortraitAngles(angles);
    } else if(cg_scoreboardHeadAnimation.integer) {
        angles[1]+=5.0f*sin(cg.time*.0012f+clientNum);
        angles[0]=2.0f*sin(cg.time*.0009f+clientNum);
    }
    AnglesToAxis(angles,head.axis);VectorCopy(ci->ovaPortraitOrigin,head.origin);
    if(own && ci->ovaPortraitOwnMesh)head.origin[2]=ci->ovaPortraitOwnZ;
    /* Tiny authored MD3 heads can otherwise sit entirely behind zNear.
     * Scale this isolated scene uniformly to preserve its projection. */
    if(head.origin[0]>0.0f && head.origin[0]<16.0f) {
        int axis;
        portraitScale=16.0f/head.origin[0];
        VectorScale(head.origin,portraitScale,head.origin);
        for(axis=0;axis<3;axis++)VectorScale(head.axis[axis],portraitScale,head.axis[axis]);
        head.nonNormalizedAxes=qtrue;
    }
    head.hModel=ci->ovaPortraitModel;head.customSkin=ci->ovaPortraitSkin;head.renderfx=RF_NOSHADOW|RF_MINLIGHT;
    head.shaderRGBA[0]=head.shaderRGBA[1]=head.shaderRGBA[2]=head.shaderRGBA[3]=255;
    view.rdflags = RDF_NOWORLDMODEL | RDF_OVA_PORTRAIT | viewFlags;
    AxisClear(view.viewaxis);view.fov_x=view.fov_y=own?27:30;
    view.x=x;view.y=y;view.width=w;view.height=h;view.time=cg.time;
    trap_R_ClearScene();trap_R_AddRefEntityToScene(&head);
    {vec3_t light={0,0,64};light[2]*=portraitScale;trap_R_AddLightToScene(light,180*portraitScale,1,1,1);}
    trap_R_RenderScene(&view);

}

static void OVA_DrawPlayerPortrait(float x,float y,float w,float h,int clientNum,qboolean scoreboard) {
    OVA_RenderPlayerPortrait(x,y,w,h,clientNum,qfalse,scoreboard ? RDF_OVA_SCOREBOARD_PORTRAIT : 0);
}
static void OVA_DrawOwnPortrait(float x,float y,float w,float h,int clientNum) {
    if(!cg_draw3dIcons.integer || !cg_drawIcons.integer)return;
    OVA_RenderPlayerPortrait(x,y,w,h,clientNum,qtrue,0);
}
