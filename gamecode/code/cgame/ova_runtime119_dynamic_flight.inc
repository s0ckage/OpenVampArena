/* At most eight16ms slices and four contacts per slice. Sweep the complete
 * current model hull; never test players, projectiles or other cosmetic parts.
 * Drop excessive stalled wall-clock time rather than creating a catch-up spike. */
static qboolean OVA_GoreFlight(localEntity_t *le) {
    int start,end,at,stop,hit,contacts,step,contents;float damping;vec3_t target,velocity;trace_t trace;
    if(!OVA_GorePart(le) || le->pos.trType==TR_STATIONARY ||
       le->ovaGoreState==GIB_SLIDING)return qfalse;
    start=MAX(le->pos.trTime,MAX(le->startTime,le->ovaGoreFlightTime));
    if(start>=cg.time)return qtrue;
    end=cg.time;step=MAX(8,128/(int)OVA_GS(SUBSTEPS));
    if(end-start>128) {
        BG_EvaluateTrajectoryDelta(&le->pos,start,velocity);
        start=end-128;VectorCopy(le->refEntity.origin,le->pos.trBase);
        VectorCopy(velocity,le->pos.trDelta);le->pos.trTime=start;
    }
    for(at=start;at<end && le->pos.trType==TR_GRAVITY;at=stop) {
        stop=MIN(end,at+step);contacts=0;
        while(at<stop && le->pos.trType==TR_GRAVITY && contacts++<4) {
            BG_EvaluateTrajectory(&le->pos,stop,target);
            OVA_GoreTrace(le,&trace,le->refEntity.origin,target);
            if(CG_PointContents(trace.endpos,-1)&CONTENTS_NODROP){CG_FreeLocalEntity(le);return qtrue;}
            if(trace.startsolid || trace.allsolid) {
                /* Rotation/moving brush may have invalidated the previous pose.
                 * Bounded local search; never leave frozen flesh inside solid. */
                if(!OVA_PlaceGib(le,le->refEntity.origin,le->refEntity.origin)) {
                    CG_FreeLocalEntity(le);return qtrue;
                }
                BG_EvaluateTrajectoryDelta(&le->pos,at,velocity);
                VectorCopy(le->refEntity.origin,le->pos.trBase);
                VectorCopy(velocity,le->pos.trDelta);le->pos.trTime=at;
                continue;
            }
            if(trace.fraction>=1){
                OVA_BloodSegment(le,le->refEntity.origin,target,at,stop);
                VectorCopy(target,le->refEntity.origin);
                contents=CG_PointContents(target,-1);
                if(contents&(CONTENTS_WATER|CONTENTS_SLIME|CONTENTS_LAVA)) {
                    BG_EvaluateTrajectoryDelta(&le->pos,stop,velocity);
                    damping=(contents&CONTENTS_WATER)?OVA_GoreWaterDamping(le,(stop-at)/1000.0f):
                        1.0f/(1.0f+2.0f*(stop-at)/1000.0f);
                    VectorScale(velocity,damping,le->pos.trDelta);
                    if(contents&CONTENTS_WATER)VectorScale(le->angles.trDelta,damping,le->angles.trDelta);
                    VectorCopy(target,le->pos.trBase);le->pos.trTime=stop;
                }
                at=stop;break;
            }
            hit=at+(int)((stop-at)*trace.fraction);
            OVA_BloodSegment(le,le->refEntity.origin,trace.endpos,at,hit);
            le->ovaGoreContactClock=hit+1;OVA_GoreWorldContact(le,&trace);OVA_GoreReflect(le,&trace);
            if(!le->id)return qtrue; /* Invalid contact pose may retire this pooled part. */
            le->ovaGoreContactClock=0;
            at=MAX(at+1,hit);
        }
        if(at<stop && le->pos.trType==TR_GRAVITY) {
            /* Bound pathological corner contact loops without tunnelling. */
            BG_EvaluateTrajectoryDelta(&le->pos,at,velocity);
            VectorScale(velocity,0.5f,le->pos.trDelta);
            VectorCopy(le->refEntity.origin,le->pos.trBase);le->pos.trTime=stop;
        }
    }
    le->ovaGoreFlightTime=end;
    return qtrue;
}
