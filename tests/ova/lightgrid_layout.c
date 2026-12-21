#include <assert.h>
#include "q_shared.h"
#include "../../code/renderercommon/tr_lightgrid_layout.h"

int main(void) {
    const vec3_t mins = {-63, -129, -1}, maxs = {64, 64, 127};
    const vec3_t grid = {64, 64, 128};
    const vec3_t zero_axis = {64, 0, 128};
    const vec3_t subnormal_axis = {64, FLT_MIN / 16.0f, 128};
    const vec3_t unbounded = {64, INFINITY, 127};
    vec3_t origin, inverse;
    int dim[3];

    assert(R_LightGridLayout(grid, mins, maxs, 64, origin, inverse, dim) == 8);
    assert(dim[0] == 2 && dim[1] == 4 && dim[2] == 1);
    assert(origin[0] == 0 && origin[1] == -128 && origin[2] == 0);
    assert(inverse[0] == 1.0f / 64 && inverse[2] == 1.0f / 128);

    assert(!R_LightGridLayout(grid, mins, maxs, 0, origin, inverse, dim));
    assert(!R_LightGridLayout(grid, mins, maxs, 63, origin, inverse, dim));
    assert(!R_LightGridLayout(grid, mins, maxs, 56, origin, inverse, dim));
    assert(!R_LightGridLayout(grid, mins, maxs, 72, origin, inverse, dim));
    assert(!R_LightGridLayout(zero_axis, mins, maxs, 64, origin, inverse, dim));
    assert(!R_LightGridLayout(subnormal_axis, mins, maxs, 64, origin, inverse, dim));
    assert(!R_LightGridLayout(grid, mins, unbounded, 64, origin, inverse, dim));
    return 0;
}
