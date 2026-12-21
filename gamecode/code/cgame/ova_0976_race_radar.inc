/* Derived from OVA MapGenerator1.4.1 race radar, MIT, 2026 contributors.
 * See assets/licenses/ova_race/MAPGEN_RADAR_MIT.txt and provenance.
 * Native source integration; no legacy replacement QVM or new wire format. */
#include "ova_0976_race_radar.h"

#define RAD_MAX 32
#define RAD_BYTES 16384
#define RAD_RANGE 131072.0f
typedef struct {
 char id[32];
 float g[3],f[2],w,low,high,b[3],r[2],h;
 int value,displayValue,digitBits[4];
 polyVert_t quads[2][4][7][4];
 polyVert_t rearPlate[4],rearLegend[46][4];
 int rearLegendCount;
} radBoard;
static radBoard radBoards[RAD_MAX];
static int radCount,radValid,radCmd,radSpawn,radTele,radDirect;
static void radPrepareQuads(void);
static float radP[3],radV[3];
static qhandle_t radShader,radRearShader;
static char radText[RAD_BYTES+1];

static int radChar(int c) {
 return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';
}
static int radBetween(float v,float low,float high) { return v>=low && v<=high; }
/* Locale independent decimal; no NaN/Inf, no unchecked atoi/atof on map data. */
static int radNumber(const char *p,float *out) {
 float v,place,mul;int neg,n,exp,en,sign;
 neg=0;v=0;place=.1f;n=0;
 if(*p=='+'||*p=='-'){neg=(*p=='-');++p;}
 while(*p>='0'&&*p<='9'){if(v>10000000.0f)return 0;v=10*v+(*p++-'0');n++;}
 if(*p=='.'){++p;while(*p>='0'&&*p<='9'){v+=place*(*p++-'0');place*=.1f;n++;}}
 if(!n)return 0;
 if(*p=='e'||*p=='E'){
  ++p;exp=0;sign=1;en=0;
  if(*p=='+'||*p=='-'){sign=(*p=='-')?-1:1;++p;}
  while(*p>='0'&&*p<='9'){exp=10*exp+(*p++-'0');if(exp>36)return 0;en++;}
  if(!en)return 0;
  mul=sign>0?10.0f:.1f;while(exp--)v*=mul;
 }
 if(*p||!radBetween(v,0,RAD_RANGE))return 0;
 *out=neg?-v:v;return 1;
}
static int radParse(char *p) {
 char *tok[18],*line,*q;float v[14],norm;int first=1,n,i,j,nid;radBoard *b;
 while(*p){
  line=p;while(*p&&*p!='\n')++p;if(*p)*p++=0;
  n=0;q=line;
  while(*q){
   while(*q==' '||*q=='\t'||*q=='\r')++q;
   if(!*q||*q=='#')break;
   if(n>=17)return 0;
   tok[n++]=q;
   while(*q&&*q!=' '&&*q!='\t'&&*q!='\r')++q;
   if(*q)*q++=0;
  }
  if(!n)continue;
  if(first){if(n!=2||strcmp(tok[0],"OVA_RADAR")||strcmp(tok[1],"1"))return 0;first=0;continue;}
  if(n!=16||strcmp(tok[0],"RADAR")||radCount>=RAD_MAX)return 0;
  nid=(int)strlen(tok[1]);if(nid<1||nid>31)return 0;
  for(j=0;j<nid;j++)if(!radChar(tok[1][j]))return 0;
  for(i=0;i<radCount;i++)if(!strcmp(radBoards[i].id,tok[1]))return 0;
  for(i=0;i<14;i++)if(!radNumber(tok[i+2],&v[i]))return 0;
  norm=v[3]*v[3]+v[4]*v[4];if(!radBetween(norm,.995f,1.005f))return 0;
  norm=v[11]*v[11]+v[12]*v[12];if(!radBetween(norm,.995f,1.005f))return 0;
  if(!radBetween(v[5],8,2048)||v[7]<=v[6]||v[7]-v[6]>4096||!radBetween(v[13],4,128))return 0;
  b=&radBoards[radCount++];memcpy(b->id,tok[1],nid+1);
  for(i=0;i<3;i++){b->g[i]=v[i];b->b[i]=v[i+8];}
  norm=(float)sqrt(v[3]*v[3]+v[4]*v[4]);b->f[0]=v[3]/norm;b->f[1]=v[4]/norm;
  norm=(float)sqrt(v[11]*v[11]+v[12]*v[12]);b->r[0]=v[11]/norm;b->r[1]=v[12]/norm;
  b->h=v[13];b->w=v[5];b->low=v[6];b->high=v[7];b->value=-1;b->displayValue=-999;
 }
 return !first; /* valid empty table: map option disabled */
}
void CG_RadarReset(void) {
 int j;radValid=0;for(j=0;j<radCount;j++)radBoards[j].value=-1;
}
void CG_RadarLoad(void) {
 char path[MAX_QPATH];int n,len,i;fileHandle_t fh;
 radCount=radValid=0;radShader=radRearShader=0;
 radDirect=!Q_strncmp(cgs.mapname,"maps/ova_gen_",13);
 if(cgs.gametype!=GT_RACE)return;
 len=(int)strlen(cgs.mapname);
 if(len<10||len+3>MAX_QPATH||(cgs.mapname[0]!='m'||cgs.mapname[1]!='a'||cgs.mapname[2]!='p'||cgs.mapname[3]!='s'||cgs.mapname[4]!='/')||strcmp(cgs.mapname+len-4,".bsp"))return;
 for(i=5;i<len-4;i++)if(!radChar(cgs.mapname[i])&&cgs.mapname[i]!='-')return;
 memcpy(path,cgs.mapname,len-4);memcpy(path+len-4,".radar",7);
 fh=0;n=trap_FS_FOpenFile(path,&fh,FS_READ);
 if(!fh)return;
 if(n<1||n>RAD_BYTES){trap_FS_FCloseFile(fh);return;}
 memset(radText,0,n);trap_FS_Read(radText,n,fh);trap_FS_FCloseFile(fh);radText[n]=0;
 for(i=0;i<n;i++)if((unsigned char)radText[i]<32&&radText[i]!='\r'&&radText[i]!='\n'&&radText[i]!='\t'){radCount=0;return;}
 if(!radParse(radText)){radCount=0;CG_Printf("Invalid race radar sidecar: %s\n",path);return;}
 if(radCount){
  radPrepareQuads();
  radShader=trap_R_RegisterShader("ova_radar/digits");
  radRearShader=trap_R_RegisterShader("ova_radar/backplate");
 }
}
void CG_RadarMeasure(void) {
 const playerState_t *ps;int i,j,ct,spawn,tele;float dt,d0,d1,t,qx,qy,qz,vx,vy,speed,step,maxMove,old2,new2;
 radBoard *b;
 if(!radCount)return;
 if(!cg.snap){CG_RadarReset();return;}
 ps=&cg.snap->ps;ct=ps->commandTime;spawn=ps->persistant[PERS_SPAWN_COUNT];tele=ps->eFlags&EF_TELEPORT_BIT;
 if(!cg.snap||cg.demoPlayback||cg.hyperspace||cg.thisFrameTeleport||
    ps->pm_type!=PM_NORMAL||ps->pm_flags&PMF_FOLLOW||ps->persistant[PERS_TEAM]==TEAM_SPECTATOR||
    ps->stats[STAT_HEALTH]<=0||ps->clientNum!=cg.clientNum){CG_RadarReset();return;}
 for(j=0;j<3;j++)if(!radBetween(ps->origin[j],-RAD_RANGE,RAD_RANGE)||!radBetween(ps->velocity[j],-RAD_RANGE,RAD_RANGE)){CG_RadarReset();return;}
 /* Frame interpolation is local; never join across backwards commands, resets,
    large gaps, known teleports or implausible corrections. No fabricated speed. */
 if(radValid&&(spawn!=radSpawn||tele!=radTele||ct<radCmd||(radCmd<=2147483397&&ct>radCmd+250)))CG_RadarReset();
 if(radValid&&ct==radCmd){
  if(ps->origin[0]==radP[0]&&ps->origin[1]==radP[1]&&ps->origin[2]==radP[2])return;
  CG_RadarReset(); /* corrected snapshot for the same command time */
 }
 if(radValid){
  dt=(float)(ct-radCmd)*.001f;old2=new2=step=0;
  for(j=0;j<3;j++){old2+=radV[j]*radV[j];new2+=ps->velocity[j]*ps->velocity[j];qx=ps->origin[j]-radP[j];step+=qx*qx;}
  maxMove=64+dt*(256+(float)sqrt(old2>new2?old2:new2));
  if(step>maxMove*maxMove)CG_RadarReset();
 }
 if(radValid)for(i=0;i<radCount;i++){
  b=&radBoards[i];d0=(radP[0]-b->g[0])*b->f[0]+(radP[1]-b->g[1])*b->f[1];
  d1=(ps->origin[0]-b->g[0])*b->f[0]+(ps->origin[1]-b->g[1])*b->f[1];
  if(b->value!=-1||d0>=0||d1<0)continue;
  t=-d0/(d1-d0);qx=radP[0]+t*(ps->origin[0]-radP[0])-b->g[0];qy=radP[1]+t*(ps->origin[1]-radP[1])-b->g[1];
  qz=radP[2]+t*(ps->origin[2]-radP[2]);if(!radBetween(qz,b->low,b->high)||!radBetween(-qx*b->f[1]+qy*b->f[0],-b->w,b->w))continue;
  vx=radV[0]+t*(ps->velocity[0]-radV[0]);vy=radV[1]+t*(ps->velocity[1]-radV[1]);speed=(float)sqrt(vx*vx+vy*vy);
  b->value=speed>=9999.5f?-2:(int)(speed+.5f);
 }
 for(j=0;j<3;j++){radP[j]=ps->origin[j];radV[j]=ps->velocity[j];}
 radCmd=ct;radSpawn=spawn;radTele=tele;radValid=1;
}

/* Static world geometry is prepared once at map load. Digit masks change only
 * with a new snapshot speed / latched gate value, never by reparsing strings. */
static const int radMask[10]={63,6,91,79,102,109,125,7,127,111};
static const float radSegments[7][4]={{.055f,.545f,.40f,.50f},{.50f,.60f,.035f,.405f},{.50f,.60f,-.405f,-.035f},
 {.055f,.545f,-.50f,-.40f},{0,.10f,-.405f,-.035f},{0,.10f,.035f,.405f},{.055f,.545f,-.05f,.05f}};
static void radQuad(const radBoard *board,polyVert_t quad[4],int rear,float plane,
                    float x0,float x1,float z0,float z1,int red,int green,int blue) {
 int i;
 float right=rear?-1.0f:1.0f;
 for(i=0;i<4;i++){
  float x=(i==1||i==2)?x1:x0;
  quad[i].xyz[0]=board->b[0]+right*board->r[0]*x-board->r[1]*plane;
  quad[i].xyz[1]=board->b[1]+right*board->r[1]*x+board->r[0]*plane;
  quad[i].xyz[2]=board->b[2]+(i>=2?z1:z0);
  quad[i].st[0]=(i==1||i==2)?1:0;quad[i].st[1]=i>=2?0:1;
  quad[i].modulate[0]=red;quad[i].modulate[1]=green;quad[i].modulate[2]=blue;quad[i].modulate[3]=255;
 }
}

static void radPrepareQuads(void){
 /* The single-sided baked face remains intact in cached maps. Cover it from
  * the rear with an opaque face whose independent text reads left to right. */
 static const int legend[3][5]={{5,5,5,5,7},{6,5,6,4,4},{7,4,7,1,7}};
 int n,d,k,side,row,col;float offset,halfWidth;radBoard *b;
 for(n=0;n<radCount;n++){
  b=&radBoards[n];
  for(side=0;side<2;side++)for(d=0;d<4;d++)for(k=0;k<7;k++){
   offset=-1.35f+.70f*d;
   radQuad(b,b->quads[side][d][k],side,side?5.75f:0.0f,
           (offset+radSegments[k][0])*b->h,(offset+radSegments[k][1])*b->h,
           radSegments[k][2]*b->h,radSegments[k][3]*b->h,255,212,105);
  }
  halfWidth=b->h>=64.0f?129.0f:b->h*1.45f+5.0f;
  radQuad(b,b->rearPlate,1,5.3f,-halfWidth,halfWidth,-53,65,21,30,33);
  b->rearLegendCount=1;
  radQuad(b,b->rearLegend[0],1,5.75f,6.0f-halfWidth,halfWidth-6.0f,-50,-48,133,212,224);
  for(d=0;d<3;d++)for(row=0;row<5;row++)for(col=0;col<3;col++){
   float x=(d*4+col-5)*3.0f,z=50.0f+(2-row)*3.0f;
   if(legend[d][row]&(4>>col))
    radQuad(b,b->rearLegend[b->rearLegendCount++],1,5.75f,x-1.48f,x+1.48f,z-1.48f,z+1.48f,169,213,194);
  }
 }
}
void CG_RadarDraw(void){
 int i,j,k,value,remaining,live,rear;float dx,dy,dz,speed,side;radBoard *b;
 if(!radShader||!radValid||!cg.snap||cg.snap->ps.pm_flags&PMF_FOLLOW||cg.snap->ps.persistant[PERS_TEAM]==TEAM_SPECTATOR)return;
 dx=cg.predictedPlayerState.velocity[0];dy=cg.predictedPlayerState.velocity[1];
 speed=(float)sqrt(dx*dx+dy*dy);
 live=radBetween(speed,0,9999.49f)?(int)(speed+.5f):-2;
 for(i=0;i<radCount;i++){
  b=&radBoards[i];dx=b->b[0]-cg.refdef.vieworg[0];dy=b->b[1]-cg.refdef.vieworg[1];dz=b->b[2]-cg.refdef.vieworg[2];
  if(dx*dx+dy*dy+dz*dz>2600.0f*2600.0f||dx*cg.refdef.viewaxis[0][0]+dy*cg.refdef.viewaxis[0][1]+dz*cg.refdef.viewaxis[0][2]<-80)continue;
  value=radDirect||b->value==-1?live:b->value;
  if(value!=b->displayValue){
   memset(b->digitBits,0,sizeof(b->digitBits));remaining=value;
   for(j=3;j>=0;j--){b->digitBits[j]=remaining==-2?64:radMask[remaining%10];if(remaining>=0){remaining/=10;if(!remaining)break;}}
   b->displayValue=value;
  }
  side=dx*b->r[1]-dy*b->r[0];
  if(side>0.0f && side<5.75f)continue;
  rear=side>=5.75f;
  if(rear){
   trap_R_AddPolyToScene(radRearShader,4,b->rearPlate);
   trap_R_AddPolysToScene(radShader,4,b->rearLegend[0],b->rearLegendCount);
  }
  for(j=0;j<4;j++)for(k=0;k<7;k++)
   if(b->digitBits[j]&(1<<k))trap_R_AddPolyToScene(radShader,4,b->quads[rear][j][k]);
 }
}
