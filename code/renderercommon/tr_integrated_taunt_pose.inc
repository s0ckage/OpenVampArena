/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ova_integrated_taunt.h"
#include "../../gamecode/code/qcommon/ova_taunt_timing.h"
#include "tr_angelyss_contact_pose.inc"

typedef struct {
	unsigned samples;
	const byte *oldBlock, *block;
	unsigned sample;
	qboolean sameStockFrame;
	float stockFraction, gestureFraction;
	const nekoBlendMesh_t *nekoBlend;
    const angelyssContactMesh_t *angelyssContact;
    vec3_t angelyssShift[3];
	float localPhase, localGait, localBlend;
} ovaTauntPose_t;

static ID_INLINE qboolean R_TauntPose(ovaTauntPose_t *pose, const ovaIntegratedTaunt_t *atlas,
		unsigned oldFrame, unsigned frame, float stockFraction, unsigned gesture, unsigned elapsed) {
	const byte *oldBlock, *block;
	unsigned sample, duration, frameMsec;

	if (!atlas || oldFrame >= atlas->stockFrames || frame >= atlas->stockFrames ||
	    !(stockFraction >= 0.0f && stockFraction <= 1.0f)) return qfalse;
	pose->samples = gesture == 0 ? atlas->offensiveSamples : atlas->samples;
	frameMsec = gesture == 0 ? atlas->offensiveMsec : atlas->frameMsec;
	duration = (pose->samples - 1) * frameMsec;
	if (gesture == OVA_TAUNT_ATLAS_LOOP_DANCE) {
		if (elapsed >= OVA_TAUNT_DANCE_DURATION) return qfalse;
		gesture = OVA_TAUNT_ATLAS_DANCE;
		elapsed = OVA_DanceSampleTime(elapsed, duration);
	}
	if (elapsed >= duration || gesture >= OVA_TAUNT_GESTURES) return qfalse;
	pose->sameStockFrame = oldFrame == frame;
	if (stockFraction == 0.0f) frame = oldFrame;
	else if (stockFraction == 1.0f) oldFrame = frame;
	block = R_TauntCacheBlock(atlas, frame, gesture);
	oldBlock = oldFrame == frame ? block : R_TauntCacheBlock(atlas, oldFrame, gesture);
	if (!block || !oldBlock) return qfalse;
	sample = elapsed / frameMsec;
	pose->oldBlock = oldBlock;
	pose->block = block;
	pose->sample = sample;
	pose->stockFraction = stockFraction;
	pose->gestureFraction = (elapsed % frameMsec) / (float)frameMsec;
	pose->nekoBlend = NULL;
	pose->angelyssContact = NULL;
	if (atlas->nekoBlend && gesture == OVA_TAUNT_DEFENSIVE_GESTURE &&
		((oldFrame == 128 && frame == 135) || (oldFrame == 135 && frame == 128)) &&
		stockFraction > 0.0f && stockFraction < 1.0f) {
		const float phase = (sample + pose->gestureFraction - 13.1f) / NEKO_BLEND_PHASE_WIDTH;
		if (fabsf(phase) < 1.0f) {
			const float weight = 1.0f - fabsf(phase);
			const float gait = oldFrame == 128 ? stockFraction : 1.0f - stockFraction;
			pose->nekoBlend = atlas->nekoBlend;
			pose->localPhase = phase;
			pose->localGait = 2.0f * gait - 1.0f;
			pose->localBlend = 4.0f * gait * (1.0f - gait) * weight * weight * (3.0f - 2.0f * weight);
		}
	}
    if (atlas->angelyssContact && gesture == OVA_TAUNT_DEFENSIVE_GESTURE &&
        (oldFrame == 181 || frame == 181)) {
        const unsigned other = oldFrame == 181 ? frame : oldFrame;
        const float gait = oldFrame == 181 ? stockFraction : 1.0f - stockFraction;
        const float phase = sample + pose->gestureFraction;
        if (other == 195 && phase > 0.0f) {
            R_AngelyssContactShift(gait, phase, pose->angelyssShift);
            pose->localGait = 2.0f * gait - 1.0f;
            pose->angelyssContact = atlas->angelyssContact;
        } else if (phase > 18.0f && phase < 19.0f) {
            const float outgoing = oldFrame == frame ? 0.0f : gait;
            const float weight = other == 98 ?
                (sqrtf(1.0001f - outgoing) - 0.01f) / (sqrtf(1.0001f) - 0.01f) : 1.0f - outgoing;
            unsigned vertex;
            R_AngelyssContactShift(0.0f, phase, pose->angelyssShift);
            for (vertex = 0; vertex < 3; ++vertex) {
                VectorScale(pose->angelyssShift[vertex], weight, pose->angelyssShift[vertex]);
            }
            pose->localGait = -1.0f;
            pose->angelyssContact = atlas->angelyssContact;
        }
    }
	return qtrue;
}

static ID_INLINE void R_NekoBlendShift(const ovaTauntPose_t *pose, unsigned point, vec3_t offset) {
	const nekoBlendMesh_t *mesh = pose->nekoBlend;
	unsigned i;
	VectorClear(offset);
	if (point < mesh->vertices[0].vertex || point > mesh->vertices[mesh->count - 1].vertex) return;
	for (i = 0; i < mesh->count; ++i) {
		const nekoBlendVertex_t *shape = &mesh->vertices[i];
		unsigned axis;
		if (shape->vertex < point) continue;
		if (shape->vertex > point) break;
		for (axis = 0; axis < 3; ++axis)
			offset[axis] = pose->localBlend * (shape->shift[axis] +
				pose->localPhase * shape->phaseSkew[axis] + pose->localGait * shape->gaitSkew[axis]);
		break;
	}
}

static ID_INLINE void R_TauntMeshShift(const ovaTauntPose_t *pose, unsigned point, vec3_t offset) {
    if (pose->nekoBlend) {
        R_NekoBlendShift(pose, point, offset);
    } else {
        const angelyssContactMesh_t *mesh = pose->angelyssContact;
        unsigned i;
        VectorClear(offset);
        if (point < mesh->vertices[0].vertex || point > mesh->vertices[mesh->count - 1].vertex) return;
        for (i = 0; i < mesh->count && mesh->vertices[i].vertex <= point; ++i) {
            if (mesh->vertices[i].vertex == point) {
                VectorCopy(pose->angelyssShift[mesh->vertices[i].control], offset);
                break;
            }
        }
    }
}

static ID_INLINE void R_TauntPositionNormal(const ovaTauntPose_t *pose, unsigned surfaceFirstVertex,
		unsigned vertexCount, unsigned vertex, const uint16_t oldStock[4], const uint16_t stock[4],
		vec3_t xyz, vec3_t normal) {
	const unsigned current = pose->sameStockFrame ? 0 : 2;
	uint16_t samples[4][4];
	float values[4][6], interpolated[6];
	unsigned i;

	OVA_TauntSamplePoint(pose->samples, pose->oldBlock, surfaceFirstVertex, vertexCount,
		vertex, pose->sample, oldStock, samples[0]);
	OVA_TauntSamplePoint(pose->samples, pose->oldBlock, surfaceFirstVertex, vertexCount,
		vertex, pose->sample + 1, oldStock, samples[1]);
	/* The two gait corners are identical when the entity has no gait
	 * interpolation. Sample and decode that pair once. */
	if (current) {
		OVA_TauntSamplePoint(pose->samples, pose->block, surfaceFirstVertex, vertexCount,
			vertex, pose->sample, stock, samples[2]);
		OVA_TauntSamplePoint(pose->samples, pose->block, surfaceFirstVertex, vertexCount,
			vertex, pose->sample + 1, stock, samples[3]);
	}
	for (i = 0; i < current + 2; ++i) {
		const unsigned lat = (samples[i][3] >> 8) * (FUNCTABLE_SIZE / 256);
		const unsigned lng = (samples[i][3] & 255) * (FUNCTABLE_SIZE / 256);
		values[i][0] = (int16_t)samples[i][0] * MD3_XYZ_SCALE;
		values[i][1] = (int16_t)samples[i][1] * MD3_XYZ_SCALE;
		values[i][2] = (int16_t)samples[i][2] * MD3_XYZ_SCALE;
		values[i][3] = tr.sinTable[(lat + FUNCTABLE_SIZE / 4) & FUNCTABLE_MASK] * tr.sinTable[lng];
		values[i][4] = tr.sinTable[lat] * tr.sinTable[lng];
		values[i][5] = tr.sinTable[(lng + FUNCTABLE_SIZE / 4) & FUNCTABLE_MASK];
	}
	OVA_TauntInterpolatePose(values[0], values[1], values[current], values[current + 1], 6,
		pose->stockFraction, pose->gestureFraction, interpolated);
	VectorCopy(interpolated, xyz);
	if (pose->nekoBlend || pose->angelyssContact) {
		vec3_t offset;
		R_TauntMeshShift(pose, surfaceFirstVertex + vertex, offset);
		VectorAdd(xyz, offset, xyz);
	}
	VectorCopy(interpolated + 3, normal);
	VectorNormalizeFast(normal);
}

#include "tr_taunt_shading.inc"

static ID_INLINE const ovaIntegratedTaunt_t *R_TauntAtlas(qhandle_t handle, unsigned lod) {
	const model_t *model = R_GetModelByHandle(handle);
	return lod <= MD3_HQ_LOD && model->type == MOD_MESH ? model->integratedTaunts[lod] : NULL;
}

static ID_INLINE qboolean R_TauntEntityPose(ovaTauntPose_t *pose, const refEntity_t *ent, unsigned lod) {
	const ovaIntegratedTaunt_t *atlas;
	if (!(ent->renderfx & RF_OVA_INTEGRATED_TAUNT) || ent->reType != RT_MODEL ||
		(!(ent->tauntGesture >= 0.0f && ent->tauntGesture < OVA_TAUNT_GESTURES) &&
		 ent->tauntGesture != OVA_TAUNT_ATLAS_LOOP_DANCE) ||
		!(ent->tauntElapsed >= 0.0f && ent->tauntElapsed < OVA_TAUNT_DANCE_DURATION)) return qfalse;
	atlas = R_TauntAtlas(ent->hModel, lod);
	return R_TauntPose(pose, atlas, ent->oldframe, ent->frame,
		ent->oldframe == ent->frame ? 1.0f : 1.0f - ent->backlerp,
		(unsigned)ent->tauntGesture, (unsigned)ent->tauntElapsed);
}
