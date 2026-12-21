/* One public utility catalogue, shared by recognition and private help.
 * Existing session MOTD flag owns automatic once-per-entry delivery. No files,
 * client stats, per-frame packets, new command registry or output queue. */
typedef struct {const char *command,*alias,*description;int utility,eliminationOnly;} ovaCommandHelp_t;
static const ovaCommandHelp_t ovaCommandHelp[]={
 {"!info",NULL,"Player commands (private).",1},
 {"!myperm",NULL,"Show your admin permission privately.",1},
 {"!playerconfig",NULL,"Show your active network, TimeNudge and client settings.",1},
 {"!time",NULL,"Server wall clock in UTC (private).",1},
 {"!name <name>",NULL,"Set your display name; style codes do not consume its visible limit.",0},
 {"!clan <tag>",NULL,"Set a clan tag (6 visible characters).",0},
 {"!awards",NULL,"RatMod medals earned in this match.",1},
 {"!awardsystem",NULL,"Requirements of the active RatMod awards.",1},
 {"!stats [ID] [page]",NULL,"Saved match/lifetime stats; legacy archive pages.",1},
 {"!rank",NULL,"Saved server top10 for the current ruleset.",1,1},
 {"!elo",NULL,"Your saved ELO/rank; provisional if unrated.",1,1},
 {"!selo",NULL,"Connected player ELO ratings.",1,1},
 {"!q",NULL,"Current player queue.",1},
 {"!maps [page]","!map","Available maps.",1},
 {"!fun",NULL,"List local funsound triggers.",1},
 {"!sound","!sounds","Toggle your funsounds.",1},
 {"/players","/clients","ID, plain name, team, ping and model.",0},
 {"/tell <ID> <message>",NULL,"Private message.",0},
 {"/clientmute <ID>","/mute","Mute this player for yourself.",0},
 {"/clientunmute <ID>","/unmute","Undo personal mute.",0},
 {"/follow <ID>",NULL,"Follow a player when allowed.",0},
 {"/follownext","/followprev","Cycle allowed follow targets.",0},
 {"/freespectator",NULL,"Return to free camera.",0},
 {"/queue",NULL,"Join/leave the waiting queue.",0},
 {"/ready",NULL,"Toggle Ready during warmup.",0},
 {"/awardstats [ID] [page]",NULL,"Historical archive (private).",0},
};
static void OVA_PlayerConfigJoinHint( gentity_t *ent ) {
    int i;
    for ( i = 0; i < (int)( sizeof( ovaCommandHelp ) / sizeof( ovaCommandHelp[0] ) ); ++i ) {
        const ovaCommandHelp_t *entry = &ovaCommandHelp[i];
        if ( !Q_stricmp( entry->command, "!playerconfig" ) ) {
            trap_SendServerCommand( ent - g_entities,
                va( "print \"%s - %s\n\"", entry->command, entry->description ) );
            break;
        }
    }
}

static qboolean OVA_CommandHelpKnown(const char *command) {
    int i,n;for(i=0;i<(int)(sizeof(ovaCommandHelp)/sizeof(ovaCommandHelp[0]));i++){
        const ovaCommandHelp_t *entry=&ovaCommandHelp[i];if(!entry->utility)continue;
        for(n=0;entry->command[n] && entry->command[n]!=' ';n++);
        if(strlen(command)==n && !Q_stricmpn(command,entry->command,n))return qtrue;
        if(entry->alias && !Q_stricmp(command,entry->alias))return qtrue;
    }return qfalse;
}
static void OVA_CommandHelp(gentity_t *ent,qboolean awards) {
    char message[900],line[176];int i,id;
    if(!ent || !ent->client || ent->client->pers.connected!=CON_CONNECTED ||
       ent->r.svFlags&SVF_BOT)return;
    id=ent-g_entities;if(id<0 || id>=level.maxclients)return;
    if(!awards) {
        Q_strncpyz(message,"=== OPENVAMPARENA COMMANDS ===\n",sizeof(message));
        for(i=0;i<(int)(sizeof(ovaCommandHelp)/sizeof(ovaCommandHelp[0]));i++) {
            if(ovaCommandHelp[i].eliminationOnly && g_gametype.integer!=GT_ELIMINATION)continue;
            Com_sprintf(line,sizeof(line),"%s%s%s: %s\n",ovaCommandHelp[i].command,ovaCommandHelp[i].alias?" / ":"",ovaCommandHelp[i].alias?ovaCommandHelp[i].alias:"",ovaCommandHelp[i].description);
            if(strlen(message)+strlen(line)>=sizeof(message)-1){trap_SendServerCommand(id,va("printChat \"%s\"",message));Q_strncpyz(message,"PLAYER COMMANDS (continued)\n",sizeof(message));}
            Q_strcat(message,sizeof(message),line);
        }
        trap_SendServerCommand(id,va("printChat \"%s\"",message));return;
    }
    /* Static, bounded, private help: no filesystem/ranking/event evaluation. */
    {
        static const char *pages[]={
            "print \"RATMOD AWARDS 1/3 - active combat rules\nImpressive: two Rail hits without a miss.\nExcellent: kills less than 3s apart.\nHumiliation: Gauntlet kill.\nAccuracy: consecutive hits MG15/LG20/RG10/CG20; a miss resets. SG counts hit pellets.\nFull SG: requires every pellet to hit.\nBerserker: every third consecutive Gauntlet kill; other weapon kills reset the chain.\nRat: three kills at %s; higher-health kills/respawn reset.\nRocket Sniper: direct Rocket hit from >=800 units.\nAir Rocket: direct hit, >=200ms airborne and >=140u below clear until 800ms; range >=140u.\nAir Grenade: direct hit, >=200ms airborne and >=140u below clear until 800ms; range >=100u.\n\"",
            "print \"RATMOD AWARDS 2/3 - active combat rules\nRocket-Rail: same enemy, <=1550ms, no ground contact since Rocket.\nLG-Rail: same enemy, <=600ms.\nRail Two: distinct targets in one server time.\nTwitch Rail: >55deg turn in <=135ms, range >=100u, no recent teleport.\nRevenge: first kill after respawn, own last killer, within 5s.\nVaporized: >100 Plasma damage to one enemy in 800ms (powerups adjust thresholds).\nShowstopper: kill a powered-up enemy.\nDead Hand: posthumously kill your killer with a projectile.\nTelefrag: actual telefrag, active round in Arena.\nTele-Missile Frag: kill with a teleported projectile.\n\"",
            "print \"RATMOD AWARDS 3/3 - Arena rules\nAmbush: kill shortly after enemy spawn/teleport, or invisible Gauntlet kill.\nStrongman: kill all >=3 current enemies before a reset.\nFrags: each third kill in the fast-kill chain; a gap of3s resets that chain.\nButcher (RatMod): Gib a corpse with the Gauntlet. Local cosmetic corpse gibs do not grant a server medal.\n!awards reads the existing RatMod match counters. !stats and /awardstats retain saved match data and clearly labelled historical OVA counters.\nNo replacement OVA streak rules are active.\n\""
        };
        for(i=0;i<3;i++) {
            if(i==0) {
                Com_sprintf(message,sizeof(message),pages[i],
                    OVA_RAT_HEALTH_LIMIT==100?"<100 HP (Vamp)":"<=30 HP");
                trap_SendServerCommand(id,message);
            } else trap_SendServerCommand(id,pages[i]);
        }
    }
}
