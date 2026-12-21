/* Exercise the CGAME round-summary parser with old and current recordings. */
#include "cg_local.h"
#include "ova_runtime119_client_round_mvp.inc"
#include <assert.h>

cgs_t cgs;
static int count;
static const char **args;

int trap_Argc( void ) {
	return count;
}

const char *CG_Argv( int arg ) {
	assert( arg >= 0 && arg < count );
	return args[arg];
}

int main( void ) {
	const char *legacy[] = {
		"ova_arenaround", "7", "1", "10", "20", "5261696c",
		"-1", "0", "0", "-", "-1", "0", "0", "-"
	};
	const char *current[] = {
		"ova_arenaround", "8", "1", "10", "20", "4c47", "101",
		"2", "3", "8", "5261696c", "102", "2", "125", "0", "4865616c", "102",
		"3", "1", "25", "4d47", "103", "4", "2", "19", "506c61736d61", "104"
	};
	cgs.gametype = GT_ELIMINATION;
	count = sizeof(legacy) / sizeof(legacy[0]);
	args = legacy;
	OVA_ArenaRoundCommand();
	assert( cgs.ovaArenaRound == 7 );
	assert( cgs.ovaArenaRoundClient[OVA_ARENA_MG] == -1 );
	assert( !cgs.ovaArenaRoundNameKey[OVA_ARENA_LG] );

	count = sizeof(current) / sizeof(current[0]);
	args = current;
	OVA_ArenaRoundCommand();
	assert( cgs.ovaArenaRound == 7 );
	current[24] = "20";
	OVA_ArenaRoundCommand();
	assert( cgs.ovaArenaRound == 8 );
	assert( cgs.ovaArenaRoundClient[OVA_ARENA_MG] == 3 );
	assert( cgs.ovaArenaRoundAttempts[OVA_ARENA_PLASMA] == 20 );
	assert( cgs.ovaArenaRoundAmount[OVA_ARENA_HEAL] == 125 );
	assert( cgs.ovaArenaRoundNameKey[OVA_ARENA_PLASMA] == 104 );
	assert( !strcmp(cgs.ovaArenaRoundName[OVA_ARENA_MG], "MG") );
	return 0;
}
