/* Phase A presentation for existing team/vote choices. No action/CVAR/state writes.
 * Shared original font/header/footer, existing IDs/handlers/disabled gates. */
#ifndef OVA_PHASEA_CHOICE_MENU_H
#define OVA_PHASEA_CHOICE_MENU_H
void OVA_ChoiceDraw(void *ptr,qboolean selected);
void OVA_ChoiceMenu(menuframework_s *menu,menutext_s *title,int selectedId);
/* Q3LCC/q3asm keeps header function symbols across units. One implementation
 * in ui_atoms, matching the existing shared UTF8 text-cell architecture. */
#ifdef OVA_PHASEA_CHOICE_IMPLEMENTATION

void OVA_ChoiceDraw(void *ptr,qboolean selected) {
    menutext_s *text=ptr;menucommon_s *item=&text->generic;
    vec4_t plate={.078f,.078f,.086f,1},ink={.95f,.95f,.94f,1};
    if(selected){plate[0]=.298f;plate[1]=.0275f;plate[2]=.0824f;}
    if(Menu_ItemAtCursor(item->parent)==item){plate[0]+=.09f;plate[1]+=.04f;plate[2]+=.05f;}
    if(item->flags&QMF_GRAYED)ink[3]=.45f;
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    UI_OVADrawSizedLabel(item->left+10,item->top+8,text->string,item->right-item->left-20,12,ink);
}
static void OVA_ChoiceHeadingDraw(void *ptr) {
    UI_OVAOverlayHeader(((menutext_s*)ptr)->string);
}
static void OVA_ChoiceRowDraw(void *ptr) {
    OVA_ChoiceDraw(ptr,(((menucommon_s*)ptr)->flags&QMF_HIGHLIGHT)!=0);
}
void OVA_ChoiceMenu(menuframework_s *menu,menutext_s *title,int selectedId) {
    int i,count=0,row=0,step,top,validSelection=0;
    title->generic.type=MTYPE_PTEXT;title->generic.x=320;title->generic.y=16;
    title->generic.flags|=QMF_INACTIVE;title->generic.ownerdraw=OVA_ChoiceHeadingDraw;title->style=UI_CENTER;
    for(i=0;i<menu->nitems;i++){
        menucommon_s *item=menu->items[i];menutext_s *text=(menutext_s*)item;
        if(item!=&title->generic && item->type==MTYPE_PTEXT && text->string &&
           *text->string && Q_stricmp(text->string,"BACK") && !(item->flags&QMF_HIDDEN))count++;
    }
    step=count>10?24:count<=4?44:count>=9?28:34;top=count>10?104:count<=4?145:126;
    for(i=0;i<menu->nitems;i++){
        menucommon_s *item=menu->items[i];menutext_s *text=(menutext_s*)item;
        if(item->type==MTYPE_BITMAP && item->name &&
           (strstr(item->name,"/back_") || strstr(item->name,"/accept_"))){item->y=435;continue;}
        if(item==&title->generic || item->type!=MTYPE_PTEXT || !text->string || !*text->string)continue;
        if(!Q_stricmp(text->string,"BACK")){item->y=435;continue;}
        if(item->flags&QMF_HIDDEN)continue;
        item->x=item->left=53;item->right=587;item->y=item->top=top+row++*step;
        item->bottom=item->top+(step<30?step-2:32);item->ownerdraw=OVA_ChoiceRowDraw;
        if(item->id==selectedId)item->flags|=QMF_HIGHLIGHT;else item->flags&=~QMF_HIGHLIGHT;
        if(item->id==selectedId && !(item->flags&(QMF_INACTIVE|QMF_GRAYED)))validSelection=1;
    }
    if(selectedId>=0)for(i=0;i<menu->nitems;i++){
        menucommon_s *item=menu->items[i];
        if(item->type==MTYPE_BITMAP && item->name && strstr(item->name,"/accept_")){
            if(validSelection)item->flags&=~(QMF_INACTIVE|QMF_GRAYED);
            else item->flags|=QMF_INACTIVE|QMF_GRAYED;
        }
    }
}
#endif /* single implementation */
#endif
