/* One definition per VM in existing bg_misc.c; q3asm has no TU-local static namespace. */
int OVA_UseVampMovementBoost(int mode,const ovaMovementConfig_t *config) {
    return (mode==GT_ELIMINATION || mode==GT_RACE) && config->valid && !config->classic;
}
int OVA_MoveToggle(int value,int inherited) {
    return value==0 || value==1?value:inherited;
}
void OVA_MoveDecode(const char *text,ovaMovementConfig_t *out) {
    int fields[5],i;const char *p=text;
    memset(out,0,sizeof(*out));
    /* QVM bg_lib sscanf does not return a conversion count. This bounded
     * five-digit descriptor needs neither libc nor a permissive parser. */
    if(!p)return;
    for(i=0;i<5;i++) {
        while(*p==' ')p++;
        if(*p<'0' || *p>'3')return;
        fields[i]=*p++-'0';
        if(i<4 && *p!=' ')return;
    }
    while(*p==' ')p++;
    if(*p || fields[0]!=1 || fields[2]>1 || fields[3]>1)return;
    out->valid=1;out->style=fields[1];out->classic=fields[2];
    out->official=fields[3];out->edgeMask=fields[4];
}
void OVA_MoveApply(pmove_t *movement,const ovaMovementConfig_t *config) {
    movement->ovaMovementValid=0;
    if(!config->valid)return;
    movement->pmove_movement=config->style;
    movement->ovaQlPhysics=config->official;
    movement->ovaMovementValid=1;movement->ovaClassicMovement=config->classic;
    movement->ovaEdgeMask=config->edgeMask;
    /* ovaVanilla and weapon flags remain gameplay-owned. */
}
