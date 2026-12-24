/* SPDX-License-Identifier: GPL-2.0-or-later
 * Local end-of-match dialog. The live game owns player input, the detached
 * renderer owns its isolated home, software mixer and capture lifetime. */
#include "../qcommon/json.h"
#define FILM_PROFILES 128
typedef struct { int count; char names[FILM_PROFILES][48]; } filmList_t;
static const char *const hudKeys[] = {
    "cg_hudMatchLayout","cg_hudRaceLayout","cg_hudMatchExtra","cg_hudRaceExtra",
    "cg_hudMatchHealth","cg_hudRaceHealth","cg_hudStatOrder",
    "cg_showWarmup","cg_showPreRound","cg_drawTeamOverlay","cg_liveBar","cg_weaponBarStyle",
    "cg_hudDamageIndicator","cg_receivedDamage","cg_receivedDamageSize","cg_receivedDamageAlpha",
    "cg_receivedDamageDuration","cg_receivedDamageTravel","cg_vampHeal","cg_vampHealSize",
    "cg_vampHealAlpha","cg_vampHealDuration","cg_vampHealTravel"
};
static struct {
    int switchAt, countdown, hud;
    filmList_t huds, graphics;
    char hudValues[ARRAY_LEN(hudKeys)][256], graphicsDir[32];
	char clips[OVA_PODIUM_SIZE][MAX_QPATH], map[MAX_QPATH], status[MAX_OSPATH];
	int mask, selected, profile, percent, serverId;
	int noHUD, aim, shape, size, color, edge, alpha;
	float x, y;
	unsigned nextPoll, lastProgress;
	qboolean open, saving, failed, advanced, allowAdvanced, profilesLoaded;
} film;
static const char *const filmProfiles[] = {
	"Current settings", "Competitive", "Balanced", "Visibility", "Normal", "Cinema"
};

void CL_CloseHighlightDialog( void ) {
    if ( film.open ) CL_ResetMouseDeltas();
    memset(&film,0,sizeof(film));
}

void CL_HighlightMapChange( int at ) {
    int64_t left=(int64_t)at-cl.serverTime;
    if (film.open && left>0 && left<=5000) film.switchAt=at;
}

/* Read only local profile files. Never execute profile contents or search
 * PK3s, server-supplied gamedirs or other installations. */
static void Film_List( filmList_t *list, const char *dir, const char *ext ) {
    int n=0,i;
    char **names=Sys_ListFiles(FS_BuildOSPath(FS_GetHomePath(),DEFAULT_GAME,dir),ext,NULL,&n,0);
    for(i=0;i<n && list->count<FILM_PROFILES;i++) {
        int len=(int)strlen(names[i])-(int)strlen(ext),j;
        if(len<1 || len>46 || Q_stricmp(names[i]+len,ext) ||
           (int)strspn(names[i],"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789- ")!=len) continue;
        for(j=list->count;j>0 && Q_stricmpn(names[i],list->names[j-1],len)<0;j--)
            Q_strncpyz(list->names[j],list->names[j-1],sizeof(list->names[j]));
        Q_strncpyz(list->names[j],names[i],len+1);
        list->count++;
    }
    if(names) Sys_FreeFileList(names);
}

static qboolean Film_Read( const char *dir, const char *name, const char *ext,
                            char *text, int size, const char *format ) {
    char kind[40],rel[128];
    FILE *fp;
    int len;
    Com_sprintf(rel,sizeof(rel),"%s/%s%s",dir,name,ext);
    fp=Sys_FOpen(FS_BuildOSPath(FS_GetHomePath(),DEFAULT_GAME,rel),"rb");
    if(!fp) return qfalse;
    len=(int)fread(text,1,size-1,fp);
    fclose(fp);
    if(!len || len>=size-1 || text[0]!='{' || memchr(text,0,len))return qfalse;
    text[len]=0;
    JSON_ValueGetString(JSON_ObjectGetNamedValue(text,text+len,"format"),text+len,kind,sizeof(kind));
    return !strcmp(kind,format);
}

static qboolean Film_LoadHUD(int slot) {
    static const int limits[][2]={{0,1},{0,1},{0,4},{0,1},{0,15},{0,1},{0,2},{8,40},{0,1},
        {150,2000},{0,120},{0,2},{8,40},{0,1},{150,2000},{0,120}};
    char text[32770],values[ARRAY_LEN(hudKeys)][256]={{0}};
    const char *end,*opts,*layouts;
    int i;
    if (!slot) { film.hud=0; return qtrue; }
    if(!Film_Read("hud",film.huds.names[slot-1],".ovahud",text,sizeof(text),"OVA-HUD-1"))return qfalse;
    end=text+strlen(text);
    layouts=JSON_ObjectGetNamedValue(text,end,"layouts");
    opts=JSON_ObjectGetNamedValue(text,end,"options");
    if(!layouts || !opts)return qfalse;
    for(i=0;i<ARRAY_LEN(hudKeys);i++) {
        char *v=values[i];
        JSON_ValueGetString(JSON_ObjectGetNamedValue(i<4?layouts:opts,end,hudKeys[i]),end,v,256);
        if(i<4) {
            if(strncmp(v,"v4",2) || strlen(v)!=(i<2?242:167) ||
                strspn(v+2,"0123456789abcdefABCDEF")!=strlen(v+2))return qfalse;
            if(i>=2) {
                /* Extra[0] is the independent reticle, including its placement. */
                const char *live=Cvar_VariableString(hudKeys[i]);
                memcpy(v+2,strlen(live)>=17 && (live[1]=='3'||live[1]=='4') ? live+2 : "2801e064fffffff",15);
            }
        } else if(*v && i<7) {
            if(strlen(v)!=(i==6?4:23) || strspn(v,"0123456789abcdefABCDEF")!=strlen(v))return qfalse;
        } else if (*v && (strlen(v)>16 || strspn(v,"0123456789.+-")!=strlen(v) || !Q_isanumber(v) ||
                   atof(v)<limits[i-7][0] || atof(v)>limits[i-7][1]))return qfalse;
    }
    memcpy(film.hudValues,values,sizeof(values));
    film.hud=slot;
    return qtrue;
}

const char *CL_FilmHudValue(const char *key) {
    int i;
    if (!film.hud || !CL_HighlightDialog() || !key) return NULL;
    for(i=0;i<ARRAY_LEN(hudKeys);i++)
        if (film.hudValues[i][0] && !Q_stricmp(key,hudKeys[i]))return film.hudValues[i];
    return NULL;
}

static void Film_Profiles(void) {
    const char *backend=Cvar_VariableString("cl_renderer");
    Com_sprintf(film.graphicsDir,sizeof(film.graphicsDir),"graphics/%s",
        !Q_stricmp(backend,"opengl2")?"GL2":!Q_stricmp(backend,"vulkan")?"VK":"GL1");
    film.profilesLoaded=qtrue;
    if(film.allowAdvanced) Film_List(&film.huds,"hud",".ovahud");
    Film_List(&film.graphics,film.graphicsDir,".gfx");
}

static void Film_Open( void ) {
	int i;
	if ( !podium.started || cls.state != CA_ACTIVE || !CL_MatchIntermission() ) return;
	memset( &film, 0, sizeof(film) );
	for ( i = 0; i < OVA_PODIUM_SIZE; ++i ) {
		if ( !podium.clips[i].played ) continue;
		Q_strncpyz( film.clips[i], podium.clips[i].path, sizeof(film.clips[i]) );
		film.mask |= 1 << i;
	}
	if ( !film.mask ) return;
	Q_strncpyz( film.map, cl.mapname, sizeof(film.map) );
	film.x = 428; film.y = 218;
	film.selected = podium.selected & film.mask;
    film.profile = 5;
    film.allowAdvanced = Cvar_VariableIntegerValue("cl_ovaAdvancedExport") != 0;
    film.noHUD = 1;
    film.aim = film.allowAdvanced ? 0 : 2;
    film.size = film.edge = film.alpha = 1;
	film.open = qtrue;
	film.serverId = cl.serverId;
	CL_ResetMouseDeltas();
}

qboolean CL_HighlightDialog( void ) {
	return film.open && cls.state == CA_ACTIVE && !clc.demoplaying &&
        film.serverId == cl.serverId && CL_MatchIntermission();
}

/* Bit 0 distinguishes the export view from regular play. The preview
 * and recorder go through exactly the same cgame reticle renderer. */
int CL_FilmStyle( void ) {
	if ( Replay_ExportWorker() ) return Cvar_VariableIntegerValue( "cl_ovaFilmStyle" );
	if ( !CL_HighlightDialog() ) return 0;
	return 1 | (film.hud<<14) | (film.noHUD<<1) | (film.aim<<2) | (film.shape<<4) | (film.size<<6) |
		(film.color<<8) | (film.edge<<11) | (film.alpha<<12);
}

static qboolean Film_Launch( void ) {
#ifdef _WIN32
	wchar_t python[MAX_OSPATH*2], script[MAX_OSPATH*2], job[MAX_OSPATH*2], line[MAX_OSPATH*7], *slash;
	PROCESS_INFORMATION process = { 0 };
	STARTUPINFOW startup = { 0 };
	char relative[MAX_QPATH], osPath[MAX_OSPATH];
	char graphics[32770];
	const qboolean named=film.profile>=ARRAY_LEN(filmProfiles);
	fileHandle_t out;
	int i;
	DWORD len = GetModuleFileNameW( NULL, python, ARRAY_LEN(python) );
	if ( !len || len >= ARRAY_LEN(python)-48 || !(slash = wcsrchr(python,L'\\')) ) return qfalse;
	*slash = 0;
	if ( !(slash = wcsrchr(python,L'\\')) ) return qfalse;
	*slash = 0;
	wcscpy( script, python );
	wcscat( script, L"\\runtime\\highlight_export.py" );
	wcscat( python, L"\\runtime\\python\\python.exe" );
	if ( GetFileAttributesW(script) == INVALID_FILE_ATTRIBUTES || GetFileAttributesW(python) == INVALID_FILE_ATTRIBUTES )
		return qfalse;
	Com_sprintf( relative, sizeof(relative), "replays/capture-%lu-%llu.txt",
		(unsigned long)GetCurrentProcessId(), (unsigned long long)Sys_Microseconds() );
	Q_strncpyz( osPath, FS_BuildOSPath(FS_GetHomePath(),DEFAULT_GAME,relative), sizeof(osPath) );
	if ( !MultiByteToWideChar(CP_ACP,0,osPath,-1,job,ARRAY_LEN(job)) ) return qfalse;
	if ( _snwprintf(line,ARRAY_LEN(line),L"\"%ls\" -I -B \"%ls\" \"%ls\"",python,script,job)<0 ) return qfalse;
	if(named && !Film_Read(film.graphicsDir,film.graphics.names[film.profile-ARRAY_LEN(filmProfiles)],
        ".gfx",graphics,sizeof(graphics),"OVA-GFX-1"))return qfalse;
	out = FS_FOpenFileWrite( relative );
	if ( !out ) return qfalse;
	FS_Printf( out, "%s\nwidth=%i\nheight=%i\n", !named && film.profile ? filmProfiles[film.profile] : "current",
		1920, 1080 );
	for ( i = 0; i < OVA_PODIUM_SIZE; ++i )
		if ( film.selected & (1 << i) ) FS_Printf( out, "%d=%s\n", i+1, film.clips[i] );
	FS_Printf( out, "style=%d\n", CL_FilmStyle() );
	Cvar_WriteFilmSettings( out );
	if (film.hud) for (i=0;i<ARRAY_LEN(hudKeys);i++)
		if (film.hudValues[i][0]) FS_Printf(out,"%s=%s\n",hudKeys[i],film.hudValues[i]);
	if (named) {
		const char *end=graphics+strlen(graphics),*values=JSON_ObjectGetNamedValue(graphics,end,"values"),*name;
		for(i=0;values && (name=Com_FilmGraphicsKey(i))!=NULL;i++) {
			char v[24];
			JSON_ValueGetString(JSON_ObjectGetNamedValue(values,end,name),end,v,sizeof(v));
			if (*v && Q_isanumber(v) && strspn(v,"0123456789.+-eE")==strlen(v)) FS_Printf(out,"%s=%s\n",name,v);
		}
	}
	FS_FCloseFile( out );
	COM_StripExtension( osPath, film.status, sizeof(film.status) );
	Q_strcat( film.status, sizeof(film.status), ".status" );
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESHOWWINDOW;
	startup.wShowWindow = SW_HIDE;
	if ( !CreateProcessW(python,line,NULL,NULL,FALSE,CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
		NULL,NULL,&startup,&process) ) return qfalse;
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	film.lastProgress = film.nextPoll = (unsigned)Sys_Milliseconds();
	film.percent = 0;
	return qtrue;
#else
	return qfalse;
#endif
}

static void Film_Tick( unsigned now ) {
	if ( !film.open ) return;
	if ( cls.state < CA_CONNECTED || clc.demoplaying ) { CL_CloseHighlightDialog(); return; }
	if ( cls.state != CA_ACTIVE ) return;
	if ( Q_stricmp( film.map, cl.mapname ) ) { CL_CloseHighlightDialog(); return; }
	/* Never retain input during a subsequent warmup or match. */
	if ( !CL_MatchIntermission() || film.serverId != cl.serverId ) {
		CL_CloseHighlightDialog();
		return;
	}
	film.countdown=0;
	if (film.switchAt) {
		int64_t left=(int64_t)film.switchAt-cl.serverTime;
		if (left<=0) { CL_CloseHighlightDialog(); return; }
		if (left<=3000) film.countdown=(int)((left+999)/1000);
	}
	if ( film.saving && (int)(now-film.nextPoll) >= 0 ) {
		FILE *in = Sys_FOpen( film.status, "rb" );
		int progress = film.percent;
		film.nextPoll = now+250;
		if ( in ) {
			if ( fscanf(in,"%d",&progress) != 1 ) progress = film.percent;
			fclose(in);
		}
		if ( progress > film.percent ) film.lastProgress = now;
		if ( progress < 0 || now-film.lastProgress > 610000u ) {
			film.saving = qfalse;
			film.failed = qtrue;
		} else if ( progress >= 100 ) {
			CL_CloseHighlightDialog();
			Com_Printf( "Highlights saved to videos/Highlights\n" );
		} else film.percent = progress;
	}
}

/* Shared layout in the same 640x480 space as the UI. The two empty
 * lines on the left are headings, never clickable parts of a button. */
enum { FILM_LEFT=22, FILM_RIGHT=446, FILM_WIDTH=172, FILM_HEIGHT=28 };
static const struct { int x, y; } filmButtons[] = {
	{FILM_LEFT,112}, {FILM_LEFT,146}, {FILM_LEFT,180},
	{FILM_LEFT,248}, {FILM_LEFT,384}, {FILM_LEFT,418}, {FILM_LEFT,282},
	{FILM_RIGHT,112}, {FILM_RIGHT,146}, {FILM_RIGHT,180},
	{FILM_RIGHT,248}, {FILM_RIGHT,282}, {FILM_RIGHT,316}, {FILM_LEFT,316}
};

static int Film_ChoiceHit(void) {
    if (liveReplay.choiceY<382 || liveReplay.choiceY>=414) return -1;
    if (liveReplay.choiceX>=190 && liveReplay.choiceX<314) return 0;
    if (liveReplay.choiceX>=326 && liveReplay.choiceX<450) return 1;
    return -1;
}

static qboolean Film_Choose(int key, qboolean repeated) {
    const int bit=1<<(liveReplay.rank-1);
    int hit;
    if (!liveReplay.confirm) {
        if (key!=K_ENTER && key!=K_KP_ENTER) return qfalse;
        if (!repeated) {
            liveReplay.confirm=qtrue;
            liveReplay.decline=qfalse;
            liveReplay.choiceX=320;
            liveReplay.choiceY=398;
        }
        return qtrue;
    }
    if (repeated) return qtrue;
    switch(key) {
    case K_ESCAPE: liveReplay.confirm=qfalse; return qtrue;
    case K_LEFTARROW: case K_RIGHTARROW:
        liveReplay.decline=!liveReplay.decline;
        liveReplay.choiceX=320;
        return qtrue;
    case K_MOUSE1:
        hit=Film_ChoiceHit();
        if (hit<0) return qtrue;
        liveReplay.decline=hit!=0;
        break;
    case K_ENTER: case K_KP_ENTER: break;
    default: return qfalse;
    }
    if (liveReplay.decline) podium.selected &= ~bit;
    else podium.selected |= bit;
    liveReplay.confirm=qfalse;
    CL_ResetMouseDeltas();
    return qtrue;
}

static void Film_Prompt(void) {
    const vec4_t dark={.05f,.08f,.12f,.96f},hot={.86f,.20f,.12f,1},idle={.16f,.21f,.26f,1};
    qhandle_t cursor;
    if (Key_GetCatcher()) return;
    if (!liveReplay.confirm) {
        SCR_FillRect(147,420,346,32,dark);
        SCR_DrawLabelBox(147,430,346,qtrue,(podium.selected&(1<<(liveReplay.rank-1)))?
            "ENTER  CHANGE SELECTION     SPACE  FINISH":"ENTER  SELECT CLIP     SPACE  FINISH",colorWhite);
        return;
    }
    SCR_FillRect(174,338,292,106,dark);
    SCR_DrawLabelBox(174,351,292,qtrue,"SAVE THIS HIGHLIGHT?",colorWhite);
    SCR_FillRect(190,382,124,32,liveReplay.decline?idle:hot);
    SCR_FillRect(326,382,124,32,liveReplay.decline?hot:idle);
    SCR_DrawLabelBox(190,392,124,qtrue,"YES",colorWhite);
    SCR_DrawLabelBox(326,392,124,qtrue,"NO",colorWhite);
    SCR_DrawLabelBox(174,423,292,qtrue,"< > SELECT    ENTER CONFIRM    ESC CANCEL",colorWhite);
    cursor=re.RegisterShaderNoMip("gfx/openvamparena/ui/cursor");
    if (cursor) SCR_DrawPic(liveReplay.choiceX-13,liveReplay.choiceY-12.5f,32,32,cursor);
}

static int Film_Hit( void ) {
	int i;
    if (film.allowAdvanced && film.x>=FILM_LEFT && film.x<FILM_LEFT+FILM_WIDTH && film.y>=22 && film.y<50) return 14;
    for ( i=0; i<ARRAY_LEN(filmButtons); ++i ) {
		const float dx = film.x-(film.advanced ? filmButtons[i].x : FILM_RIGHT), dy = film.y-filmButtons[i].y;
		if ((!film.allowAdvanced && i>=6) || (!film.advanced && (i>6 || (i<3 && !(film.mask&(1<<i)))))) continue;
        if ( dx>=0 && dx<FILM_WIDTH && dy>=0 && dy<FILM_HEIGHT ) return i;
	}
	return -1;
}

static qboolean Film_Key( int key, qboolean repeated ) {
	int hit;
	if (liveReplay.rank && CL_LiveReplayPlaying() && !Key_GetCatcher() && CL_MatchIntermission()) {
        if (!liveReplay.confirm && (key==K_SPACE || key==K_ESCAPE)) {
            if (repeated) return qtrue;
            /* Finish locally. Only fully received clips can enter the export list. */
            podium.clips[liveReplay.rank-1].played=qtrue;
            liveReplayReview.serverId=cl.serverId;
            liveReplayReview.time=cl.serverTime;
            liveReplayReview.podium=qtrue;
            if (key==K_SPACE) Film_Open();
            memset(&podium,0,sizeof(podium));
            CL_LiveReplayStop();
            return qtrue;
        }
        return Film_Choose(key,repeated);
    }
    if ( !CL_HighlightDialog() || Key_GetCatcher() ) return qfalse;
	if (key==K_KP_ENTER) key=K_ENTER;
    if ((key==K_LEFTARROW || key==K_RIGHTARROW) && !film.saving) {
        int count;
        if (repeated) return qtrue;
        if (!film.profilesLoaded) Film_Profiles();
        count=ARRAY_LEN(filmProfiles)+film.graphics.count;
        film.profile=(film.profile+(key==K_LEFTARROW ? count-1 : 1))%count;
        return qtrue;
    }
    if (key==K_ESCAPE && film.advanced) {
        if (!repeated) film.advanced=qfalse;
        return qtrue;
    }
    if (key>='1' && key<='3') {
        if (!repeated && !film.saving) film.selected^=film.mask & (1<<(key-'1'));
        return qtrue;
    }
    if ( key!=K_MOUSE1 && key!=K_ESCAPE && key!=K_ENTER ) return qfalse;
	if ( repeated ) return qtrue;
	hit = key==K_ESCAPE ? 5 : key==K_ENTER ? (film.selected && !film.saving ? 4 : 5) : Film_Hit();
    if ((hit==14 || hit==3) && !film.saving && !film.profilesLoaded) Film_Profiles();
	if (hit==14 && !film.saving) film.advanced=!film.advanced;
    if ( hit==5 ) {
		CL_CloseHighlightDialog();
	} else if ( !film.saving ) {
		if ( hit>=0 && hit<3 ) film.selected ^= film.mask & (1<<hit);
		if ( hit==3 ) {
			int count=ARRAY_LEN(filmProfiles)+film.graphics.count;
			film.profile=(film.profile+(film.x<(film.advanced ? 108 : FILM_RIGHT+FILM_WIDTH/2) ? count-1 : 1))%count;
		}
		if (hit==13 && !film.noHUD) {
			int count=film.huds.count+1;
			if(!Film_LoadHUD((film.hud+(film.x<108 ? count-1 : 1))%count)) {
				Com_Printf("Invalid HUD file. Keeping previous layout.\n");
			}
		}
		if ( hit==6 ) film.noHUD ^= 1;
		if ( hit==7 ) film.aim=(film.aim+(film.x<490 ? 2 : 1))%3;
		if ( film.aim==1 ) {
			if ( hit==8 ) film.shape=(film.shape+1)%3;
			if ( hit==9 ) film.size=(film.size+1)%3;
			if ( hit==10 ) film.color=(film.color+1)%8;
			if ( hit==11 ) film.edge ^= 1;
			if ( hit==12 ) film.alpha=(film.alpha+1)%3;
		}
		if ( hit==4 && film.selected ) {
			film.saving = Film_Launch();
			film.failed = !film.saving;
		}
	}
	return qtrue;
}

static void Film_Section(int x,int y,const char *text,const float *color) {
	static const vec4_t line={.68f,.70f,.76f,.42f};
	SCR_FillRect(x+3,y+6,20,1,line);
	SCR_FillRect(x+FILM_WIDTH-23,y+6,20,1,line);
	SCR_DrawLabelBox(x+26,y,FILM_WIDTH-52,qtrue,text,color);
}

static void Film_Button( int id, const char *label, qboolean active, qboolean enabled ) {
	const int x=film.advanced ? filmButtons[id].x : FILM_RIGHT, y=filmButtons[id].y, w=FILM_WIDTH, h=FILM_HEIGHT;
	static const vec4_t idle={.149f,.149f,.161f,1}, hot={.279f,.279f,.291f,1};
	static const vec4_t selected={.298f,.0275f,.0824f,1}, selectedHot={.428f,.1575f,.2124f,1};
	static const vec4_t muted={.45f,.48f,.54f,1}, locked={.11f,.125f,.15f,1};
	const qboolean hover = enabled && Film_Hit()==id;
	const float *plate = !enabled ? locked : active ? (hover ? selectedHot : selected) : hover ? hot : idle;
	SCR_FillRect(x,y,w,h,plate);
	SCR_DrawLabelBox(x+11,y+(h-12)/2,w-22,qtrue,label,enabled?colorWhite:muted);
}

void CL_DrawHighlightDialog( void ) {
	static const vec4_t panel={.045f,.052f,.068f,.97f}, red={.78f,.1f,.2f,1}, silver={.76f,.79f,.84f,1};
	static const vec4_t track={.17f,.19f,.22f,1};
	int i;
	static const char *const shapes[]={"Dot","Cross with gap","Solid cross"};
	static const char *const sizes[]={"Small","Medium","Large"};
	static const char *const modes[]={"Config","Custom","Off"};
	static const char *const colors[]={"White","Red","Green","Blue","Yellow","Cyan","Magenta","Black"};
	const qboolean edit = film.aim==1 && !film.saving;
    const int footer = film.advanced ? FILM_LEFT : FILM_RIGHT;
	qhandle_t cursor;
	if ( !CL_HighlightDialog() || Key_GetCatcher() ) return;
	for ( i=0; i<MAX_KEYS; ++i ) {
		const char *binding;
		if ( !Key_IsDown(i) || !(binding=Key_GetBinding(i)) ) continue;
		if ( !Q_stricmp(binding,"+scores") || !Q_stricmp(binding,"+acc") || !Q_stricmp(binding,"+chat") ) return;
	}
	if (film.allowAdvanced) {
        SCR_FillRect(FILM_LEFT,22,FILM_WIDTH,FILM_HEIGHT,track);
    SCR_DrawLabelBox(FILM_LEFT,30,FILM_WIDTH,qtrue,film.advanced?"BACK TO RANK":"EXPORT SETTINGS",colorWhite);
    }
    if (!film.advanced) {
        SCR_FillRect(FILM_RIGHT-10,56,FILM_WIDTH+20,401,panel);
        SCR_DrawLabelBox(FILM_RIGHT,71,FILM_WIDTH,qtrue,"SAVE HIGHLIGHTS",colorWhite);
        SCR_DrawLabelBox(FILM_RIGHT,91,FILM_WIDTH,qtrue,"1080p  60 FPS  1x  AUDIO",silver);
    } else {
	for ( i=0; i<2; ++i ) {
		const int x = i ? FILM_RIGHT : FILM_LEFT;
		SCR_FillRect(x-10,56,FILM_WIDTH+20,i ? 300 : 402,panel);
		SCR_FillRect(x-10,56,FILM_WIDTH+20,3,red);
		SCR_DrawLabelBox(x,69,FILM_WIDTH,qtrue,i ? "CROSSHAIR" : "SAVE HIGHLIGHTS",colorWhite);
		SCR_DrawLabelBox(x,86,FILM_WIDTH,qtrue,i ? "Recording only" : "Select clips for MP4",silver);
		Film_Section(x,222,i ? "Appearance" : "Export graphics",silver);
	}
	}
    for ( i=0; i<OVA_PODIUM_SIZE; ++i ) {
        int bit = 1 << i;
		if (film.mask&bit) Film_Button(i,va("%s  HIGHLIGHT %i",film.selected&bit ? "[x]" : "[ ]",i+1),
			(film.selected&bit)!=0, (film.mask&bit)!=0 && !film.saving);
	}
	Film_Button(3,va("<  %.20s  >",film.profile<ARRAY_LEN(filmProfiles)?filmProfiles[film.profile]:film.graphics.names[film.profile-ARRAY_LEN(filmProfiles)]),qfalse,!film.saving);
	if (film.advanced) Film_Button(13,va("<  %.20s  >",film.hud?film.huds.names[film.hud-1]:"Current HUD"),film.hud!=0,!film.noHUD && !film.saving && film.huds.count);
	if(film.countdown) {
		SCR_FillRect(252,168,136,67,panel);
		SCR_FillRect(252,168,136,2,red);
		SCR_DrawLabelBox(252,177,136,qtrue,"MAP CHANGE",silver);
		SCR_DrawStringExt(304,195,32,va("%d",film.countdown),colorWhite,qtrue,qtrue);
	}
	if (film.allowAdvanced) Film_Button(6,film.noHUD ? "HUD   Off" : "HUD   On",!film.noHUD,!film.saving);
	if (!film.allowAdvanced) {
        SCR_DrawLabelBox(footer,224,FILM_WIDTH,qtrue,"VIDEO PROFILE",silver);
        SCR_DrawLabelBox(footer,303,FILM_WIDTH,qtrue,"1 - 3   Select clips",silver);
    }
    if ( film.saving ) {
        SCR_FillRect(footer,353,FILM_WIDTH,3,track);
		SCR_FillRect(footer,353,FILM_WIDTH*film.percent/100.f,3,red);
		SCR_DrawLabelBox(footer,362,FILM_WIDTH,qtrue,va("Exporting  %d%%",film.percent),silver);
	} else Film_Section(footer,358,film.failed ? "Check FFmpeg / assets" :
		"videos/Highlights",film.failed ? red : silver);
	Film_Button(4,film.saving ? "Saving..." : "SAVE MP4   [ENTER]",qtrue,film.selected && !film.saving);
	Film_Button(5,"CONTINUE   [ESC]",!film.selected,qtrue);
	if (film.advanced) {
    Film_Button(7,va("<   %s   >",modes[film.aim]),film.aim==1,!film.saving);
	Film_Button(8,shapes[film.shape],qfalse,edit);
	Film_Button(9,va("Size    %s",sizes[film.size]),qfalse,edit);
	Film_Button(10,va("Color    %s",colors[film.color]),qfalse,edit);
	Film_Button(11,film.edge ? "Black outline   On" : "Black outline   Off",qfalse,edit);
	Film_Button(12,va("Opacity    %d%%",50+25*film.alpha),qfalse,edit);
	}
    cursor=re.RegisterShaderNoMip("gfx/openvamparena/ui/cursor");
	if ( cursor ) SCR_DrawPic(film.x-13,film.y-12.5f,32,32,cursor);
}
