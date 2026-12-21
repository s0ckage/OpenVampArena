/* Existing com_errorMessage -> main menu -> explicit acknowledgement path.
 * Same engine reason, original font and common header/footer. No updater,
 * automatic retry, protocol change or invented remote build identity. */
#define OVA_ERROR_BYTES 4096
#define OVA_ERROR_ROWS OVA_ERROR_BYTES
#define OVA_ERROR_COLUMNS 192
#define OVA_ERROR_VISIBLE_ROWS 10
#define OVA_ERROR_TEXT_WIDTH (OVA_UI_RIGHT-OVA_UI_LEFT-24)
static struct {
    menuframework_s menu;
    menutext_s ok;
    char message[OVA_ERROR_BYTES],display[OVA_ERROR_BYTES];
    struct {int offset,bytes;} lines[OVA_ERROR_ROWS];
    int count,first;
} ovaError;

/* Measure once when opening, retaining complete visible data. Ranges index
 * the bounded normalized text, so even4095 newlines need no huge string grid.
 * Word breaks retain spaces; UTF8 units are never cut between display rows. */
static void OVA_ErrorWrap(void) {
    int i=0,n=0,start=0,pos=0,lastSpace=-1,bytes,length,end,need,j;
    char probe[OVA_ERROR_COLUMNS+1];
    while(ovaError.message[i] && n<OVA_ERROR_BYTES-1) {
        unsigned char ch=(unsigned char)ovaError.message[i++];
        if(ch=='^' && ovaError.message[i] && ovaError.message[i]!='^'){i++;continue;}
        if(ch=='\r')continue;
        if(ch=='\t')ch=' ';
        if((ch<32 && ch!='\n') || ch==127)continue;
        ovaError.display[n++]=(char)ch;
    }
    ovaError.display[n]=0;
    while(pos<n && ovaError.count<OVA_ERROR_ROWS-1) {
        if(ovaError.display[pos]=='\n') {
            ovaError.lines[ovaError.count].offset=start;
            ovaError.lines[ovaError.count++].bytes=pos-start;
            start=++pos;lastSpace=-1;continue;
        }
        bytes=1;need=(unsigned char)ovaError.display[pos];
        need=need>=194 && need<=223?2:need>=224 && need<=239?3:need>=240 && need<=244?4:1;
        for(j=1;j<need;j++)if(pos+j>=n || ((unsigned char)ovaError.display[pos+j]&192)!=128)break;
        if(j==need)bytes=need;
        length=pos-start+bytes;
        if(length<=OVA_ERROR_COLUMNS) {
            memcpy(probe,ovaError.display+start,length);probe[length]=0;
        }
        if(pos>start && (length>OVA_ERROR_COLUMNS || UI_OVATextWidth(probe,UI_SMALLFONT)>OVA_ERROR_TEXT_WIDTH)) {
            end=lastSpace>=start?lastSpace+1:pos;
            ovaError.lines[ovaError.count].offset=start;
            ovaError.lines[ovaError.count++].bytes=end-start;
            start=pos=end;lastSpace=-1;continue;
        }
        if(ovaError.display[pos]==' ')lastSpace=pos;
        pos+=bytes;
    }
    ovaError.lines[ovaError.count].offset=start;
    ovaError.lines[ovaError.count++].bytes=n-start;
}
static void OVA_ErrorAcknowledge(void *item,int event) {
    if(event!=QM_ACTIVATED)return;
    trap_Cvar_Set("com_errorMessage","");
    UI_MainMenu();
}
static sfxHandle_t OVA_ErrorKey(int key) {
    int step=0,limit=ovaError.count-OVA_ERROR_VISIBLE_ROWS;
    if(limit<0)limit=0;
    switch(key) {
    case K_PGDN:step=OVA_ERROR_VISIBLE_ROWS;break;
    case K_PGUP:step=-OVA_ERROR_VISIBLE_ROWS;break;
    case K_MWHEELDOWN:step=3;break;
    case K_MWHEELUP:step=-3;break;
    case K_ENTER:case K_KP_ENTER:case K_ESCAPE:case K_MOUSE4:
        OVA_ErrorAcknowledge(NULL,QM_ACTIVATED);return menu_null_sound;
    default:return Menu_DefaultKey(&ovaError.menu,key);
    }
    ovaError.first+=step;
    if(ovaError.first<0)ovaError.first=0;
    if(ovaError.first>limit)ovaError.first=limit;
    return menu_null_sound;
}
static void OVA_ErrorDraw(void) {
    int i,index,last=ovaError.first+OVA_ERROR_VISIBLE_ROWS;
    char row[OVA_ERROR_COLUMNS+1],page[96];
    vec4_t panel={.063f,.063f,.071f,.93f},muted={.714f,.714f,.737f,1};
    /* This existing modal owns its background; Refresh skips the generic one.
     * Never erase its shared header afterwards with the old black fill. */
    UI_OVAConceptBackground(qfalse);
    UI_DrawString(OVA_UI_RIGHT-12,OVA_UI_HEADER_TEXT_Y,"ERROR",UI_RIGHT|UI_SMALLFONT,color_white);
    UI_FillRect(OVA_UI_LEFT,118,OVA_UI_RIGHT-OVA_UI_LEFT,214,panel);
    for(i=0;i<OVA_ERROR_VISIBLE_ROWS && ovaError.first+i<ovaError.count;i++) {
        index=ovaError.first+i;
        memcpy(row,ovaError.display+ovaError.lines[index].offset,ovaError.lines[index].bytes);
        row[ovaError.lines[index].bytes]=0;
        UI_DrawString(OVA_UI_LEFT+12,128+i*20,row,UI_SMALLFONT,color_white);
    }
    if(last>ovaError.count)last=ovaError.count;
    if(ovaError.count>OVA_ERROR_VISIBLE_ROWS) {
        Com_sprintf(page,sizeof(page),"LINES %i-%i / %i  |  PGUP / PGDN / WHEEL",ovaError.first+1,last,ovaError.count);
        UI_DrawString(OVA_UI_LEFT+12,338,page,UI_SMALLFONT,muted);
    }
    UI_DrawString(OVA_UI_LEFT,364,"Client version: " RATMOD_VERSION,UI_SMALLFONT,muted);
    UI_DrawString(OVA_UI_LEFT,386,"Details are in the console. OK returns to the main menu.",UI_SMALLFONT,muted);
    Menu_Draw(&ovaError.menu); /* Existing common OK widget, drawn after text. */
}
static qboolean OVA_ShowConnectionError(void) {
    memset(&ovaError,0,sizeof(ovaError));
    trap_Cvar_VariableStringBuffer("com_errorMessage",ovaError.message,sizeof(ovaError.message));
    if(!ovaError.message[0])return qfalse;
    OVA_ErrorWrap();
    ovaError.menu.fullscreen=qtrue;ovaError.menu.wrapAround=qtrue;ovaError.menu.ovaDialog=qtrue;
    ovaError.menu.showlogo=qfalse;ovaError.menu.draw=OVA_ErrorDraw;ovaError.menu.key=OVA_ErrorKey;
    ovaError.ok.generic.type=MTYPE_PTEXT;
    ovaError.ok.generic.flags=QMF_CENTER_JUSTIFY|QMF_NODEFAULTINIT;
    ovaError.ok.generic.x=OVA_UI_RIGHT-OVA_UI_ACTION_WIDTH/2;
    ovaError.ok.generic.y=OVA_UI_ACTION_Y;
    ovaError.ok.generic.left=OVA_UI_RIGHT-OVA_UI_ACTION_WIDTH;ovaError.ok.generic.right=OVA_UI_RIGHT;
    ovaError.ok.generic.top=OVA_UI_ACTION_Y-6;ovaError.ok.generic.bottom=ovaError.ok.generic.top+OVA_UI_ACTION_HEIGHT;
    ovaError.ok.generic.callback=OVA_ErrorAcknowledge;
    ovaError.ok.string="OK";ovaError.ok.color=color_white;ovaError.ok.style=UI_CENTER|UI_SMALLFONT;
    Menu_AddItem(&ovaError.menu,&ovaError.ok);
    uis.menusp=0;UI_PushMenu(&ovaError.menu);Menu_SetCursor(&ovaError.menu,0);m_entersound=qfalse;
    return qtrue;
}
