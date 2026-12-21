/* One asynchronous, locally trusted compiler job per server instance. */
#include "../qcommon/ova_generated_map.h"

static char sv_generatedJob[OVA_GENERATED_MAP_ID_LENGTH + 1];
static unsigned sv_generatedPoll;
static unsigned sv_generatedQueued;

#define SV_GENERATOR_CLAIM_TIMEOUT 15000u
static int sv_generatedPhase;
static unsigned int sv_generatedRetries;
static int sv_generatedMode;
static int sv_generatedTransitionServerId;
static char sv_generatedProfile[32];
static char sv_generatedFrom[MAX_QPATH];
#define SV_RACE_CENTERLINE_RECIPE 75

static void SV_GeneratorNotice(const char *text) {
	if (com_sv_running->integer) SV_SendServerCommand(NULL,"print \"%s\n\"",text);
	else Com_Printf("%s\n",text);
#ifndef DEDICATED
	Cvar_Set("ui_ovaGenerationStatus",text);
#endif
}

static const char *SV_GeneratedPath(const char *name) {
	return FS_BuildOSPath(FS_GetHomePath(), FS_GetCurrentGameDir(), name);
}

static void SV_GeneratorPhaseNotice(const char *message, qboolean finished) {
#ifndef DEDICATED
	Cvar_Set("ui_ovaGenerationActive", finished ? "0" : "1");
#endif
	SV_GeneratorNotice(message);
	if (com_sv_running->integer)
		SV_SendServerCommand(NULL,"ova_mapgen %s \"%s\"",finished ? "result" : "working",message);
}

static void SV_CheckGeneratorPhase(const char *path) {
	char line[48], id[OVA_GENERATED_MAP_ID_LENGTH + 1], stage[9];
	const char *message;
	int phase;
	FILE *file = Sys_FOpen(SV_GeneratedPath(path), "rb");

	if (!file) return;
	line[0] = 0;
	(void)fgets(line, sizeof(line), file);
	fclose(file);

	if (sscanf(line, "%14[0-9] %8[A-Z]", id, stage) != 2 || strcmp(id, sv_generatedJob)) return;
	if (!strcmp(stage, "GENERATE")) {
		phase = 1;
		message = va("Generating map %s...", id);
	} else if (!strcmp(stage, "COMPILE")) {
		phase = 2;
		message = "Compiling map...";
	} else if (!strcmp(stage, "VALIDATE")) {
		phase = 3;
		message = "Validating geometry...";
	} else if (!strcmp(stage, "PREPARE")) {
		phase = 4;
		message = NULL;
	} else {
		return;
	}
	if (phase <= sv_generatedPhase) return;
	sv_generatedPhase = phase;
	if (message) SV_GeneratorPhaseNotice(message,qfalse);
}

void SV_ClearMapGenerationNoticeOnEntry(client_t *client) {
	if (sv_generatedTransitionServerId && sv_generatedTransitionServerId == sv.serverId && !*sv_generatedJob)
		SV_SendServerCommand(client,"ova_mapgen result \"\"");
}

static qboolean SV_GeneratedFileExists(const char *name) {
	FILE *file = Sys_FOpen(SV_GeneratedPath(name), "rb");
	if (!file) return qfalse;
	fclose(file);
	return qtrue;
}

#ifndef DEDICATED
static qboolean sv_generatedLocal;

static qboolean SV_StartLocalGeneratedMap(const char *id) {
	char script[MAX_OSPATH], game[MAX_OSPATH];
	const char *root;

#ifdef _WIN32
	root = Sys_DefaultPackagePath();
#else
	root = Cvar_VariableString("fs_basepath");
#endif
	if (Com_sprintf(script,sizeof(script),"%s/runtime/mapgen/src/server_worker.py", root) >= sizeof(script))
		return qfalse;
	Q_strncpyz(game,SV_GeneratedPath(NULL),sizeof(game));
	return Sys_StartLocalMapGeneration(script,game,id);
}

void SV_CancelLocalGeneratedMap(void) {
	if (!sv_generatedLocal) return;
	Sys_StopLocalMapGeneration();
	FS_Remove(SV_GeneratedPath(va("map_ova_gen_%s.pk3",sv_generatedJob)));
	FS_Remove(SV_GeneratedPath("mapgen/local-receipt"));
	FS_Remove(SV_GeneratedPath("mapgen/local-receipt.tmp"));
	FS_Remove(SV_GeneratedPath("mapgen/random-request"));
	FS_Remove(SV_GeneratedPath("mapgen/tools/compiler-install.lock"));
	sv_generatedLocal = qfalse;
	sv_generatedJob[0] = '\0';
	Cvar_Set("ui_ovaGenerationActive", "0");
	Cvar_Set("ui_ovaGenerationStatus", "");
}
#endif

static qboolean SV_QueueGeneratedMap(const char *id, qboolean local, qboolean random) {
	char line[32], staging[MAX_OSPATH], request[MAX_OSPATH];
	FS_Remove(SV_GeneratedPath("mapgen/random-request"));
	Com_sprintf(line, sizeof(line), "%s\n", id);
	if (random) FS_WriteFile("mapgen/random-request", line, strlen(line));
#ifndef DEDICATED
	if (local) {
		FS_Remove(SV_GeneratedPath("mapgen/local-receipt"));
		FS_Remove(SV_GeneratedPath("mapgen/local-progress"));
		if (!SV_StartLocalGeneratedMap(id)) {
			FS_Remove(SV_GeneratedPath("mapgen/random-request"));
			SV_GeneratorPhaseNotice("Could not start the local map generator.", qtrue);
			return qfalse;
		}
		sv_generatedLocal = qtrue;
	} else
#endif
	{
		FS_Remove(SV_GeneratedPath("mapgen/receipt"));
		FS_Remove(SV_GeneratedPath("mapgen/progress"));
		FS_WriteFile("mapgen/request.tmp",line,strlen(line));
		if (!SV_GeneratedFileExists("mapgen/request.tmp")) return qfalse;
		Q_strncpyz(staging,SV_GeneratedPath("mapgen/request.tmp"),sizeof(staging));
		Q_strncpyz(request,SV_GeneratedPath("mapgen/request"),sizeof(request));
		if (rename(staging,request)) return qfalse;
	}
	Q_strncpyz(sv_generatedJob,id,sizeof(sv_generatedJob));
	sv_generatedQueued = sv_generatedPoll = (unsigned) Sys_Milliseconds();
	sv_generatedPhase = 0;
	SV_GeneratorPhaseNotice("Waiting for map generator...", qfalse);
	return qtrue;
}

static void SV_GenerateMap_f(void) {
	const char *arg = Cmd_Argv(1);
	int mode = sv_gametype->integer;
	char id[OVA_GENERATED_MAP_ID_LENGTH + 1];
	unsigned int seed;
	int preset;
	const qboolean random = !OVA_GeneratedMapId(arg);
#ifndef DEDICATED
	const qboolean local = !com_dedicated->integer;
#else
	const qboolean local = qfalse;
#endif

	const qboolean create = local && !strcmp(Cmd_Argv(0),"ova_create_generated");
	if (create) {
		if (Cmd_Argc()!=3) return;
        if (strcmp(Cmd_Argv(2),"RACE")) return;
        mode=2;
    }
	if ((!local && !Cvar_VariableIntegerValue("sv_ovaMapGenerate")) || (!create && !com_sv_running->integer) ||
		Q_stricmp(FS_GetCurrentGameDir(), "openvamparena") ||
		mode != 2)
		return;
	if (random && ((*arg && strcmp(arg, "random")))) return;
	if (*sv_generatedJob || SV_GeneratedFileExists("mapgen/request") || SV_GeneratedFileExists("mapgen/working")) {
		if (local) Com_Printf("A map is already being generated.\n");
		else SV_GeneratorNotice("A map is already being generated.");
		return;
	}
	if (!random) {
		if (arg[2] != '1') return;
		Q_strncpyz(id,arg,sizeof(id));
	} else {
		if (!Sys_RandomBytes((byte *)&seed, sizeof(seed))) return;
		preset = 1 + (seed >> 16) % 3;
		seed = 1u + seed % 2147483646u;
		Com_sprintf(id,sizeof(id),"%02d1%d%010u",SV_RACE_CENTERLINE_RECIPE,preset,seed);
	}
	if (!strcmp(Cvar_VariableString("mapname"),va("ova_gen_%s",id))) {
		SV_GeneratorNotice("This generated map is already active.");
		return;
	}
	if (SV_QueueGeneratedMap(id, local, random)) {
		sv_generatedMode = mode;
		Q_strncpyz(sv_generatedProfile, create ? Cmd_Argv(2) : "", sizeof(sv_generatedProfile));
		Q_strncpyz(sv_generatedFrom, Cvar_VariableString("mapname"), sizeof(sv_generatedFrom));
		sv_generatedRetries = random ? 1 : 0;
	}
}

void SV_PollGeneratedMap(void) {
	char line[96], id[OVA_GENERATED_MAP_ID_LENGTH+1], result[8];
	char map[MAX_QPATH], pak[MAX_QPATH], digest[65];
	FILE *receipt;
	const char *receiptName = "mapgen/receipt";
	const char *progressName = "mapgen/progress";
#ifndef DEDICATED
	const qboolean local = sv_generatedLocal;
#else
	const qboolean local = qfalse;
#endif

	const unsigned now = (unsigned) Sys_Milliseconds();

	if (!*sv_generatedJob || now - sv_generatedPoll < 500u) return;
	sv_generatedPoll = now;
#ifndef DEDICATED
	if (local) {
		progressName = "mapgen/local-progress";
		SV_CheckGeneratorPhase(progressName);
		if (Sys_PollLocalMapGeneration() == 0) return;
		receiptName = "mapgen/local-receipt";
	} else
#endif
	SV_CheckGeneratorPhase(progressName);

	receipt = Sys_FOpen(SV_GeneratedPath(receiptName),"rb");
	if (!receipt) {
#ifndef DEDICATED
		if (local) goto localFailure;
#endif
		/* Removing the queued file competes atomically with the worker's
		 * rename to "working". A worker that has claimed it can finish. */
		if (!sv_generatedPhase && now - sv_generatedQueued >= SV_GENERATOR_CLAIM_TIMEOUT &&
		    remove(SV_GeneratedPath("mapgen/request")) == 0) {
			sv_generatedJob[0] = '\0';
			FS_Remove(SV_GeneratedPath("mapgen/random-request"));
			SV_GeneratorPhaseNotice("Map generator did not start. The current map remains active.", qtrue);
		}
		return;
	}
	digest[0] = '\0';
	if (!fgets(line,sizeof(line),receipt) || sscanf(line,"%14[0-9] %7[A-Z] %64[0-9a-f]",id,result,digest) < 2 ||
		strcmp(id,sv_generatedJob)) {
		fclose(receipt);
#ifndef DEDICATED
		if (local) goto localFailure;
#endif
		return;
	}
	fclose(receipt);
	FS_Remove(SV_GeneratedPath(receiptName));
	FS_Remove(SV_GeneratedPath(progressName));
	if (sv_generatedRetries && (!strcmp(result, "RETRY") || !strcmp(result, "SIMILAR")) &&
	    (*sv_generatedProfile || sv_gametype->integer == sv_generatedMode) &&
	    !strcmp(sv_generatedFrom, Cvar_VariableString("mapname"))) {
		unsigned int draw;
		--sv_generatedRetries;
		if (Sys_RandomBytes((byte *)&draw, sizeof(draw))) {
			char retryId[OVA_GENERATED_MAP_ID_LENGTH + 1];
			const unsigned int oldSeed = atoi(id + 4);
			const unsigned int seed = 1u + (oldSeed + draw % 2147483645u) % 2147483646u;
			Com_sprintf(retryId, sizeof(retryId), "%.4s%010u", id, seed);
			if (SV_QueueGeneratedMap(retryId, local, qtrue)) return;
		}
	}
	FS_Remove(SV_GeneratedPath("mapgen/random-request"));
	if (!strcmp(result, "SIMILAR")) {
		sv_generatedJob[0] = '\0';
#ifndef DEDICATED
		sv_generatedLocal = qfalse;
#endif
		SV_GeneratorPhaseNotice("Recent maps use similar layouts. The current map remains active.",qtrue);
		return;
	}
#ifndef DEDICATED
	if (local && strcmp(result, "PASS")) goto localFailure;
	sv_generatedLocal = qfalse;
#endif
	sv_generatedJob[0] = '\0';
	Com_sprintf(map,sizeof(map),"ova_gen_%s",id);
	Com_sprintf(pak,sizeof(pak),"map_%s.pk3",map);
	if (strcmp(result,"PASS") || strlen(digest) != 64 || !SV_GeneratedFileExists(pak)) {
		SV_GeneratorPhaseNotice("Map generation failed. The current map remains active.",qtrue);
		return;
	}
	if ((!*sv_generatedProfile && sv_gametype->integer != sv_generatedMode) || strcmp(sv_generatedFrom,Cvar_VariableString("mapname"))) {
		FS_Remove(SV_GeneratedPath(pak));
		SV_GeneratorPhaseNotice("Map generation cancelled after the game changed.",qtrue);
		return;
	}
	Com_Printf("Generated map %s validated SHA-256 %s\n",id,digest);
	if (*sv_generatedProfile) {
		Cvar_Set("g_gametype",va("%d",sv_generatedMode));
		Cvar_Set("g_gameplayProfile",sv_generatedProfile);
		Cvar_Set("sv_pure","1");
		Cvar_Set("sv_maxclients","32");
		Cvar_Set("bot_minplayers","0");
		Cvar_Set("bot_enable","0");
	}
	#ifndef DEDICATED
	Cvar_Set("ui_ovaGenerationActive", "0");
	Cvar_Set("ui_ovaGenerationStatus","");
#endif
	// Close the HUD notice on the old reliable stream before the new gamestate.
	// The existing client treats an empty result as clearing the notice.
	if (com_sv_running->integer)
		SV_SendServerCommand(NULL,"ova_mapgen result \"\"");
	if (SV_SpawnServer(map,qfalse,!*sv_generatedProfile,qfalse)) {
		sv_generatedTransitionServerId = sv.serverId;
	} else {
		SV_GeneratorPhaseNotice("Could not load the generated map. The current map remains active.",qtrue);
	}
	Cvar_Set("sv_cheats","0");
#ifndef DEDICATED
	return;

localFailure:
	SV_CancelLocalGeneratedMap();
	SV_GeneratorPhaseNotice("Local map generation failed. See mapgen/local.log.",qtrue);
#endif
}
