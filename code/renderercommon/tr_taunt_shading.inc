/* SPDX-License-Identifier: GPL-2.0-or-later */

typedef struct {
	vec3_t original, corrected;
} tauntFaceArea_t;

static const tauntBlendShading_t *R_TauntBuildShading(const ovaTauntPose_t *pose, unsigned base,
		unsigned vertices, const vec4_t *xyz, tauntFaceArea_t areas[OVA_TAUNT_MAX_SHADE_VERTICES]) {
	const tauntBlendShading_t *shade;
	unsigned i;
    if (pose->nekoBlend) {
        shade = pose->nekoBlend->shading;
    } else {
        const angelyssContactMesh_t *mesh = pose->angelyssContact;
        shade = NULL;
        for (i = 0; i < mesh->shadingCount; ++i) {
            if (mesh->shading[i]->surfaceFirst == base) {
                shade = mesh->shading[i];
                break;
            }
        }
    }
	if (!shade || base != shade->surfaceFirst || vertices != shade->surfaceVertices ||
		shade->count > OVA_TAUNT_MAX_SHADE_VERTICES) return NULL;
	memset(areas, 0, shade->count * sizeof(*areas));
	for (i = 0; i < shade->faceCount; ++i) {
		const tauntShadeFace_t *face = &shade->faces[i];
		vec3_t old[3], e1, e2, areaOld, areaNew;
		unsigned corner;
		for (corner = 0; corner < 3; ++corner) {
			const unsigned vertex = face->vertex[corner];
			vec3_t shift;
			R_TauntMeshShift(pose, base + vertex, shift);
			VectorSubtract(xyz[vertex], shift, old[corner]);
		}
		VectorSubtract(old[2], old[0], e1);
		VectorSubtract(old[1], old[0], e2);
		CrossProduct(e1, e2, areaOld);
		VectorSubtract(xyz[face->vertex[2]], xyz[face->vertex[0]], e1);
		VectorSubtract(xyz[face->vertex[1]], xyz[face->vertex[0]], e2);
		CrossProduct(e1, e2, areaNew);
		for (corner = 0; corner < 3; ++corner) {
			const int slot = face->slot[corner];
			if (slot < 0) continue;
			VectorAdd(areas[slot].original, areaOld, areas[slot].original);
			VectorAdd(areas[slot].corrected, areaNew, areas[slot].corrected);
		}
	}
	return shade;
}

/* Keep the authored normal as the base. Carry the difference of the local
 * face areas through the blend, and fade the rotation near thin faces. */
static void R_TauntTransportNormal(const ovaTauntPose_t *pose, const tauntShadeVertex_t *vertex,
		const tauntFaceArea_t *area, vec3_t normal) {
	const float gait = (pose->localGait + 1.0f) * 0.5f;
	vec3_t neutral, before, after, additive, rotation, axis, turn, second;
	float floor, oldArea, newArea, alignment, confidence, radial, angular;
	VectorMA(vertex->neutral[0], gait, vertex->neutral[1], neutral);
	VectorMA(neutral, gait * gait, vertex->neutral[2], neutral);
	floor = MAX(0.03f, 0.12f * VectorLength(neutral));
	VectorCopy(area->original, before);
	VectorCopy(area->corrected, after);
	oldArea = VectorNormalize(before);
	newArea = VectorNormalize(after);
	VectorSubtract(area->corrected, area->original, additive);
	if (DotProduct(additive, additive) <= 1.0e-12f) return;
	VectorMA(normal, 1.0f / MAX(oldArea, floor), additive, additive);
	if (!VectorNormalize(additive)) return;
	alignment = DotProduct(before, after);
	radial = Com_Clamp(0.0f, 1.0f, (MIN(oldArea, newArea) / floor - 1.0f) * 0.5f);
	angular = Com_Clamp(0.0f, 1.0f, (alignment - 0.55f) / 0.35f);
	confidence = radial * radial * (3.0f - 2.0f * radial) * angular * angular * (3.0f - 2.0f * angular);
	CrossProduct(before, after, axis);
	CrossProduct(axis, normal, turn);
	CrossProduct(axis, turn, second);
	VectorAdd(normal, turn, rotation);
	VectorMA(rotation, 1.0f / MAX(1.0f + alignment, 0.05f), second, rotation);
	VectorNormalize(rotation);
	VectorScale(additive, 1.0f - confidence, additive);
	VectorMA(additive, confidence, rotation, additive);
	VectorNormalize(additive);
	VectorAdd(normal, additive, normal);
	VectorNormalize(normal);
}
