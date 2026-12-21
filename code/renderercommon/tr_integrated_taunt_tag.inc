/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tr_integrated_taunt_pose.inc"

qboolean R_IntegratedTauntTag(orientation_t *tag, qhandle_t handle, int oldFrame, int frame,
		float fraction, unsigned gesture, unsigned elapsed) {
	const model_t *model = R_GetModelByHandle(handle);
	ovaTauntPose_t selected = { 0 }, current;
	const TAUNT_STOCK_TAG *oldStock, *stock;
	float oldTag[12], newTag[12], corners[4][12], value[12];
	qboolean ready = qfalse, missing = qfalse;
	unsigned lod, i;

	if (model->type != MOD_MESH || !model->TAUNT_STOCK_LODS[0]) return qfalse;
    /* Optional registration-time capability query. Atlas decoding is async;
     * a cold cache must not permanently disable an otherwise valid model.
     * No blocks are queued/decompressed and no tag is written in this mode. */
    if (!tag) {
        for (lod=0;lod<=MD3_HQ_LOD;lod++)
            if (model->integratedTaunts[lod]) return qtrue;
        return qfalse;
    }
	if (r_lodbias->integer <= -3 && model->integratedTaunts[MD3_HQ_LOD]) {
		ready = R_TauntPose(&selected, model->integratedTaunts[MD3_HQ_LOD], oldFrame, frame,
			fraction, gesture, elapsed);
	} else {
		for (lod = 0; lod < MD3_MAX_LODS; ++lod) {
			if (!model->integratedTaunts[lod]) continue;
			if (!R_TauntPose(&current, model->integratedTaunts[lod], oldFrame, frame,
				fraction, gesture, elapsed)) {
				missing = qtrue;
			} else if (!ready) {
				ready = qtrue;
				selected = current;
			}
		}
	}
	if (!ready || missing) return qfalse;
	oldStock = R_GetTag(model->TAUNT_STOCK_LODS[0], oldFrame, "tag_torso");
	stock = R_GetTag(model->TAUNT_STOCK_LODS[0], frame, "tag_torso");
	if (!oldStock || !stock) return qfalse;
	VectorCopy(oldStock->origin, oldTag);
	VectorCopy(stock->origin, newTag);
	memcpy(oldTag + 3, oldStock->axis, sizeof(oldStock->axis));
	memcpy(newTag + 3, stock->axis, sizeof(stock->axis));
	if (!OVA_TauntSampleTag(selected.samples, selected.oldBlock, selected.sample, oldTag, corners[0]) ||
		!OVA_TauntSampleTag(selected.samples, selected.oldBlock, selected.sample + 1, oldTag, corners[1]) ||
		!OVA_TauntSampleTag(selected.samples, selected.block, selected.sample, newTag, corners[2]) ||
		!OVA_TauntSampleTag(selected.samples, selected.block, selected.sample + 1, newTag, corners[3]))
		return qfalse;
	OVA_TauntInterpolatePose(corners[0], corners[1], corners[2], corners[3], 12,
		selected.stockFraction, selected.gestureFraction, value);
	VectorCopy(value, tag->origin);
	for (i = 0; i < 3; ++i) {
		VectorCopy(value + 3 + 3*i, tag->axis[i]);
		if (VectorNormalize(tag->axis[i]) < 0.001f) return qfalse;
	}
	return qtrue;
}
#undef TAUNT_STOCK_TAG
#undef TAUNT_STOCK_LODS
