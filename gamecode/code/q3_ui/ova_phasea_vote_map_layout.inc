/* Viewport rows are independent of the existing server map-list protocol. */
#include "ova_phasea_ui_text_cells.h"
static void OVA_VoteMapHeadingDraw(void *ptr) {UI_OVAOverlayHeader(((menutext_s*)ptr)->string);}
static void OVA_VoteMapHitDraw(void *ptr) { /* The cached levelshot owns the visible card. */ }
static void OVA_VoteMapOptionDraw(void *ptr) {
    menucommon_s *item=ptr;vec4_t plate={.078f,.078f,.086f,1};const char *value;
    if(Menu_ItemAtCursor(item->parent)==item){plate[0]=.18f;plate[1]=.045f;plate[2]=.07f;}
    UI_FillRect(item->left,item->top,item->right-item->left,item->bottom-item->top,plate);
    UI_OVADrawSizedLabel(item->left+6,item->top+7,item->name,item==&s_votemenu_map.type.generic?38:45,11,color_white);
    if(item==&s_votemenu_map.type.generic)value=s_votemenu_map.type.itemnames[s_votemenu_map.type.curvalue];
    else value=s_votemenu_map.sort.curvalue?"ON":"OFF";
    UI_OVADisplayString(item->right-6,item->top+7,value,color_white,11,item->right-item->left-52,2);
}
static void OVA_VoteMapFilterDraw(void *ptr) {
    const char *label=s_votemenu_map.filter.generic.name;
    vec4_t plate={.078f,.078f,.086f,1};UI_FillRect(53,94,195,28,plate);
    UI_OVADrawSizedLabel(59,101,"FILTER",48,11,color_white);
    s_votemenu_map.filter.generic.name=NULL;MenuField_Draw(&s_votemenu_map.filter);s_votemenu_map.filter.generic.name=label;
}
static void OVA_VoteMapBounds(menucommon_s *item,int left,int top,int width,int height) {
    item->x=item->left=left;item->y=item->top=top;item->right=left+width;item->bottom=top+height;
}
static void OVA_VoteMapLayout(void) {
    int i;
    s_votemenu_map.banner.generic.type=MTYPE_PTEXT;s_votemenu_map.banner.generic.ownerdraw=OVA_VoteMapHeadingDraw;
    s_votemenu_map.banner.generic.flags|=QMF_INACTIVE;
    s_votemenu_map.back.generic.y=s_votemenu_map.go.generic.y=435;
    OVA_VoteMapBounds(&s_votemenu_map.filter.generic,111,101,137,21);
    s_votemenu_map.filter.generic.left=53;s_votemenu_map.filter.generic.top=94;s_votemenu_map.filter.generic.bottom=122;
    s_votemenu_map.filter.field.widthInChars=12;s_votemenu_map.filter.generic.ownerdraw=OVA_VoteMapFilterDraw;
    OVA_VoteMapBounds(&s_votemenu_map.type.generic,260,94,189,28);s_votemenu_map.type.generic.ownerdraw=OVA_VoteMapOptionDraw;
    OVA_VoteMapBounds(&s_votemenu_map.sort.generic,461,94,126,28);s_votemenu_map.sort.generic.ownerdraw=OVA_VoteMapOptionDraw;
    for(i=0;i<MAX_MAPSPERPAGE;i++){
        int left=53+(i%MAX_MAPCOLS)*134,top=128+(i/MAX_MAPCOLS)*122;
        menubitmap_s *pic=&s_votemenu_map.mappics[i],*hit=&s_votemenu_map.mapbuttons[i];
        pic->generic.x=left;pic->generic.y=top;pic->width=130;pic->height=118;
        OVA_VoteMapBounds(&hit->generic,left,top,130,118);hit->width=130;hit->height=118;hit->generic.ownerdraw=OVA_VoteMapHitDraw;
    }
    s_votemenu_map.arrows.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    s_votemenu_map.mapname.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;s_votemenu_map.page.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    s_votemenu_map.prevpage.generic.flags |= QMF_HIDDEN|QMF_INACTIVE;
    s_votemenu_map.nextpage.generic.flags |= QMF_HIDDEN|QMF_INACTIVE;
    s_votemenu_map.go.generic.flags&=~QMF_GRAYED;
    if(!filtered_list.num_maps)s_votemenu_map.go.generic.flags|=QMF_GRAYED|QMF_INACTIVE;
}
static void OVA_VoteMapName(int left,int top,const char *name) {
    const unsigned char *p=(const unsigned char*)name,*begin;char line[MAX_MAPNAME_LENGTH+4];int length=0,row=0,n;
    while(*p){
        begin=p;OVA_UINextTextCode(&p);n=(int)(p-begin);if(length+n>=(int)sizeof(line))return;
        memcpy(line+length,begin,n);line[length+n]=0;
        if(length&&UI_OVASizedLabelWidth(line,9)>122){line[length]=0;UI_OVADrawSizedLabel(left,top+row++*10,line,122,9,color_white);length=0;memcpy(line,begin,n);line[n]=0;}
        length+=n;
    }
    if(length)UI_OVADrawSizedLabel(left,top+row*10,line,122,9,color_white);
}

static int OVA_VoteMapLastRow(void) {
    int rows=(filtered_list.num_maps+MAX_MAPCOLS-1)/MAX_MAPCOLS;
    return rows>MAX_MAPROWS ? rows-MAX_MAPROWS : 0;
}
static void OVA_VoteMapScrollTo(int row) {
    int last=OVA_VoteMapLastRow();
    if(row<0)row=0;
    if(row>last)row=last;
    if(row==s_votemenu_map.pagenum)return;
    s_votemenu_map.pagenum=row;
    UI_VoteMapMenu_Update();
}
static void OVA_VoteMapScrollDraw(void) {
    int thumb,travel,y,row,last=OVA_VoteMapLastRow();
    vec4_t track={.12f,.12f,.14f,1},ink={.52f,.12f,.2f,1};
    if(!last)return;
    thumb=242*MAX_MAPROWS/(last+MAX_MAPROWS);
    if(thumb<24)thumb=24;
    travel=242-thumb;
    if(s_votemenu_map.dragging && trap_Key_IsDown(K_MOUSE1)){
        row=((uis.cursory-128-s_votemenu_map.dragOffset)*last+travel/2)/travel;
        OVA_VoteMapScrollTo(row);
    } else s_votemenu_map.dragging=qfalse;
    y=128+travel*s_votemenu_map.pagenum/last;
    UI_FillRect(591,128,10,242,track);
    UI_FillRect(592,y,8,thumb,ink);
}
static sfxHandle_t OVA_VoteMapKey(int key) {
    menucommon_s *item=Menu_ItemAtCursor(&s_votemenu_map.menu);
    int last=OVA_VoteMapLastRow();
    int slot,index,top,delta,thumb,y;
    if(key==K_MOUSE1 && last && uis.cursorx>=589 && uis.cursorx<=603 &&
       uis.cursory>=128 && uis.cursory<=370){
        thumb=242*MAX_MAPROWS/(last+MAX_MAPROWS);
        if(thumb<24)thumb=24;
        y=128+(242-thumb)*s_votemenu_map.pagenum/last;
        s_votemenu_map.dragOffset=(uis.cursory>=y && uis.cursory<y+thumb)?uis.cursory-y:thumb/2;
        s_votemenu_map.dragging=qtrue;
        OVA_VoteMapScrollDraw();
        return menu_move_sound;
    }
    if(key==K_PGUP || key==K_PGDN || key==K_MWHEELUP || key==K_MWHEELDOWN){
        delta=(key==K_PGUP || key==K_PGDN)?MAX_MAPROWS:1;
        if(key==K_PGUP || key==K_MWHEELUP)delta=-delta;
        OVA_VoteMapScrollTo(s_votemenu_map.pagenum+delta);
        return menu_move_sound;
    }
    if(item && item->id>=ID_PICTURES && item->id<ID_PICTURES+MAX_MAPSPERPAGE){
        switch(key){
        case K_UPARROW:case K_KP_UPARROW:delta=-MAX_MAPCOLS;break;
        case K_DOWNARROW:case K_KP_DOWNARROW:delta=MAX_MAPCOLS;break;
        case K_LEFTARROW:case K_KP_LEFTARROW:delta=-1;break;
        case K_RIGHTARROW:case K_KP_RIGHTARROW:delta=1;break;
        default:return Menu_DefaultKey(&s_votemenu_map.menu,key);
        }
        top=s_votemenu_map.pagenum*MAX_MAPCOLS;
        slot=item->id-ID_PICTURES;
        index=top+slot+delta;
        if(index<0 || index>=filtered_list.num_maps)return Menu_DefaultKey(&s_votemenu_map.menu,key);
        if(index<top)OVA_VoteMapScrollTo(index/MAX_MAPCOLS);
        if(index>=top+MAX_MAPSPERPAGE)OVA_VoteMapScrollTo(index/MAX_MAPCOLS-MAX_MAPROWS+1);
        Menu_SetCursorToItem(&s_votemenu_map.menu,&s_votemenu_map.mapbuttons[index-s_votemenu_map.pagenum*MAX_MAPCOLS]);
        return menu_move_sound;
    }
    return Menu_DefaultKey(&s_votemenu_map.menu,key);
}
