/* Read only on a selected-head change. Frame-zero triangle vertices, rather
 * than padded MD3 frame bounds, determine the visible own-portrait baseline.
 * The own portrait has a fixed front-facing orientation; other portraits keep
 * their existing motion. No model mutation, allocation or drawing-frame I/O. */
#include "../qcommon/qfiles.h"
static qboolean OVA_PortraitMeshBaseline(const char *path,float distance,float *originZ) {
    static md3Triangle_t triangles[MD3_MAX_TRIANGLES];
    static md3XyzNormal_t vertices[MD3_MAX_VERTS];
    md3Header_t headerData,*header=&headerData;
    fileHandle_t file;int length,offset,surfaceIndex,count=0;qboolean valid=qfalse;
    float lower=-1e20f;
    length=trap_FS_FOpenFile(path,&file,FS_READ);
    if(!file)return qfalse;
    if(length<(int)sizeof(md3Header_t) || length>67108864) {
        trap_FS_FCloseFile(file);return qfalse;
    }
    trap_FS_Read(header,sizeof(*header),file);
    if(LittleLong(header->ident)!=MD3_IDENT || LittleLong(header->version)!=MD3_VERSION ||
       LittleLong(header->numFrames)<1 || LittleLong(header->numSurfaces)<1 ||
       LittleLong(header->numSurfaces)>MD3_MAX_SURFACES ||
       LittleLong(header->ofsEnd)<(int)sizeof(*header) || LittleLong(header->ofsEnd)>length)goto done;
    offset=LittleLong(header->ofsSurfaces);
    for(surfaceIndex=0;surfaceIndex<LittleLong(header->numSurfaces);surfaceIndex++) {
        md3Surface_t surfaceData,*surface=&surfaceData;
        int end,verts,tris,triangleOffset,vertexOffset,i,j;
        if(offset%4 || offset<(int)sizeof(md3Header_t) || offset>length-(int)sizeof(md3Surface_t))goto done;
        /* ioq3 PK3 seeks return the requested offset; loose-file seeks return
         * zero. Only a negative result is failure on either actual path. */
        if(trap_FS_Seek(file,offset,FS_SEEK_SET)<0)goto done;
        trap_FS_Read(surface,sizeof(*surface),file);
        end=LittleLong(surface->ofsEnd);verts=LittleLong(surface->numVerts);
        tris=LittleLong(surface->numTriangles);
        triangleOffset=LittleLong(surface->ofsTriangles);vertexOffset=LittleLong(surface->ofsXyzNormals);
        if(LittleLong(surface->ident)!=MD3_IDENT || end<(int)sizeof(*surface) ||
           end>length-offset || verts<1 || verts>MD3_MAX_VERTS ||
           tris<1 || tris>MD3_MAX_TRIANGLES ||
           triangleOffset%4 || triangleOffset<(int)sizeof(*surface) || triangleOffset>end-tris*(int)sizeof(*triangles) ||
           vertexOffset%4 || vertexOffset<(int)sizeof(*surface) || vertexOffset>end-verts*(int)sizeof(*vertices))goto done;
        if(trap_FS_Seek(file,offset+triangleOffset,FS_SEEK_SET)<0)goto done;
        trap_FS_Read(triangles,tris*sizeof(*triangles),file);
        if(trap_FS_Seek(file,offset+vertexOffset,FS_SEEK_SET)<0)goto done;
        trap_FS_Read(vertices,verts*sizeof(*vertices),file);
        for(i=0;i<tris;i++)for(j=0;j<3;j++) {
            int index=LittleLong(triangles[i].indexes[j]);float x,z,required;
            if(index<0 || index>=verts)goto done;
            x=LittleShort(vertices[index].xyz[0])*MD3_XYZ_SCALE;
            z=LittleShort(vertices[index].xyz[2])*MD3_XYZ_SCALE;
            if(distance-x<=1)goto done;
            /* yaw 180: camera depth = distance - model x. NDC bottom -0.9
             * leaves 5% of the square viewport below actual mesh geometry. */
            required=-.9f*.2679491924f*(distance-x)-z;
            if(required>lower)lower=required;
            count++;
        }
        offset+=end;
    }
    if(count){*originZ=lower;valid=qtrue;}
done:
    trap_FS_FCloseFile(file);return valid;
}
