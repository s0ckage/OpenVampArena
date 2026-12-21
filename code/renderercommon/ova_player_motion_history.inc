typedef struct {
    unsigned frame;
    int time;
    qhandle_t model;
    qboolean teleport;
    vec3_t origin;
    vec3_t axis[3];
} playerMotionSample_t;

static playerMotionSample_t playerMotionHistory[2][RF_OVA_MOTION_ID_MASK + 1];

void R_ClearPlayerMotionHistory( void ) {
    Com_Memset( playerMotionHistory, 0, sizeof(playerMotionHistory) );
}

static void R_UpdatePlayerMotionHistory( void ) {
    const unsigned frame = (unsigned)tr.frameCount;
    int i;

    for ( i = 0; i < tr.refdef.num_entities; ++i ) {
        trRefEntity_t *entity = &tr.refdef.entities[i];
        playerMotionSample_t *current, *previous;
        vec3_t movement;
        if ( !entity->playerMotionId || (entity->e.renderfx & (RF_DEPTHHACK | RF_FIRST_PERSON | RF_THIRD_PERSON)) )
            continue;

        current = &playerMotionHistory[frame & 1][entity->playerMotionId];
        previous = &playerMotionHistory[(frame - 1) & 1][entity->playerMotionId];
        if ( previous->model == entity->e.hModel && previous->frame == frame - 1 && !(tr.refdef.rdflags & RDF_OVA_CAMERA_CUT) &&
             previous->teleport == entity->playerMotionTeleport &&
             tr.refdef.time >= previous->time && tr.refdef.time - (double)previous->time <= 100.0 ) {
            VectorSubtract( entity->e.origin, previous->origin, movement );
            if ( VectorLengthSquared( movement ) <= Square(128.0f) ) {
                entity->hasPreviousPlayerTransform = qtrue;
                VectorCopy( previous->origin, entity->previousPlayerOrigin );
                Com_Memcpy( entity->previousPlayerAxis, previous->axis, sizeof(previous->axis) );
            }
        }

        // Shell and outline submissions reuse the identity. Preserve the base model pose.
        if ( current->frame == frame && current->model )
            continue;
        current->frame = frame;
        current->time = tr.refdef.time;
        current->model = entity->e.hModel;
        current->teleport = entity->playerMotionTeleport;
        VectorCopy( entity->e.origin, current->origin );
        Com_Memcpy( current->axis, entity->e.axis, sizeof(current->axis) );
    }
}
