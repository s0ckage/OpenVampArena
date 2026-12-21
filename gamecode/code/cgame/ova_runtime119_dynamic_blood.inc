/* Cosmetic blood has its own live and admission budgets. No allocation may
 * evict an unrelated transient effect just to add optional blood. */
#define OVA_BLOOD_LIVE_LIMIT 192
#define OVA_BLOOD_WINDOW_LIMIT 64
static int ovaBloodCount,ovaBloodPeak,ovaBloodAdmissions,ovaBloodWindow;
void OVA_PrintBloodParticleStats(void) {
    CG_Printf("OVA BLOOD PARTICLES live=%i peak=%i\n",ovaBloodCount,ovaBloodPeak);
}

qboolean OVA_BloodBudgetAvailable(void) {
    if(OVA_GS(PARTICLES)<=0)return qfalse;
    if(cg.time<ovaBloodWindow || cg.time-ovaBloodWindow>=100) {
        ovaBloodWindow=cg.time;ovaBloodAdmissions=0;
    }
    return cg_freeLocalEntities && ovaBloodCount<MIN(OVA_BLOOD_LIVE_LIMIT,(int)OVA_GS(MAX_PARTICLES)) &&
        ovaBloodAdmissions<OVA_BLOOD_WINDOW_LIMIT;
}
qboolean OVA_AdmitBlood(void) {
    return OVA_BloodBudgetAvailable() && OVA_AdmitWarmupEffect(OVA_WARMUP_BLOOD_PARTICLE);
}
void OVA_TagBlood(localEntity_t *le) {
    if(le->leFlags&LEF_OVA_BLOOD_PARTICLE)return;
    le->leFlags|=LEF_OVA_BLOOD_PARTICLE;
    ovaBloodCount++;ovaBloodAdmissions++;
    ovaBloodPeak=MAX(ovaBloodPeak,ovaBloodCount);
}
