/* The renderer reports the authored animation envelope. It is suitable for
 * the flight broad phase, but has empty space beneath many poses. Cache the
 * vertices of the registered gore MD3s for exact contact during settling.
 * Extra or replacement models without this layout keep the ordinary hull. */
#define OVA_GIB_MESH_COUNT 15
#define OVA_GIB_MESH_FRAMES 32
#define OVA_GIB_MESH_VERTICES 48

typedef struct {
    qhandle_t model;
    int frames, vertices;
    short points[OVA_GIB_MESH_FRAMES][OVA_GIB_MESH_VERTICES][3];
} ovaGibMesh_t;

static ovaGibMesh_t ovaGibMeshes[OVA_GIB_MESH_COUNT];

qhandle_t OVA_RegisterGibModel(const char *path) {
    static union {
        md3Header_t align;
        byte bytes[16384];
    } data;
    const qhandle_t model = trap_R_RegisterModel(path);
    const md3Header_t *header;
    const md3Surface_t *surface;
    const md3XyzNormal_t *points;
    ovaGibMesh_t *mesh = NULL;
    fileHandle_t file;
    int i, frame, vertex, axis, size, offset, end, xyz, frames, vertices;

    if (!model) return model;
    for (i = 0; i < OVA_GIB_MESH_COUNT; ++i) {
        if (ovaGibMeshes[i].model == model) return model;
        if (!mesh && !ovaGibMeshes[i].model) mesh = &ovaGibMeshes[i];
    }
    if (!mesh) return model;
    size = trap_FS_FOpenFile(path, &file, FS_READ);
    if (!file) return model;
    if (size < (int)sizeof(*header) || size > (int)sizeof(data.bytes)) {
        trap_FS_FCloseFile(file);
        return model;
    }
    trap_FS_Read(data.bytes, size, file);
    trap_FS_FCloseFile(file);
    header = &data.align;
    if (LittleLong(header->ident) != MD3_IDENT || LittleLong(header->version) != MD3_VERSION ||
        LittleLong(header->numSurfaces) != 1) return model;
    offset = LittleLong(header->ofsSurfaces);
    if (offset < (int)sizeof(*header) || offset > size - (int)sizeof(*surface) || (offset & 3)) return model;
    surface = (const md3Surface_t *)(data.bytes + offset);
    frames = LittleLong(surface->numFrames);
    vertices = LittleLong(surface->numVerts);
    end = LittleLong(surface->ofsEnd);
    xyz = LittleLong(surface->ofsXyzNormals);
    if (frames < 1 || frames > OVA_GIB_MESH_FRAMES || frames != LittleLong(header->numFrames) ||
        vertices < 3 || vertices > OVA_GIB_MESH_VERTICES ||
        end < (int)sizeof(*surface) || end > size - offset ||
        xyz < (int)sizeof(*surface) || (xyz & 1) ||
        xyz > end - frames * vertices * (int)sizeof(*points)) return model;
    points = (const md3XyzNormal_t *)(data.bytes + offset + xyz);
    for (frame = 0; frame < frames; ++frame) {
        for (vertex = 0; vertex < vertices; ++vertex) {
            for (axis = 0; axis < 3; ++axis)
                mesh->points[frame][vertex][axis] = LittleShort(points[vertex].xyz[axis]);
        }
        points += vertices;
    }
    mesh->frames = frames;
    mesh->vertices = vertices;
    mesh->model = model;
    return model;
}

static const ovaGibMesh_t *OVA_FindGibMesh(qhandle_t model) {
    int i;
    if (model) for (i = 0; i < OVA_GIB_MESH_COUNT; ++i)
        if (ovaGibMeshes[i].model == model) return &ovaGibMeshes[i];
    return NULL;
}

/* Use exactly the same old/current frame blend as the three MD3 renderers.
 * Axis columns already include the fragment's individual proportions. */
static float OVA_GibPoseExtent(const ovaGibMesh_t *mesh, const refEntity_t *pose,
                               const vec3_t normal, vec3_t mins, vec3_t maxs,
                               vec3_t vertices[OVA_GIB_MESH_VERTICES], int extremes[7]) {
    const int frame = MAX(0, MIN(mesh->frames - 1, pose->frame));
    const int old = MAX(0, MIN(mesh->frames - 1, pose->oldframe));
    const float back = Com_Clamp(0, 1, pose->backlerp) * MD3_XYZ_SCALE;
    const float front = MD3_XYZ_SCALE - back;
    float lowest = 1e10f, height, weight;
    int i, axis;

    ClearBounds(mins, maxs);
    for (i = 0; i < mesh->vertices; ++i) {
        VectorClear(vertices[i]);
        for (axis = 0; axis < 3; ++axis) {
            weight = front * mesh->points[frame][i][axis] + back * mesh->points[old][i][axis];
            VectorMA(vertices[i], weight, pose->axis[axis], vertices[i]);
        }
        for (axis = 0; axis < 3; ++axis) {
            if (vertices[i][axis] < mins[axis]) extremes[axis * 2] = i;
            if (vertices[i][axis] > maxs[axis]) extremes[axis * 2 + 1] = i;
        }
        AddPointToBounds(vertices[i], mins, maxs);
        height = DotProduct(vertices[i], normal);
        if (height < lowest) {
            lowest = height;
            extremes[6] = i;
        }
    }
    return lowest;
}

/* Measure the live support patch on the interpolated flesh mesh. The
 * centroid of the remaining contact band is the hinge during a peel. */
static float OVA_GibContactBand(const localEntity_t *le,vec3_t hinge,float *overhang) {
    const ovaGibMesh_t *mesh=OVA_FindGibMesh(le->refEntity.hModel);
    vec3_t vertices[OVA_GIB_MESH_VERTICES],mins,maxs,offset,center,delta;
    int extremes[7],i,count=0;
    float low,depth;
    VectorClear(hinge);
    *overhang=0;
    if(!mesh)return 0;
    low=OVA_GibPoseExtent(mesh,&le->refEntity,le->ovaGoreSupport,mins,maxs,vertices,extremes);
    VectorClear(center);
    for(i=0;i<mesh->vertices;i++) {
        VectorAdd(center,vertices[i],center);
        if(DotProduct(vertices[i],le->ovaGoreSupport)-low<=MAX(.07f,.025f*le->ovaGibRadius)) {
            VectorAdd(hinge,vertices[i],hinge);
            count++;
        }
    }
    VectorScale(center,1.0f/mesh->vertices,center);
    VectorScale(hinge,1.0f/MAX(1,count),hinge);
    VectorSubtract(center,hinge,hinge);
    depth=DotProduct(hinge,le->ovaGoreSupport);
    VectorMA(hinge,-depth,le->ovaGoreSupport,delta);
    *overhang=VectorLength(delta)/MAX(1.0f,le->ovaGibRadius);
    VectorSubtract(le->refEntity.origin,le->ovaContactOrigin,offset);
    return .035f-DotProduct(offset,le->ovaGoreSupport)-low;
}

/* The broad-phase animation box may overlap valid sloped ground.
 * Check the visible pose against nearby geometry and verify its lowest
 * point is still above the same support plane before accepting a tip. */
static qboolean OVA_GibSeatAtContact(refEntity_t *pose, const ovaGibMesh_t *mesh,
                                   const vec3_t point, const vec3_t normal, float *gap) {
    vec3_t vertices[OVA_GIB_MESH_VERTICES], mins, maxs, offset, candidate, vertex, start, end;
    int extremes[7], i;
    float height, correction;
    trace_t trace;

    height = OVA_GibPoseExtent(mesh,pose,normal,mins,maxs,vertices,extremes);
    VectorSubtract(pose->origin,point,offset);
    *gap = DotProduct(offset,normal) + height;
    correction = .035f - *gap;
    VectorMA(pose->origin,correction,normal,candidate);

    VectorAdd(candidate,vertices[extremes[6]],vertex);
    VectorMA(vertex,-(*gap+correction),normal,vertex);
    VectorMA(vertex,1.0f,normal,start);
    VectorMA(vertex,-1.0f,normal,end);
    CG_Trace(&trace,start,NULL,NULL,end,-1,CONTENTS_SOLID);
    if (trace.startsolid || trace.allsolid || trace.fraction >= 1.0f ||
        trace.entityNum != ENTITYNUM_WORLD || DotProduct(trace.plane.normal,normal) < .985f ||
        fabs(DotProduct(trace.endpos,normal)-DotProduct(point,normal)) > .5f)
        return qfalse;

    CG_Trace(&trace,candidate,mins,maxs,candidate,-1,CONTENTS_SOLID);
    if (trace.startsolid || trace.allsolid) {
        for (i = 0; i < 7; ++i) {
            VectorAdd(candidate,vertices[extremes[i]],vertex);
            CG_Trace(&trace,candidate,NULL,NULL,vertex,-1,CONTENTS_SOLID);
            if (trace.startsolid || trace.allsolid || trace.fraction < 1.0f) return qfalse;
        }
    }
    VectorCopy(candidate,pose->origin);
    *gap += correction;
    return qtrue;
}

/* The contact impulse may tip a part once. Pick the nearest lower-energy
 * pose about the actual support point, never a scripted local-Z half turn.
 * Reject a tip that runs into a wall or loses its supporting tread. */
static void OVA_GibSeatFloor(localEntity_t *le,qboolean impact) {
    const ovaGibMesh_t *mesh=OVA_FindGibMesh(le->refEntity.hModel);
    const float *normal=le->ovaGoreSupport;
    refEntity_t pose=le->refEntity;
    vec3_t vertices[OVA_GIB_MESH_VERTICES],mins,maxs,spin,trialUp,rotated;
    int extremes[7],i,j;
    float gap,lowest,best,height,angle=0,step;
    if(!mesh)return;
    /* Frame 31 has a flat contact band. Do not upend a correctly seated
     * model to follow one protruding vertex of a transient flight frame. */
    if(impact && OVA_GS(ROTATION)>0 &&
       DotProduct(pose.axis[2],normal)<.995f*le->ovaGoreScale[2]) {
        lowest=OVA_GibPoseExtent(mesh,&pose,normal,mins,maxs,vertices,extremes);
        CrossProduct(vertices[extremes[6]],normal,spin);
        if(VectorNormalize(spin)>.08f*le->ovaGibRadius) {
            best=lowest+.03f;
            /* Evaluate support heights without tracing until we have a winner. */
            for(j=1;j<=4;j++) {
                step=7.0f*j;
                RotatePointAroundVector(trialUp,spin,normal,-step);
                height=1e10f;
                for(i=0;i<mesh->vertices;i++) {
                    height=MIN(height,DotProduct(vertices[i],trialUp));
                    if(height<=best)break;
                }
                if(height>best) {best=height;angle=step;}
            }
            if(angle>0) {
                for(i=0;i<3;i++)
                    RotatePointAroundVector(pose.axis[i],spin,le->refEntity.axis[i],angle);
                RotatePointAroundVector(rotated,spin,vertices[extremes[6]],angle);
                VectorSubtract(vertices[extremes[6]],rotated,rotated);
                VectorMA(pose.origin,-DotProduct(rotated,normal),normal,pose.origin);
                VectorAdd(pose.origin,rotated,pose.origin);
            }
        }
    }
    if(!OVA_GibSeatAtContact(&pose,mesh,le->ovaContactOrigin,normal,&gap)) {
        if(angle<=0)return;
        pose=le->refEntity;
        if(!OVA_GibSeatAtContact(&pose,mesh,le->ovaContactOrigin,normal,&gap))return;
    }
    le->refEntity=pose;
    VectorCopy(pose.origin,le->pos.trBase);
    if(OVA_GS(DEBUG) && impact)
        CG_Printf("OVA GIB REST time=%i id=%i gap=%.3f normal=%.3f %.3f %.3f\n",
            cg.time,le->id,gap,normal[0],normal[1],normal[2]);
}
