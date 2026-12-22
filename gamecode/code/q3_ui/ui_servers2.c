/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
/*
=======================================================================

MULTIPLAYER MENU (SERVER BROWSER)

=======================================================================
*/


#include "ui_local.h"


#define MAX_GLOBALSERVERS		256
#define MAX_PINGREQUESTS		32
#define MAX_ADDRESSLENGTH		64
#define MAX_HOSTNAMELENGTH		255
#define MAX_MAPNAMELENGTH		20
#define MAX_LISTBOXITEMS		256
#define MAX_LOCALSERVERS		124
#define MAX_STATUSLENGTH		64
#define MAX_LEAGUELENGTH		28
#define MAX_LISTBOXWIDTH		70
#define OVA_BROWSER_ROW_HEIGHT 28
#define OVA_BROWSER_SOURCE_FIRST 100

#define ART_BACK0			"menu/art_blueish/back_0"
#define ART_BACK1			"menu/art_blueish/back_1"
#define ART_CREATE0			"menu/art_blueish/create_0"
#define ART_CREATE1			"menu/art_blueish/create_1"
#define ART_SPECIFY0			"menu/art_blueish/specify_0"
#define ART_SPECIFY1			"menu/art_blueish/specify_1"
#define ART_REFRESH0			"menu/art_blueish/refresh_0"
#define ART_REFRESH1			"menu/art_blueish/refresh_1"
#define ART_CONNECT0			"menu/art_blueish/fight_0"
#define ART_CONNECT1			"menu/art_blueish/fight_1"
#define ART_ARROWS0			"menu/art_blueish/arrows_vert_0"
#define ART_ARROWS_UP			"menu/art_blueish/arrows_vert_top"
#define ART_ARROWS_DOWN			"menu/art_blueish/arrows_vert_bot"
#define ART_UNKNOWNMAP			"menu/art_blueish/unknownmap"
#define ART_REMOVE0			"menu/art_blueish/delete_0"
#define ART_REMOVE1			"menu/art_blueish/delete_1"

#define ID_MASTER			10
#define ID_GAMETYPE			11
#define ID_SORTKEY			12
#define ID_SHOW_FULL                    13
#define ID_SHOW_EMPTY                   14

#define ID_LIST				15
#define ID_SCROLL_UP                    16
#define ID_SCROLL_DOWN                  17
#define ID_BACK				18
#define ID_REFRESH			19
#define ID_SPECIFY			20
#define ID_HISTORY 127
#define ID_CREATE			21
#define ID_CONNECT			22
#define ID_REMOVE			23

//Beta 23
#define ID_ONLY_HUMANS                  24
#define ID_HIDE_PRIVATE                 25

#define ID_FILTER	                26

#define GR_LOGO				30
#define GR_LETTERS			31

#define UIAS_LOCAL			0
#define UIAS_GLOBAL1 AS_GLOBAL
#define UIAS_GLOBAL2			2
#define UIAS_GLOBAL3			3
#define UIAS_GLOBAL4			4
#define UIAS_GLOBAL5			5
#define UIAS_FAVORITES AS_FAVORITES

#define SORT_HOST			0
#define SORT_MAP			1
#define SORT_CLIENTS                    2
#define SORT_GAME			3
#define SORT_PING			4
#define SORT_HUMANS                     5

#define GAMES_ALL			0
#define GAMES_FFA			1
#define GAMES_TEAMPLAY                  2
#define GAMES_TOURNEY                   3
#define GAMES_CTF			4
#define GAMES_1FCTF                     5
#define GAMES_OBELISK                   6
#define GAMES_HARVESTER                 7
#define GAMES_ELIMINATION		8
#define GAMES_CTF_ELIMINATION		9
#define GAMES_LMS			10
#define GAMES_DOUBLE_D			11
#define GAMES_DOM                       12
#define GAMES_TH                        13
#ifdef WITH_MULTITOURNAMENT
#define GAMES_MULTITOURNAMENT           14
#endif


static const char *master_items[] = {"Internet", "Favorites", "LAN", NULL};
static const int browser_sources[] = {AS_GLOBAL, AS_FAVORITES, AS_LOCAL};
static const int browser_sorts[] = {SORT_PING, SORT_CLIENTS, SORT_HOST};
#define ID_RESET_FILTERS 27

static const char *servertype_items[] = {
	"All",
	"Free For All",
	"Team Deathmatch",
	"Tournament",
	"Capture the Flag",
        "One Flag Capture",
        "Overload",
        "Harvester",
	"Elimination",
	"CTF Elimination",
	"Last Man Standing",
	"Double Domination",
        "Domination",
        "Treasure Hunter",
#ifdef WITH_MULTITOURNAMENT
        "Multitournament",
#endif
	NULL
};

static const char *sortkey_items[] = {"Ping", "Players", "Name", NULL};

static char* gamenames[] = {
	"DM ",	// deathmatch
	"1v1",	// tournament
	"SP ",	// single player
	"Team DM",	// team deathmatch
	"CTF",	// capture the flag
	"One Flag CTF",		// one flag ctf
	"OverLoad",				// Overload
	"Harvester",			// Harvester
	"Elimination",
	"CTF Elimination",
	"Last Man Standing",
	"Double Domination",
        "Domination",	// Dom replaces Rocket Arena 3
	"Treasure Hunter",
	"Multitournament",
	"???",			// unknown
	NULL
};

static char* netnames[] = {
	"???",
	"IP4",
        "IP6",
	NULL
};

static char quake3worldMessage[] = "Visit www.openarena.ws - News, Community, Events, Files";


typedef struct {
	char	adrstr[MAX_ADDRESSLENGTH];
	int		start;
	qboolean retryOnTimeout;
} pinglist_t;

typedef struct servernode_s {
	char	adrstr[MAX_ADDRESSLENGTH];
	char	hostname[MAX_HOSTNAMELENGTH+3];
	char	mapname[MAX_MAPNAMELENGTH];
	int		numclients;
        int             humanclients;
        qboolean        needPass;
	int		maxclients;
	int		pingtime;
	int		verifiedTime;
    int nextProfilePoll;
	int		gametype;
	char	gamename[16];
    char gameplayProfile[32];
    char assetProvider[3];
	int		nettype;
	int		minPing;
	int		maxPing;
	//qboolean bPB;

} servernode_t; 
static qboolean OVA_BrowserModeMatches(const servernode_t *server);

typedef struct {
	char			buff[MAX_LISTBOXWIDTH+64]; //	+60 gives room for color codes... Sago: I need four more
	servernode_t*	servernode;
} table_t;

typedef struct {
	menuframework_s		menu;

	menutext_s			banner;

	menulist_s			master;
    menutext_s sourceTabs[3];
	menulist_s			gametype;
	menulist_s			sortkey;
	menuradiobutton_s	showfull;
	menuradiobutton_s	showempty;
        
        menuradiobutton_s	onlyhumans;
        menuradiobutton_s	hideprivate;

        menufield_s	        filter;
    menutext_s reset;
    char selectedAddress[MAX_ADDRESSLENGTH];

	menulist_s			list;
	menubitmap_s		mappic;
	menubitmap_s		arrows;
	menubitmap_s		up;
	menubitmap_s		down;
	menutext_s			status;
	menutext_s			statusbar;

    menutext_s remove;
    menutext_s back;
    menutext_s refresh;
    menutext_s specify;
    menutext_s create,history;
    menutext_s go;

	pinglist_t			pinglist[MAX_PINGREQUESTS];
	table_t				table[MAX_LISTBOXITEMS];
	char*				items[MAX_LISTBOXITEMS];
	int					numqueriedservers;
	int					*numservers;
	servernode_t		*serverlist;	
	int					currentping;
	qboolean			refreshservers;
    qboolean searchTimedOut;
	int					nextpingtime;
	int					maxservers;
	int					refreshtime;
	char				favoriteaddresses[MAX_FAVORITESERVERS][MAX_ADDRESSLENGTH];
	int					numfavoriteaddresses;
} arenaservers_t;

static arenaservers_t	g_arenaservers;


static servernode_t		g_globalserverlist[MAX_GLOBALSERVERS];
static int				g_numglobalservers;
static servernode_t		g_localserverlist[MAX_LOCALSERVERS];
static int				g_numlocalservers;
static servernode_t		g_favoriteserverlist[MAX_FAVORITESERVERS];
static int				g_numfavoriteservers;
static int				g_servertype;
static int				g_gametype;
static int				g_sortkey;
static int				g_emptyservers;
static int				g_fullservers;

static int				g_onlyhumans;
static int                              g_hideprivate;
static void ArenaServers_StopRefresh(void);

/*
 *Removes illigal chars but keeps colors
 */
char *Q_CleanStrWithColor( char *string ) {
	char*	d;
	char*	s;
	int		c;

	s = string;
	d = string;
	while ((c = *s) != 0 ) {
		if ( Q_IsColorString( s ) ) {
			*d++ = c;
		}
		else if ( c >= 0x20 && c <= 0x7E ) {
			*d++ = c;
		}
		s++;
	}
	*d = '\0';

	return string;
}


/*
=================
ArenaServers_MaxPing
=================
*/
static int ArenaServers_MaxPing( void ) {
	int		maxPing;

	maxPing = (int)trap_Cvar_VariableValue( "cl_maxPing" );
	if( maxPing < 100 ) {
		maxPing = 100;
	}
	return maxPing;
}


/*
=================
ArenaServers_Compare
=================
*/
static int QDECL ArenaServers_Compare(const void *a,const void *b) {
    const servernode_t *x=a,*y=b;
    if(g_sortkey==SORT_CLIENTS && x->numclients!=y->numclients)return x->numclients>y->numclients?-1:1;
    if(g_sortkey==SORT_HOST)return Q_stricmp(x->hostname,y->hostname);
    if(x->pingtime!=y->pingtime)return x->pingtime<y->pingtime?-1:1;
    return Q_stricmp(x->hostname,y->hostname);
}


/*
=================
ArenaServers_Go
=================
*/
static int ovaBrowserClickTime=-1000;
static char ovaBrowserClickAddress[MAX_ADDRESSLENGTH];
static qboolean ovaBrowserJoining;
/* Validate a single host:port token, leaving resolution and the complete
 * connection lifecycle to the regular engine connect command. */
static qboolean OVA_BrowserAddressValid(const char *address) {
    const char *end,*scan,*port;int number=0;
    if(!address || !address[0])return qfalse;
    if(address[0]=='[') {
        end=strchr(address,']');
        if(!end || end==address+1 || end[1]!=':' || !strchr(address+1,':') || strchr(address+1,':')>end)return qfalse;
        for(scan=address+1;scan<end;scan++)
            if(!((*scan>='a' && *scan<='z') || (*scan>='A' && *scan<='Z') ||
                (*scan>='0' && *scan<='9') || *scan==':' || *scan=='.' || *scan=='%' || *scan=='-' || *scan=='_'))return qfalse;
    } else {
        end=strchr(address,':');if(!end || end==address)return qfalse;
        for(scan=address;scan<end;scan++)
            if(!((*scan>='a' && *scan<='z') || (*scan>='A' && *scan<='Z') ||
                (*scan>='0' && *scan<='9') || *scan=='.' || *scan=='-'))return qfalse;
    }
    port=end+(address[0]=='['?2:1);if(!*port)return qfalse;
    for(scan=port;*scan;scan++) {
        if(*scan<'0' || *scan>'9')return qfalse;
        number=number*10+(*scan-'0');if(number>65535)return qfalse;
    }
    return number>0;
}
static qboolean OVA_BrowserQLBlocked(const servernode_t *server) {
    char selected[8];
    if (Q_stricmp(server->assetProvider,"ql")) return qfalse;
    trap_Cvar_VariableStringBuffer("ova_assetMode",selected,sizeof(selected));
    return Q_stricmp(selected,"ql") || !trap_Cvar_VariableValue("ova_qlWorldReady");
}

static void ArenaServers_Go(void) {
    servernode_t server;char command[MAX_ADDRESSLENGTH+16];int selected=g_arenaservers.list.curvalue;
    if(selected<0 || selected>=g_arenaservers.list.numitems || !g_arenaservers.table[selected].servernode)return;
    if(ovaBrowserJoining)return;
    server=*g_arenaservers.table[selected].servernode;
    if(!OVA_BrowserAddressValid(server.adrstr) || !OVA_BrowserModeMatches(&server))return;
    if(OVA_BrowserQLBlocked(&server)) {
        static const char *lines[5];
        char selected[8];
        trap_Cvar_VariableStringBuffer("ova_assetMode",selected,sizeof(selected));
        lines[0]="QUAKE LIVE ASSETS REQUIRED";
        if(!Q_stricmp(selected,"ql")) {
            lines[1]="Required Quake Live assets are missing or incomplete.";
            lines[2]="Verify Quake Live in Steam.";
        } else {
            lines[1]=trap_Cvar_VariableValue("cl_qlInstallAvailable") ?
                "Quake Live is installed. OpenArena is currently active." :
                "Install Quake Live through Steam to join this server.";
            lines[2]="Restart OpenVampArena with Quake Live assets.";
        }
        lines[3]=NULL;
        UI_Message(lines);
        return;
    }
    Com_sprintf(command,sizeof(command),"connect %s\n",server.adrstr);
    trap_Print(va("OVA_BROWSER_JOIN selected=%i address=%s command=%s",selected,server.adrstr,command));
    trap_Print(va("OVA_BROWSER_SELECTION hostname=%s map=%s profile=%s source=%i\n",
        server.hostname,server.mapname,server.gameplayProfile,g_servertype));
    if(server.needPass){UI_SpecifyPasswordMenu(command,server.hostname);return;}
    ovaBrowserJoining=qtrue;
    trap_Cmd_ExecuteText(EXEC_APPEND,command);
}

/*
=================
ArenaServers_UpdatePicture
=================
*/
static void ArenaServers_UpdatePicture( void ) {
	static char		picname[64];
	servernode_t*	servernodeptr;

	if( !g_arenaservers.list.numitems ) {
		g_arenaservers.mappic.generic.name = NULL;
	}
	else {
		servernodeptr = g_arenaservers.table[g_arenaservers.list.curvalue].servernode;
		Com_sprintf( picname, sizeof(picname), "levelshots/%s", servernodeptr->mapname );
		g_arenaservers.mappic.generic.name = picname;
	
	}

	g_arenaservers.mappic.shader = UI_MapPreview(g_arenaservers.mappic.generic.name);
}

/*
=================
	Q_strcpyColor - This function will return the real length of the string if numChars
		len of character data is desired. It looks for color codes and adds 2 to the length
		for each combo found. This is used to make color strings show up correctly in column
		formatted environments. Otherwise, the columns will be off 2 * num of color codes.
=================
*/
int Q_strcpyColor( const char *src, char *dest, int numChars )
{
int count, len;
char *d;
const char *s;

	if( !src || !dest )
	{
		return 0;
	}

	count = len = 0;
	s = src;
	d = dest;

	while( *s && count < numChars )
	{
		if( Q_IsColorString( s ))
		{
			*d++ = *s++;
			*d++ = *s++;
			len += 2;
			continue;
		}
		*d = *s;
		s++;
		d++;
		count++;
		len++;
	}

	// Now fill up the end of the string with space characters if needed...
	while( count < numChars )
	{
		*d = ' ';
                //d[len] = ' ';
		d++;
		len++;
		count++;
	}
	return len;
}

static int ovaBrowseMode;
static char *ovaModeTitles[] = {"VAMP ELIMINATION", "CLASSIC ELIMINATION", "RACE"};
static qboolean OVA_BrowserModeMatches(const servernode_t *server) {
    if(ovaBrowseMode == 2)return server->gametype==GT_RACE &&
        (!Q_stricmp(server->gameplayProfile,"RACE") || !Q_stricmp(server->gamename,"openvamparena"));
    if(server->gametype != GT_ELIMINATION)return qfalse;
    return !Q_stricmp(server->gameplayProfile,
                     ovaBrowseMode == 1 ? "QL_VANILLA" : "OVA_COMPETITIVE");
}
void UI_ModeServersMenu(int mode) {
    if(mode < 0 || mode > 2) return;
    ovaBrowseMode = mode;
    UI_ArenaServersMenu();
}
static qboolean ArenaServers_Filtered(servernode_t *server) {
    char name[MAX_HOSTNAMELENGTH+3],filter[MAX_EDIT_LINE];
    if(!OVA_BrowserModeMatches(server)) return qfalse;
    Q_strncpyz(name,server->hostname,sizeof(name));Q_CleanStr(name);
    Q_strncpyz(filter,g_arenaservers.filter.field.buffer,sizeof(filter));Q_CleanStr(filter);
    return !filter[0] || Q_stristr(name,filter) || Q_stristr(server->mapname,filter);
}

/*
=================
ArenaServers_UpdateMenu
=================
*/
static void ArenaServers_UpdateMenu(void) {
    int i,j=0,selected=0,count=*g_arenaservers.numservers;
    servernode_t *server;char name[MAX_HOSTNAMELENGTH+3];
    if(count<0)count=0;if(count>g_arenaservers.maxservers)count=g_arenaservers.maxservers;
    for(i=0;i<count && j<MAX_LISTBOXITEMS;i++) {
        server=&g_arenaservers.serverlist[i];
        if(!g_emptyservers && !server->numclients)continue;
        if(!g_fullservers && server->maxclients>0 && server->numclients>=server->maxclients)continue;
        if(g_onlyhumans && server->humanclients<=0)continue;
        if(g_hideprivate && server->needPass)continue;
        if(!ArenaServers_Filtered(server))continue;
        Q_strncpyz(name,server->hostname,sizeof(name));Q_CleanStr(name);
        g_arenaservers.table[j].servernode=server;
        Com_sprintf(g_arenaservers.table[j].buff,sizeof(g_arenaservers.table[j].buff),
            "%-30.30s %-16.16s %2d/%-2d %4d%s",name,server->mapname,server->numclients,server->maxclients,server->pingtime,server->needPass?" LOCK":"");
        if(!Q_stricmp(server->adrstr,g_arenaservers.selectedAddress))selected=j;
        j++;
    }
    g_arenaservers.list.numitems=j;g_arenaservers.list.curvalue=selected;
    if(g_arenaservers.list.top>selected)g_arenaservers.list.top=selected;
    if(selected>=g_arenaservers.list.top+g_arenaservers.list.height)g_arenaservers.list.top=selected-g_arenaservers.list.height+1;
    if(j) {
        Q_strncpyz(g_arenaservers.selectedAddress,g_arenaservers.table[selected].servernode->adrstr,sizeof(g_arenaservers.selectedAddress));
        g_arenaservers.list.generic.flags&=~QMF_GRAYED;g_arenaservers.go.generic.flags&=~QMF_GRAYED;
    } else {
        g_arenaservers.selectedAddress[0]=0;g_arenaservers.list.top=0;
        g_arenaservers.list.generic.flags|=QMF_GRAYED;g_arenaservers.go.generic.flags|=QMF_GRAYED;
    }
    if(j)g_arenaservers.remove.generic.flags&=~QMF_GRAYED;else g_arenaservers.remove.generic.flags|=QMF_GRAYED;

    g_arenaservers.status.style=UI_CENTER|UI_SMALLFONT|(g_arenaservers.refreshservers?UI_PULSE:0);
    if(g_arenaservers.refreshservers && j)
        Com_sprintf(g_arenaservers.status.string,MAX_STATUSLENGTH,"%d matching server%s. Searching...",j,j==1?"":"s");
    else if(g_arenaservers.refreshservers)Com_sprintf(g_arenaservers.status.string,MAX_STATUSLENGTH,"Searching %s...",master_items[g_arenaservers.master.curvalue]);
    else if(g_arenaservers.searchTimedOut && !count)Q_strncpyz(g_arenaservers.status.string,"Search timed out. REFRESH to retry.",MAX_STATUSLENGTH);
    else if(g_arenaservers.numqueriedservers<0)Q_strncpyz(g_arenaservers.status.string,"No directory response. REFRESH to retry.",MAX_STATUSLENGTH);
    else if(!count)Q_strncpyz(g_arenaservers.status.string,"No servers found. REFRESH to retry.",MAX_STATUSLENGTH);
    else Com_sprintf(g_arenaservers.status.string,MAX_STATUSLENGTH,"%d matching server%s.",j,j==1?"":"s");
    g_arenaservers.statusbar.string=count && !j?"No matches. RESET filters or change search.":"";
}


/*
=================
ArenaServers_Remove
=================
*/
static void ArenaServers_Remove( void )
{
	int				i;
	servernode_t*	servernodeptr;
	table_t*		tableptr;

	if (!g_arenaservers.list.numitems)
		return;

	// remove selected item from display list
	// items are in scattered order due to sort and cull
	// perform delete on list box contents, resync all lists

	tableptr      = &g_arenaservers.table[g_arenaservers.list.curvalue];
	servernodeptr = tableptr->servernode;

        // find address in master list
	for (i=0; i<g_arenaservers.numfavoriteaddresses; i++)
	{
		if (!Q_stricmp(g_arenaservers.favoriteaddresses[i],servernodeptr->adrstr))
		{
			// delete address from master list
 			if (i < g_arenaservers.numfavoriteaddresses-1)
 			{
 				// shift items up
				memmove( &g_arenaservers.favoriteaddresses[i], &g_arenaservers.favoriteaddresses[i+1], (g_arenaservers.numfavoriteaddresses - i - 1)* MAX_ADDRESSLENGTH );
			}
 			g_arenaservers.numfavoriteaddresses--;
 			memset( &g_arenaservers.favoriteaddresses[g_arenaservers.numfavoriteaddresses], 0, MAX_ADDRESSLENGTH );
 			break;
                }
	}	

	// find address in server list
	for (i=0; i<g_numfavoriteservers; i++)
	{
		if (&g_favoriteserverlist[i] == servernodeptr)
		{
			// delete address from server list
 			if (i < g_numfavoriteservers-1)
 			{
 				// shift items up
				memmove( &g_favoriteserverlist[i], &g_favoriteserverlist[i+1], (g_numfavoriteservers - i - 1)*sizeof(servernode_t));
 			}
 			g_numfavoriteservers--;
 			memset( &g_favoriteserverlist[ g_numfavoriteservers ], 0, sizeof(servernode_t));
 			break;
                }
	}	

	g_arenaservers.numqueriedservers = g_arenaservers.numfavoriteaddresses;
	g_arenaservers.currentping       = g_arenaservers.numfavoriteaddresses;
}


/*
=================
ArenaServers_Insert
=================
*/
static void ArenaServers_Insert( char* adrstr, char* info, int pingtime )
{
	servernode_t*	servernodeptr;
	char*			s;
	int				i;


	if ((pingtime >= ArenaServers_MaxPing()) && (g_servertype != UIAS_FAVORITES))
	{
		// slow global or local servers do not get entered
		return;
	}

	// Unrelated games must not exhaust the result table.
	if (g_servertype==AS_GLOBAL && Q_stricmp(Info_ValueForKey(info,"game"),"openvamparena"))
		return;

	i = *g_arenaservers.numservers;
	if (g_servertype==AS_GLOBAL) {
		for (i=0; i<*g_arenaservers.numservers; i++)
			if (!Q_stricmp(g_arenaservers.serverlist[i].adrstr, adrstr)) break;
	}
	if (i<*g_arenaservers.numservers) {
		servernodeptr = &g_arenaservers.serverlist[i];
	} else if (*g_arenaservers.numservers >= g_arenaservers.maxservers) {
		// list full;
		servernodeptr = g_arenaservers.serverlist+(*g_arenaservers.numservers)-1;
	} else {
		// next slot
		servernodeptr = g_arenaservers.serverlist+(*g_arenaservers.numservers);
		(*g_arenaservers.numservers)++;
	}

	servernodeptr->verifiedTime = uis.realtime;
    servernodeptr->nextProfilePoll = uis.realtime;
	Q_strncpyz( servernodeptr->adrstr, adrstr, MAX_ADDRESSLENGTH );

	Q_strncpyz( servernodeptr->hostname, Info_ValueForKey( info, "hostname"), MAX_HOSTNAMELENGTH );
	Q_CleanStrWithColor( servernodeptr->hostname );
	//Q_strupr( servernodeptr->hostname );

	Q_strncpyz( servernodeptr->mapname, Info_ValueForKey( info, "mapname"), MAX_MAPNAMELENGTH );
	Q_CleanStr( servernodeptr->mapname );
	Q_strupr( servernodeptr->mapname );

    Q_strncpyz(servernodeptr->gameplayProfile, Info_ValueForKey(info,"g_gameplayProfile"), sizeof(servernodeptr->gameplayProfile));
    /* Modern OVA nodes advertise their mode in getinfo. Classify them
     * immediately, even if the independent getstatus request is delayed. */
    if (!servernodeptr->gameplayProfile[0] && !Q_stricmp(Info_ValueForKey(info,"game"),"openvamparena")) {
        s=Info_ValueForKey(info,"ova_mode");
        if (!Q_stricmp(s,"vamp"))
            Q_strncpyz(servernodeptr->gameplayProfile,"OVA_COMPETITIVE",sizeof(servernodeptr->gameplayProfile));
        else if (!Q_stricmp(s,"classic"))
            Q_strncpyz(servernodeptr->gameplayProfile,"QL_VANILLA",sizeof(servernodeptr->gameplayProfile));
    }
    s=Info_ValueForKey(info,"ova_assets");
    if(Q_stricmp(s,"oa") && Q_stricmp(s,"ql")) s=Info_ValueForKey(info,"sv_ovaAssetPolicy");
    Q_strncpyz(servernodeptr->assetProvider, !Q_stricmp(s,"oa") ? "oa" : !Q_stricmp(s,"ql") ? "ql" : "",
        sizeof(servernodeptr->assetProvider));
	servernodeptr->numclients = atoi( Info_ValueForKey( info, "clients") );
        servernodeptr->humanclients = atoi( Info_ValueForKey( info, "g_humanplayers") );
        servernodeptr->needPass = atoi( Info_ValueForKey( info, "g_needpass") );
	servernodeptr->maxclients = atoi( Info_ValueForKey( info, "sv_maxclients") );
	servernodeptr->pingtime   = pingtime;
	servernodeptr->minPing    = atoi( Info_ValueForKey( info, "minPing") );
	servernodeptr->maxPing    = atoi( Info_ValueForKey( info, "maxPing") );

	
	s = Info_ValueForKey( info, "nettype" );
	for (i=0; ;i++)
	{
		if (!netnames[i])
		{
			servernodeptr->nettype = 0;
			break;
		}
		else if (!Q_stricmp( netnames[i], s ))
		{
			servernodeptr->nettype = i;
			break;
		}
	}
	
	servernodeptr->nettype = (int)Com_Clamp(0,2,atoi(Info_ValueForKey(info, "nettype")));

	s = Info_ValueForKey( info, "game");
	i = atoi( Info_ValueForKey( info, "gametype") );
	if( i < 0 ) {
		i = 0;
	}
#ifdef WITH_MULTITOURNAMENT
	else if( i > 13 ) {
		i = 14;
	}
#else
	else if( i > 12 ) {
		i = 13;
	}
#endif
	if( *s ) {
		servernodeptr->gametype = i;//-1;
		Q_strncpyz( servernodeptr->gamename, s, sizeof(servernodeptr->gamename) );
	}
	else {
		servernodeptr->gametype = i;
		Q_strncpyz( servernodeptr->gamename, gamenames[i], sizeof(servernodeptr->gamename) );
	}
}


/*
=================
ArenaServers_InsertFavorites

Insert nonresponsive address book entries into display lists.
=================
*/
void ArenaServers_InsertFavorites( void )
{
	int		i;
	int		j;
	char	info[MAX_INFO_STRING];

	// resync existing results with new or deleted cvars
	info[0] = '\0';
	Info_SetValueForKey( info, "hostname", "No Response" );
	for (i=0; i<g_arenaservers.numfavoriteaddresses; i++)
	{
		// find favorite address in refresh list
		for (j=0; j<g_numfavoriteservers; j++)
			if (!Q_stricmp(g_arenaservers.favoriteaddresses[i],g_favoriteserverlist[j].adrstr))
				break;

		if ( j >= g_numfavoriteservers)
		{
			// not in list, add it
			ArenaServers_Insert( g_arenaservers.favoriteaddresses[i], info, ArenaServers_MaxPing() );
		}
	}
}


/*
=================
ArenaServers_LoadFavorites

Load cvar address book entries into local lists.
=================
*/
void ArenaServers_LoadFavorites( void )
{
	int				i;
	int				j;
	int				numtempitems;
	char			adrstr[MAX_ADDRESSLENGTH];
	servernode_t	templist[MAX_FAVORITESERVERS];
	qboolean		found;

	found        = qfalse;

	// copy the old
	memcpy( templist, g_favoriteserverlist, sizeof(servernode_t)*MAX_FAVORITESERVERS );
	numtempitems = g_numfavoriteservers;

	// clear the current for sync
	memset( g_favoriteserverlist, 0, sizeof(servernode_t)*MAX_FAVORITESERVERS );
	g_numfavoriteservers = 0;

	// resync existing results with new or deleted cvars
	for (i=0; i<MAX_FAVORITESERVERS; i++)
	{
		trap_Cvar_VariableStringBuffer( va("server%d",i+1), adrstr, MAX_ADDRESSLENGTH );
		if (!adrstr[0])
			continue;

		// quick sanity check to avoid slow domain name resolving
		// first character must be numeric
		if (adrstr[0] < '0' || adrstr[0] > '9')
			continue;

		// favorite server addresses must be maintained outside refresh list
		// this mimics local and global netadr's stored in client
		// these can be fetched to fill ping list
		strcpy( g_arenaservers.favoriteaddresses[g_numfavoriteservers], adrstr );

		// find this server in the old list
		for (j=0; j<numtempitems; j++)
			if (!Q_stricmp( templist[j].adrstr, adrstr ))
				break;

		if (j < numtempitems)
		{
			// found server - add exisiting results
			memcpy( &g_favoriteserverlist[g_numfavoriteservers], &templist[j], sizeof(servernode_t) );
			found = qtrue;
		}
		else
		{
			// add new server
			Q_strncpyz( g_favoriteserverlist[g_numfavoriteservers].adrstr, adrstr, MAX_ADDRESSLENGTH );
			g_favoriteserverlist[g_numfavoriteservers].pingtime = ArenaServers_MaxPing();
		}

		g_numfavoriteservers++;
	}

	g_arenaservers.numfavoriteaddresses = g_numfavoriteservers;

	if (!found)
	{
		// no results were found, reset server list
		// list will be automatically refreshed when selected
		g_numfavoriteservers = 0;
	}
}


/*
=================
ArenaServers_StopRefresh
=================
*/
static void ArenaServers_StopRefresh( void )
{
	if (!g_arenaservers.refreshservers)
		// not currently refreshing
		return;

	g_arenaservers.refreshservers = qfalse;

	if (g_servertype == UIAS_FAVORITES)
	{
		// nonresponsive favorites must be shown
		ArenaServers_InsertFavorites();
	}

	// final tally
	if (g_arenaservers.numqueriedservers >= 0)
	{
		g_arenaservers.currentping       = *g_arenaservers.numservers;
		g_arenaservers.numqueriedservers = *g_arenaservers.numservers; 
	}
	
	// sort
	qsort( g_arenaservers.serverlist, *g_arenaservers.numservers, sizeof( servernode_t ), ArenaServers_Compare);

	ArenaServers_UpdateMenu();
}


/*
=================
ArenaServers_DoRefresh
=================
*/
static void ArenaServers_QueuePings(void) {
    int i,j;char adrstr[MAX_ADDRESSLENGTH];
	// send ping requests in reasonable bursts
	// iterate ping through all found servers
	for (i=0; i<MAX_PINGREQUESTS && g_arenaservers.currentping < g_arenaservers.numqueriedservers; i++)
	{
		if (trap_LAN_GetPingQueueCount() >= MAX_PINGREQUESTS)
		{
			// ping queue is full
			break;
		}

		// find empty slot
		for (j=0; j<MAX_PINGREQUESTS; j++)
			if (!g_arenaservers.pinglist[j].adrstr[0])
				break;

		if (j >= MAX_PINGREQUESTS)
			// no empty slots available yet - wait for timeout
			break;

		// get an address to ping

		if (g_servertype == UIAS_FAVORITES) {
		  strcpy( adrstr, g_arenaservers.favoriteaddresses[g_arenaservers.currentping] );
		} else {
		  int index=g_arenaservers.currentping;
          trap_LAN_GetServerAddressString(g_servertype,index,adrstr,sizeof(adrstr));
		}

		g_arenaservers.pinglist[j].retryOnTimeout = qfalse;
		strcpy( g_arenaservers.pinglist[j].adrstr, adrstr );
		g_arenaservers.pinglist[j].start = uis.realtime;

		trap_Cmd_ExecuteText( EXEC_NOW, va( "ping %s\n", adrstr )  );

		// advance to next server
		g_arenaservers.currentping++;
	}
}

static void ArenaServers_DoRefresh( void )
{
	int		i;
	int		j;
	int		time;
	int		maxPing;
	char	adrstr[MAX_ADDRESSLENGTH];
	char	info[MAX_INFO_STRING];

	if (uis.realtime < g_arenaservers.refreshtime)
	{
	  if (g_servertype != UIAS_FAVORITES) {
			if (g_servertype == UIAS_LOCAL) {
				if (!trap_LAN_GetServerCount(g_servertype)) {
					return;
				}
			}
			if (g_servertype != AS_GLOBAL && trap_LAN_GetServerCount(g_servertype) < 0) {
			  // still waiting for response
			  return;
			}
	  }
	}

	if (uis.realtime < g_arenaservers.nextpingtime)
	{
		// wait for time trigger
		return;
	}

	// trigger at 10Hz intervals
	g_arenaservers.nextpingtime = uis.realtime + 10;

	// process ping results
	maxPing = ArenaServers_MaxPing();
	for (i=0; i<MAX_PINGREQUESTS; i++)
	{
		trap_LAN_GetPing( i, adrstr, MAX_ADDRESSLENGTH, &time );
		if (!adrstr[0])
		{
			// ignore empty or pending pings
			continue;
		}

		// find ping result in our local list
		for (j=0; j<MAX_PINGREQUESTS; j++)
			if (!Q_stricmp( adrstr, g_arenaservers.pinglist[j].adrstr ))
				break;

		if (j < MAX_PINGREQUESTS)
		{
			// found it
			if (!time)
			{
				time = uis.realtime - g_arenaservers.pinglist[j].start;
				if (time < maxPing)
				{
					// still waiting
					continue;
				}
			}

			if (time > maxPing)
			{
				// stale it out
				info[0] = '\0';
				time    = maxPing;
			}
			else
			{
				trap_LAN_GetPingInfo( i, info, MAX_INFO_STRING );
			}

			if (time >= maxPing && g_arenaservers.pinglist[j].retryOnTimeout)
			{
				g_arenaservers.pinglist[j].retryOnTimeout = qfalse;
				g_arenaservers.pinglist[j].start = uis.realtime;
				trap_LAN_ClearPing(i);
				trap_Cmd_ExecuteText(EXEC_NOW, va("ping %s\n", adrstr));
				continue;
			}

			// insert ping results
			ArenaServers_Insert( adrstr, info, time );

			// clear this query from internal list
			g_arenaservers.pinglist[j].adrstr[0] = '\0';
   		}

		// clear this query from external list
		trap_LAN_ClearPing( i );
	}

	// get results of servers query
	// counts can increase as servers respond
	if (g_servertype == UIAS_FAVORITES) {
	  g_arenaservers.numqueriedservers = g_arenaservers.numfavoriteaddresses;
	} else {
	  int discovered = trap_LAN_GetServerCount(g_servertype);
      g_arenaservers.numqueriedservers = (discovered>0 ? discovered : 0);
	}

//	if (g_arenaservers.numqueriedservers > g_arenaservers.maxservers)
//		g_arenaservers.numqueriedservers = g_arenaservers.maxservers;

	ArenaServers_QueuePings();

	g_arenaservers.searchTimedOut = uis.realtime >= g_arenaservers.refreshtime &&
        (trap_LAN_GetPingQueueCount() || g_arenaservers.currentping<g_arenaservers.numqueriedservers);
    if (g_arenaservers.searchTimedOut || (!trap_LAN_GetPingQueueCount() &&
	    (g_servertype != AS_GLOBAL || uis.realtime >= g_arenaservers.refreshtime)))
	{
		if (g_servertype == AS_GLOBAL) {
			int keep=0;
			for (j=0; j<*g_arenaservers.numservers; j++) {
				servernode_t *row=&g_arenaservers.serverlist[j];
				if (row->verifiedTime >= g_arenaservers.refreshtime-5000)
					g_arenaservers.serverlist[keep++]=*row;
			}
			*g_arenaservers.numservers=keep;
		}
		// all pings completed
		ArenaServers_StopRefresh();
		return;
	}

	// update the user interface with ping status
	ArenaServers_UpdateMenu();
}


/*
=================
ArenaServers_StartRefresh
=================
*/
static void ArenaServers_StartRefresh(void) {
    int i;char protocol[32];
    *g_arenaservers.numservers=0;
    for(i=0;i<MAX_PINGREQUESTS;i++){g_arenaservers.pinglist[i].adrstr[0]=0;trap_LAN_ClearPing(i);}
    g_arenaservers.searchTimedOut=qfalse;g_arenaservers.refreshservers=qtrue;g_arenaservers.currentping=0;g_arenaservers.nextpingtime=0;
    g_arenaservers.numqueriedservers=0;
    g_arenaservers.refreshtime=uis.realtime+5000;
    ArenaServers_UpdateMenu();
    if(g_servertype==AS_LOCAL)trap_Cmd_ExecuteText(EXEC_APPEND,"localservers\n");
    else if(g_servertype==AS_GLOBAL){
        trap_Cvar_VariableStringBuffer("debug_protocol",protocol,sizeof(protocol));
        if(!protocol[0])Com_sprintf(protocol,sizeof(protocol),"%d",(int)trap_Cvar_VariableValue("protocol"));
        /* Ask for the wire gametype first. Scanning every protocol-68 game
         * exhausts the ping window before our servers are reached. */
        trap_Cmd_ExecuteText(EXEC_APPEND,va("globalservers 0 %s empty full gametype=%d\n",
            protocol,ovaBrowseMode==2 ? GT_RACE : GT_ELIMINATION));
    }
}


/*
=================
ArenaServers_SaveChanges
=================
*/
void ArenaServers_SaveChanges( void )
{
	int	i;

	for (i=0; i<g_arenaservers.numfavoriteaddresses; i++)
		trap_Cvar_Set( va("server%d",i+1), g_arenaservers.favoriteaddresses[i] );

	for (; i<MAX_FAVORITESERVERS; i++)
		trap_Cvar_Set( va("server%d",i+1), "" );
}


/*
=================
ArenaServers_Sort
=================
*/
void ArenaServers_Sort( int type ) {
	if( g_sortkey == type ) {
		return;
	}

	g_sortkey = type;
	qsort( g_arenaservers.serverlist, *g_arenaservers.numservers, sizeof( servernode_t ), ArenaServers_Compare);
}


/*
=================
ArenaServers_SetType
=================
*/
int ArenaServers_SetType(int type) {
    ArenaServers_StopRefresh();
    g_servertype=type;
    g_arenaservers.remove.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    if(type==AS_LOCAL){g_arenaservers.serverlist=g_localserverlist;g_arenaservers.numservers=&g_numlocalservers;g_arenaservers.maxservers=MAX_LOCALSERVERS;}
    else if(type==AS_FAVORITES){g_arenaservers.serverlist=g_favoriteserverlist;g_arenaservers.numservers=&g_numfavoriteservers;g_arenaservers.maxservers=MAX_FAVORITESERVERS;g_arenaservers.remove.generic.flags&=~(QMF_HIDDEN|QMF_INACTIVE);}
    else {g_servertype=AS_GLOBAL;g_arenaservers.serverlist=g_globalserverlist;g_arenaservers.numservers=&g_numglobalservers;g_arenaservers.maxservers=MAX_GLOBALSERVERS;}
    ovaBrowserJoining=qfalse;ovaBrowserClickTime=-1000;ovaBrowserClickAddress[0]=0;
    g_arenaservers.selectedAddress[0]=0;
    ArenaServers_StartRefresh();return g_servertype;
}

/*
=================
ArenaServers_Event
=================
*/
static void OVA_ShowGeneratedHistory(void);
static void ArenaServers_Event(void *ptr,int event) {
    int id=((menucommon_s *)ptr)->id;
    if(id==ID_LIST && event==QM_GOTFOCUS){
        if(g_arenaservers.list.curvalue>=0 && g_arenaservers.list.curvalue<g_arenaservers.list.numitems)
            Q_strncpyz(g_arenaservers.selectedAddress,g_arenaservers.table[g_arenaservers.list.curvalue].servernode->adrstr,sizeof(g_arenaservers.selectedAddress));
        return;
    }
    if(event!=QM_ACTIVATED)return;
    if(id>=OVA_BROWSER_SOURCE_FIRST && id<OVA_BROWSER_SOURCE_FIRST+3) {
        static const int sourceIndex[3]={0,2,1};
        int selected=sourceIndex[id-OVA_BROWSER_SOURCE_FIRST];
        if(selected!=g_arenaservers.master.curvalue) {
            g_arenaservers.master.curvalue=selected;
            ArenaServers_Event(&g_arenaservers.master,QM_ACTIVATED);
        }
        return;
    }
    switch(id){
    case ID_MASTER: ArenaServers_SetType(browser_sources[g_arenaservers.master.curvalue]);trap_Cvar_SetValue("ui_browserMaster",g_servertype);break;
    case ID_SORTKEY: ArenaServers_Sort(browser_sorts[g_arenaservers.sortkey.curvalue]);trap_Cvar_SetValue("ui_browserSortKey",g_sortkey);break;
    case ID_SHOW_FULL:g_fullservers=g_arenaservers.showfull.curvalue;trap_Cvar_SetValue("ui_browserShowFull",g_fullservers);break;
    case ID_SHOW_EMPTY:g_emptyservers=g_arenaservers.showempty.curvalue;trap_Cvar_SetValue("ui_browserShowEmpty",g_emptyservers);break;
    case ID_ONLY_HUMANS:g_onlyhumans=g_arenaservers.onlyhumans.curvalue;trap_Cvar_SetValue("ui_browserOnlyHumans",g_onlyhumans);break;
    case ID_HIDE_PRIVATE:g_hideprivate=g_arenaservers.hideprivate.curvalue;trap_Cvar_SetValue("ui_browserHidePrivate",g_hideprivate);break;
    case ID_RESET_FILTERS:
        g_fullservers=g_emptyservers=1;g_onlyhumans=g_hideprivate=0;
        g_arenaservers.showfull.curvalue=g_arenaservers.showempty.curvalue=1;
        g_arenaservers.onlyhumans.curvalue=g_arenaservers.hideprivate.curvalue=0;
        g_arenaservers.filter.field.buffer[0]=0;g_arenaservers.filter.field.cursor=0;g_arenaservers.filter.field.scroll=0;
        trap_Cvar_SetValue("ui_browserShowFull",1);trap_Cvar_SetValue("ui_browserShowEmpty",1);
        trap_Cvar_SetValue("ui_browserOnlyHumans",0);trap_Cvar_SetValue("ui_browserHidePrivate",0);break;
    case ID_FILTER:break;
    case ID_BACK:ArenaServers_StopRefresh();ArenaServers_SaveChanges();UI_PopMenu();return;
    case ID_REFRESH:ArenaServers_StartRefresh();break;
    case ID_SPECIFY:UI_SpecifyServerMenu();return;
    case ID_HISTORY: if (ovaBrowseMode == 2) OVA_ShowGeneratedHistory(); return;
    case ID_CREATE:
                trap_Cvar_Set("ui_ovaHostProfile",ovaBrowseMode==2?"RACE":ovaBrowseMode==1?"QL_VANILLA":"OVA_COMPETITIVE");
        if(ovaBrowseMode == 2){trap_Cvar_Set("g_gameplayProfile","RACE");UI_StartServerMenu(qtrue);return;}
        trap_Cvar_Set("g_gameplayProfile",ovaBrowseMode == 1 ? "QL_VANILLA" : "OVA_COMPETITIVE");
        UI_StartServerMenu(qtrue);return;
    case ID_LIST:case ID_CONNECT:ArenaServers_Go();return;
    case ID_REMOVE:ArenaServers_Remove();break;
    }
    ArenaServers_UpdateMenu();
}


/*
=================
ArenaServers_MenuDraw
=================
*/
/* All server data is drawn from the same selected table node used by Go. */
/* Conservative original-font advances also bound the same-atlas fallback.
 * Keep every UTF8 codepoint intact; selected details retain the complete name. */
#define OVA_BROWSER_TEXT_LINES 16
#define OVA_BROWSER_TEXT_BYTES (MAX_HOSTNAMELENGTH+40)
static int OVA_BrowserWrap(const char *text,float width,char lines[OVA_BROWSER_TEXT_LINES][OVA_BROWSER_TEXT_BYTES]) {
    int line=0,length=0,lastBreak=0;float used=0;
    memset(lines,0,OVA_BROWSER_TEXT_LINES*OVA_BROWSER_TEXT_BYTES);
    if(!text || !*text)return 0;
    while(*text && line<OVA_BROWSER_TEXT_LINES) {
        char glyph[8];int bytes=1,i;float advance;
        while(text[bytes] && ((unsigned char)text[bytes]&192)==128 && bytes<4)bytes++;
        for(i=0;i<bytes;i++)glyph[i]=text[i];glyph[bytes]=0;
        advance=UI_OVATextWidth(glyph,UI_SMALLFONT);
        if(length && (used+advance>width || length+bytes>=OVA_BROWSER_TEXT_BYTES)) {
            if(lastBreak){text-=length-lastBreak;lines[line][lastBreak]=0;}
            line++;length=0;used=0;lastBreak=0;if(line==OVA_BROWSER_TEXT_LINES)break;
            continue;
        }
        memcpy(lines[line]+length,glyph,bytes);length+=bytes;lines[line][length]=0;
        if(bytes==1 && (glyph[0]==' ' || glyph[0]=='_' || glyph[0]=='-'))lastBreak=length;
        used+=advance;text+=bytes;
    }
    return line<OVA_BROWSER_TEXT_LINES?line+1:line;
}
static void OVA_BrowserText(float x,float y,const char *text,float height,float width,const float *color) {
    char fitted[OVA_BROWSER_TEXT_BYTES];int length,end;
    if(!text || !*text || width<=0)return;
    Q_strncpyz(fitted,text,sizeof(fitted));
    if(UI_OVASizedLabelWidth(fitted,height)>width) {
        length=strlen(fitted);
        do {
            end=length-1;while(end>0 && ((unsigned char)fitted[end]&192)==128)end--;
            length=end;fitted[length]=0;
            Q_strcat(fitted,sizeof(fitted),"...");
        } while(length>0 && UI_OVASizedLabelWidth(fitted,height)>width);
    }
    /* All rows retain the same readable ink height; full selected names are
     * wrapped below the table. Never squeeze long names into tiny letters. */
    UI_OVADrawSizedLabel((int)x,(int)y,fitted,width,height,(float*)color);
}
static void OVA_BrowserSourceDraw(void *ptr) {
    menutext_s *tab=ptr;static const int sourceIndex[3]={0,2,1};
    int index=tab->generic.id-OVA_BROWSER_SOURCE_FIRST;
    qboolean active=g_arenaservers.master.curvalue==sourceIndex[index];
    qboolean focus=Menu_ItemAtCursor(&g_arenaservers.menu)==tab;
    vec4_t normal={.094f,.094f,.106f,1},chosen={.416f,.051f,.133f,1},hover={.54f,.094f,.192f,1};
    UI_FillRect(tab->generic.left,tab->generic.top,tab->generic.right-tab->generic.left,
        tab->generic.bottom-tab->generic.top,active?chosen:focus?hover:normal);
    if(active)UI_FillRect(tab->generic.left,tab->generic.bottom-1,tab->generic.right-tab->generic.left,1,color_white);
    OVA_BrowserText(tab->generic.left+10,tab->generic.y,tab->string,11,tab->generic.right-tab->generic.left-20,color_white);
}
static void OVA_BrowserCell(float x,float y,const char *text,float width,const float *color) {
    OVA_BrowserText(x,y,text,11,width,color);
}
static qboolean ovaBrowserScrollDragging;
static void OVA_BrowserScrollDraw(menulist_s *list) {
    const int x=591;int viewport=list->height*OVA_BROWSER_ROW_HEIGHT,thumb,y,maximum,top;
    vec4_t track={.12f,.12f,.14f,1},ink={.52f,.12f,.2f,1};
    maximum=list->numitems-list->height;if(maximum<=0)return;thumb=viewport*list->height/list->numitems;if(thumb<24)thumb=24;
    if(ovaBrowserScrollDragging){
        if(trap_Key_IsDown(K_MOUSE1)){int travel=viewport-thumb;if(travel<1)travel=1;top=(uis.cursory-list->generic.y-thumb/2)*maximum/travel;if(top<0)top=0;if(top>maximum)top=maximum;list->top=top;list->oldvalue=list->curvalue;list->curvalue=top;if(list->generic.callback)list->generic.callback(list,QM_GOTFOCUS);}
        else ovaBrowserScrollDragging=qfalse;
    }
    y=list->generic.y+(viewport-thumb)*list->top/maximum;UI_FillRect(x,list->generic.y,10,viewport,track);UI_FillRect(x+1,y,8,thumb,ink);
}
static void OVA_BrowserListDraw(void *ptr) {
    menulist_s *list=ptr;int visible,index,details=0;char count[40],name[MAX_HOSTNAMELENGTH+3];
    char lines[OVA_BROWSER_TEXT_LINES][OVA_BROWSER_TEXT_BYTES];servernode_t *chosen=0;
    vec4_t header={.149f,.149f,.161f,1},rows[2]={{.078f,.078f,.086f,1},{.094f,.094f,.106f,1}},selected={.298f,.0275f,.0824f,1};
    if(list->numitems>0 && list->curvalue>=0 && list->curvalue<list->numitems) {
        char detail[OVA_BROWSER_TEXT_BYTES];chosen=g_arenaservers.table[list->curvalue].servernode;
        if(chosen) {
            Q_strncpyz(name,chosen->hostname,sizeof(name));Q_CleanStr(name);
            Com_sprintf(detail,sizeof(detail),"Selected: %s%s%s",name,chosen->needPass?" [PASSWORD]":"",
                OVA_BrowserQLBlocked(chosen)?" [QL REQUIRED]":"");
            details=OVA_BrowserWrap(detail,OVA_UI_RIGHT-OVA_UI_LEFT,lines);
        }
    }
    /* Very long selected names reserve their full detail lines; no hidden
     * hostname suffix, overlapping columns or unbounded fixed-cell fallback. */
    list->height=(int)Com_Clamp(2,5,(401-238-details*12-30)/OVA_BROWSER_ROW_HEIGHT);
    if(list->top>list->curvalue)list->top=list->curvalue;
    if(list->curvalue>=list->top+list->height)list->top=list->curvalue-list->height+1;
    list->generic.bottom=list->generic.y+list->height*OVA_BROWSER_ROW_HEIGHT;
    OVA_BrowserScrollDraw(list);
    UI_FillRect(OVA_UI_LEFT,214,OVA_UI_RIGHT-OVA_UI_LEFT,20,header);
    OVA_BrowserText(63,219,"SERVER",11,187,text_color_normal);
    OVA_BrowserText(261,219,"MAP",11,91,text_color_normal);
    OVA_BrowserText(361,219,"MODE / ASSETS",11,94,text_color_normal);
    OVA_BrowserText(462,219,"PLAYERS",11,68,text_color_normal);
    OVA_BrowserText(540,219,"PING",11,37,text_color_normal);
    for(visible=0;visible<list->height;visible++) {
        float y=list->generic.y+visible*OVA_BROWSER_ROW_HEIGHT;servernode_t *server;
        index=list->top+visible;
        UI_FillRect(OVA_UI_LEFT,y,OVA_UI_RIGHT-OVA_UI_LEFT,OVA_BROWSER_ROW_HEIGHT-2,
            index<list->numitems && index==list->curvalue?selected:rows[visible&1]);
        if(index>=list->numitems)continue;
        server=g_arenaservers.table[index].servernode;if(!server)continue;
        if(index==list->curvalue)UI_FillRect(OVA_UI_LEFT,y,2,OVA_BROWSER_ROW_HEIGHT-2,color_white);
        Q_strncpyz(name,server->hostname,sizeof(name));Q_CleanStr(name);
        OVA_BrowserText(63,y+5,name,11,187,color_white);
        /* Full selected address is below the table, never over the name row. */
        OVA_BrowserCell(261,y+5,server->mapname,91,color_white);
        {
            const char *mode=ovaBrowseMode==2?"RACE":ovaBrowseMode==1?"CLASSIC":"VAMP";
            const char *provider=server->assetProvider;
            OVA_BrowserText(361,y+5,!Q_stricmp(provider,"oa") ? va("%s | OA",mode) :
                !Q_stricmp(provider,"ql") ? va("%s | QL",mode) : mode,11,94,
                OVA_BrowserQLBlocked(server)?text_color_disabled:color_white);
        }
        Com_sprintf(count,sizeof(count),"%i / %i",server->numclients,server->maxclients);
        OVA_BrowserText(462,y+5,count,11,68,color_white);
        Com_sprintf(count,sizeof(count),"%i",server->pingtime);
        OVA_BrowserText(540,y+5,count,11,37,color_white);
    }
    if(chosen) {
        int i;float y=list->generic.bottom+4;
        for(i=0;i<details;i++)OVA_BrowserText(OVA_UI_LEFT,y+i*12,lines[i],11,OVA_UI_RIGHT-OVA_UI_LEFT,color_white);
        OVA_BrowserText(OVA_UI_LEFT,y+details*12,chosen->adrstr,11,OVA_UI_RIGHT-OVA_UI_LEFT,text_color_normal);
        OVA_BrowserText(OVA_UI_LEFT,y+(details+1)*12,g_arenaservers.status.string,11,OVA_UI_RIGHT-OVA_UI_LEFT,text_color_normal);
    } else {
        if(g_arenaservers.refreshservers) {
            int phase=(uis.realtime/6)&255;
            float width=OVA_UI_RIGHT-OVA_UI_LEFT-32;
            vec4_t track={.18f,.18f,.20f,1},red={.74f,.03f,.12f,1};
            if(phase>127)phase=255-phase;
            OVA_BrowserText(OVA_UI_LEFT+16,250,"SEARCHING FOR SERVERS",16,width,color_white);
            UI_FillRect(OVA_UI_LEFT+16,273,width,4,track);
            UI_FillRect(OVA_UI_LEFT+16+(width-56)*phase/127.f,273,56,4,red);
        }
        OVA_BrowserText(OVA_UI_LEFT+10,282,g_arenaservers.status.string,12,OVA_UI_RIGHT-OVA_UI_LEFT-20,color_white);
        OVA_BrowserText(OVA_UI_LEFT+10,306,g_arenaservers.statusbar.string,12,OVA_UI_RIGHT-OVA_UI_LEFT-20,color_white);
    }
}
#include "ova_browser_hover.inc"
/* Older dedicated servers advertise their elimination rules only in getstatus. */
static void ArenaServers_ResolveProfiles(void) {
    static int nextCheck;
    char response[MAX_STRING_CHARS * 4];
    int i;
    if (uis.realtime < nextCheck && nextCheck - uis.realtime <= 200) return;
    nextCheck = uis.realtime + 200;
    for (i = 0; i < *g_arenaservers.numservers; i++) {
        servernode_t *row = &g_arenaservers.serverlist[i];
        const char *profile;
        if (row->gametype != GT_ELIMINATION || row->gameplayProfile[0] ||
            Q_stricmp(row->gamename, "openvamparena") || row->nextProfilePoll < 0 ||
            row->nextProfilePoll > uis.realtime) continue;
        if (uis.realtime - row->verifiedTime > 5000) {
            trap_LAN_ServerStatus(row->adrstr, NULL, 0);
            row->nextProfilePoll = -1;
            continue;
        }
        row->nextProfilePoll = uis.realtime + 400;
        if (!trap_LAN_ServerStatus(row->adrstr, response, sizeof(response))) continue;
        profile = Info_ValueForKey(response, "g_gameplayProfile");
        if (!profile[0]) profile = Info_ValueForKey(response, "ova_ruleProfile");
        if (!Q_stricmp(profile, "CLASSIC")) profile = "QL_VANILLA";
        Q_strncpyz(row->gameplayProfile, profile, sizeof(row->gameplayProfile));
        row->nextProfilePoll = -1;
        ArenaServers_UpdateMenu();
    }
}
static void ArenaServers_MenuDraw(void) {
    if(g_arenaservers.refreshservers)ArenaServers_DoRefresh();
    ArenaServers_ResolveProfiles();
    Menu_Draw(&g_arenaservers.menu);
    if(g_arenaservers.refreshservers)
        OVA_BrowserText(OVA_UI_LEFT+8,115,g_arenaservers.status.string,12,OVA_UI_RIGHT-OVA_UI_LEFT-16,color_white);
    OVA_BrowserHover(&g_arenaservers.list);
}


/*
=================
ArenaServers_MenuKey
=================
*/
static sfxHandle_t ArenaServers_MenuKey(int key) {
    sfxHandle_t sound;char before[MAX_EDIT_LINE];
    menucommon_s *focus=Menu_ItemAtCursor(&g_arenaservers.menu);
    if(focus && focus->type!=MTYPE_FIELD && ovaHover.ready && ovaHover.count>12 &&
       (key==K_LEFTARROW || key==K_RIGHTARROW) &&
       UI_CursorInRect(g_arenaservers.list.generic.x,g_arenaservers.list.generic.y,
                       OVA_UI_RIGHT-12-g_arenaservers.list.generic.x,
                       g_arenaservers.list.height*OVA_BROWSER_ROW_HEIGHT)) {
        ovaHover.page=(int)Com_Clamp(0,(ovaHover.count-1)/12,ovaHover.page+(key==K_LEFTARROW?-1:1));
        return menu_move_sound;
    }
    /* Browser arrows select rows even when entry focus is on a source/action.
     * Text editing and Tab keep their normal widget/menu navigation. */
    if((key==K_UPARROW || key==K_DOWNARROW || key==K_KP_UPARROW || key==K_KP_DOWNARROW) &&
        focus && focus->type!=MTYPE_FIELD && g_arenaservers.list.numitems>0 &&
        !(g_arenaservers.list.generic.flags&(QMF_GRAYED|QMF_INACTIVE))) {
        Menu_SetCursorToItem(&g_arenaservers.menu,&g_arenaservers.list);
        return ScrollList_Key(&g_arenaservers.list,key==K_UPARROW || key==K_KP_UPARROW?K_UPARROW:K_DOWNARROW);
    }
    if(key==K_MOUSE1 && uis.cursorx>=589 && uis.cursorx<=603 && uis.cursory>=g_arenaservers.list.generic.y && uis.cursory<=g_arenaservers.list.generic.bottom && g_arenaservers.list.numitems>g_arenaservers.list.height) {
        ovaBrowserScrollDragging=qtrue;OVA_BrowserScrollDraw(&g_arenaservers.list);return menu_move_sound;
    }
    if(Menu_ItemAtCursor(&g_arenaservers.menu)==&g_arenaservers.list) {
        if(key==K_ENTER || key==K_KP_ENTER) {ArenaServers_Go();return menu_null_sound;}
        if(key==K_MOUSE1 && (g_arenaservers.list.generic.flags&QMF_HASMOUSEFOCUS)) {
            int row;const char *address;
            if(!UI_CursorInRect(g_arenaservers.list.generic.x,g_arenaservers.list.generic.y,
                g_arenaservers.list.generic.right-g_arenaservers.list.generic.left,g_arenaservers.list.height*OVA_BROWSER_ROW_HEIGHT))return menu_null_sound;
            row=g_arenaservers.list.top+(uis.cursory-g_arenaservers.list.generic.y)/OVA_BROWSER_ROW_HEIGHT;
            if(row<0 || row>=g_arenaservers.list.numitems)return menu_null_sound;
            g_arenaservers.list.oldvalue=g_arenaservers.list.curvalue;
            g_arenaservers.list.curvalue=row;
            if(g_arenaservers.list.generic.callback)g_arenaservers.list.generic.callback(&g_arenaservers.list,QM_GOTFOCUS);
            sound=menu_move_sound;
            address=g_arenaservers.table[row].servernode->adrstr;
            if(ovaBrowserClickAddress[0] && !Q_stricmp(address,ovaBrowserClickAddress) &&
                uis.realtime>=ovaBrowserClickTime && uis.realtime-ovaBrowserClickTime<=350) {
                ovaBrowserClickAddress[0]=0;ArenaServers_Go();return menu_null_sound;
            }
            Q_strncpyz(ovaBrowserClickAddress,address,sizeof(ovaBrowserClickAddress));
            ovaBrowserClickTime=uis.realtime;return sound;
        }
    }
    if(key==K_F5){ArenaServers_StartRefresh();return menu_move_sound;}
    if(key==K_SPACE && g_arenaservers.refreshservers && Menu_ItemAtCursor(&g_arenaservers.menu)!=&g_arenaservers.filter){ArenaServers_StopRefresh();return menu_move_sound;}
    if((key==K_DEL || key==K_KP_DEL) && g_servertype==AS_FAVORITES && Menu_ItemAtCursor(&g_arenaservers.menu)==&g_arenaservers.list){ArenaServers_Remove();ArenaServers_UpdateMenu();return menu_move_sound;}
    if(key==K_MOUSE4 || key==K_ESCAPE){OVA_HoverClear();ArenaServers_StopRefresh();ArenaServers_SaveChanges();}
    if(key==K_MWHEELUP || key==K_MWHEELDOWN || key==K_PGUP || key==K_PGDN) {
        int steps=(key==K_PGUP || key==K_PGDN)?g_arenaservers.list.height:1;
        if(g_arenaservers.list.numitems<=0 || (g_arenaservers.list.generic.flags&(QMF_GRAYED|QMF_INACTIVE)))return menu_null_sound;
        while(steps-->0)ScrollList_Key(&g_arenaservers.list,(key==K_MWHEELUP || key==K_PGUP)?K_UPARROW:K_DOWNARROW);
        return menu_move_sound;
    }
    Q_strncpyz(before,g_arenaservers.filter.field.buffer,sizeof(before));
    sound=Menu_DefaultKey(&g_arenaservers.menu,key);
    if(strcmp(before,g_arenaservers.filter.field.buffer))ArenaServers_UpdateMenu();
    return sound;
}


/*
=================
ArenaServers_MenuInit
=================
*/
/* Browser filters share fixed cells, independent of translated/value width. */
static void OVA_BrowserOptionDraw(void *ptr) {
    menucommon_s *item=ptr;
    const char *value;
    int left=item->id==ID_SHOW_EMPTY || item->id==ID_ONLY_HUMANS?OVA_UI_LEFT:326;
    int right=left==OVA_UI_LEFT?314:OVA_UI_RIGHT;
    vec4_t fill={.078f,.078f,.086f,1};float *color=item->flags&QMF_GRAYED?text_color_disabled:text_color_normal;
    if(Menu_ItemAtCursor(item->parent)==item){fill[0]=.416f;fill[1]=.051f;fill[2]=.133f;}
    if(item->id==ID_SORTKEY){left=390;right=516;}
    UI_FillRect(left,item->y-3,right-left,OVA_UI_ROW_HEIGHT,fill);
    if(item->type==MTYPE_RADIOBUTTON)value=((menuradiobutton_s*)item)->curvalue?"On":"Off";
    else {menulist_s *s=ptr;value=s->curvalue>=0 && s->curvalue<s->numitems?s->itemnames[s->curvalue]:"";}
    OVA_BrowserText(left+10,item->y,item->name,11,item->id==ID_SORTKEY?45:170,color);
    OVA_BrowserText(right-56,item->y,value,11,46,color);
    item->left=left;item->right=right;item->top=item->y-3;item->bottom=item->top+OVA_UI_ROW_HEIGHT;
}
static void OVA_BrowserFilterActionDraw(void *ptr) {
    menutext_s *item=ptr;vec4_t fill={.10f,.10f,.10f,1};
    if(Menu_ItemAtCursor(item->generic.parent)==item)fill[0]=fill[1]=fill[2]=.43f;
    item->generic.left=536;item->generic.right=OVA_UI_RIGHT;
    item->generic.top=item->generic.y-3;item->generic.bottom=item->generic.top+OVA_UI_ROW_HEIGHT;
    UI_FillRect(536,item->generic.top,OVA_UI_RIGHT-536,OVA_UI_ROW_HEIGHT,fill);
    UI_DrawString((536+OVA_UI_RIGHT)/2,item->generic.y,item->string,UI_CENTER|UI_SMALLFONT,
        item->generic.flags&QMF_GRAYED?text_color_disabled:color_white);
}
static void OVA_BrowserControl(void *ptr,int type,int id,const char *name,int x,int y) {
    menucommon_s *item=ptr;item->type=type;item->id=id;item->name=name;item->x=x;item->y=y;
    item->flags=QMF_SMALLFONT;item->callback=ArenaServers_Event;
    if(type==MTYPE_SPINCONTROL || type==MTYPE_RADIOBUTTON)item->ownerdraw=OVA_BrowserOptionDraw;
}
static void OVA_BrowserAction(menutext_s *item,int id,char *name,int x,int y) {
    OVA_BrowserControl(item,MTYPE_PTEXT,id,NULL,x,y);item->string=name;item->style=UI_CENTER|UI_SMALLFONT;item->color=color_white;
    if(id==ID_REFRESH || id==ID_RESET_FILTERS)item->generic.ownerdraw=OVA_BrowserFilterActionDraw;
}
static void OVA_BrowserCreateDraw(void *ptr) {
    menutext_s *item=ptr;
    int x=item->generic.x,y=item->generic.y;
    vec4_t plate={.075f,.075f,.09f,1};
    float width=UI_OVASizedLabelWidth(item->string,12);
    if(Menu_ItemAtCursor(item->generic.parent)==item){plate[0]=.36f;plate[1]=.035f;plate[2]=.09f;}
    UI_FillRect(x-80,y-3,160,20,plate);
    UI_OVADrawSizedLabel((int)(x-width*.5f),y,item->string,width,12,color_white);
}
#define HISTORY_ROWS 10
static struct {
    menuframework_s menu;
    menutext_s title,rows[HISTORY_ROWS],back,prev,next,empty;
    char ids[HISTORY_ROWS][16];
    int page;
} generatedHistory;

static void HistoryBuild(void);
static void HistoryEvent(void *ptr,int event) {
    int id=((menucommon_s *)ptr)->id;
    const char *code;
    if(event!=QM_ACTIVATED)return;
    if(id==-1){UI_PopMenu();return;}
    if(id==-2 || id==-3){generatedHistory.page+=id==-2?-1:1;HistoryBuild();return;}
    if (id < 0 || id >= HISTORY_ROWS || trap_Cvar_VariableValue("ui_ovaGenerationActive")) return;
    code=generatedHistory.ids[id];
    if (ovaBrowseMode == 2 && code[2] == '1')
        trap_Cmd_ExecuteText(EXEC_APPEND,va("ova_create_generated %s RACE\n",code));
}
static void HistoryItem(menutext_s *item,int id,char *label,int x,int y) {
    OVA_BrowserAction(item,id,label,x,y);
    item->generic.callback=HistoryEvent;
    Menu_AddItem(&generatedHistory.menu,item);
}
static void HistoryRowDraw(void *ptr) {
    menutext_s *item=ptr;
    const qboolean focused=Menu_ItemAtCursor(item->generic.parent)==item;
    const float width=UI_OVASizedLabelWidth(item->string,12);
    vec4_t plate={.149f,.149f,.161f,1};
    if(focused)VectorSet(plate,.416f,.051f,.133f);
    UI_OVADrawButtonPlate(item->generic.x-80,item->generic.y-4,160,22,plate);
    UI_OVADrawSizedLabel((int)(item->generic.x-width*.5f),item->generic.y,item->string,width,12,color_white);
}
static void HistoryDraw(void) {
    Menu_Draw(&generatedHistory.menu);
    UI_OVADrawMapGenerationStatus(411);
}

static void HistoryBuild(void) {
    fileHandle_t file;
    int bytes=trap_FS_FOpenFile("generated-history.txt",&file,FS_READ);
    int records=bytes>0 ? bytes/15 : 0;
    int start=generatedHistory.page*HISTORY_ROWS, i, j, shown=0, found=0;
    memset(&generatedHistory.menu,0,sizeof(generatedHistory.menu));
    generatedHistory.menu.fullscreen=qtrue;
    generatedHistory.menu.wrapAround=qtrue;
    generatedHistory.menu.draw=HistoryDraw;
    generatedHistory.title.generic.type=MTYPE_BTEXT;
    generatedHistory.title.generic.flags=QMF_INACTIVE;
    generatedHistory.title.string="GENERATED MAPS";
    generatedHistory.title.color=color_white;
    Menu_AddItem(&generatedHistory.menu,&generatedHistory.title);
    for(i=0;i<records && shown<=HISTORY_ROWS;i++){
        char code[15];
        trap_FS_Seek(file,(records-1-i)*15,FS_SEEK_SET);
        trap_FS_Read(code,14,file);code[14]=0;
        for(j=0;j<14 && code[j]>='0' && code[j]<='9';j++){}
        if(j==14 && code[2]=='1' && found++>=start) {
            menutext_s *row;
            if(shown==HISTORY_ROWS)break;
            row=&generatedHistory.rows[shown];
            Q_strncpyz(generatedHistory.ids[shown],code,sizeof(generatedHistory.ids[shown]));
            HistoryItem(row,shown,generatedHistory.ids[shown],320,100+26*shown);
            shown++;
            row->generic.ownerdraw=HistoryRowDraw;
            row->generic.left=row->generic.x-80;
            row->generic.right=row->generic.x+80;
            row->generic.top=row->generic.y-4;
            row->generic.bottom=row->generic.top+22;
        }
    }
    if(bytes>=0)trap_FS_FCloseFile(file);
    if(!found){HistoryItem(&generatedHistory.empty,-4,"No generated maps played yet",320,168);generatedHistory.empty.generic.flags|=QMF_INACTIVE;}
    if(start>0)HistoryItem(&generatedHistory.prev,-2,"PREVIOUS",150,395);
    if(found>start+HISTORY_ROWS)HistoryItem(&generatedHistory.next,-3,"NEXT",490,395);
    HistoryItem(&generatedHistory.back,-1,"BACK",320,436);
    Menu_SetCursorToItem(&generatedHistory.menu,&generatedHistory.back);
}
static void OVA_ShowGeneratedHistory(void){
    memset(&generatedHistory,0,sizeof(generatedHistory));
    HistoryBuild();UI_PushMenu(&generatedHistory.menu);
}

static void ArenaServers_MenuInit(void) {
    int i,value;static char statusbuffer[MAX_STATUSLENGTH];
    static char *sourceLabels[3]={"INTERNET","LAN","FAVORITES"};
    memset(&g_arenaservers,0,sizeof(g_arenaservers));ArenaServers_Cache();
    g_arenaservers.menu.fullscreen=qtrue;g_arenaservers.menu.wrapAround=qtrue;
    OVA_HoverClear();
    g_arenaservers.menu.draw=ArenaServers_MenuDraw;g_arenaservers.menu.key=ArenaServers_MenuKey;
    g_arenaservers.banner.generic.type=MTYPE_BTEXT;g_arenaservers.banner.generic.x=320;g_arenaservers.banner.generic.y=16;
    g_arenaservers.banner.string=ovaModeTitles[ovaBrowseMode];g_arenaservers.banner.style=UI_CENTER;g_arenaservers.banner.color=color_white;
    OVA_BrowserControl(&g_arenaservers.master,MTYPE_SPINCONTROL,ID_MASTER,"Source:",120,103);g_arenaservers.master.itemnames=master_items;g_arenaservers.master.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    OVA_BrowserControl(&g_arenaservers.sortkey,MTYPE_SPINCONTROL,ID_SORTKEY,"Sort:",435,138);g_arenaservers.sortkey.itemnames=sortkey_items;
    OVA_BrowserControl(&g_arenaservers.filter,MTYPE_FIELD,ID_FILTER,"Search:",118,138);g_arenaservers.filter.field.widthInChars=32;g_arenaservers.filter.field.maxchars=MAX_HOSTNAMELENGTH;
    OVA_BrowserControl(&g_arenaservers.showempty,MTYPE_RADIOBUTTON,ID_SHOW_EMPTY,"Show empty:",144,166);
    OVA_BrowserControl(&g_arenaservers.showfull,MTYPE_RADIOBUTTON,ID_SHOW_FULL,"Show full:",400,166);
    OVA_BrowserControl(&g_arenaservers.onlyhumans,MTYPE_RADIOBUTTON,ID_ONLY_HUMANS,"Players only:",144,190);
    OVA_BrowserControl(&g_arenaservers.hideprivate,MTYPE_RADIOBUTTON,ID_HIDE_PRIVATE,"Hide pw:",400,190);
    OVA_BrowserAction(&g_arenaservers.refresh,ID_REFRESH,"REFRESH",556,428);g_arenaservers.refresh.generic.ownerdraw=0;
    OVA_BrowserAction(&g_arenaservers.reset,ID_RESET_FILTERS,"RESET",556,138);
    g_arenaservers.list.generic.type=MTYPE_SCROLLLIST;g_arenaservers.list.generic.flags=QMF_HIGHLIGHT_IF_FOCUS;
    g_arenaservers.list.generic.id=ID_LIST;g_arenaservers.list.generic.callback=ArenaServers_Event;
    g_arenaservers.list.generic.x=OVA_UI_LEFT;g_arenaservers.list.generic.y=238;g_arenaservers.list.width=(OVA_UI_RIGHT-OVA_UI_LEFT)/SMALLCHAR_WIDTH;g_arenaservers.list.height=5;g_arenaservers.list.generic.ownerdraw=OVA_BrowserListDraw;
    g_arenaservers.list.itemnames=(const char **)g_arenaservers.items;
    for(i=0;i<MAX_LISTBOXITEMS;i++)g_arenaservers.items[i]=g_arenaservers.table[i].buff;
    g_arenaservers.status.generic.type=MTYPE_TEXT;g_arenaservers.status.generic.x=320;g_arenaservers.status.generic.y=366;
    g_arenaservers.status.string=statusbuffer;g_arenaservers.status.style=UI_CENTER|UI_SMALLFONT;g_arenaservers.status.color=color_white;
    g_arenaservers.statusbar.generic.type=MTYPE_TEXT;g_arenaservers.statusbar.generic.x=320;g_arenaservers.statusbar.generic.y=386;
    g_arenaservers.statusbar.style=UI_CENTER|UI_SMALLFONT;g_arenaservers.statusbar.color=text_color_normal;
    OVA_BrowserAction(&g_arenaservers.history,ID_HISTORY,"GENERATED MAPS",485,387);
    g_arenaservers.history.generic.ownerdraw=OVA_BrowserCreateDraw;
    OVA_BrowserAction(&g_arenaservers.create,ID_CREATE,"CREATE GAME",485,364);
    g_arenaservers.create.generic.ownerdraw=OVA_BrowserCreateDraw;
    OVA_BrowserAction(&g_arenaservers.specify,ID_SPECIFY,"JOIN BY IP",320,412);
    OVA_BrowserAction(&g_arenaservers.remove,ID_REMOVE,"REMOVE",396,412);
    OVA_BrowserAction(&g_arenaservers.go,ID_CONNECT,"CONNECT",500,412);
    OVA_BrowserAction(&g_arenaservers.back,ID_BACK,"BACK",320,444);
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.banner);
    for(i=0;i<3;i++) {
        menutext_s *tab=&g_arenaservers.sourceTabs[i];int width=(OVA_UI_RIGHT-OVA_UI_LEFT-12)/3;
        OVA_BrowserAction(tab,OVA_BROWSER_SOURCE_FIRST+i,sourceLabels[i],OVA_UI_LEFT+i*(width+6)+width/2,92);
        tab->generic.ownerdraw=OVA_BrowserSourceDraw;tab->generic.flags|=QMF_NODEFAULTINIT;
        tab->generic.left=OVA_UI_LEFT+i*(width+6);tab->generic.right=tab->generic.left+width;
        tab->generic.top=87;tab->generic.bottom=111;Menu_AddItem(&g_arenaservers.menu,tab);
    }
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.master);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.sortkey);
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.filter);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.reset);
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.showempty);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.showfull);
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.onlyhumans);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.hideprivate);
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.list);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.status);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.statusbar);
    g_arenaservers.list.generic.left=OVA_UI_LEFT;g_arenaservers.list.generic.right=OVA_UI_RIGHT;
    g_arenaservers.list.generic.top=238;g_arenaservers.list.generic.bottom=238+g_arenaservers.list.height*OVA_BROWSER_ROW_HEIGHT;
    g_arenaservers.list.generic.flags|=QMF_NODEFAULTINIT;
    g_arenaservers.status.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;g_arenaservers.statusbar.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    /* Race hosting validates installed BSP capabilities in the map picker. */
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.create);
    if(ovaBrowseMode==2)Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.history);
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.specify);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.refresh);/* Delete still removes favourites; keep three action buttons. */
    g_arenaservers.create.generic.left=g_arenaservers.history.generic.left=405;
    g_arenaservers.create.generic.right=g_arenaservers.history.generic.right=565;
    g_arenaservers.create.generic.top=361;g_arenaservers.create.generic.bottom=381;
    g_arenaservers.history.generic.top=384;g_arenaservers.history.generic.bottom=404;
    Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.go);Menu_AddItem(&g_arenaservers.menu,&g_arenaservers.back);
    ArenaServers_LoadFavorites();
    g_gametype=GAMES_ALL;g_sortkey=SORT_PING;g_arenaservers.sortkey.curvalue=0;
    value=(int)trap_Cvar_VariableValue("ui_browserSortKey");for(i=0;i<3;i++)if(browser_sorts[i]==value){g_sortkey=value;g_arenaservers.sortkey.curvalue=i;}
    g_fullservers=g_arenaservers.showfull.curvalue=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("ui_browserShowFull"));
    g_emptyservers=g_arenaservers.showempty.curvalue=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("ui_browserShowEmpty"));
    g_onlyhumans=g_arenaservers.onlyhumans.curvalue=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("ui_browserOnlyHumans"));
    trap_Cvar_Register(NULL,"ui_browserHidePrivate","0",CVAR_ARCHIVE);
    g_hideprivate=g_arenaservers.hideprivate.curvalue=(int)Com_Clamp(0,1,trap_Cvar_VariableValue("ui_browserHidePrivate"));
    trap_Cvar_Register(NULL,"debug_protocol","",0);
    /* Owner RX UI07: each browser opening starts in INTERNET. Stored favorite
       addresses and manual Favorites/LAN navigation use the existing paths. */
    g_arenaservers.master.curvalue=0;
    value=AS_GLOBAL;
    trap_Cvar_SetValue("ui_browserMaster",value);ArenaServers_SetType(value);
}


/*
=================
ArenaServers_Cache
=================
*/
void ArenaServers_Cache( void ) {
	trap_R_RegisterShaderNoMip( ART_BACK0 );
	trap_R_RegisterShaderNoMip( ART_BACK1 );
	trap_R_RegisterShaderNoMip( ART_CREATE0 );
	trap_R_RegisterShaderNoMip( ART_CREATE1 );
	trap_R_RegisterShaderNoMip( ART_SPECIFY0 );
	trap_R_RegisterShaderNoMip( ART_SPECIFY1 );
	trap_R_RegisterShaderNoMip( ART_REFRESH0 );
	trap_R_RegisterShaderNoMip( ART_REFRESH1 );
	trap_R_RegisterShaderNoMip( ART_CONNECT0 );
	trap_R_RegisterShaderNoMip( ART_CONNECT1 );
	trap_R_RegisterShaderNoMip( ART_ARROWS0  );
	trap_R_RegisterShaderNoMip( ART_ARROWS_UP );
	trap_R_RegisterShaderNoMip( ART_ARROWS_DOWN );
	trap_R_RegisterShaderNoMip( ART_UNKNOWNMAP );
}


/*
=================
UI_ArenaServersMenu
=================
*/
void UI_ArenaServersMenu( void ) {
	ArenaServers_MenuInit();
	UI_PushMenu( &g_arenaservers.menu );
}						  
