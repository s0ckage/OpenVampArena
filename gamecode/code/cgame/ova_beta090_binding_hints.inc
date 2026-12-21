/* Read the engine's existing binding table only while a hint is visible.
 * A small local display cache avoids scanning every rendered frame; rebinding
 * is reflected within250ms, including after a map/time reset. */
enum { OVA_HINT_YES,OVA_HINT_NO,OVA_HINT_READY,OVA_HINT_TEAMYES,OVA_HINT_TEAMNO };
static const char *OVA_BindingHint(int action) {
    static const char *commands[5][4]={
        {"vote yes","vote 1","vote y",NULL},
        {"vote no","vote 0","vote n",NULL},
        {"ready","readyup",NULL,NULL},
        {"teamvote yes","teamvote 1","teamvote y",NULL},
        {"teamvote no","teamvote 0","teamvote n",NULL}
    };
    static char names[5][32];
    static int checked[5];
    int i,key;
    if(action<0 || action>=5)return "UNBOUND";
    if(!names[action][0] || cg.time<checked[action] || cg.time-checked[action]>=250) {
        checked[action]=cg.time;key=-1;
        for(i=0;commands[action][i] && key<0;i++)key=trap_Key_GetKey(commands[action][i]);
        Q_strncpyz(names[action],"UNBOUND",sizeof(names[action]));
        if(key>=0) {
            trap_Key_KeynumToStringBuf(key,names[action],sizeof(names[action]));
            Q_strupr(names[action]);
            /* A caret binding is a key, never an embedded text color escape. */
            if(!Q_stricmp(names[action],"^"))Q_strncpyz(names[action],"0x5E",sizeof(names[action]));
        }
    }
    return names[action];
}
