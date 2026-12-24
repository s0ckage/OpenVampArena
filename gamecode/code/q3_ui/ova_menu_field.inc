/* Same atlas/13-unit ink as compact option labels, with measured glyph advances.
 * Passwords are masked as they are drawn: never copy or replace secret bytes. */
static void UI_OVAFieldCell(const char *text,int bytes,qboolean password,char cell[5]) {
    if (password) {
        cell[0]='*';
        cell[1]=0;
    } else {
        if (bytes>4) bytes=4;
        memcpy(cell,text,bytes);
        cell[bytes]=0;
    }
}
void UI_OVAFieldDraw(menufield_s *f,qboolean password) {
    int size=OVA_DENSE(&f->generic)?10:13;
    int i,next,cells,len=strlen(f->field.buffer),start=f->field.scroll,width=f->field.widthInChars;
    float room=width*SMALLCHAR_WIDTH,prefix=0,x,advance;
    char cell[5];
    qboolean focus=Menu_ItemAtCursor(f->generic.parent)==f;
    float *color=(f->generic.flags&QMF_GRAYED)?text_color_disabled:color_white;
    if(room>f->generic.right-f->generic.x-8)room=f->generic.right-f->generic.x-8;
    if(width<1 || room<2)return;
    if(start>len)start=len;
    if(start>f->field.cursor)start=f->field.cursor;
    if(start<0)start=0;
    for(i=start,cells=0;i<f->field.cursor;i=next,cells++) {
        next=OVA097_Utf8Next(f->field.buffer,i,len);
        UI_OVAFieldCell(f->field.buffer+i,next-i,password,cell);
        prefix+=UI_OVASizedLabelWidth(cell,size);
    }
    while(start<f->field.cursor && (cells>=width || prefix>room-2)) {
        next=OVA097_Utf8Next(f->field.buffer,start,len);
        UI_OVAFieldCell(f->field.buffer+start,next-start,password,cell);
        start=next;
        cells--;
        prefix-=UI_OVASizedLabelWidth(cell,size);
    }
    f->field.scroll=start;
    UI_OVADrawRowPlate(&f->generic);
    if(f->generic.name)UI_OVADrawSizedLabel(f->generic.left+8,f->generic.y+1,
        f->generic.name,f->generic.x-f->generic.left-16,size,color);
    x=f->generic.x;
    for(i=start,cells=0;i<len && cells<width;i=next,cells++) {
        next=OVA097_Utf8Next(f->field.buffer,i,len);
        UI_OVAFieldCell(f->field.buffer+i,next-i,password,cell);
        advance=UI_OVASizedLabelWidth(cell,size);
        if(x+advance>f->generic.x+room)break;
        /* Each literal glyph keeps the same height, including wide W/M and
         * caret characters in user commands. Width is never an8-unit squeeze. */
        UI_OVADrawSizedLabel((int)x,f->generic.y+1,cell,advance+1,size,color);x+=advance;
    }
    if(focus && !(f->generic.flags&QMF_GRAYED) && ((uis.realtime/250)&1))
        UI_FillRect(f->generic.x+prefix,
            f->generic.y+1,1,size+1,color);
}
