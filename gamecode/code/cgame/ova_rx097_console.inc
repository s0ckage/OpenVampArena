#define OVA_NAME_RENDER
#include "../qcommon/ova_name_style.h"
static int OVA097_ConsoleScalarBytes(const char *text) {
    const char *end=text;OVA_TextScalar(&end);return end-text;
}
/* Carry the resolved state, rather than raw history, across a wrapped line. */
static char *OVA_WriteRGB(char *p,unsigned int rgb) {
    int shift;
    *p++='^';*p++='x';
    for(shift=20;shift>=0;shift-=4)*p++="0123456789abcdef"[(rgb>>shift)&15];
    return p;
}
static char *OVA097_ConsoleCommit(console_t *console,char *p) {
    *p=0;
    CG_InvalidateConsoleRow(console, console->insertIdx%CONSOLE_MAXHEIGHT);
    console->msgTimes[console->insertIdx%CONSOLE_MAXHEIGHT]=cg.time;
    console->insertIdx++;
    p=console->msgs[console->insertIdx%CONSOLE_MAXHEIGHT];
    return p;
}
static char *OVA_ContinueInk(char *p,const ovaNameInk_t *ink) {
    if(ink->face!=OVA_NO_INK) {
        if(ink->face & OVA_PALETTE_INK){*p++='^';*p++='0'+(ink->face&15);}
        else {p=OVA_WriteRGB(p,ink->face);*p++='^';*p++='N';}
    }
    if(ink->shade!=OVA_NO_INK)p=OVA_WriteRGB(p,ink->shade);
    if(ink->pulse){*p++='^';*p++=ink->pulse;}
    if(ink->flash){*p++='^';*p++=ink->flash;}
    *p=0;return p;
}
static void CG_AddConsoleRows(const char *str,console_t *console) {
    char *line,*p;int len=0,bytes,capacity,token;
    unsigned int rgb;
    ovaNameInk_t ink;
    line=console->msgs[console->insertIdx%CONSOLE_MAXHEIGHT];p=line;*p=0;
    capacity=sizeof(console->msgs[0])-1;
    OVA_NameReset(&ink);
    while(*str) {
        if(*str=='\n') {
            p=line=OVA097_ConsoleCommit(console,p);len=0;str++;OVA_NameReset(&ink);
            if(!*str)return;continue;
        }
        rgb=0;token=OVA_NameToken(str,&rgb);
        bytes=token?token:OVA097_ConsoleScalarBytes(str);
        if((!token && len>=CONSOLE_WIDTH) || p-line+bytes>capacity) {
            line=OVA097_ConsoleCommit(console,p);p=OVA_ContinueInk(line,&ink);len=0;
        }
        if (*str == OVA_NAME_BOUNDARY)
            OVA_NameReset(&ink);
        else if (token)
            OVA_NameControl(&ink,str[1],rgb);
        else
            len++;
        memcpy(p,str,bytes);p+=bytes;str+=bytes;
    }
    OVA097_ConsoleCommit(console,p);
}

void CG_AddToGenericConsole(const char *str,console_t *console) {
    qboolean chat = console == &cgs.chat || console == &cgs.teamChat;
    int first=console->insertIdx;
    CG_AddConsoleRows(str,console);
    if(chat){
        console_t *history=&cgs.ovaChatHistory;
        int i;
        OVA_MeasureChat(console,first);
        for(i=MAX(first,console->insertIdx-CONSOLE_MAXHEIGHT);i<console->insertIdx;i++){
            int from=i%CONSOLE_MAXHEIGHT,to=history->insertIdx%CONSOLE_MAXHEIGHT;
            Q_strncpyz(history->msgs[to],console->msgs[from],sizeof(history->msgs[to]));
            history->msgTimes[to]=console->msgTimes[from];
            history->indent[to]=console->indent[from];history->span[to]=console->span[from];
            CG_InvalidateConsoleRow(history,to);
            history->insertIdx++;
        }
    }else if(console==&cgs.ovaChatHistory)OVA_MeasureChat(console,first);
}

void CG_AddToSingleLineConsole(const char *str,console_t *console) {
    CG_AddConsoleRows(str,console);
}
