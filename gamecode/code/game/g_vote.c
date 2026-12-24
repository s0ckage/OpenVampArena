/*
===========================================================================
Copyright (C) 2008-2009 Poul Sander

This file is part of Open Arena source code.

Open Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Open Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Open Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "g_local.h"
#include "../qcommon/qfiles.h"

/*
==================
allowedVote
 *Note: Keep this in sync with allowedVote in ui_votemenu.c (except for cg_voteNames and g_voteNames)
==================
 */
#define MAX_VOTENAME_LENGTH 32 /* bounded /elimination_activewarmup/ plus NUL */
int allowedVote(const char *commandStr) {
    char tempStr[MAX_VOTENAME_LENGTH];
    int length;
    char voteNames[MAX_STRING_CHARS];
    if (!Q_stricmp(commandStr,"randommap") && g_gametype.integer!=GT_RACE) return qfalse;
    if (!Q_stricmp(commandStr, "randommap") && trap_Cvar_VariableIntegerValue("sv_ovaLocalMapGenerate"))
        return qtrue;
    trap_Cvar_VariableStringBuffer( "g_voteNames", voteNames, sizeof( voteNames ) );
    if(!Q_stricmp(voteNames, "*" ))
        return qtrue; //if star, everything is allowed
    length = strlen(commandStr);
    if(length>MAX_VOTENAME_LENGTH-3)
    {
        //Error: too long
        return qfalse;
    }
    //Now constructing a string that starts and ends with '/' like: "/clientkick/"
    tempStr[0] = '/';
    tempStr[1] = '\0';
    Q_strcat(tempStr,sizeof(tempStr),commandStr);
    Q_strcat(tempStr, sizeof(tempStr), "/");
    if(Q_stristr(voteNames,tempStr) != NULL)
        return qtrue;
    else
        return qfalse;
}

/*
==================
getMappage
==================
 */

t_mappage getMappage(int page, qboolean largepage, qboolean recommendedOnly) {
    t_mappage result;
    struct maplist_s *maplist = BG_Alloc(sizeof(*maplist));
    int limit = largepage ? MAPS_PER_LARGEPAGE : MAPS_PER_PAGE;
    int start, i;
    getCompleteMaplist(recommendedOnly, 0, 0, maplist);
    memset(&result, 0, sizeof(result));
    if (page < 0 || page > MAX_MAPS / limit || page * limit >= maplist->num)
        page = 0;
    result.pagenumber = !maplist->num && recommendedOnly ? -1 : page;
    start = page * limit;
    for (i = 0; i < limit && start + i < maplist->num; ++i)
        Q_strncpyz(result.mapname[i], maplist->mapname[start + i], MAX_MAPNAME);
    BG_Free(maplist);
    return result;
}


t_mappage getGTMappage(int page, qboolean largepage) {
	t_mappage result;
	struct maplist_s *maplist;
	int maps_in_page = largepage ? MAPS_PER_LARGEPAGE : MAPS_PER_PAGE;
	int i;
	int start;

	maplist = BG_Alloc(sizeof(*maplist));

	// FIXME: not very optimized, this gets called for every page and
	// assembles the complete list each time
	getCompleteMaplist(qfalse, G_GametypeBitsCurrent(), 0, maplist);

	memset(&result,0,sizeof(result));
	result.pagenumber = page;

	start = maps_in_page * page;
	if (start >= maplist->num) {
		if (page > 0) {
			result = getGTMappage(0, largepage);
			goto out;
		}
		goto out;
	}

	for(i = 0; i < maps_in_page && i+start < maplist->num; ++i) {
		Q_strncpyz(result.mapname[i],maplist->mapname[i+start],MAX_MAPNAME);
	}

out:
	BG_Free(maplist);
	return result;
}

/* Arena metadata can advertise Race even when the BSP is an ordinary arena. */
static qboolean RaceMapHasCourse(const char *mapname) {
    enum { NO_MARKER, RACE_POINT, TIMER_START, TIMER_FINISH };
    dheader_t header;
    fileHandle_t file;
    char *entities, *cursor;
    const char *token;
    int size, offset, length, pointCount = 0;
    qboolean start = qfalse, finish = qfalse;

    size = trap_FS_FOpenFile(va("maps/%s.bsp", mapname), &file, FS_READ);
    if (!file) return qfalse;
    if (size < (int)sizeof(header)) {
        trap_FS_FCloseFile(file);
        return qfalse;
    }
    memset(&header, 0, sizeof(header));
    trap_FS_Read(&header, sizeof(header), file);
    offset = LittleLong(header.lumps[LUMP_ENTITIES].fileofs);
    length = LittleLong(header.lumps[LUMP_ENTITIES].filelen);
    if (LittleLong(header.ident) != BSP_IDENT || offset < (int)sizeof(header) || offset > size ||
        length <= 0 || length > MAX_MAP_ENTSTRING || length > size - offset ||
        !BG_CanAlloc(length + 1) || trap_FS_Seek(file, offset, FS_SEEK_SET) < 0) {
        trap_FS_FCloseFile(file);
        return qfalse;
    }

    entities = BG_Alloc(length + 1);
    memset(entities, 0, length + 1);
    trap_FS_Read(entities, length, file);
    trap_FS_FCloseFile(file);
    cursor = entities;
    while (!strcmp(COM_Parse(&cursor), "{")) {
        int marker = NO_MARKER;
        while (*(token = COM_Parse(&cursor)) && strcmp(token, "}")) {
            const qboolean classname = !Q_stricmp(token, "classname");
            token = COM_Parse(&cursor);
            if (!*token || !strcmp(token, "}")) break;
            if (!classname) continue;
            if (!Q_stricmp(token, "race_point")) marker = RACE_POINT;
            else if (!Q_stricmp(token, "target_startTimer")) marker = TIMER_START;
            else if (!Q_stricmp(token, "target_stopTimer")) marker = TIMER_FINISH;
            else marker = NO_MARKER;
        }
        if (!*token) break;
        if (marker == RACE_POINT) ++pointCount;
        else if (marker == TIMER_START) start = qtrue;
        else if (marker == TIMER_FINISH) finish = qtrue;
        if (pointCount >= 2 || (start && finish)) break;
    }
    BG_Free(entities);
    return pointCount >= 2 || (start && finish);
}

/* The server owns the mode filter. A second, legacy g_votemapsfile
 * may narrow the selection further. A present empty list permits nothing. */
static char ovaVotePool[MAX_MAPS_TEXT];
static void LoadVotePool(void) {
    fileHandle_t file=0;
    const char *path=g_gametype.integer==GT_RACE ? "race/votemaps.cfg" : "vamp-classic/votemaps.cfg";
    int bytes=trap_FS_FOpenFile(path,&file,FS_READ);
    if(!file){Q_strncpyz(ovaVotePool,"*",sizeof(ovaVotePool));return;}
    ovaVotePool[0]=0;
    if(bytes>0 && bytes<(int)sizeof(ovaVotePool)) {
        trap_FS_Read(ovaVotePool,bytes,file);
        ovaVotePool[bytes]=0;
    }
    trap_FS_FCloseFile(file);
}
static qboolean PoolAllows(const char *map,qboolean generated) {
    char *cursor=ovaVotePool,*token;
    while((token=COM_Parse(&cursor)) && *token) {
        if(!strcmp(token,"*") || (generated && !Q_stricmp(token,"@generated")) ||
           (*map && !Q_stricmp(token,map)))return qtrue;
    }
    return qfalse;
}
qboolean G_AllowRaceGeneration(const char *id) {
    if(g_gametype.integer!=GT_RACE)return qfalse;
    LoadVotePool();
    return PoolAllows(id,qtrue);
}
static qboolean MapFilter(const char *mapname, int gametypebits_filter, int numPlayers) {
    int bits = G_GametypeBitsForMap(mapname);
    int mode = g_gametype.integer;
    int modeBit = 1 << mode;
    char policy[8];
    if(!Q_stricmp(mapname,"ova_hud_preview") || !Q_stricmpn(mapname,"ova_gen_",8) ||
       !PoolAllows(mapname,qfalse))return qfalse;
    trap_Cvar_VariableStringBuffer("sv_ovaAssetPolicy",policy,sizeof(policy));
    if ((mode == GT_RACE || (bits & (1 << GT_RACE))) && !(bits & modeBit)) {
        /* A mixed-mode Race map must explicitly support the other mode. */
        return qfalse;
    }
    if (mode == GT_RACE && !RaceMapHasCourse(mapname)) return qfalse;
    if (!Q_stricmp(policy, "oa")) {
        fileHandle_t file;
        if (!Q_stricmpn(mapname,"ql-local-",9)) return qfalse;
        if (mode != GT_RACE) {
            trap_FS_FOpenFile(va("maps/%s.bsp",mapname), &file, FS_READ);
            if (!file) return qfalse;
            trap_FS_FCloseFile(file);
        }
    }
    if (bits && mode == GT_ELIMINATION &&
        !(bits & (modeBit | (1 << GT_FFA) | (1 << GT_TOURNAMENT))))
        return qfalse;
	if (gametypebits_filter && !(gametypebits_filter & bits)) {
		return qfalse;
	}
	if (numPlayers > 0) {
		int minPlayers = 0, maxPlayers = 0;
		G_MapMinMaxPlayers(mapname, &minPlayers, &maxPlayers);
		if ((minPlayers > 0 && numPlayers < minPlayers) || (maxPlayers > 0 && numPlayers > maxPlayers)) {
			return qfalse;
		}
	}
	return qtrue;
}

/* QL BSPs use a separate, local provider. They can be enumerated before
 * a QL map is active; opening maps/ql-local-*.bsp then would fail. */
static qboolean LocalQLVoteAvailable(void) {
    int i;
    if (trap_Cvar_VariableValue("dedicated")) return qfalse;
    for (i=0;i<level.maxclients;i++) {
        if (level.clients[i].pers.connected!=CON_DISCONNECTED &&
            !level.clients[i].pers.localClient && !(g_entities[i].r.svFlags&SVF_BOT))
            return qfalse;
    }
    return qtrue;
}

static void AppendVoteMaps(struct maplist_s *out,char *buffer,int count,int bits,int players) {
    int i;
    for (i=0;i<count && out->num<MAX_MAPS;i++) {
        char name[MAX_MAPNAME];
        int length=strlen(buffer);
        if (length>4 && length-4<sizeof(name) && !Q_stricmp(buffer+length-4,".bsp")) {
            Q_strncpyz(name,buffer,length-3);
            if (MapFilter(name,bits,players))
                Q_strncpyz(out->mapname[out->num++],name,sizeof(name));
        }
        buffer+=length+1;
    }
}

void getCompleteMaplist(qboolean recommenedonly, int gametypebits_filter, int numPlayers, struct maplist_s *out) {
	fileHandle_t	file;
	char *token,*pointer;
	char *buffer;
	int nummaps;

	buffer = BG_Alloc(MAX_MAPNAME_BUFFER);

	memset(out,0,sizeof(*out));
        memset(buffer,0,MAX_MAPNAME_BUFFER);

	LoadVotePool();
	//Check if there is a votemaps.cfg
	trap_FS_FOpenFile(g_votemaps.string,&file,FS_READ);
	if (!file && recommenedonly) {
		// if no votemaps.cfg and we only want recommened maps, try recommenedmaps.cfg
		trap_FS_FOpenFile(g_recommendedMapsFile.string,&file,FS_READ);
	}

	G_LoadArenas();

	if(file)
	{
		//there is a recommendedmaps file or a votemaps.cfg file, take allowed maps from there
		trap_FS_Read(buffer,MAX_MAPNAME_BUFFER-1,file);
		pointer = buffer;
		token = COM_Parse(&pointer);
		while (token && token[0] != 0 && out->num < MAX_MAPS) {
			/* The arena type parser also uses COM_Parse's token buffer. */
			Q_strncpyz(out->mapname[out->num], token, MAX_MAPNAME);
			if (MapFilter(out->mapname[out->num], gametypebits_filter, numPlayers))
				out->num++;
			token = COM_Parse(&pointer);
		}
                trap_FS_FCloseFile(file);
		goto out;
	}
	if (!file && recommenedonly) {
		goto out;
	}

        nummaps = trap_FS_GetFileList("maps",".bsp",buffer,MAX_MAPNAME_BUFFER);
        AppendVoteMaps(out,buffer,nummaps,gametypebits_filter,numPlayers);
        if (LocalQLVoteAvailable()) {
            nummaps=trap_FS_GetFileList("ova/ql/maps",".bsp",buffer,MAX_MAPNAME_BUFFER);
            AppendVoteMaps(out,buffer,nummaps,gametypebits_filter,numPlayers);
        }
out:
	BG_Free(buffer);
}

/*
==================
allowedMap
==================
 */

static qboolean G_ValidMapName(const char *mapname, size_t capacity) {
    const char *ch;
    if (!*mapname || strlen(mapname) >= capacity) return qfalse;
    for (ch = mapname; *ch; ++ch) {
        if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_+", *ch))
            return qfalse;
    }
    return qtrue;
}

int allowedMap(const char *mapname) {
    int length;
    fileHandle_t	file;           //To check that the map actually exists.
    char                buffer[MAX_MAPS_TEXT];
    char                *token,*pointer;
    qboolean            found;

    if (!G_ValidMapName(mapname, MAX_MAPNAME)) return qfalse;

    if (!Q_stricmpn(mapname,"ql-local-",9)) {
        int i,count;
        char *maps,*entry;
        qboolean available=qfalse;
        if (!LocalQLVoteAvailable()) return qfalse;
        maps=BG_Alloc(MAX_MAPNAME_BUFFER);
        count=trap_FS_GetFileList("ova/ql/maps",".bsp",maps,MAX_MAPNAME_BUFFER);
        entry=maps;
        for(i=0;i<count;i++,entry+=strlen(entry)+1) {
            if(!Q_stricmp(entry,va("%s.bsp",mapname))) {available=qtrue;break;}
        }
        BG_Free(maps);
        if (!available) return qfalse;
    } else {
        trap_FS_FOpenFile(va("maps/%s.bsp",mapname),&file,FS_READ);
        if (!file) return qfalse;
        trap_FS_FCloseFile(file);
    }

    G_LoadArenas();
    LoadVotePool();
    if (!MapFilter(mapname, 0, 0))
        return qfalse;

    //Now read the file votemaps.cfg to see what maps are allowed
    trap_FS_FOpenFile(g_votemaps.string,&file,FS_READ);

    if(!file)
        return qtrue; //if no file, everything is allowed
    length = strlen(mapname);
    if(length>MAX_MAPNAME_LENGTH-3)
    {
        //Error: too long
        trap_FS_FCloseFile(file);
        return qfalse;
    }

    memset(buffer, 0, sizeof(buffer));

    //Add file checking here
    trap_FS_Read(&buffer,MAX_MAPS_TEXT-1,file);
    found = qfalse;
    pointer = buffer;
    token = COM_Parse(&pointer);
    while(token[0]!=0 && !found) {
        if(!Q_stricmp(token,mapname))
            found = qtrue;
        token = COM_Parse(&pointer);
    }

    trap_FS_FCloseFile(file);
    //The map was not found
    return found;
}

/* Keep the existing rotation when a map is selected explicitly. */
qboolean G_FormatMapChange(const char *mapname, char *command, int size) {
    char nextmap[MAX_STRING_CHARS];

    char qualified[MAX_MAPNAME];
    if (!allowedMap(mapname)) {
        if (!Q_stricmpn(mapname,"ql-local-",9) || strlen(mapname)+9>=sizeof(qualified)) return qfalse;
        Com_sprintf(qualified,sizeof(qualified),"ql-local-%s",mapname);
        if (!allowedMap(qualified)) return qfalse;
        mapname=qualified;
    }
    trap_Cvar_VariableStringBuffer("nextmap", nextmap, sizeof(nextmap));
    if (*nextmap) {
        Com_sprintf(command, size, "map %s; set nextmap \"%s\"", mapname, nextmap);
    } else {
        Com_sprintf(command, size, "map %s", mapname);
    }
    return qtrue;
}

qboolean G_FormatNextMap(char *command, int size) {
    char nextmap[MAX_STRING_CHARS];

    trap_Cvar_VariableStringBuffer("nextmap", nextmap, sizeof(nextmap));
    if (!*nextmap) return qfalse;
    if (g_gametype.integer == GT_RACE) {
        char *cursor = nextmap;
        const char *token = COM_Parse(&cursor);
        char mapname[MAX_MAPNAME];
        /* Player votes may only select a single validated map or a restart. */
        if (!Q_stricmp(nextmap, "map_restart 0")) {
            Q_strncpyz(command, nextmap, size);
            return qtrue;
        }
        if (Q_stricmp(token, "map")) return qfalse;
        token = COM_Parse(&cursor);
        if (!G_ValidMapName(token, sizeof(mapname))) return qfalse;
        Q_strncpyz(mapname, token, sizeof(mapname));
        if (*COM_Parse(&cursor)) return qfalse;
        return G_FormatMapChange(mapname, command, size);
    }
    Q_strncpyz(command, "vstr nextmap", size);
    return qtrue;
}

/*
==================
allowedGametype
==================
 */
#define MAX_GAMETYPENAME_LENGTH 5 //currently the longest string is "/12/\0" (5 chars)
int allowedGametype(char *gametypeStr) {
    char tempStr[MAX_GAMETYPENAME_LENGTH];
    int length;
    char voteGametypes[MAX_CVAR_VALUE_STRING];
    trap_Cvar_VariableStringBuffer( "g_voteGametypes", voteGametypes, sizeof( voteGametypes ) );
    if(!Q_stricmp(voteGametypes, "*" ))
        return qtrue; //if star, everything is allowed
    length = strlen(gametypeStr);
    if(length>MAX_GAMETYPENAME_LENGTH-3)
    {
        //Error: too long
        return qfalse;
    }
    tempStr[0] = '/';
    tempStr[1] = '\0';
    Q_strcat(tempStr,sizeof(tempStr),gametypeStr);
    Q_strcat(tempStr, sizeof(tempStr), "/");
    if(Q_stristr(voteGametypes,tempStr) != NULL)
        return qtrue;
    else {
        return qfalse;
    }
}

// these are a bit arbitrary, but do prevent some integer overruns
#define MAX_TIMELIMIT (60*24)
#define MAX_FRAGLIMIT (1 << 16)
#define MAX_CAPTURELIMIT (1 << 16)
/*
==================
allowedTimelimit
==================
 */
int allowedTimelimit(int limit) {
    int min, max;
    min = g_voteMinTimelimit.integer;
    max = g_voteMaxTimelimit.integer;
    if (limit > MAX_TIMELIMIT) {
	    // hard limit
	    return qfalse;
    }
    if(limit<min && limit != 0)
        return qfalse;
    if(max!=0 && limit>max)
        return qfalse;
    if(limit==0 && max > 0)
        return qfalse;
    return qtrue;
}

/*
==================
allowedBots
==================
 */
int allowedBots(int numbots) {
    int min, max;
    min = g_voteMinBots.integer;
    max = g_voteMaxBots.integer;
    if (numbots <= max && numbots >= min) {
	    return qtrue;
    }
    return qfalse;
}

/*
==================
allowedFraglimit
==================
 */
int allowedFraglimit(int limit) {
    int min, max;
    min = g_voteMinFraglimit.integer;
    max = g_voteMaxFraglimit.integer;
    if (limit > MAX_FRAGLIMIT) {
	    // hard limit
	    return qfalse;
    }
    if(limit<min && limit != 0)
        return qfalse;
    if(max != 0 && limit>max)
        return qfalse;
    if(limit==0 && max > 0)
        return qfalse;
    return qtrue;
}

int allowedCapturelimit(int limit) {
    int min, max;
    min = g_voteMinCapturelimit.integer;
    max = g_voteMaxCapturelimit.integer;
    if (limit > MAX_CAPTURELIMIT) {
	    // hard limit
	    return qfalse;
    }
    if(limit<min && limit != 0)
        return qfalse;
    if(max != 0 && limit>max)
        return qfalse;
    if(limit==0 && max > 0)
        return qfalse;
    return qtrue;
}


char *parseCustomVote(char *buf, t_customvote *result) {
	char	*token,*pointer;
	char	key[MAX_TOKEN_CHARS];

	pointer = buf;

	token = COM_Parse( &pointer );
        if ( !token[0] ) {
            return NULL;
	}

        if ( strcmp( token, "{" ) ) {
		Com_Printf( "Missing { in votecustom.cfg\n" );
		return NULL;
	}

        memset(result,0,sizeof(*result));

	result->lightvote = qtrue;
	result->passRatio = -1;

        while ( 1 ) {
            token = COM_ParseExt( &pointer, qtrue );
            if ( !token[0] ) {
                    Com_Printf( "Unexpected end of customvote.cfg\n" );
                    return NULL;
            }
            if ( !strcmp( token, "}" ) ) {
                    return pointer;
            }
            Q_strncpyz( key, token, sizeof( key ) );

            token = COM_ParseExt( &pointer, qfalse );
            if ( !token[0] ) {
                Com_Printf("Invalid/missing argument to %s in customvote.cfg\n",key);
            }
            if(!Q_stricmp(key,"votecommand")) {
                Q_strncpyz(result->votename,token,sizeof(result->votename));
            } else if(!Q_stricmp(key,"displayname")) {
                Q_strncpyz(result->displayname,token,sizeof(result->displayname));
            } else if(!Q_stricmp(key,"command")) {
                Q_strncpyz(result->command,token,sizeof(result->command));
            } else if(!Q_stricmp(key,"description")) {
                Q_strncpyz(result->description,token,sizeof(result->description));
            } else if(!Q_stricmp(key,"lightvote")) {
		result->lightvote = atoi(token) > 0 ? qtrue : qfalse;
            } else if(!Q_stricmp(key,"passratio")) {
		result->passRatio = atof(token);
		if (result->passRatio <= 0) {
			result->passRatio = -1;
		} else if (result->passRatio > 1.0) {
			result->passRatio = 1.0;
		}
            } else {
                Com_Printf("Unknown key in customvote.cfg: %s\n",key);
            }

	}
	return NULL;
}

#define CUSTOMVOTE_BUFFER_SIZE (128*1024)

/*
==================
getCustomVote
 *Returns a custom vote, including entries beyond the menu list.
==================
 */
t_customvote getCustomVote(char* votecommand) {
    t_customvote result;
    fileHandle_t	file;
    char *pointer;
    char *buffer;
    
    buffer = BG_Alloc(CUSTOMVOTE_BUFFER_SIZE);

    trap_FS_FOpenFile(g_votecustom.string,&file,FS_READ);

    if(!file) {
        memset(&result,0,sizeof(result));
        goto out;
    }

    memset(buffer,0,CUSTOMVOTE_BUFFER_SIZE);

    trap_FS_Read(buffer,CUSTOMVOTE_BUFFER_SIZE-1,file);
    trap_FS_FCloseFile(file);

    pointer = buffer;

    while ( qtrue ) {
	if (!(pointer = parseCustomVote(pointer, &result))) {
		break;
	}

        if(!Q_stricmp(result.votename,votecommand)) {
		goto out;
        }
    }

    //Nothing was found
    memset(&result,0,sizeof(result));

out:
    BG_Free(buffer);
    return result;
}

char custom_vote_info[MAX_CVAR_VALUE_STRING];

/*
==================
VoteParseCustomVotes
 *Reads the file votecustom.cfg. Finds all the commands that can be used with
 *"/callvote custom COMMAND" and adds the commands to custom_vote_info
==================
 */
int VoteParseCustomVotes ( void ) {
    t_customvote result;
    fileHandle_t	file;
    char *buffer;
    char *pointer;
    int numCommands = 0;

    buffer = BG_Alloc(CUSTOMVOTE_BUFFER_SIZE);

    memset(&custom_vote_info, 0, sizeof(custom_vote_info));

    trap_FS_FOpenFile(g_votecustom.string,&file,FS_READ);

    if(!file) {
	    goto out;
    }

    memset(buffer,0,CUSTOMVOTE_BUFFER_SIZE);

    trap_FS_Read(buffer,CUSTOMVOTE_BUFFER_SIZE-1,file);
    trap_FS_FCloseFile(file);

    pointer = buffer;

    while (numCommands < OVA_CUSTOM_VOTE_MENU_ITEMS) {

	if (!(pointer = parseCustomVote(pointer, &result))) {
		break;
	}

	if (BG_ValidCustomVoteName(result.votename) && result.command[0]) {
        if (strlen(custom_vote_info) + strlen(result.votename) + 1 >= sizeof(custom_vote_info))
            break;
		Q_strcat(custom_vote_info,sizeof(custom_vote_info),va("%s ",result.votename));
		numCommands++;
	}



    }

out:
    BG_Free(buffer);
    return numCommands;
}

/*
==================
VotePrintCustomVotes
==================
 */
int VotePrintCustomVotes (gentity_t *ent) {
    t_customvote result;
    fileHandle_t	file;
    char *buffer;
    char *pointer;
    char printBuf[512];
    const char *delim = " - " S_COLOR_GREEN;
    const char *linestart = S_COLOR_WHITE;
    int numCommands = 0;

    buffer = BG_Alloc(CUSTOMVOTE_BUFFER_SIZE);

    trap_FS_FOpenFile(g_votecustom.string,&file,FS_READ);

    if(!file) {
	    goto out;
    }

    memset(buffer,0,CUSTOMVOTE_BUFFER_SIZE);
    memset(&printBuf, 0, sizeof(printBuf));
    Q_strncpyz(printBuf, S_COLOR_CYAN "Custom vote commands are: \n", sizeof(printBuf));

    trap_FS_Read(buffer,CUSTOMVOTE_BUFFER_SIZE-1,file);
    trap_FS_FCloseFile(file);

    pointer = buffer;

    for (;;) {

	if (!(pointer = parseCustomVote(pointer, &result))) {
		break;
	}
	if (strlen(result.command) && strlen(result.votename)) {
		if (strlen(printBuf) + 
				strlen(linestart) +
				strlen(result.votename) + 
				(result.description[0] ? (strlen(delim) + strlen(result.description)) : 0)
			 	+ 2 >= sizeof(printBuf)) {
			trap_SendServerCommand( ent-g_entities, va("print \"%s\"", printBuf) );
			memset(&printBuf, 0, sizeof(printBuf));
		}
		Q_strcat(printBuf, sizeof(printBuf), linestart);
		Q_strcat(printBuf, sizeof(printBuf), result.votename);
		if (result.description[0]) {
			Q_strcat(printBuf, sizeof(printBuf), delim);
			Q_strcat(printBuf, sizeof(printBuf), result.description);
		}
		Q_strcat(printBuf, sizeof(printBuf), "\n");
		numCommands++;
	}

    }

    if (printBuf[0]) {
	    trap_SendServerCommand( ent-g_entities, va("print \"%s\"", printBuf) );
    }

out:
    BG_Free(buffer);
    return numCommands;
}


void G_SetVoteExecTime(void) {
	level.voteExecuteTime = level.realtime + 3000;
	// make sure vote gets executed if it passed just at the end of a warmup
	if (level.warmupTime > 0 && level.warmupTime <= level.voteExecuteTime) {
		level.voteExecuteTime = level.warmupTime - 3*1000.0/g_serverFps;
		if (level.voteExecuteTime <= level.realtime + 1000/g_serverFps) {
			level.voteExecuteTime = level.realtime;
		}
	}
}

#define VOTE_REJECTED_REPEAT_TIME (120*1000)
qboolean G_CheckRejectedVote(void) {
	return (level.lastFailedVoteTime > 0 
			&& level.time - level.lastFailedVoteTime < VOTE_REJECTED_REPEAT_TIME
			&& Q_strncmp (level.voteString, level.lastFailedVote, sizeof(level.voteString)) == 0);
}

void G_ResetRejectedVote(void) {
	level.lastFailedVoteTime = 0;
	level.lastFailedVote[0] = '\0';
}

void G_SaveRejectedVote(void) {
	if (!g_voteRepeatLimit.integer) {
		return;
	}
	if (!G_CheckRejectedVote()) {
		level.lastFailedVoteCount = 0;
	}
	level.lastFailedVoteTime = level.time;
	Q_strncpyz(level.lastFailedVote, level.voteString, sizeof(level.lastFailedVote));
	level.lastFailedVoteCount++;
}

static void G_SendVoteResult(qboolean passed) {
	if (!g_usesRatVM.integer) {
		return;
	}
	trap_SendServerCommand( -1, va("vresult %s", passed ? "p" : "f"));
}

qboolean G_IsMapVote(void) {
    return !Q_stricmpn(level.voteString, "map ", sizeof("map ") - 1) ||
        !Q_stricmpn(level.voteString, "ova_generate_map ", sizeof("ova_generate_map ") - 1);
}

static void G_VoteResult(qboolean passed) {
    if (G_IsMapVote())
        trap_SendServerCommand(-1, passed ? "cp \"Vote accepted.\"" : "cp \"Vote failed.\"");
	if (level.voteClient >= 0 && level.voteClient < MAX_CLIENTS) {
		if (!passed) {
			level.clients[level.voteClient].pers.failedVoteCount++;
		} else {
			level.clients[level.voteClient].pers.failedVoteCount = 0;
		}
	}
	G_SendVoteResult(passed);
}

/*
==================
CheckVote
==================
*/
void G_ExecutePendingVote(void) {
    const int team = level.voteMoveTeam;
    int target = level.voteKickClient;
    gentity_t *player;

    level.voteExecuteTime = 0;
    level.ovaMapNoticeAt = 0;
    if (team == TEAM_FREE) {
        if (!strcmp(level.voteString,"hitbox 0") || !strcmp(level.voteString,"hitbox 1")) {
            if (g_allowVote.integer && allowedVote("hitbox")) {
                const char *value = level.voteString[7]=='1' ? "1" : "0";
                trap_Cvar_Set(level.ovaRulesLocked ? "g_nextHitbox" : "g_playerCylinders",value);
                G_Printf("Hitbox vote applied: %s%s\n",value[0]=='1'?"Quake Zero":"Q3E",
                         level.ovaRulesLocked?" next match":"");
            }
            return;
        }
        if(!Q_stricmp(level.voteString,"normalwarmup")) {
            if(g_allowVote.integer && allowedVote("normalwarmup"))OVA_NormalWarmupVote();
            return;
        }
        if(!Q_stricmp(level.voteString,"dismissbot")) {
            if(g_allowVote.integer && allowedVote("clientkick") && target>=0 && target<level.maxclients &&
               level.clients[target].pers.ovaClientInstanceSerial==level.voteMoveSerial &&
               (g_entities[target].r.svFlags&SVF_BOT))OVA_DismissPracticeBot(target);
            return;
        }
        trap_SendConsoleCommand(EXEC_APPEND, va("%s\n", level.voteString));
        return;
    }

    level.voteMoveTeam = TEAM_FREE;
    level.voteKickClient = -1;
    if (target < 0 || target >= level.maxclients) {
        return;
    }
    player = &g_entities[target];
    if (!g_allowVote.integer || !allowedVote("moveplayer") ||
        !G_CanVoteMovePlayer(player, level.voteMoveFromTeam, team) ||
        player->client->pers.ovaClientInstanceSerial != level.voteMoveSerial ||
        !G_MovePlayer(player, team, NULL, qfalse)) {
        trap_SendServerCommand(-1, "print \"Move vote expired or team rules prevent the move.\\n\"");
        return;
    }
    G_LogPrintf("OVA_VOTE_MOVE: client %d team %d -> %d instance %u\n",
                target, level.voteMoveFromTeam, team, level.voteMoveSerial);
}

void CheckVote( void ) {
    /* A vote may have passed while the final review owned the screen. Start
       the notice when the vote is actually free to run. */
    if (level.voteExecuteTime && !level.ovaMapNoticeAt && !OVA_FinalReviewPending() &&
        (G_IsElimGT() || g_gametype.integer == GT_FFA) && G_IsMapVote()) {
        level.ovaMapNoticeAt = level.time + 3000;
        level.voteExecuteTime = level.realtime + 3000;
        trap_SendServerCommand(-1, va("ova_mapchange %i", level.ovaMapNoticeAt));
    }
	if ( level.voteExecuteTime && level.voteExecuteTime < level.realtime && !OVA_FinalReviewPending() ) {
        G_ExecutePendingVote();
	}
	if ( !level.voteTime ) {
		return;
	}
	if ( !level.numVotingClients ) {
		// The final eligible voter left. A ratio ballot cannot divide by zero.
		G_SendVoteResult(qfalse);
	} else if ( level.realtime - level.voteTime >= VOTE_TIME ) {
            if(g_dmflags.integer & DF_LIGHT_VOTING && level.voteLightAllowed) {
                //Let pass if there was at least twice as many for as against
                if ( level.voteYes > level.voteNo*2 ) {
                    trap_SendServerCommand( -1, "print \"Vote passed. At least 2 of 3 voted yes\n\"" );
		    G_VoteResult(qtrue);
		    G_SetVoteExecTime();
                } else {
                    //Let pass if there is more yes than no and at least 2 yes votes and at least 30% yes of all on the server
                    if ( level.voteYes > level.voteNo && level.voteYes >= 2 && (level.voteYes*10)>(level.numVotingClients*3) ) {
                        trap_SendServerCommand( -1, "print \"Vote passed. More yes than no.\n\"" );
			G_VoteResult(qtrue);
			G_SetVoteExecTime();
                    } else {
                        trap_SendServerCommand( -1, "print \"Vote failed.\n\"" );
		    	G_VoteResult(qfalse);
		    }
                }
	    } else if (level.votePassRatio > 0) {
                trap_SendServerCommand( -1, va("print \"Vote failed (requires %i percent of the votes to pass).\n\"", (int)(level.votePassRatio*100)));
		G_VoteResult(qfalse);
            } else {
                trap_SendServerCommand( -1, "print \"Vote failed.\n\"" );
		G_VoteResult(qfalse);
            }
	} else if (level.votePassRatio > 0) {
		if ((float)level.voteYes/level.numVotingClients > level.votePassRatio) {
			trap_SendServerCommand( -1, "print \"Vote passed.\n\"" );
		    	G_VoteResult(qtrue);
			G_SetVoteExecTime();
		} else if ((float)level.voteNo/level.numVotingClients >= 1.0-level.votePassRatio) {
			// same behavior as a timeout
			trap_SendServerCommand( -1, va("print \"Vote failed (requires %i percent of the votes to pass).\n\"", (int)(level.votePassRatio*100)));
		    	G_VoteResult(qfalse);

			// vote was actively rejected, prevent same client from calling it again immediately
			G_SaveRejectedVote();
		} else {
			// still waiting for a majority
			return;
		}
	} else {
		// ATVI Q3 1.32 Patch #9, WNF
		if ( level.voteYes > (level.numVotingClients)/2 ) {
			// execute the command, then remove the vote
			trap_SendServerCommand( -1, "print \"Vote passed.\n\"" );
		    	G_VoteResult(qtrue);
			G_SetVoteExecTime();
		} else if ( level.numVotingClients - level.voteNo <= level.numVotingClients / 2 ) {
			// same behavior as a timeout
			trap_SendServerCommand( -1, "print \"Vote failed.\n\"" );
		    	G_VoteResult(qfalse);

			// vote was actively rejected, prevent same client from calling it again immediately
			G_SaveRejectedVote();
		} else {
			// still waiting for a majority
			return;
		}
	}
	level.voteTime = 0;
	trap_SetConfigstring( CS_VOTE_TIME, "" );

}

static void G_ClearVote( void ) {
    level.voteTime = 0;
    level.voteExecuteTime = 0;
    level.ovaMapNoticeAt = 0;
    level.voteString[0] = 0;
    level.voteDisplayString[0] = 0;
    level.voteKickClient = -1;
    level.voteKickType = 0;
    level.voteMoveTeam = TEAM_FREE;
    trap_SetConfigstring( CS_VOTE_TIME, "" );
    trap_SetConfigstring( CS_VOTE_STRING, "" );	
    trap_SetConfigstring( CS_VOTE_YES, "" );
    trap_SetConfigstring( CS_VOTE_NO, "" );
}


qboolean G_CancelVote( void ) {
    int team;
    qboolean cancelled = qfalse;

    if (level.voteTime || level.voteExecuteTime) {
        if (level.voteTime) {
            G_SaveRejectedVote();
            G_VoteResult(qfalse);
        } else {
            G_SendVoteResult(qfalse);
        }
        G_ClearVote();
        cancelled = qtrue;
    }
    for (team = 0; team < 2; ++team) {
        if (!level.teamVoteTime[team]) continue;
        level.teamVoteTime[team] = 0;
        trap_SetConfigstring(CS_TEAMVOTE_TIME + team, "");
        cancelled = qtrue;
    }
    return cancelled;
}


/*
==================
CountVotes

 Iterates through all the clients and counts the votes
==================
*/
void CountVotes( void ) {
    int i;
    int yes=0,no=0;

    level.numVotingClients=0;

    for ( i = 0 ; i < level.maxclients ; i++ ) {
            if ( level.clients[ i ].pers.connected != CON_CONNECTED 
			    && (level.clients[ i ].pers.connected != CON_CONNECTING || level.clients[ i ].pers.clientFlags & CLF_FIRSTCONNECT))  
                continue; // client not connected and isn't being carried over from last level

            if (level.clients[i].sess.sessionTeam == TEAM_SPECTATOR)
		continue; //Don't count spectators

            if ( g_entities[i].r.svFlags & SVF_BOT )
                continue; //Is a bot

            if ( G_ClientMuteFlags(&level.clients[i]) & (CLMUTE_MUTED | CLMUTE_VOTEMUTED) )
                continue; // Client is muted and cannot vote

            //The client can vote
            level.numVotingClients++;

            if ( level.clients[ i ].pers.connected != CON_CONNECTED )
                continue; //Client was not fully connected, and can't vote (yet)

            //Did the client vote yes?
            if(level.clients[i].vote>0)
                yes++;

            //Did the client vote no?
            if(level.clients[i].vote<0)
                no++;
    }

    //See if anything has changed
    if(level.voteYes != yes) {
        level.voteYes = yes;
        trap_SetConfigstring( CS_VOTE_YES, va("%i", level.voteYes ) );
    }

    if(level.voteNo != no) {
        level.voteNo = no;
        trap_SetConfigstring( CS_VOTE_NO, va("%i", level.voteNo ) );
    }
}

void ClientLeaving(int clientNumber) {
    int team;
    // A reused slot must never inherit a nomination from the previous player.
    for (team = 0; team < 2; ++team) {
        if (level.teamVoteTime[team] && !Q_strncmp(level.teamVoteString[team], "leader ", 7) &&
            atoi(level.teamVoteString[team] + 7) == clientNumber) {
            level.teamVoteTime[team] = 0;
            trap_SetConfigstring(CS_TEAMVOTE_TIME + team, "");
        }
    }
    if(clientNumber == level.voteKickClient) {
            G_ClearVote();
    }
    // if this client called a vote
    if (clientNumber == level.voteClient) {
	    level.voteClient = -1;
    }
}

