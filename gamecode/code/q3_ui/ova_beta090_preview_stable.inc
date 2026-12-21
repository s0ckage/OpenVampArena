/* UI only. Build one envelope at model selection, not from the current pose.
 * Existing cached MD3 frame bounds and renderer tags; no draw-time file IO. */
static void OVA_PreviewUnion(vec3_t mins,vec3_t maxs,const vec3_t lo,const vec3_t hi) {
    int i;for(i=0;i<3;i++){if(lo[i]<mins[i])mins[i]=lo[i];if(hi[i]>maxs[i])maxs[i]=hi[i];}
}
static qboolean OVA_PreviewFrameAllowed(const playerInfo_t *pi,qhandle_t model,int frame) {
    int a,first,last,any=0;
    if(model==pi->legsModel){first=LEGS_WALKCR;last=LEGS_TURN;}
    else if(model==pi->torsoModel){first=TORSO_GESTURE;last=TORSO_STAND2;}
    else return qtrue;
    /* Player selectors only present their fixed weapon idle pose. Controls retain
     * the complete weapon/animation envelope for their interactive actions. */
    if(pi->ovaPreviewIdleOnly)first=last=model==pi->legsModel?LEGS_IDLE:TORSO_STAND;
    for(a=first;a<=last;a++)if(pi->animations[a].numFrames>0) {
        any=1;
        if(frame>=pi->animations[a].firstFrame && frame<pi->animations[a].firstFrame+pi->animations[a].numFrames)return qtrue;
    }
    /* Unavailable/corrupt animation metadata retains the renderer fallback.
     * Death poses are not used by the actual preview controls. */
    return !any && frame==0;
}
static int OVA_PreviewAllFrames(const playerInfo_t *pi,qhandle_t model,vec3_t mins,vec3_t maxs) {
    int k,i,j,found=0;
    trap_R_ModelBounds(model,mins,maxs);
    for(k=0;k<OVA_PREVIEW_MODELS;k++)if(ovaPreviewBounds[k].model==model) {
        ovaPreviewBounds_t *cache=&ovaPreviewBounds[k];
        for(i=0;i<cache->count;i++)if(OVA_PreviewFrameAllowed(pi,model,i)) {
            for(j=0;j<3;j++) {
                if(!found || cache->bounds[i][0][j]<mins[j])mins[j]=cache->bounds[i][0][j];
                if(!found || cache->bounds[i][1][j]>maxs[j])maxs[j]=cache->bounds[i][1][j];
            }
            found=1;
        }
        return cache->count;
    }
    return 1;
}
static void OVA_PreviewAllTags(const playerInfo_t *pi,qhandle_t model,int count,const char *tag,const vec3_t lo,const vec3_t hi,vec3_t mins,vec3_t maxs) {
    vec3_t point;orientation_t pose;int i,j,corner,sample,found=0;

    for(i=0;i<count;i++)if(OVA_PreviewFrameAllowed(pi,model,i))for(sample=0;sample<2;sample++) {
        /* Include adjacent-frame blends, not just tag endpoints. */
        /* UI_CM_LERPTAG fills pose but the engine UI syscall returns zero even
         * on success. Consume the transform, like UI_PositionEntityOnTag.
         * Missing tags are already returned as identity at the parent origin. */
        trap_CM_LerpTag(&pose,model,i,OVA_PreviewFrameAllowed(pi,model,(i+1)%count)?(i+1)%count:i,sample?0.5f:0,tag);
        found=1;
        for(corner=0;corner<8;corner++) {
            VectorCopy(pose.origin,point);
            for(j=0;j<3;j++)VectorMA(point,(corner&(1<<j))?hi[j]:lo[j],pose.axis[j],point);
            OVA_PreviewUnion(mins,maxs,point,point);
        }
    }
    if(!found)OVA_PreviewUnion(mins,maxs,lo,hi); /* same parent-origin fallback as drawing */
}
static void OVA_PreviewStableEnvelope(playerInfo_t *pi) {
    vec3_t lowerMin,lowerMax,upperMin,upperMax,headMin,headMax,weaponMin,weaponMax,lo,hi;
    vec3_t point;orientation_t tag;playerInfo_t weapon;float radius,xy,length;int w,i,corner,legsFrames,torsoFrames;
    if(!pi->legsModel || !pi->torsoModel || !pi->headModel)return;
    legsFrames=OVA_PreviewAllFrames(pi,pi->legsModel,lowerMin,lowerMax);
    torsoFrames=OVA_PreviewAllFrames(pi,pi->torsoModel,upperMin,upperMax);
    OVA_PreviewAllFrames(pi,pi->headModel,headMin,headMax);
    OVA_PreviewAllTags(pi,pi->torsoModel,torsoFrames,"tag_head",headMin,headMax,upperMin,upperMax);
    VectorSet(weaponMin,0,0,0);VectorSet(weaponMax,0,0,0);
    memset(&weapon,0,sizeof(weapon));
    for(w=WP_GAUNTLET;w<WP_NUM_WEAPONS;w++) {
        if(pi->ovaPreviewIdleOnly && w!=pi->currentWeapon)continue;
        UI_PlayerInfo_SetWeapon(&weapon,w);
        if(!weapon.weaponModel)continue;
        trap_R_ModelBounds(weapon.weaponModel,lo,hi);OVA_PreviewUnion(weaponMin,weaponMax,lo,hi);
        if(weapon.barrelModel) {
            trap_CM_LerpTag(&tag,weapon.weaponModel,0,0,0,"tag_barrel");
            trap_R_ModelBounds(weapon.barrelModel,lo,hi);radius=0;
            for(corner=0;corner<8;corner++) {
                for(i=0;i<3;i++)point[i]=(corner&(1<<i))?hi[i]:lo[i];
                length=VectorLength(point);if(length>radius)radius=length;
            }
            /* Barrel spin must not change framing, whichever authored axis. */
            for(i=0;i<3;i++){lo[i]=tag.origin[i]-radius;hi[i]=tag.origin[i]+radius;}
            OVA_PreviewUnion(weaponMin,weaponMax,lo,hi);
        }
    }
    OVA_PreviewAllTags(pi,pi->torsoModel,torsoFrames,"tag_weapon",weaponMin,weaponMax,upperMin,upperMax);
    OVA_PreviewAllTags(pi,pi->legsModel,legsFrames,"tag_torso",upperMin,upperMax,lowerMin,lowerMax);
    xy=0;
    for(corner=0;corner<4;corner++) {
        point[0]=(corner&1)?lowerMax[0]:lowerMin[0];point[1]=(corner&2)?lowerMax[1]:lowerMin[1];point[2]=0;
        length=VectorLength(point);if(length>xy)xy=length;
    }
    /* Complete Z-axis rotation shares one camera. No weapon/pose-driven zoom. */
    VectorSet(pi->ovaPreviewMin,-xy,-xy,lowerMin[2]);
    VectorSet(pi->ovaPreviewMax,xy,xy,lowerMax[2]);pi->ovaPreviewFramed=qtrue;
}
void UI_PlayerInfo_FitIdlePreview(playerInfo_t *pi) {
    pi->ovaPreviewIdleOnly=qtrue;
    OVA_PreviewStableEnvelope(pi);
}
static qboolean OVA_PreviewPointerFree(void) {
    menuframework_s *menu=uis.activemenu;menucommon_s *item;int i;
    if(!menu)return qtrue;
    for(i=0;i<menu->nitems;i++) {
        item=menu->items[i];if(!item || (item->flags&(QMF_INACTIVE|QMF_HIDDEN|QMF_GRAYED)))continue;
        if(UI_CursorInRect(item->left,item->top,item->right-item->left+1,item->bottom-item->top+1))return qfalse;
    }
    return qtrue;
}
qboolean UI_OVAPreviewClick(float x,float y,float w,float h,int key) {
    return (key==K_MOUSE1 || key==K_MOUSE2) && UI_CursorInRect(x-16,y,w+32,h) && OVA_PreviewPointerFree();
}
void UI_DrawPlayerArrows(float x,float y,float w,float h,const playerInfo_t *pi) {
    float middle=y+h*.5f-8;
    if (!pi->legsModel || !pi->torsoModel || !pi->headModel || !pi->animations[0].numFrames) return;
    UI_DrawString(x+2,middle,"<",UI_SMALLFONT,color_white);
    UI_DrawString(x+w-12,middle,">",UI_SMALLFONT,color_white);
}

static void OVA_PreviewDrag(playerInfo_t *pi,float x,float y,float w,float h) {
    qboolean left=trap_Key_IsDown(K_MOUSE1),right=trap_Key_IsDown(K_MOUSE2),down=left||right;
    float middle=y+h*.5f-8,mouseX=UI_OVACursorPixelX();
    if(down && !pi->ovaPreviewMouseDown && OVA_PreviewPointerFree() && UI_CursorInRect(x-16,y,w+32,h)) {
        qboolean leftArrow=UI_CursorInRect(x,middle-4,14,24);
        qboolean rightArrow=UI_CursorInRect(x+w-14,middle-4,14,24);
        if(right || leftArrow || rightArrow) {
            int direction=right || rightArrow?1:-1;
            pi->ovaPreviewYaw=AngleNormalize180(pi->ovaPreviewYaw+direction*15);
        } else {
            pi->ovaPreviewDragging=qtrue;
            pi->ovaPreviewMouseX=mouseX; /* No jump on capture. */
        }
    }
    if(!left || right)pi->ovaPreviewDragging=qfalse;
    if(pi->ovaPreviewDragging && mouseX!=pi->ovaPreviewMouseX)
        pi->ovaPreviewYaw=AngleNormalize180(pi->ovaPreviewYaw+mouseX-pi->ovaPreviewMouseX);
    pi->ovaPreviewMouseX=mouseX;pi->ovaPreviewMouseDown=down;
}
