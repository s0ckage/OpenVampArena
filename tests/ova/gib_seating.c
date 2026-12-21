/* SPDX-License-Identifier: GPL-2.0-or-later
 * Run from the project root with all 15 shipped MD3 paths as arguments. */
#include <assert.h>
#include <stdio.h>
#define OVA_GORE_FIXTURE
#include "cg_local.h"
#include "../qcommon/qfiles.h"
#include "ova_runtime119_live_gore_settings.h"
#include "ova_gib_support.inc"
cg_t cg;
static FILE *input;
static int handle;
static float wall;
void QDECL CG_Printf(const char *fmt,...) {}
float Com_Clamp(float a,float b,float x){return x<a?a:x>b?b:x;}
qhandle_t trap_R_RegisterModel(const char *path){return ++handle;}
int trap_FS_FOpenFile(const char *path,fileHandle_t *f,fsMode_t mode){
    input=fopen(path,"rb");assert(input);*f=1;
    fseek(input,0,SEEK_END);long size=ftell(input);rewind(input);return (int)size;
}
void trap_FS_Read(void *buf,int len,fileHandle_t f){assert(fread(buf,1,len,input)==(size_t)len);}
void trap_FS_FCloseFile(fileHandle_t f){fclose(input);}
void CG_Trace(trace_t *t,const vec3_t a,const vec3_t mins,const vec3_t maxs,
              const vec3_t b,int skip,int mask){
    memset(t,0,sizeof(*t));
    t->entityNum=ENTITYNUM_WORLD;t->fraction=1;
    if(a[0]+(mins?mins[0]:0)<wall || a[2]+(mins?mins[2]:0)<0)t->startsolid=qtrue;
    if(b[0]<wall)t->fraction=0;
    if(b[2]<0 && a[2]>0){
        t->fraction=a[2]/(a[2]-b[2]);t->plane.normal[2]=1;
        for(int i=0;i<3;i++)t->endpos[i]=a[i]+t->fraction*(b[i]-a[i]);
    }
}
int main(int argc,char **argv){
    assert(argc==16);
    for(int j=1;j<argc;j++){
        localEntity_t e={0};
        vec3_t v[OVA_GIB_MESH_VERTICES],lo,hi,frozen[3];
        int ex[7];
        e.refEntity.hModel=OVA_RegisterGibModel(argv[j]);
        const ovaGibMesh_t *mesh=OVA_FindGibMesh(e.refEntity.hModel);
        assert(mesh && mesh->frames==32);
        e.ovaGoreSupport[2]=1;
        AxisClear(e.refEntity.axis);
        VectorSet(e.ovaGoreScale,1,1,1);
        e.refEntity.origin[2]=30;
        e.refEntity.frame=e.refEntity.oldframe=31;
        OVA_GibPoseExtent(mesh,&e.refEntity,e.ovaGoreSupport,lo,hi,v,ex);
        wall=lo[0]-.01f;
        OVA_GibSeatFloor(&e,qtrue);
        AxisCopy(e.refEntity.axis,frozen);
        for(int k=0;k<30;k++){
            OVA_GibSeatFloor(&e,qfalse);
            assert(!memcmp(frozen,e.refEntity.axis,sizeof(frozen)));
        }
        float z=OVA_GibPoseExtent(mesh,&e.refEntity,e.ovaGoreSupport,lo,hi,v,ex);
        assert(fabs(e.refEntity.origin[2]+z-.035f)<.001f);
        assert(e.refEntity.origin[0]+lo[0]>=wall);
        int supported=0;
        for(int k=0;k<mesh->vertices;k++)if(v[k][2]-z<.2f)supported++;
        assert(supported>=3);
        {
            vec3_t lever;
            float overhang,gap;
            e.refEntity.frame=e.refEntity.oldframe=15;
            VectorSet(e.ovaGoreSupport,1,0,0);
            VectorSet(e.refEntity.axis[0],0,0,-1);
            VectorSet(e.refEntity.axis[1],0,1,0);
            VectorSet(e.refEntity.axis[2],1,0,0);
            VectorSet(e.refEntity.origin,20,0,0);
            e.ovaGibRadius=8;
            gap=OVA_GibContactBand(&e,lever,&overhang);
            z=OVA_GibPoseExtent(mesh,&e.refEntity,e.ovaGoreSupport,lo,hi,v,ex);
            assert(fabs(20+gap+z-.035f)<.001f && lever[0]>0);
            e.refEntity.frame=e.refEntity.oldframe=19;
            OVA_GibContactBand(&e,lever,&overhang);
            assert(overhang>0 && isfinite(overhang));
            VectorSet(e.ovaGoreSupport,0,0,1);
            VectorClear(e.refEntity.origin);
            e.refEntity.frame=e.refEntity.oldframe=31;
        }
        /* A wedged incoming piece gets one bounded adjustment, never
         * a delayed rotation towards the authored upright direction. */
        vec3_t tilt={0,0,1};
        wall=-32; e.refEntity.origin[2]=30;
        tilt[0]=34;AnglesToAxis(tilt,e.refEntity.axis);
        OVA_GibSeatFloor(&e,qtrue);
        AxisCopy(e.refEntity.axis,frozen);
        OVA_GibSeatFloor(&e,qfalse);
        assert(!memcmp(frozen,e.refEntity.axis,sizeof(frozen)));
        z=OVA_GibPoseExtent(mesh,&e.refEntity,e.ovaGoreSupport,lo,hi,v,ex);
        assert(fabs(e.refEntity.origin[2]+z-.035f)<.001f);
    }
    return 0;
}
