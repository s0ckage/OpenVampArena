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
		"cg_hitBeep", "cg_killBeep", "cg_hitSound", "cg_crosshairHit",
		"cg_crosshairHitTime", "cg_crosshairHitStyle", "cg_drawCrosshair",
		"cg_crosshairSize", "cg_crosshairAlpha",
		"cg_deadBodyDarken",
		"cg_damagePlumSize", "cg_damagePlumColors"
	};
	static const char *models[] = {"model", "headmodel", "cg_forceEnemyModel", "cg_forceTeamModel"};
	static const char *colors[] = {
		"color1", "color2", "cg_enemyColor", "cg_teamColor", "cg_crosshairColor",
		"cg_crosshairHitColor"
	};
	unsigned int i;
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

static int CL_ReadImportConfig(const char *path, qboolean apply) {
	char line[2048], directive[16], key[MAX_QPATH], value[MAX_STRING_CHARS];
	char filtered[1024], aliases[128][64], command[64], name[64];
	size_t aliasCount = 0;
	fileOffset_t size;
	fileTime_t mtime, ctime;
	int imported = 0;
    if(apply)ovaImportUnsupported=0;
	char *source;
	const char *cursor;

	if (!Sys_GetFileStats(path, &size, &mtime, &ctime) || size <= 0 || size > 1024*1024)
		return 0;
	source = CL_LoadImportText(path, (size_t)size);
	cursor = source;
	if (!source) return 0;
	CL_ImportComments(source);
	/* The 0.9.7.6 importer first excludes commands shadowed by aliases. */
	while (CL_NextImportLine(&cursor, line, sizeof(line))) {
		const char *rest = OVA_InputToken(line, command, sizeof(command));
		size_t i;
		if (!rest || !OVA_InputEqual(command, "alias") ||
		    !OVA_InputToken(rest, name, sizeof(name))) continue;
		for (i = 0; i < aliasCount && !OVA_InputEqual(name, aliases[i]); ++i) {}
		if (i != aliasCount) continue;
		if (aliasCount == ARRAY_LEN(aliases)) { Z_Free(source); return 0; }
		Q_strncpyz(aliases[aliasCount++], name, sizeof(name));
	}
	/* External scripts must not drive the renderer. Extract only bounded
	 * numeric visual settings as data before stripping script commands. */
	cursor = source;
	while (CL_NextImportLine(&cursor, line, sizeof(line))) {
		const char *scan = filtered;
		if (!OVA_FilterInputLine(line, filtered, sizeof(filtered), aliases, aliasCount) ||
		    Q_stricmpn(filtered, "seta r_", 7)) continue;
		COM_ParseExt(&scan, qfalse);
		Q_strncpyz(key, COM_ParseExt(&scan, qfalse), sizeof(key));
		Q_strncpyz(value, COM_ParseExt(&scan, qfalse), sizeof(value));
		if (!Q_stricmp(key,"r_enableBloom")) Q_strncpyz(key,"r_bloom",sizeof(key));
		if (!Q_stricmp(key,"r_bloomBrightThreshold")) Q_strncpyz(key,"r_bloom_threshold",sizeof(key));
		if (apply) {
			Cvar_Get(key, value, CVAR_ARCHIVE);
			Cvar_Set2(key, value, qfalse);
		}
		++imported;
	}
	Com_FilterOldFile(path, source, qtrue);
	cursor = source;
	while (CL_NextImportLine(&cursor, line, sizeof(line))) {
		const char *scan = line, *setting;
		qboolean legacyLine;
		legacyLine = OVA_FilterInputLine(scan, filtered, sizeof(filtered), aliases, aliasCount);
		if (legacyLine) scan = filtered;
		Q_strncpyz(directive, COM_ParseExt(&scan, qfalse), sizeof(directive));
		Q_strncpyz(key, COM_ParseExt(&scan, qfalse), sizeof(key));
		Q_strncpyz(value, COM_ParseExt(&scan, qfalse), sizeof(value));
		if (!*key || !*value || *COM_ParseExt(&scan, qfalse) || strpbrk(value, ";\\")) continue;
		if ((!Q_stricmp(directive, "seta") || !Q_stricmp(directive, "set") || !Q_stricmp(directive, "setu")) &&
			(setting = legacyLine ? key : CL_ImportSetting(key, value)) != NULL) {
			if (apply) {
				const char *useValue = value;
                Cvar_Get(setting, useValue, CVAR_ARCHIVE);
				Cvar_Set2(setting, useValue, qfalse);
				if (!Q_stricmp(setting,"model")) {
					Cvar_Get("headmodel", useValue, CVAR_ARCHIVE | CVAR_USERINFO);
					Cvar_Set2("headmodel", useValue, qfalse);
				}
			}
			++imported;
		} else if (!Q_stricmp(directive, "bind") && (legacyLine || CL_ImportableBinding(value))) {
			const int keynum = Key_StringToKeynum(key);
			size_t i;
			if (!OVA_InputKey(key) || keynum < 0 || keynum == K_CONSOLE || keynum == K_ESCAPE) continue;
			if (!OVA_InputToken(value, command, sizeof(command))) continue;
			for (i = 0; i < aliasCount && !OVA_InputEqual(command, aliases[i]); ++i) {}
			if (i < aliasCount) continue;
			if (apply) {
				const char *binding = value;
				if (!Q_stricmp(value,"+gesture")) binding = "+button3";
				else if (!Q_stricmp(value,"togglezoom")) {
					binding = "+zoom";
					Cvar_Get("cg_zoomToggle","0",CVAR_ARCHIVE);
					Cvar_Set("cg_zoomToggle","1");
				}
				Key_SetBinding(keynum, binding);
			}
			++imported;
		} else if(apply && directive[0] && directive[0]!='/')++ovaImportUnsupported;
	}
	Z_Free(source);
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
    if (total > 0) {
        Cvar_Get("ova_graphicsPreset","0",CVAR_ARCHIVE);
        Cvar_Set("ova_graphicsPreset","0");
    }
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
