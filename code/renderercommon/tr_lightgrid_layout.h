#ifndef TR_LIGHTGRID_LAYOUT_H
#define TR_LIGHTGRID_LAYOUT_H

#include <float.h>

/* All BSP renderers use an eight-byte light grid sample. Bound the grid by
 * the payload while deriving its dimensions, before converting to integers. */
static unsigned R_LightGridLayout( const vec3_t gridSize, const vec3_t mins, const vec3_t maxs,
	int dataBytes, vec3_t origin, vec3_t inverseSize, int bounds[3] )
{
	unsigned points = 1, samples;
	int axis;

	if ( dataBytes <= 0 || dataBytes % 8 )
		return 0;
	samples = (unsigned)dataBytes / 8;
	for ( axis = 0; axis < 3; ++axis ) {
		float last, count;
		if ( !(gridSize[axis] > 0.0f) )
			return 0;
		inverseSize[axis] = 1.0f / gridSize[axis];
		if ( !(inverseSize[axis] > 0.0f && inverseSize[axis] <= FLT_MAX) )
			return 0;
		origin[axis] = gridSize[axis] * ceil( mins[axis] / gridSize[axis] );
		last = gridSize[axis] * floor( maxs[axis] / gridSize[axis] );
		count = (last - origin[axis]) / gridSize[axis] + 1.0f;
		if ( !(count >= 1.0f && count < (double)(samples / points) + 1.0) )
			return 0;
		bounds[axis] = (int)count;
		points *= (unsigned)bounds[axis];
	}
	return points == samples ? points : 0;
}

#endif
