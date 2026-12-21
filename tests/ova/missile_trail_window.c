#include <assert.h>
#include "../../gamecode/code/cgame/ova_missile_trail_window.h"

int main(void) {
	const float before[] = {50, 1, 18}, after[] = {60, 1, 18};
	const float contact[] = {57, 1.5f, 18}, unrelated[] = {57, 5, 18};
	const float atSegmentStart[] = {49, 1, 18};
	const float grenadeBefore[] = {50, 1, 18}, grenadeAfter[] = {54, 1, 10};
	const float grenadeContact[] = {52, 1, 14.3f};
	int first, last, impact;

	/* The collision arrives with the tick-end time, but the path intersects
	 * the reported point three milliseconds earlier. Both modes must stop there. */
	impact = OVA_MissileTrailImpactTime(1040, 1050, before, after, contact);
	assert(impact == 1047);
	assert(OVA_MissileTrailWindow(1055, 1041, 1000, impact, 4, 8, &first, &last));
	assert(first == 1044 && last == 1047);
	assert(OVA_FireMissileTrailWindow(1055, 1000, impact, 40, &first, &last));
	assert(first == 1011 && last == 1047);
	assert(OVA_MissileTrailImpactTime(1040, 1050, before, after, atSegmentStart) == 1040);
	assert(OVA_MissileTrailImpactTime(1040, 1050, before, after, unrelated) == 1050);
	assert(OVA_MissileTrailImpactTime(1040, 1050, before, before, contact) == 1050);
	assert(OVA_MissileTrailImpactTime(1040, 1050, grenadeBefore, grenadeAfter, grenadeContact) == 1044);
	/* An impact received late must not leave smoke beyond the impact. */
	assert(OVA_MissileTrailWindow(1090, 1000, 900, 1041, 10, 8, &first, &last));
	assert(first == 1010 && last == 1041);
	assert(!OVA_MissileTrailWindow(1090, 1050, 900, 1041, 10, 8, &first, &last));

	/* The new trajectory of a teleported or jumppad-pushed missile is
	 * only valid from the switch forward. This also covers a bounce. */
	assert(OVA_MissileTrailWindow(1120, 1000, 1085, 0, 10, 8, &first, &last));
	assert(first == 1085 && last == 1120);
	/* Separate render frames continue that same phase without duplicating
	 * a previously sampled point at the trajectory boundary. */
	assert(OVA_MissileTrailWindow(1102, 1085, 1085, 0, 10, 8, &first, &last));
	assert(first == 1095 && last == 1102);
	assert(OVA_MissileTrailWindow(1120, 1102, 1085, 0, 10, 8, &first, &last));
	assert(first == 1105 && last == 1120);
	assert(!OVA_MissileTrailWindow(1120, 1000, 1085, 1085, 10, 8, &first, &last));
	assert(!OVA_MissileTrailWindow(1120, 1000, 1125, 0, 10, 8, &first, &last));
	assert(!OVA_MissileTrailWindow(1100, 1110, 900, 0, 10, 8, &first, &last));
	assert(OVA_MissileTrailWindow(1100, 901, 900, 0, 10, 4, &first, &last));
	assert(first == 1070 && last == 1100);
	assert(OVA_ThinMissileTrailStep(1000, 1, 0) == 4);
	assert(OVA_ThinMissileTrailStep(1000, 0.5f, 0) == 2);
	assert(OVA_ThinMissileTrailStep(1500, 0.5f, 1) == 1);
	assert(OVA_MissileTrailWindow(1134, 1100, 1061, 0, 2, 20, &first, &last));
	assert(first == 1101 && last == 1134);
	assert(OVA_MissileTrailWindow(1134, 1100, 1126, 0, 1, 40, &first, &last));
	assert(first == 1126 && last == 1134);
	/* No particle backlog and no reach into an earlier trajectory. */
	assert(OVA_FireMissileTrailWindow(1360, 900, 0, 210, &first, &last));
	assert(first == 1150 && last == 1360);
	assert(OVA_FireMissileTrailWindow(1360, 1296, 1315, 210, &first, &last));
	assert(first == 1296 && last == 1315);
	assert(OVA_FireMissileTrailWindow(1515, 900, 1315, 210, &first, &last));
	assert(first == 1205 && last == 1315);
	assert(!OVA_FireMissileTrailWindow(1735, 900, 1315, 210, &first, &last));
	assert(!OVA_FireMissileTrailWindow(1360, 1360, 0, 210, &first, &last));
	assert(!OVA_FireMissileTrailWindow(1360, 1355, 1340, 210, &first, &last));
	assert(OVA_FireMissileTrailWindow(1360, 1355, 0, 210, &first, &last));
	assert(first == 1355 && last == 1360);
	return 0;
}
