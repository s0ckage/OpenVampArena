/* Same complete frozen weapon snapshot and native weapon-ID order. All used
 * weapons fit, including misses and splash-only damage; no per-frame sort. */
static void OVA_DrawMvpWeapons(int data[WP_NUM_WEAPONS][3],const int *v,qboolean ready,qboolean round) {
    int w,count=0,index=0;float height,y,icon;
    char text[96];vec4_t heading={.16f,.16f,.172f,.94f},stripe[2]={{.078f,.078f,.086f,.88f},{.098f,.098f,.11f,.88f}};
    vec4_t best={.20f,.13f,.16f,.94f},muted={.714f,.714f,.737f,1};
    OVA_ScoreText(255,194,round?"ROUND WEAPONS":"MATCH WEAPONS",muted,11,216,0);
    OVA_HudRect(255,207,325,20,heading);
    OVA_ScoreText(263,209,"WEAPON",muted,11,164,0);OVA_ScoreText(509,209,"DMG",muted,11,104,2);OVA_ScoreText(571,209,"ACC",muted,11,68,2);
    if(!ready) {
        OVA_ScoreText(263,240,"WEAPON SUMMARY UNAVAILABLE",muted,11,344,0);return;
    }
    for(w=1;w<WP_NUM_WEAPONS;w++)if(data[w][0] || data[w][1] || data[w][2])count++;
    height=count?MIN(30.0f,146.0f/count):30;
    for(w=1;w<WP_NUM_WEAPONS;w++) {
        const int *m=data[w];
        if(!m[0] && !m[1] && !m[2])continue;
        y=234+index*height;OVA_HudRect(255,y,325,height-1,w==v[4]?best:stripe[index&1]);index++;
        icon=MIN(16.0f,height-2);
        if(cg_weapons[w].weaponIcon) {
            trap_R_SetColor(ovaWhite);CG_DrawPic(OVA_HudX(263),y+(height-icon)*.5f,CG_HeightToWidth(icon),icon,cg_weapons[w].weaponIcon);trap_R_SetColor(NULL);
        }
        OVA_ScoreText(285,y+(height-11)*.5f,OVA_MvpWeaponName(w),ovaWhite,11,142,0);
        Com_sprintf(text,sizeof(text),"%i",m[0]);OVA_ScoreText(509,y+(height-11)*.5f,text,ovaWhite,11,104,2);
        if(m[1])Com_sprintf(text,sizeof(text),"%i%%",(int)(100.0*m[2]/m[1]));else Q_strncpyz(text,"-",sizeof(text));
        OVA_ScoreText(571,y+(height-11)*.5f,text,ovaWhite,11,68,2);
    }
    if(!count)OVA_ScoreText(263,240,"NO WEAPONS USED",muted,11,344,0);
    /* Owner: no redundant footer; totals remain above, original frozen data unchanged. */
}

static void OVA_DrawMvpWeaponRow(void) {
    OVA_DrawMvpWeapons(cgs.ovaMatchMvpWeapons,cgs.ovaMatchMvpValues,
        cgs.ovaMatchMvpWeaponsEpoch==cgs.ovaMatchMvpStart,qfalse);
}
static void OVA_DrawRoundMvpWeapons(int slot) {
    OVA_DrawMvpWeapons(cgs.ovaRoundWeapons[slot],cgs.ovaMvpTeamValues[slot],
        cgs.ovaRoundWeaponsRound[slot]==cgs.ovaMvpRound && cgs.ovaRoundWeaponsEnd[slot]==cgs.ovaMvpEnd,qtrue);
}
