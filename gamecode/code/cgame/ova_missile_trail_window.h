/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_MISSILE_TRAIL_WINDOW_H
#define OVA_MISSILE_TRAIL_WINDOW_H

static int OVA_ThinMissileTrailStep(float speed, float scale, int grenade) {
	const float spacing = grenade ? 3900.0f : 4800.0f;
	int step = (int)(spacing * scale / (speed > 260.0f ? speed : 260.0f));
	return step < 1 ? 1 : (step > 20 ? 20 : step);
}

/* Map the snapped collision point back onto the last server frame's chord.
 * Allow integer coordinate snapping and the short chord's curvature error.
 * An inconsistent point keeps the original tick-end time. */
static int OVA_MissileTrailImpactTime(int begin, int end, const float before[3],
                                     const float after[3], const float contact[3]) {
	float chord[3], offset[3], lengthSquared = 0, along = 0, errorSquared = 0, fraction;
	int i;

	if (begin >= end) return end;
	for (i = 0; i < 3; ++i) {
		chord[i] = after[i] - before[i];
		offset[i] = contact[i] - before[i];
		lengthSquared += chord[i] * chord[i];
		along += chord[i] * offset[i];
	}
	if (!(lengthSquared >= 0.0001f)) return end;
	fraction = along < 0 ? 0 : (along > lengthSquared ? 1 : along / lengthSquared);
	for (i = 0; i < 3; ++i) {
		const float error = offset[i] - chord[i] * fraction;
		errorSquared += error * error;
	}
	if (!(errorSquared <= 4.0f)) return end;
	return begin + (int)((end - begin) * fraction);
}

/* A new trajectory starts at a bounce, jumppad or teleporter exit.
 * Only that segment can be sampled from the current snapshot. */
static int OVA_MissileTrailWindow(int now, int previous, int segmentStart,
                                  int impact, int step, int limit, int *first, int *last) {
	int lower, phase;

	*last = impact > 0 && impact < now ? impact : now;
	lower = *last - step * limit;
	if (lower < previous) lower = previous;
	if (lower >= *last || segmentStart >= *last) return 0;
	if (segmentStart > lower) {
		/* The first valid point is the exit, bounce or push position. */
		*first = segmentStart;
		return 1;
	}

	/* Keep the cadence relative to this trajectory across render frames. */
	phase = ((unsigned)lower - (unsigned)segmentStart) % (unsigned)step;
	*first = lower + step - phase;
	return *first <= *last;
}

/* A render-time ribbon can only traverse the current authoritative segment. */
static int OVA_FireMissileTrailWindow(int now, int segmentStart, int impact,
                                     int duration, int *first, int *last) {
	*last = impact > 0 && impact < now ? impact : now;
	/* After impact, the head stays put and the tail advances at half speed. */
	*first = *last - duration + (now - *last) / 2;
	if (*first < segmentStart) *first = segmentStart;
	return *first < *last;
}

#endif
