#ifndef OVA_RX096_MVP_FRAMING_H
#define OVA_RX096_MVP_FRAMING_H
/* Same large body framing in recording and in-game card.
 * Own rendered player parts only. Cache once per model/presentation; no IO. */
#ifndef OVA_MVP_FRAME_LERPTAG
#define OVA_MVP_FRAME_LERPTAG trap_R_LerpTag
#define OVA_MVP_FRAME_DEFAULT_TAG
#endif
#define OVA_MVP_FRAME_MIN(a,b) ((a)<(b)?(a):(b))
#define OVA_MVP_FRAME_MAX(a,b) ((a)>(b)?(a):(b))
typedef struct {qhandle_t models[3];int token,room;vec3_t low,high;qboolean valid;} ovaMvpFraming_t;
static void OVA_MvpFrameParts(ovaMvpFraming_t *cache,refEntity_t *legs,refEntity_t *torso,refEntity_t *head,
                             refdef_t *view,int token,int jumpRoom,float jump,qhandle_t referenceLower,qhandle_t referenceUpper) {
    refEntity_t *parts[3],reference[3];qhandle_t model[3];vec3_t base,mins,maxs,p,shift;int i,j,k,corner;float radius=0;
    parts[0]=legs;parts[1]=torso;parts[2]=head;VectorCopy(legs->origin,base);
    model[0]=referenceLower?referenceLower:legs->hModel;
    model[1]=referenceUpper?referenceUpper:torso->hModel;model[2]=head->hModel;
    if(!cache->valid || cache->token!=token || cache->room!=jumpRoom ||
       cache->models[0]!=model[0] || cache->models[1]!=model[1] || cache->models[2]!=model[2]) {
        /* Frame one stable assembled reference, not whichever native/death
         * bounds or active Dance companion happened to draw first. This also
         * makes re-recording and saved-slot playback use the same camera. */
        memset(reference,0,sizeof(reference));
        for(i=0;i<3;i++){reference[i].hModel=model[i];AxisClear(reference[i].axis);}
        for(i=1;i<3;i++){
            orientation_t tag;
            VectorCopy(reference[i-1].origin,reference[i].origin);
            AxisCopy(reference[i-1].axis,reference[i].axis);
            if(OVA_MVP_FRAME_LERPTAG(&tag,model[i-1],0,0,1,i==1?"tag_torso":"tag_head")){
                VectorCopy(reference[i-1].origin,reference[i].origin);
                for(j=0;j<3;j++)for(k=0;k<3;k++)
                    reference[i].origin[k]+=tag.origin[j]*reference[i-1].axis[j][k];
                MatrixMultiply(tag.axis,reference[i-1].axis,reference[i].axis);
            }
        }
        VectorSet(cache->low,1e6f,1e6f,1e6f);VectorSet(cache->high,-1e6f,-1e6f,-1e6f);
        for(i=0;i<3;i++){
            cache->models[i]=model[i];trap_R_ModelBounds(model[i],mins,maxs);
            for(corner=0;corner<8;corner++){
                VectorCopy(reference[i].origin,p);
                for(j=0;j<3;j++)for(k=0;k<3;k++)p[k]+=reference[i].axis[j][k]*((corner&(1<<j))?maxs[j]:mins[j]);
                for(j=0;j<3;j++){cache->low[j]=OVA_MVP_FRAME_MIN(cache->low[j],p[j]);cache->high[j]=OVA_MVP_FRAME_MAX(cache->high[j],p[j]);}
            }
        }
        if(jumpRoom){
            for(corner=0;corner<4;corner++){float x=corner&1?cache->high[0]:cache->low[0],y=corner&2?cache->high[1]:cache->low[1];radius=OVA_MVP_FRAME_MAX(radius,sqrt(x*x+y*y));}
            cache->low[0]=cache->low[1]=-radius;cache->high[0]=cache->high[1]=radius;
        }
        for(j=0;j<3;j++){cache->low[j]-=4;cache->high[j]+=4;}
        cache->token=token;cache->room=jumpRoom;cache->valid=qtrue;
    }
    shift[0]=OVA_MVP_FRAME_MAX((cache->high[1]-cache->low[1])*.5f/tan(view->fov_x*M_PI/360),
                 (cache->high[2]-cache->low[2])*.5f/tan(view->fov_y*M_PI/360))-cache->low[0]+6;
    shift[1]=-(cache->low[1]+cache->high[1])*.5f;shift[2]=-(cache->low[2]+cache->high[2])*.5f;
    for(i=0;i<3;i++){VectorSubtract(parts[i]->origin,base,parts[i]->origin);VectorAdd(parts[i]->origin,shift,parts[i]->origin);parts[i]->origin[2]+=jump;}
    /* Follow the recorded vertical translation instead of shrinking the
     * whole body to reserve another 64 units. Pose/jump samples stay intact;
     * only this isolated preview camera follows the model. */
    view->vieworg[2]+=jump;
}
#ifdef OVA_MVP_FRAME_DEFAULT_TAG
#undef OVA_MVP_FRAME_LERPTAG
#undef OVA_MVP_FRAME_DEFAULT_TAG
#endif
#undef OVA_MVP_FRAME_MIN
#undef OVA_MVP_FRAME_MAX
#endif
