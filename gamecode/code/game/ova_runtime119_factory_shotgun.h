/* Measured owned QL2016 cg_trueShotgun1: six/six/eight fixed pellets.
 * Project-authored reconstruction from twenty rendered impact centers.
 * 1024u wall / 1024x768 / FOV90: residual <1 pixel, see DEV23_WEAPON_REFERENCE.
 * Not closed-source QL code or the older Wolfcam screenshot approximation.
 * Shared by GAME damage tracing and CGAME impact/prediction, no seed jitter.
 */
#define OVA_FACTORY_SHOTGUN_COUNT 20
#define OVA_FACTORY_SHOTGUN_DAMAGE 5
static void OVA_FactoryShotgunEnd(const vec3_t origin,const vec3_t forward,
 const vec3_t right,const vec3_t up,int pellet,vec3_t end) {
 int count,index;float radius,phase,t,r,u;
 if(pellet<6){count=6;index=pellet;radius=250;phase=0;}
 else if(pellet<12){count=6;index=pellet-6;radius=500;phase=-20;}
 else {count=8;index=pellet-12;radius=750;phase=0;}
 t=(phase+index*360.0f/count)*(M_PI/180.0f);
 r=radius*16*cos(t);u=radius*16*sin(t);
 VectorMA(origin,8192*16,forward,end);
 VectorMA(end,r,right,end);VectorMA(end,u,up,end);
}
