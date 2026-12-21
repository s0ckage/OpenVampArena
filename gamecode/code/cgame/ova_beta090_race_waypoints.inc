/* Static QL race_point graph, read once from the already legal map entity text.
 * Defrag brush timers remain a distinct server adapter. No opponent information,
 * per-frame entity parsing, gameplay collisions, or new map/network data. */
#include "ova_runtime119_race_course.h"
static ovaRacePoint_t ovaRaceVisualPoints[OVA_RACE_MAX_POINTS];
static char ovaRaceVisualNames[OVA_RACE_MAX_POINTS][MAX_QPATH];
static char ovaRaceVisualTargets[OVA_RACE_MAX_POINTS][MAX_QPATH];
static vec3_t ovaRaceVisualOrigins[OVA_RACE_MAX_POINTS];
/* Cached supporting planes cover the largest billboard's horizontal footprint.
 * Rendering only uses these nine map-load samples; triggers never use them. */
#define OVA_RACE_VISUAL_SUPPORTS 9
static vec3_t ovaRaceVisualSupportOrigins[OVA_RACE_MAX_POINTS][OVA_RACE_VISUAL_SUPPORTS];
static vec3_t ovaRaceVisualSupportNormals[OVA_RACE_MAX_POINTS][OVA_RACE_VISUAL_SUPPORTS];
static int ovaRaceVisualSupportCount[OVA_RACE_MAX_POINTS];
static ovaRaceCourse_t ovaRaceVisualCourse;
static int ovaRaceVisualRoute;
static qhandle_t ovaRaceVisualShader;

void CG_OVA_RaceVisualProgress(int route) {
    ovaRaceVisualRoute=route>=0 && route<ovaRaceVisualCourse.startCount?route:0;
}

void CG_OVA_LoadRaceWaypoints(void) {
    char token[MAX_TOKEN_CHARS],key[MAX_TOKEN_CHARS],classname[MAX_QPATH];
    char name[MAX_QPATH],target[MAX_QPATH],originText[128],modes[128],notModes[128];
    int count=0,i,valid,axis,x,y,support;
    char developer[16];
    vec3_t origin,start,down;trace_t trace;
    memset(&ovaRaceVisualCourse,0,sizeof(ovaRaceVisualCourse));
    memset(ovaRaceVisualSupportCount,0,sizeof(ovaRaceVisualSupportCount));
    ovaRaceVisualRoute=0;ovaRaceVisualShader=0;
    if(cgs.gametype!=GT_RACE)return;
    while(trap_GetEntityToken(token,sizeof(token))) {
        if(strcmp(token,"{"))return;
        classname[0]=name[0]=target[0]=originText[0]=modes[0]=notModes[0]=0;
        while(trap_GetEntityToken(key,sizeof(key)) && strcmp(key,"}")) {
            if(!trap_GetEntityToken(token,sizeof(token)) || !strcmp(token,"}"))return;
            if(!strcmp(key,"classname"))Q_strncpyz(classname,token,sizeof(classname));
            else if(!strcmp(key,"targetname"))Q_strncpyz(name,token,sizeof(name));
            else if(!strcmp(key,"target"))Q_strncpyz(target,token,sizeof(target));
            else if(!strcmp(key,"origin"))Q_strncpyz(originText,token,sizeof(originText));
            else if(!strcmp(key,"gametype"))Q_strncpyz(modes,token,sizeof(modes));
            else if(!strcmp(key,"not_gametype"))Q_strncpyz(notModes,token,sizeof(notModes));
        }
        if(strcmp(classname,"race_point") || (*modes && !strstr(modes,"race")) || strstr(notModes,"race"))continue;
        if(count>=OVA_RACE_MAX_POINTS)return;
        {char *p=originText;valid=1;
         for(axis=0;axis<3;axis++) {
             char *value=COM_Parse(&p);if(!*value){valid=0;break;}
             origin[axis]=atof(value);
             if(!(origin[axis]>=-65536 && origin[axis]<=65536)){valid=0;break;}
         }
         if(!valid)return;}
        Q_strncpyz(ovaRaceVisualNames[count],name,MAX_QPATH);
        Q_strncpyz(ovaRaceVisualTargets[count],target,MAX_QPATH);
        ovaRaceVisualPoints[count].name=ovaRaceVisualNames[count];
        ovaRaceVisualPoints[count].target=ovaRaceVisualTargets[count];
        VectorCopy(origin,ovaRaceVisualPoints[count].origin);
        /* At most nine downward world probes once on map load. The 41-unit
         * 46-unit radius covers the largest full square billboard at any roll.
         * Start above
         * the authored point to include small adjacent rises, but reject
         * ceilings/overhead floors above that local range. */
        VectorCopy(origin,ovaRaceVisualOrigins[count]);
        for(y=-1;y<=1;y++)for(x=-1;x<=1;x++) {
            VectorCopy(origin,start);start[0]+=46*x;start[1]+=46*y;start[2]+=48;
            VectorCopy(start,down);down[2]=origin[2]-256;
            trap_CM_BoxTrace(&trace,start,down,vec3_origin,vec3_origin,0,MASK_SOLID);
            if(trace.startsolid || trace.allsolid || trace.fraction>=1 || trace.plane.normal[2]<=.5f || trace.endpos[2]>origin[2]+32)continue;
            support=ovaRaceVisualSupportCount[count]++;
            VectorCopy(trace.endpos,ovaRaceVisualSupportOrigins[count][support]);
            VectorCopy(trace.plane.normal,ovaRaceVisualSupportNormals[count][support]);
            if(!x && !y)ovaRaceVisualOrigins[count][2]=trace.endpos[2];
        }
        count++;
    }
    if(!OVA_RaceValidate(ovaRaceVisualPoints,count,&ovaRaceVisualCourse))return;
    ovaRaceVisualShader=trap_R_RegisterShaderNoMip("openvamparena/race_waypoint");
    CG_Printf("OVA_RACE_VISUAL: QL point graph points=%i starts=%i; map XY unchanged, visual floor grounding only\n",count,ovaRaceVisualCourse.startCount);
    trap_Cvar_VariableStringBuffer("developer",developer,sizeof(developer));
    for(i=0;i<count;i++) {
        if(atoi(developer))
            CG_Printf("OVA_RACE_MARKER: point=%i origin=%.1f %.1f %.1f groundZ=%.1f supports=%i\n",i,
                ovaRaceVisualPoints[i].origin[0],ovaRaceVisualPoints[i].origin[1],ovaRaceVisualPoints[i].origin[2],ovaRaceVisualOrigins[i][2],ovaRaceVisualSupportCount[i]);
    }
}

void CG_OVA_AddRaceWaypoints(void) {
    int point,ordinal,corner,axis,completed,next,support;
    float height,width,alpha,side,up,extent,required;vec3_t centre;polyVert_t verts[4];
    static const float sides[4]={-1,-1,1,1},ups[4]={-1,1,1,-1};
    /* Supplied full 640x640 RGBA original; no cropped logo/icon region.
     * Camera-facing square maps every source pixel including the long tips. */
    static const float uv[4][2]={{1,1},{1,0},{0,0},{0,1}};
    if(cgs.gametype!=GT_RACE || !ovaRaceVisualCourse.valid || !ovaRaceVisualShader)return;
    point=ovaRaceVisualCourse.starts[ovaRaceVisualRoute];
    for(ordinal=0;point>=0 && ordinal<OVA_RACE_MAX_POINTS;ordinal++,point=ovaRaceVisualCourse.nextPoint[point]) {
        completed=ordinal<cg.ovaRaceNext && (cg.ovaRaceActive || cg.ovaRaceTime>0);
        next=!completed && ordinal==cg.ovaRaceNext;
        /* Fixed 52 x 52 world-unit square in every progress state. Ordinary
         * perspective remains; no distance-based or active-marker scaling. */
        height=26.0f;width=height;
        alpha=completed?96.0f:(next?192.0f:160.0f);
        VectorCopy(ovaRaceVisualOrigins[point],centre);
        /* The lowest corner stays above the cached support planes even with
         * camera pitch/roll. Local plane normals include sloping floors; a
         * raised neighbouring step is not missed by a centre-only ray. */
        centre[2]+=width*fabs(cg.refdef.viewaxis[1][2])+height*fabs(cg.refdef.viewaxis[2][2])+5;
        for(support=0;support<ovaRaceVisualSupportCount[point];support++) {
            const float *normal=ovaRaceVisualSupportNormals[point][support];
            const float *floor=ovaRaceVisualSupportOrigins[point][support];
            extent=width*fabs(DotProduct(normal,cg.refdef.viewaxis[1]))+height*fabs(DotProduct(normal,cg.refdef.viewaxis[2]));
            required=floor[2]+(extent+5-normal[0]*(centre[0]-floor[0])-normal[1]*(centre[1]-floor[1]))/normal[2];
            if(required>centre[2])centre[2]=required;
        }
        for(corner=0;corner<4;corner++) {
            side=sides[corner]*width;up=ups[corner]*height;
            for(axis=0;axis<3;axis++)verts[corner].xyz[axis]=centre[axis]+cg.refdef.viewaxis[1][axis]*side+cg.refdef.viewaxis[2][axis]*up;
            verts[corner].st[0]=uv[corner][0];verts[corner].st[1]=uv[corner][1];
            verts[corner].modulate[0]=verts[corner].modulate[1]=verts[corner].modulate[2]=255;
            verts[corner].modulate[3]=(byte)alpha;
        }
        trap_R_AddPolyToScene(ovaRaceVisualShader,4,verts);
    }
}
