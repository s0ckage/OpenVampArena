/* Independent MIX/DEVICE categories retain their original immediate audio
 * callbacks. Lists use the shared viewport; no artificial numbered pages. */
static void OVA_SoundCatalogPage(int page) {
    static menucommon_s *all[] = {
        &ovaSound.master.generic, &ovaSound.effects.generic, &ovaSound.hitKill.generic,
        &ovaSound.announcer.generic, &ovaSound.music.generic, &ovaSound.intro.generic,
        &ovaSound.hitsounds.generic,
        &ovaSound.killsounds.generic, &ovaSound.ambient.generic, &ovaSound.chatBeep.generic,
        &ovaSound.teamChatBeep.generic, &ovaSound.output.generic, &ovaSound.outputMode.generic,
        &ovaSound.hrtf.generic, &ovaSound.efx.generic,
        &ovaSound.doppler.generic, &ovaSound.gain.generic
    };
    menucommon_s *rows[(sizeof(all)/sizeof(all[0]))];
    int i,count=0;
    ovaSound.page=page?1:0;
    trap_Cvar_SetValue("ui_ovaAudioSection",ovaSound.page);
    for(i=0;i<(sizeof(all)/sizeof(all[0]));i++) {
        if (all[i]==&ovaSound.outputMode.generic && !ovaSound.outputModeSelectable) continue;
        all[i]->flags&=~(QMF_HIDDEN|QMF_INACTIVE);
        if((i>=11)!=ovaSound.page)all[i]->flags|=QMF_HIDDEN|QMF_INACTIVE;
        else rows[count++]=all[i];
    }
    for(i=0;i<2;i++) {
        ovaSound.sections[i].generic.flags&=~QMF_HIGHLIGHT;
        if(i==ovaSound.page)ovaSound.sections[i].generic.flags|=QMF_HIGHLIGHT;
    }
    ovaSound.menu.scrollSplit=page?0:6;
    UI_OVAScrollConfigure(&ovaSound.menu,rows,count,174,ovaSound.page?304:395,OVA_DENSE_STEP);
}
static sfxHandle_t OVA_SoundCatalogKey(int key) {
    if(!ovaSound.outputPending && UI_OVAResetKey(&ovaSound.menu,key))return menu_move_sound;
    return Menu_DefaultKey(&ovaSound.menu,key);
}
static void OVA_SoundCatalogFooter(void) { /* position is drawn by shared viewport */ }
