/* Exercise the real packet-entity delta selection without a running server. */
#include "sv_snapshot.c"
#include <assert.h>

server_t sv;
serverStatic_t svs;
static cvar_t developer, padding;
cvar_t *com_developer = &developer;
cvar_t *sv_padPackets = &padding;

static int bytes, deltaDistance, sentEntities;

void QDECL Com_DPrintf( const char *fmt, ... ) {
	(void)fmt;
}

void QDECL Com_Printf( const char *fmt, ... ) {
	(void)fmt;
}

void MSG_WriteByte( msg_t *msg, int value ) {
	(void)msg;
	if ( bytes++ == 1 ) {
		deltaDistance = value;
	}
}

void MSG_WriteLong( msg_t *msg, int value ) {
	(void)msg;
	(void)value;
}

void MSG_WriteBits( msg_t *msg, int value, int bits ) {
	(void)msg;
	(void)value;
	(void)bits;
}

void MSG_WriteData( msg_t *msg, const void *data, int length ) {
	(void)msg;
	(void)data;
	(void)length;
}

void MSG_WriteDeltaPlayerstate( msg_t *msg, const playerState_t *from, const playerState_t *to ) {
	(void)msg;
	(void)from;
	(void)to;
}

void MSG_WriteDeltaEntity( msg_t *msg, const entityState_t *from, const entityState_t *to, qboolean force ) {
	(void)msg;
	if ( to && (force || memcmp( from, to, sizeof( *to ) )) ) {
		++sentEntities;
	}
}

static void CheckSnapshot( client_t *client, int expectedDistance, int expectedEntities ) {
	msg_t message = { 0 };
	bytes = 0;
	deltaDistance = -1;
	sentEntities = 0;
	SV_WriteSnapshotToClient( client, &message );
	printf( "delta=%i entities=%i\n", deltaDistance, sentEntities );
	assert( deltaDistance == expectedDistance && sentEntities == expectedEntities );
}

int main( void ) {
	static client_t client;
	static entityState_t opponent;
	clientSnapshot_t *waiting = &client.frames[10 & PACKET_MASK];
	clientSnapshot_t *active = &client.frames[11 & PACKET_MASK];

	sv.pure = qtrue;
	sv.ovaTaunts = qtrue;
	opponent.number = 1;
	opponent.clientNum = 1;
	opponent.eType = ET_PLAYER;
	waiting->num_entities = active->num_entities = 1;
	waiting->ents[0] = active->ents[0] = &opponent;
	waiting->frameNum = active->frameNum = 3;
	client.state = CS_PRIMED;
	client.netchan.outgoingSequence = 10;
	CheckSnapshot( &client, 0, 0 );
	client.state = CS_ACTIVE;
	client.pureAuthentic = qtrue;
	client.deltaActive = qtrue;
	client.messageAcknowledge = 10;
	client.deltaStart = 10;
	client.netchan.outgoingSequence = 11;
	/* The buffered primed frame contained the opponent, but its packet didn't. */
	CheckSnapshot( &client, 0, 1 );
#ifndef OVA_BASELINE
	/* The same unchanged opponent can be omitted once the client has it. */
	waiting->deltaMessageNum = 10;
	CheckSnapshot( &client, 1, 0 );
	/* An expired snapshot store still needs a complete packet. */
	svs.lastValidFrame = 4;
	CheckSnapshot( &client, 0, 1 );
#endif
	return 0;
}
