#include "ova_legacy_input_parser.h"
/* First-run configuration import reads local settings as data. */
static char ovaConfigSource[MAX_OSPATH];
static cvar_t *ovaConfigDecision;
static int ovaImportUnsupported;
#ifdef _WIN32
static qboolean ovaImportConfirmOverwrite;
#endif

static qboolean CL_ImportToken(const char *value, const char *punctuation, size_t limit) {
	const unsigned char *ch = (const unsigned char *)value;
	if (!*ch || strlen(value) >= limit) return qfalse;
	for (; *ch; ++ch) {
		if (!Q_isalpha(*ch) && (*ch < '0' || *ch > '9') && !strchr(punctuation, *ch)) return qfalse;
	}
	return qtrue;
}

static const char *CL_ImportSetting(const char *key, const char *value) {
	static const char *numbers[] = {
		"cg_playerLean",
		"cg_hitBeep", "cg_killBeep", "cg_hitSound", "cg_drawCrosshair",
		"cg_crosshairAlpha",
		"cg_deadBodyDarken",
		"cg_damagePlumSize", "cg_damagePlumColors"
	};
	static const char *models[] = {"model", "headmodel", "cg_forceEnemyModel", "cg_forceTeamModel"};
	static const char *colors[] = {
		"color1", "color2", "cg_enemyColor", "cg_teamColor"
	};
	unsigned int i;
	if (!Q_stricmp(key, "cg_forceModelEnemy")) key = "cg_forceEnemyModel";
	if (!Q_stricmp(key, "cg_forceModelTeam")) key = "cg_forceTeamModel";
	if (!Q_stricmp(key, "cg_enemyModel")) key = "cg_forceEnemyModel";
	if (!Q_stricmp(key, "cg_teamModel")) key = "cg_forceTeamModel";
	if (!Q_stricmp(key, "cg_killSound")) key = "cg_killBeep";
	if (!Q_stricmp(key, "cg_zoomToggleMode"))
		return (!strcmp(value,"0") || !strcmp(value,"1")) ? "cg_zoomToggle" : NULL;
	if (!Q_stricmp(key, "cg_damagePlums"))
		return CL_ImportToken(value," ,",128) ? "cg_damagePlums" : NULL;
	if (!Q_stricmp(key, "cg_deadBodyColor")) {
		const char *hex = value;
		size_t count;
		if (hex[0] == '#') ++hex;
		else if (hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) hex += 2;
		count = strspn(hex, "0123456789abcdefABCDEF");
		return (count == 6 || count == 8) && hex[count] == '\0' ? "cg_deadBodyColor" : NULL;
	}
	for (i = 0; i < ARRAY_LEN(numbers); ++i)
		if (!Q_stricmp(key, numbers[i]))
			{
				double v;
				return OVA_InputNumber(value, &v) && v >= 0 && v <=
					(!Q_stricmp(key,"cg_crosshairAlpha") ? 1 : 1000) ? numbers[i] : NULL;
			}
	for (i = 0; i < ARRAY_LEN(models); ++i)
		if (!Q_stricmp(key, models[i]))
			return CL_ImportToken(value,"-_/ *",MAX_QPATH) && !strstr(value,"..") &&
				!strchr(value,' ') && value[0] != '/' ? models[i] : NULL;
	for (i = 0; i < ARRAY_LEN(colors); ++i)
		if (!Q_stricmp(key, colors[i]))
			return CL_ImportToken(value," #.,+-",64) ? colors[i] : NULL;
	return NULL;
}

static qboolean CL_ImportableBinding(const char *command) {
	static const char *commands[] = {
		"+attack", "+forward", "+back", "+moveleft", "+moveright", "+moveup",
		"+movedown", "+speed", "+strafe", "+left", "+right", "+zoom", "+scores",
		"+button3", "+gesture", "togglezoom", "+acc", "+button2", "weapnext", "weapprev", "messagemode",
		"messagemode2", "weapon 1", "weapon 2", "weapon 3", "weapon 4", "weapon 5",
		"weapon 6", "weapon 7", "weapon 8", "weapon 9", "weapon 10",
		"weapon 11", "weapon 12", "weapon 13"
	};
	unsigned int i;
	for (i = 0; i < ARRAY_LEN(commands); ++i)
		if (!Q_stricmp(command, commands[i])) return qtrue;
	return qfalse;
}

/* 0.9.7.6 accepts UTF-8 and BOM-marked UTF-16 in either byte order. */
static char *CL_LoadImportText(const char *path, size_t size) {
	FILE *file = Sys_FOpen(path, "rb");
	byte *raw;
	char *out;
	size_t i, n = 0;
	if (!file) return NULL;
	raw = Z_Malloc(size + 1);
	if (fread(raw, 1, size, file) != size) {
		fclose(file);
		Z_Free(raw);
		return NULL;
	}
	fclose(file);
	if (size >= 2 && ((raw[0] == 255 && raw[1] == 254) ||
	                  (raw[0] == 254 && raw[1] == 255))) {
		qboolean big = raw[0] == 254;
		if (size & 1) { Z_Free(raw); return NULL; }
		out = Z_Malloc(3 * (size / 2) + 1);
		for (i = 2; i < size; i += 2) {
			unsigned cp = big ? (raw[i] << 8) | raw[i+1] : raw[i] | (raw[i+1] << 8);
			if (cp >= 0xd800 && cp <= 0xdbff && i + 3 < size) {
				unsigned low = big ? (raw[i+2] << 8) | raw[i+3] : raw[i+2] | (raw[i+3] << 8);
				if (low >= 0xdc00 && low <= 0xdfff) {
					cp = 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
					i += 2;
				}
			}
			if (!cp || (cp >= 0xd800 && cp <= 0xdfff)) {
				Z_Free(raw); Z_Free(out); return NULL;
			}
			if (cp < 0x80) out[n++] = (char)cp;
			else {
				if (cp >= 0x10000) {
					out[n++] = (char)(0xf0 | (cp >> 18));
					out[n++] = (char)(0x80 | ((cp >> 12) & 63));
				} else if (cp >= 0x800) out[n++] = (char)(0xe0 | (cp >> 12));
				else out[n++] = (char)(0xc0 | (cp >> 6));
				if (cp >= 0x800) out[n++] = (char)(0x80 | ((cp >> 6) & 63));
				out[n++] = (char)(0x80 | (cp & 63));
			}
		}
		out[n] = 0;
		Z_Free(raw);
		return out;
	}
	if (memchr(raw, 0, size)) { Z_Free(raw); return NULL; }
	if (size >= 3 && !memcmp(raw, "\xef\xbb\xbf", 3)) {
		memmove(raw, raw+3, size-3);
		size -= 3;
	}
	raw[size] = 0;
	return (char *)raw;
}

/* Strip block comments before the command scanner splits on semicolons.
 * Do not let unmatched quotes carry over into the next physical line. */
static void CL_ImportComments(char *p) {
	qboolean quoted = qfalse;
	while (*p) {
		if (*p == '\r' || *p == '\n') quoted = qfalse;
		else if (*p == '"') quoted = !quoted;
		else if (!quoted && p[0] == '/' && p[1] == '/') {
			p += strcspn(p, "\r\n");
			continue;
		} else if (!quoted && p[0] == '/' && p[1] == '*') {
			char *end = strstr(p + 2, "*/");
			if (!end) { *p = 0; return; }
			end += 2;
			for (; p != end; ++p) if (*p != '\r' && *p != '\n') *p = ' ';
			continue;
		}
		++p;
	}
}

static qboolean CL_NextImportLine(const char **cursor, char *line, size_t capacity) {
	while (**cursor) {
		const char *start = *cursor;
		const char *end = start;
		qboolean quoted = qfalse;
		size_t n;
		while (*end && *end!='\r' && *end!='\n') {
			if (*end=='"') quoted = !quoted;
			if (!quoted && (*end==';' || (end[0]=='/' && end[1]=='/'))) break;
			++end;
		}
		n = (size_t)(end-start);
		if (*end=='/') end += strcspn(end, "\r\n");
		*cursor = end + strspn(end, ";\r\n");
		if (quoted) continue;
		if (!n || n >= capacity) continue;
		memcpy(line, start, n);
		line[n] = 0;
		return qtrue;
	}
	return qfalse;
}

/* Parse CFGs as data. Never dispatch foreign commands to the console.
 * Local includes share a byte budget and cannot leave the selected folder. */
#ifndef _WIN32
#include <sys/stat.h>
#endif
typedef struct {
    char name[64],body[768],clean[768];
    int state,alias;
} ovaScript_t;
typedef struct {
    ovaScript_t defs[256];
    int count,files;
    size_t bytes,used;
    char visited[32][MAX_OSPATH];
    char text[1024*1024+1];
} ovaImport_t;

static qboolean Import_IncludePath(const char *root,const char *arg,char *out) {
    int i;
    if(!*arg || *arg=='/' || *arg=='\\' || strstr(arg,"..") ||
       arg[strspn(arg,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-. /\\")])return qfalse;
    if(strlen(root)+strlen(arg)+6>=MAX_OSPATH)return qfalse;
    Com_sprintf(out,MAX_OSPATH,"%s%s",root,arg);
    COM_DefaultExtension(out,MAX_OSPATH,".cfg");
    if(Q_stricmp(COM_GetExtension(out),"cfg"))return qfalse;
    for(i=(int)strlen(root);;i++) {
        char ch=out[i];
        if(ch && ch!='/' && ch!='\\')continue;
        out[i]=0;
#ifdef _WIN32
        {
            DWORD flags=GetFileAttributesA(out);
            if(flags==INVALID_FILE_ATTRIBUTES || flags&FILE_ATTRIBUTE_REPARSE_POINT)return qfalse;
        }
#else
        {
            struct stat st;
            if(lstat(out,&st) || S_ISLNK(st.st_mode) || (!ch && !S_ISREG(st.st_mode)))return qfalse;
        }
#endif
        if(!ch)break;
        out[i]='/';
    }
    return qtrue;
}

static void Import_Flatten(ovaImport_t *ctx,const char *path,int depth) {
    char line[2048],verb[64],arg[MAX_OSPATH],base[MAX_OSPATH],child[MAX_OSPATH];
    fileOffset_t size;
    fileTime_t mtime,ctime;
    char *source;
    const char *cursor,*tail;
    int i;
    if(depth>7 || ctx->files>=32 || !Sys_GetFileStats(path,&size,&mtime,&ctime) ||
       size<=0 || size>1024*1024-ctx->bytes)return;
    Q_strncpyz(base,path,sizeof(base));
    for(i=0;base[i];i++)if(base[i]=='\\')base[i]='/';
    for(i=0;i<ctx->files;i++)if(!Q_stricmp(ctx->visited[i],base))return;
    Q_strncpyz(ctx->visited[ctx->files++],base,MAX_OSPATH);
    ctx->bytes+=(size_t)size;
    source=CL_LoadImportText(path,(size_t)size);
    if(!source)return;
    CL_ImportComments(source);
    base[COM_SkipPath(base)-base]=0;
    cursor=source;
    while(CL_NextImportLine(&cursor,line,sizeof(line))) {
        size_t len=strlen(line);
        tail=OVA_InputToken(line,verb,sizeof(verb));
        if(!tail)continue;
        if(!Q_stricmp(verb,"exec") || !Q_stricmp(verb,"execq") || !Q_stricmp(verb,"execifexists")) {
            tail=OVA_InputToken(tail,arg,sizeof(arg));
            if(tail && OVA_InputEnd(tail) && Import_IncludePath(base,arg,child))
                Import_Flatten(ctx,child,depth+1);
            continue;
        }
        if(ctx->used+len+1>=sizeof(ctx->text))break;
        memcpy(ctx->text+ctx->used,line,len);
        ctx->used+=len;
        ctx->text[ctx->used++]='\n';
    }
    Z_Free(source);
}

static ovaScript_t *Import_Find(ovaImport_t *ctx,const char *name) {
    int i;
    for(i=0;i<ctx->count;i++)if(!Q_stricmp(ctx->defs[i].name,name))return &ctx->defs[i];
    return NULL;
}

static qboolean Import_Action(ovaImport_t *ctx,const char *in,char *out,int cap,int depth) {
    char line[768],cmd[64],key[64],v[256],tmp[768];
    const char *p=in;
    int n=0;
    double number;
    if(depth>12 || !*in || strlen(in)>=sizeof(line) || strpbrk(in,"\"\\\r\n") || strstr(in,"//"))return qfalse;
    *out=0;
    while(CL_NextImportLine(&p,line,sizeof(line))) {
        const char *tail=OVA_InputToken(line,cmd,sizeof(cmd));
        ovaScript_t *d;
        if(!tail || ++n>32)return qfalse;
        tail=OVA_InputSpace(tail);
        d=Import_Find(ctx,cmd);
        if(!Q_stricmp(cmd,"vstr")) {
            tail=OVA_InputToken(tail,key,sizeof(key));
            if(!tail || !OVA_InputEnd(tail) || !(d=Import_Find(ctx,key)) || d->alias)return qfalse;
        } else if(d && (!d->alias || *tail))return qfalse;
        if(d) {
            if(!d->state) {
                d->state=-1;
                if(Import_Action(ctx,d->body,d->clean,sizeof(d->clean),depth+1))d->state=1;
            }
            if(d->state!=1)return qfalse;
            Com_sprintf(tmp,sizeof(tmp),"%s%s",d->alias?"":"vstr ",d->name);
        } else if(OVA_InputAction(OVA_InputSpace(line)) || CL_ImportableBinding(OVA_InputSpace(line)) ||
            (!*tail && cmd[0]=='-' && (cmd[0]='+',OVA_InputAction(cmd))) ||
            !Q_stricmp(OVA_InputSpace(line),"weapon toggle")) {
            Q_strncpyz(tmp,OVA_InputSpace(line),sizeof(tmp));
            if(!Q_stricmp(tmp,"+gesture"))Q_strncpyz(tmp,"+button3",sizeof(tmp));
        } else if(!Q_stricmp(cmd,"wait") && (!*tail || (strlen(tail)<=2 && strspn(tail,"0123456789")==strlen(tail))))
            Q_strncpyz(tmp,OVA_InputSpace(line),sizeof(tmp));
        else if(!Q_stricmp(cmd,"bind") && (tail=OVA_InputToken(tail,key,sizeof(key))) && OVA_InputKey(key) &&
            (tail=OVA_InputToken(tail,v,sizeof(v))) && OVA_InputEnd(tail) && (d=Import_Find(ctx,v)) && d->alias)
            Com_sprintf(tmp,sizeof(tmp),"bind %s %s",key,v);
        else if(OVA_FilterInputLine(line,tmp,sizeof(tmp),NULL,0) && !Q_stricmpn(tmp,"seta ",5)) {
            const char *a=OVA_InputToken(tmp,cmd,sizeof(cmd));
            if(!a || !(a=OVA_InputToken(a,key,sizeof(key))) || !OVA_InputToken(a,v,sizeof(v)) ||
                !Q_stricmpn(key,"r_",2) || !OVA_InputNumber(v,&number))return qfalse;
            Com_sprintf(tmp,sizeof(tmp),"%s %s",key,v);
        } else return qfalse;
        if(strlen(out)+strlen(tmp)+3>=(size_t)cap)return qfalse;
        if(*out)Q_strcat(out,cap,"; ");
        Q_strcat(out,cap,tmp);
    }
    return *out!=0;
}

static int CL_ReadImportConfig(const char *path, qboolean apply) {
    char line[2048],cmd[64],key[MAX_QPATH],v[1024],filtered[1024];
    const char *p,*tail;
    int i,imported=0;
    ovaImport_t *ctx=Z_Malloc(sizeof(*ctx));
    if(apply)ovaImportUnsupported=0;
    Import_Flatten(ctx,path,0);
    p=ctx->text;
    while(CL_NextImportLine(&p,line,sizeof(line))) {
        ovaScript_t *d;
        int alias;
        tail=OVA_InputToken(line,cmd,sizeof(cmd));
        if(!tail)continue;
        alias=!Q_stricmp(cmd,"alias");
        if(!alias && Q_stricmp(cmd,"set") && Q_stricmp(cmd,"seta"))continue;
        tail=OVA_InputToken(tail,key,sizeof(key));
        if(!tail || !(tail=OVA_InputToken(tail,v,768)) || !OVA_InputEnd(tail) ||
           key[strspn(key,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_+-0123456789.")] ||
           !Q_stricmp(key,"name") || !Q_stricmp(key,"model") || !Q_stricmp(key,"password") ||
           !Q_stricmp(key,"sensitivity") || !Q_stricmp(key,"vstr") || !Q_stricmp(key,"exec") ||
           OVA_InputAction(key) || !Q_stricmpn(key,"r_",2) || !Q_stricmpn(key,"s_",2) || !Q_stricmpn(key,"m_",2) || !Q_stricmpn(key,"g_",2) ||
           !Q_stricmpn(key,"cg_",3)|| !Q_stricmpn(key,"cl_",3)|| !Q_stricmpn(key,"ui_",3)||
           !Q_stricmpn(key,"fs_",3)|| !Q_stricmpn(key,"sv_",3)|| !Q_stricmpn(key,"com_",4)||
           !Q_stricmpn(key,"ova_",4) || !Q_stricmpn(key,"oq_",3) || !Q_stricmpn(key,"net_",4))continue;
        if(!alias && !strpbrk(v," ;") && !OVA_InputAction(v))continue;
        if(Cvar_FindVar(key) && !(Cvar_Flags(key)&CVAR_USER_CREATED))continue;
        d=Import_Find(ctx,key);
        if(!d) {
            if(ctx->count>=ARRAY_LEN(ctx->defs))continue;
            d=&ctx->defs[ctx->count++];
        }
        Q_strncpyz(d->name,key,sizeof(d->name));
        Q_strncpyz(d->body,v,sizeof(d->body));
        d->alias=alias;
    }
    for(i=0;i<ctx->count;i++) {
        ovaScript_t *d=&ctx->defs[i];
        if(!d->state) {
            d->state=-1;
            if(Import_Action(ctx,d->body,d->clean,sizeof(d->clean),0))d->state=1;
        }
    }
    for(i=0;i<ctx->count;i++) {
        ovaScript_t *d=&ctx->defs[i];
        if(d->state!=1)continue;
        if(apply) {
            if(d->alias) {
                Com_sprintf(filtered,sizeof(filtered),"alias %s \"%s\"",d->name,d->clean);
                Cmd_LoadAliasLines(filtered);
            } else {
                Cvar_Get(d->name,d->clean,CVAR_ARCHIVE);
                Cvar_Set2(d->name,d->clean,qfalse);
            }
        }
        ++imported;
    }
    p=ctx->text;
    while(CL_NextImportLine(&p,line,sizeof(line))) {
        const char *setting=NULL;
        tail=OVA_InputToken(line,cmd,sizeof(cmd));
        if(!tail)continue;
        if(!Q_stricmp(cmd,"bind")) {
            int id;
            tail=OVA_InputToken(tail,key,sizeof(key));
            if(!tail || !OVA_InputKey(key) || (id=Key_StringToKeynum(key))<0 || id==K_CONSOLE || id==K_ESCAPE)continue;
            tail=OVA_InputSpace(tail);
            if(*tail=='"') {
                tail=OVA_InputToken(tail,v,sizeof(v));
                if(!tail || !OVA_InputEnd(tail))continue;
            } else if(strlen(tail)<sizeof(v))Q_strncpyz(v,tail,sizeof(v));
            else continue;
            if(!Q_stricmp(v,"readyup"))Q_strncpyz(v,"ready",sizeof(v));
            if(!Q_stricmp(v,"+chat"))Q_strncpyz(v,"messagemode",sizeof(v));
            if(!Import_Action(ctx,v,filtered,sizeof(filtered),0)) {if(apply)ovaImportUnsupported++;continue;}
            if(apply) {
                if(!Q_stricmp(filtered,"togglezoom")) {
                    Q_strncpyz(filtered,"+zoom",sizeof(filtered));
                    Cvar_Get("cg_zoomToggle","0",CVAR_ARCHIVE);Cvar_Set("cg_zoomToggle","1");
                }
                Key_SetBinding(id,filtered);
            }
            ++imported;
            continue;
        }
        if(!Q_stricmp(cmd,"alias"))continue;
        if(OVA_FilterInputLine(line,filtered,sizeof(filtered),NULL,0)) {
            tail=OVA_InputToken(filtered,cmd,sizeof(cmd));
            if(!tail || !(tail=OVA_InputToken(tail,key,sizeof(key))) || !OVA_InputToken(tail,v,sizeof(v)))continue;
            setting=key;
        } else {
            if(!Q_stricmp(cmd,"seta") || !Q_stricmp(cmd,"set") || !Q_stricmp(cmd,"setu"))
                tail=OVA_InputToken(tail,key,sizeof(key));
            else Q_strncpyz(key,cmd,sizeof(key));
            if(!tail || !(tail=OVA_InputToken(tail,v,sizeof(v))) || !OVA_InputEnd(tail))continue;
            if(!Q_stricmp(key,"cg_crosshairColor") && strlen(v)==7 && v[0]=='#' &&
                strspn(v+1,"0123456789abcdefABCDEF")==6) {
                const char *names[]={"cg_crosshairColorRed","cg_crosshairColorGreen","cg_crosshairColorBlue"};
                int j;
                for(j=0;apply && j<3;j++) {
                    char hex[3]={v[1+j*2],v[2+j*2],0};
                    Cvar_Get(names[j],"1",CVAR_ARCHIVE);
                    Cvar_Set2(names[j],va("%.6f",strtol(hex,NULL,16)/255.0),qfalse);
                }
                ++imported;continue;
            }
            setting=CL_ImportSetting(key,v);
        }
        if(!setting || !Q_stricmpn(setting,"r_",2)) { if(apply)ovaImportUnsupported++;continue; }
        if(apply) {
            Cvar_Get(setting,v,CVAR_ARCHIVE);
            Cvar_Set2(setting,v,qfalse);
            if(!Q_stricmp(setting,"model")) {Cvar_Get("headmodel",v,CVAR_ARCHIVE);Cvar_Set2("headmodel",v,qfalse);}
        }
        ++imported;
    }
    Z_Free(ctx);
    return imported;
}

static qboolean CL_ImportCurrentConfig(const char *path) {
    char current[MAX_OSPATH],candidate[MAX_OSPATH];int i;
	Com_sprintf(current,sizeof(current),"%s/%s/%s",FS_GetHomePath(),FS_GetCurrentGameDir(),Com_ProfileConfigName());
    Q_strncpyz(candidate,path,sizeof(candidate));
    for(i=0;current[i];i++)if(current[i]=='\\')current[i]='/';
    for(i=0;candidate[i];i++)if(candidate[i]=='\\')candidate[i]='/';
    return !Q_stricmp(current,candidate);
}

/* QL may split bindings and cvars between two files in the same profile. */
static qboolean CL_QLConfigSibling(const char *path, char *sibling, size_t size) {
	const char *slash = strrchr(path, '/');
	const char *name = COM_SkipPath(path);
	const char *other;

	if (!Q_stricmp(name, "repconfig.cfg")) other = "qzconfig.cfg";
	else if (!Q_stricmp(name, "qzconfig.cfg")) other = "repconfig.cfg";
	else return qfalse;
	if (!slash || (size_t)(slash + 1 - path) + strlen(other) >= size) return qfalse;
	Q_strncpyz(sibling, path, slash + 2 - path);
	Q_strcat(sibling, size, other);
	return CL_ReadImportConfig(sibling, qfalse) != 0;
}

static qboolean CL_ChooseImportConfig(const char *path, const char *provider) {
	char sibling[MAX_OSPATH];

	if (CL_ImportCurrentConfig(path) || !CL_ReadImportConfig(path, qfalse)) return qfalse;
	Q_strncpyz(ovaConfigSource, path, sizeof(ovaConfigSource));
	Cvar_Set("cl_ovaImportAvailable", provider);
	Cvar_Set("cl_ovaImportSource",
		!Q_stricmp(provider, "Quake Live") && CL_QLConfigSibling(path, sibling, sizeof(sibling))
		? va("%s + %s", COM_SkipPath(path), COM_SkipPath(sibling)) : COM_SkipPath(path));
	return qtrue;
}

typedef struct {
	char path[MAX_OSPATH];
	fileTime_t modified;
} ovaImportCandidate_t;

static void CL_CheckQLConfigDirectory(const char *directory, ovaImportCandidate_t *candidate) {
	static const char *files[] = {"repconfig.cfg", "qzconfig.cfg", "config.cfg"};
	char path[MAX_OSPATH];
	fileTime_t modified, created;
	fileOffset_t size;
	int i;

	for (i = 0; i < ARRAY_LEN(files); ++i) {
		if (Com_sprintf(path, sizeof(path), "%s/%s", directory, files[i]) >= sizeof(path)) continue;
		if (!Sys_GetFileStats(path, &size, &modified, &created)) continue;
		if (candidate->path[0] && (modified < candidate->modified ||
		    (modified == candidate->modified && strcmp(path, candidate->path) >= 0))) continue;
		if (!CL_ReadImportConfig(path, qfalse)) continue;
		Q_strncpyz(candidate->path, path, sizeof(candidate->path));
		candidate->modified = modified;
	}
}

static void CL_FindQLProfiles(const char *root, qboolean steamUserData, ovaImportCandidate_t *candidate) {
	char path[MAX_OSPATH];
	int i, count = 0;
	char **ids = Sys_ListFiles(root, "/", NULL, &count, 0);

	for (i = 0; ids && i < count; ++i) {
		if (!ids[i][0] || strspn(ids[i], "0123456789") != strlen(ids[i])) continue;
		if (steamUserData) {
			if (Com_sprintf(path, sizeof(path), "%s/%s/282440/local", root, ids[i]) < sizeof(path))
				CL_CheckQLConfigDirectory(path, candidate);
			if (Com_sprintf(path, sizeof(path), "%s/%s/282440/local/baseq3", root, ids[i]) < sizeof(path))
				CL_CheckQLConfigDirectory(path, candidate);
		} else if (Com_sprintf(path, sizeof(path), "%s/%s/baseq3", root, ids[i]) < sizeof(path)) {
			CL_CheckQLConfigDirectory(path, candidate);
		}
	}
	if (ids) Sys_FreeFileList(ids);
	if (!steamUserData && Com_sprintf(path, sizeof(path), "%s/baseq3", root) < sizeof(path))
		CL_CheckQLConfigDirectory(path, candidate);
}

#ifdef _WIN32
static qboolean CL_ChooseLegacyImport(const char *root, const char *directory, const char *provider) {
	char path[MAX_OSPATH];
	return Com_sprintf(path, sizeof(path), "%s/%s/%s", root, directory, Q3CONFIG_CFG) < sizeof(path) &&
		CL_ChooseImportConfig(path, provider);
}
#endif

static void CL_CheckImportConfig(qboolean manual, const char *source) {
	char install[MAX_OSPATH], profiles[MAX_OSPATH];
	ovaImportCandidate_t latest = {{0}, 0};
	const char *legacy;
	const char *steam;
#ifdef _WIN32
	char steamClient[MAX_OSPATH];
	const char *defaultHome = Sys_DefaultHomePath();
	ovaImportConfirmOverwrite = manual && FS_FileExists(Com_ProfileConfigName());
#else
	char path[MAX_OSPATH];
#endif

	ovaConfigDecision = Cvar_Get("cl_ovaImportDecision", "", CVAR_ARCHIVE | CVAR_PROTECTED);
	Cvar_Get("cl_ovaImportAvailable", "", CVAR_ROM | CVAR_PROTECTED);
	Cvar_Get("cl_ovaImportSource", "", CVAR_ROM | CVAR_PROTECTED);
	Cvar_Get("cl_ovaImportError", "", CVAR_ROM | CVAR_PROTECTED);
	Cvar_Get("cl_ovaImportResult", "", CVAR_ROM | CVAR_PROTECTED);
	Cvar_Get("cl_ovaConfigPath", "", CVAR_ROM | CVAR_PROTECTED);
	ovaConfigSource[0] = '\0';
	Cvar_Set("cl_ovaImportAvailable", "");
	Cvar_Set("cl_ovaImportSource", "");
	Cvar_Set("cl_ovaImportError", "");

#ifdef _WIN32
	if (defaultHome && !Q_stricmp(Cvar_VariableString("fs_homepath"), defaultHome))
		Cvar_Set("cl_ovaConfigPath", va("%%APPDATA%%\\OpenVampArena\\openvamparena\\%s", Com_ProfileConfigName()));
	else
#endif
		Cvar_Set("cl_ovaConfigPath", va("%s/%s/%s", Cvar_VariableString("fs_homepath"),
			FS_GetCurrentGameDir(), Com_ProfileConfigName()));

	if (!manual || Q_stricmp(FS_GetCurrentGameDir(), DEFAULT_GAME))
		return;

	if (source && *source) {
		CL_ChooseImportConfig(source, "Quake Live");
		return;
	}

	if (FS_QLInstallation(install, sizeof(install))) CL_FindQLProfiles(install, qfalse, &latest);
	steam = Cvar_VariableString("fs_steampath");
#ifdef _WIN32
	if (!*steam && Sys_SteamClientRoot(steamClient, sizeof(steamClient))) steam = steamClient;
#endif
	if (*steam && Com_sprintf(profiles, sizeof(profiles), "%s/userdata", steam) < sizeof(profiles))
		CL_FindQLProfiles(profiles, qtrue, &latest);
	if (latest.path[0] && CL_ChooseImportConfig(latest.path, "Quake Live")) return;

#ifdef _WIN32
	legacy = getenv("APPDATA");
	if (legacy && *legacy) {
		if (CL_ChooseLegacyImport(legacy, "OpenVampArena/openvamparena", "OpenVampArena") ||
		    CL_ChooseLegacyImport(legacy, "OpenVampArena/baseoa", "OpenVampArena") ||
		    CL_ChooseLegacyImport(legacy, "OpenVampArena-0.9.7.6/openvamparena", "OpenVampArena") ||
		    CL_ChooseLegacyImport(legacy, "OpenArena/baseoa", "OpenArena")) return;
	}
#else
	legacy = getenv("HOME");
	if (legacy && *legacy &&
	    Com_sprintf(path, sizeof(path), "%s/.openarena/baseoa/%s", legacy, Q3CONFIG_CFG) < sizeof(path))
		CL_ChooseImportConfig(path, "OpenArena");
#endif
}

static int CL_ApplySelectedConfig(qboolean includeSibling) {
	char sibling[MAX_OSPATH];
	int total = 0, skipped = 0;

	if (includeSibling && !Q_stricmp(Cvar_VariableString("cl_ovaImportAvailable"), "Quake Live") &&
	    CL_QLConfigSibling(ovaConfigSource, sibling, sizeof(sibling))) {
		total = CL_ReadImportConfig(sibling, qtrue);
		skipped = ovaImportUnsupported;
	}
	total += CL_ReadImportConfig(ovaConfigSource, qtrue);
	ovaImportUnsupported += skipped;
	return total;
}

qboolean CL_ApplyLauncherConfigImport(void) {
	const char *source = Cvar_VariableString("ova_launcherConfigSource");
	const qboolean automatic = !*source;
	CL_CheckImportConfig(qtrue, source);
	if (!ovaConfigSource[0] || Q_stricmp(Cvar_VariableString("cl_ovaImportAvailable"), "Quake Live"))
		return qfalse;
	if (!CL_ApplySelectedConfig(automatic))
		return qfalse;
	Cvar_Set("cl_ovaImportDecision", "accepted");
	return qtrue;
}

static void CL_ImportConfig_f(void) {
	const char *action = Cmd_Argv(1);
	int applied;
    if (Cmd_Argc()==2 && !Q_stricmp(action,"menu")) {
        if (cls.state != CA_DISCONNECTED) {
            Cvar_Set("cl_ovaImportError", "Return to the main menu to import settings and controls.");
            Cbuf_InsertText("ui_ova_import\n");
            return;
        }
        CL_CheckImportConfig(qtrue, NULL);
        if(!ovaConfigSource[0])Cvar_Set("cl_ovaImportError","No compatible local QL or OVA configuration was found.");
        Cbuf_InsertText("ui_ova_import\n");
        return;
    }
	if (Cmd_Argc() != 2 || !ovaConfigSource[0] ||
		cls.state != CA_DISCONNECTED || Q_stricmp(FS_GetCurrentGameDir(), DEFAULT_GAME))
		return;
	if (Q_stricmp(action, "accept") && Q_stricmp(action, "skip")) return;
#ifdef _WIN32
	if (!Q_stricmp(action, "accept") && ovaImportConfirmOverwrite &&
	    !Sys_FirstRunQuestion(L"Import supported settings and key bindings into your OpenVampArena profile?")) {
		return;
	}
#endif
	applied = !Q_stricmp(action, "accept") ? CL_ApplySelectedConfig(qtrue) : 0;
	if (!applied && !Q_stricmp(action,"accept")) {
		Cvar_Set("cl_ovaImportError","The selected configuration is unavailable or contains no supported settings.");
		Cvar_Set("cl_ovaImportAvailable","");
		ovaConfigSource[0]='\0';
		return;
	}
	if (applied) {
		Cvar_Set("cl_ovaImportResult",va("%d settings/bindings imported; %d unsupported lines skipped.",applied,ovaImportUnsupported));
        /* Imported latched video settings take effect on the next normal restart. */
	}
	Com_Printf("OVA config import: %d settings and bindings applied.\n", applied);
	Cvar_Set("cl_ovaImportDecision", applied ? "accepted" : "skipped");
	Cvar_Set("cl_ovaImportAvailable", "");
	if (applied) Com_WriteConfiguration();
	ovaConfigSource[0] = '\0';
}
