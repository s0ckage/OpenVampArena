/* Vertical viewport for the existing menucommon_s controls. Their callbacks,
 * value storage and apply/back transactions are unchanged. */
#define OVA_SCROLL_X ((menu->scrollRight ? menu->scrollRight : OVA_UI_RIGHT)+7)
#define OVA_SCROLL_W 10

static int OVA_ScrollIndex(menuframework_s *menu,const menucommon_s *item) {
    int i;if(!menu || !menu->scrollEnabled || !item)return -1;
    i=item->scrollIndex;
    if(i>=0 && i<menu->scrollCount && menu->scrollRows[i]==item)return i;
    return -1;
}
qboolean UI_OVAScrollIsRow(menucommon_s *item) {
    return item && OVA_ScrollIndex(item->parent,item)>=0;
}
static int OVA_ScrollMaximum(menuframework_s *menu) {
    int lines=menu->scrollCount;
    int maximum;
    if(menu->scrollSplit)lines=OVA_MAX(menu->scrollSplit,lines-menu->scrollSplit);
    maximum=lines*menu->scrollStep-(menu->scrollBottom-menu->scrollTop);
    return maximum>0?maximum:0;
}
void UI_OVAScrollLayout(menuframework_s *menu) {
    int i,y;if(!menu || !menu->scrollEnabled)return;
    menu->scrollOffset=(int)Com_Clamp(0,OVA_ScrollMaximum(menu),menu->scrollOffset);
    for(i=0;i<menu->scrollCount;i++) {
        menucommon_s *item=menu->scrollRows[i];
        int line=i;
        if(menu->scrollSplit) {
            item->left=OVA_UI_CONTENT_LEFT;item->right=315;
            if(i>=menu->scrollSplit) {
                line-=menu->scrollSplit;
                item->left=325;item->right=OVA_UI_RIGHT;
            }
            item->x=item->right-9;
        }
        y=menu->scrollTop+line*menu->scrollStep-menu->scrollOffset;
        if(menu->scrollRight)item->right=menu->scrollRight;
        item->y=y+(menu->scrollStep==OVA_DENSE_STEP?1:3);item->top=y;item->bottom=y+OVA_MIN(menu->scrollStep-1,OVA_UI_ROW_HEIGHT);
    }
}
void UI_OVAScrollConfigure(menuframework_s *menu,menucommon_s **rows,int count,
                            int top,int bottom,int step) {
    int i;qboolean same;
    if(!menu || count<0 || count>MAX_MENUITEMS || top>=bottom || step<OVA_DENSE_STEP)return;
    same=menu->scrollEnabled && count==menu->scrollCount && top==menu->scrollTop && bottom==menu->scrollBottom;
    for(i=0;same && i<count;i++)if(menu->scrollRows[i]!=rows[i])same=qfalse;
    if(!same){menu->scrollOffset=0;menu->scrollDragging=qfalse;}
    menu->scrollEnabled=qtrue;menu->scrollCount=count;
    menu->scrollTop=top;menu->scrollBottom=bottom;menu->scrollStep=step;
    for(i=0;i<count;i++){menu->scrollRows[i]=rows[i];rows[i]->scrollIndex=i;}
    UI_OVAScrollLayout(menu);
}
void UI_OVAScrollEnsure(menuframework_s *menu) {
    menucommon_s *item;int index,top,bottom;
    if(!menu || !menu->scrollEnabled || menu->cursor<0 || menu->cursor>=menu->nitems)return;
    item=menu->items[menu->cursor];index=OVA_ScrollIndex(menu,item);if(index<0)return;
    if(menu->scrollSplit && index>=menu->scrollSplit)index-=menu->scrollSplit;
    top=index*menu->scrollStep;bottom=top+item->bottom-item->top;
    if(top<menu->scrollOffset)menu->scrollOffset=top;
    if(bottom>menu->scrollOffset+menu->scrollBottom-menu->scrollTop)
        menu->scrollOffset=bottom-(menu->scrollBottom-menu->scrollTop);
    UI_OVAScrollLayout(menu);
}
qboolean UI_OVAScrollVisible(menucommon_s *item) {
    menuframework_s *menu=item?item->parent:NULL;
    if(OVA_ScrollIndex(menu,item)<0)return qtrue;
    return item->top>=menu->scrollTop && item->bottom<=menu->scrollBottom;
}
qboolean UI_OVAScrollHit(menucommon_s *item) {
    menuframework_s *menu=item?item->parent:NULL;
    if(OVA_ScrollIndex(menu,item)<0)return qtrue;
    return uis.cursory>=menu->scrollTop && uis.cursory<menu->scrollBottom;
}
void UI_OVAScrollClip(menucommon_s *item) {
    menuframework_s *menu=item?item->parent:NULL;
    if(OVA_ScrollIndex(menu,item)>=0)
        UI_OVAScissor(qtrue,OVA_UI_LEFT,menu->scrollTop,OVA_UI_RIGHT-OVA_UI_LEFT,menu->scrollBottom-menu->scrollTop);
    else UI_OVAScissor(qfalse,0,0,0,0);
}
static void OVA_ScrollThumb(menuframework_s *menu,float *top,float *height) {
    float viewport=menu->scrollBottom-menu->scrollTop;
    int maximum=OVA_ScrollMaximum(menu);
    *height=maximum?viewport*viewport/(viewport+maximum):viewport;
    if(*height<24)*height=24;
    *top=menu->scrollTop+(maximum?(viewport-*height)*menu->scrollOffset/maximum:0);
}
void UI_OVAScrollDraw(menuframework_s *menu) {
    vec4_t track={.12f,.12f,.14f,1},thumb={.52f,.12f,.2f,1},edge={.34f,.34f,.38f,1};
    float y,h;
    if(!menu || !menu->scrollEnabled || !OVA_ScrollMaximum(menu))return;
    UI_OVAScissor(qfalse,0,0,0,0);OVA_ScrollThumb(menu,&y,&h);
    UI_FillRect(OVA_SCROLL_X,menu->scrollTop,OVA_SCROLL_W,menu->scrollBottom-menu->scrollTop,track);
    UI_DrawRect(OVA_SCROLL_X,menu->scrollTop,OVA_SCROLL_W,menu->scrollBottom-menu->scrollTop,edge);
    if(menu->scrollDragging || (uis.cursorx>=OVA_SCROLL_X && uis.cursorx<=OVA_SCROLL_X+OVA_SCROLL_W && uis.cursory>=y && uis.cursory<=y+h))thumb[0]=.72f;
    UI_FillRect(OVA_SCROLL_X+1,y,OVA_SCROLL_W-2,h,thumb);
}
static void OVA_ScrollMove(menuframework_s *menu,int offset) {
    menucommon_s *focus=Menu_ItemAtCursor(menu);int i,direction=offset<menu->scrollOffset?-1:1;
    menu->scrollOffset=offset;UI_OVAScrollLayout(menu);
    /* Keep keyboard selection visible when wheel/track moves past it. Never
     * activate or alter a widget merely because the viewport changed. */
    if(OVA_ScrollIndex(menu,focus)>=0 &&
       (focus->top<menu->scrollTop || focus->bottom>menu->scrollBottom)) {
        for(i=direction>0?0:menu->scrollCount-1;i>=0 && i<menu->scrollCount;i+=direction) {
            menucommon_s *item=menu->scrollRows[i];
            if(item->top>=menu->scrollTop && item->bottom<=menu->scrollBottom &&
               !(item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED))) {
                Menu_SetCursorToItem(menu,item);return;
            }
        }
        /* A GL1 viewport may contain only unavailable GL2 options. Keep a
         * usable footer action selected instead of an invisible old row. */
        for(i=0;i<menu->nitems;i++) {
            menucommon_s *item=menu->items[i];
            if(OVA_ScrollIndex(menu,item)<0 && item->y>=400 &&
               !(item->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED|QMF_MOUSEONLY))) {
                Menu_SetCursor(menu,i);return;
            }
        }
    }
}
qboolean UI_OVAScrollMouse(menuframework_s *menu) {
    float y,h,travel;int maximum;
    if(!menu || !menu->scrollEnabled || !menu->scrollDragging)return qfalse;
    if(!trap_Key_IsDown(K_MOUSE1)){menu->scrollDragging=qfalse;return qfalse;}
    OVA_ScrollThumb(menu,&y,&h);maximum=OVA_ScrollMaximum(menu);
    travel=menu->scrollBottom-menu->scrollTop-h;
    if(travel>0)OVA_ScrollMove(menu,menu->scrollDragOffset+(int)((uis.cursory-menu->scrollDragY)*maximum/travel));
    return qtrue;
}
qboolean UI_OVAScrollKey(menuframework_s *menu,int key,qboolean down) {
    menucommon_s *item;int i,index,direction=0;float y,h;
    if(!menu || !menu->scrollEnabled || menu->scrollCapture)return qfalse;
    if(key==K_MOUSE1 && !down){qboolean dragged=menu->scrollDragging;menu->scrollDragging=qfalse;return dragged;}
    if(!down)return qfalse;
    item=Menu_ItemAtCursor(menu);index=OVA_ScrollIndex(menu,item);
    if(key==K_MOUSE1 && OVA_ScrollMaximum(menu)>0 && uis.cursorx>=OVA_SCROLL_X-2 && uis.cursorx<=OVA_SCROLL_X+OVA_SCROLL_W+2 &&
       uis.cursory>=menu->scrollTop && uis.cursory<=menu->scrollBottom) {
        OVA_ScrollThumb(menu,&y,&h);
        if(uis.cursory>=y && uis.cursory<=y+h) {
            menu->scrollDragging=qtrue;menu->scrollDragY=uis.cursory;menu->scrollDragOffset=menu->scrollOffset;
        } else OVA_ScrollMove(menu,menu->scrollOffset+(uis.cursory<y?-1:1)*(menu->scrollBottom-menu->scrollTop));
        return qtrue;
    }
    if(key==K_MWHEELUP || key==K_MWHEELDOWN || key==K_PGUP || key==K_PGDN) {
        int amount=(key==K_PGUP || key==K_PGDN)?menu->scrollBottom-menu->scrollTop:menu->scrollStep*3;
        if(key==K_MWHEELUP || key==K_PGUP)amount=-amount;
        OVA_ScrollMove(menu,menu->scrollOffset+amount);return qtrue;
    }
    if (key == K_HOME || key == K_KP_HOME || key == K_END || key == K_KP_END) {
        const qboolean first = key == K_HOME || key == K_KP_HOME;
        if (item && item->type == MTYPE_FIELD) return qfalse;
        if (item && item->type == MTYPE_SLIDER && (item->flags & QMF_OVA_FPS_BAR) &&
            !(item->flags & (QMF_GRAYED | QMF_INACTIVE | QMF_HIDDEN))) {
            Slider_Key((menuslider_s *)item, key);
            return qtrue;
        }
        if (item) {
            OVA_ScrollMove(menu, first ? 0 : OVA_ScrollMaximum(menu));
            return qtrue;
        }
    }
    if(key==K_UPARROW || key==K_KP_UPARROW)direction=-1;
    if(key==K_DOWNARROW || key==K_KP_DOWNARROW)direction=1;
    if(key==K_TAB)direction=trap_Key_IsDown(K_SHIFT)?-1:1;
    if(direction) {
        if(key!=K_TAB && item && (item->callback==OVA_CategoryEvent || item->ownerdraw==UI_OVASectionDraw))
            index=direction>0?-1:menu->scrollCount;
        if(key!=K_TAB && (index>=0 || (item && (item->callback==OVA_CategoryEvent || item->ownerdraw==UI_OVASectionDraw)))) {
            for(i=index+direction;i>=0 && i<menu->scrollCount;i+=direction) {
                menucommon_s *next=menu->scrollRows[i];
                if(!(next->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED|QMF_MOUSEONLY))){Menu_SetCursorToItem(menu,next);return qtrue;}
            }
            if(menu->settingsCategory)return OVA_SettingsFocusCategory(menu,menu->settingsCategory-1);
        }
        for(i=1;i<=menu->nitems;i++) {
            int next=(menu->cursor+menu->nitems+i*direction)%menu->nitems;
            menucommon_s *candidate=menu->items[next];
            if(!(candidate->flags&(QMF_HIDDEN|QMF_INACTIVE|QMF_GRAYED|QMF_MOUSEONLY))) {
                Menu_SetCursor(menu,next);return qtrue;
            }
        }
        return qtrue;
    }
    if(index>=0 && !(item->flags&(QMF_GRAYED|QMF_INACTIVE|QMF_HIDDEN)) &&
       (key==K_LEFTARROW || key==K_RIGHTARROW || key==K_KP_LEFTARROW || key==K_KP_RIGHTARROW || key==K_ENTER || key==K_KP_ENTER)) {
        if(key==K_KP_LEFTARROW)key=K_LEFTARROW;if(key==K_KP_RIGHTARROW)key=K_RIGHTARROW;
        if(item->type==MTYPE_SPINCONTROL){SpinControl_Key((menulist_s*)item,key);return qtrue;}
        if(item->type==MTYPE_RADIOBUTTON){RadioButton_Key((menuradiobutton_s*)item,key);return qtrue;}
        if(item->type==MTYPE_SLIDER){Slider_Key((menuslider_s*)item,key);return qtrue;}
    }
    return qfalse;
}
