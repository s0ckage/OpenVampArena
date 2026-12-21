/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_INTEGRATED_TAUNT_H
#define OVA_INTEGRATED_TAUNT_H

#include "../qcommon/puff.h"

#define OVA_TAUNT_FILE_MAX (64u * 1024u * 1024u)
#define OVA_TAUNT_GESTURES 4u
#define OVA_TAUNT_LIVE_GESTURES 3u
#define OVA_TAUNT_DEFENSIVE_GESTURE 1u
#define OVA_TAUNT_HEADER_BYTES 64u
#define OVA_TAUNT_ENTRY_BYTES 16u
#define OVA_TAUNT_POINT_BYTES 8u
#define OVA_TAUNT_TAG_BYTES 48u
#define OVA_TAUNT_MAX_SURFACES 32u
#define OVA_TAUNT_MAX_VERTICES 4096u
#define OVA_TAUNT_MAX_STOCK_FRAMES 1024u
#define OVA_TAUNT_MAX_SAMPLES 64u

typedef struct {
	uint32_t vertex;
	vec3_t shift, phaseSkew, gaitSkew;
} nekoBlendVertex_t;

typedef struct {
	uint32_t vertex;
	vec3_t neutral[3];
} tauntShadeVertex_t;

typedef struct {
	unsigned vertex[3];
	int slot[3];
} tauntShadeFace_t;

typedef struct {
	uint32_t surfaceFirst, surfaceVertices, count, faceCount;
	const tauntShadeVertex_t *vertices;
	const tauntShadeFace_t *faces;
} tauntBlendShading_t;

typedef struct {
	const char *name;
	uint32_t length, fingerprint, count;
	const nekoBlendVertex_t *vertices;
	const tauntBlendShading_t *shading;
} nekoBlendMesh_t;

typedef struct {
    unsigned vertex, control;
} angelyssContactVertex_t;

typedef struct {
    const char *name;
    uint32_t length, fingerprint, count;
    const angelyssContactVertex_t *vertices;
    const tauntBlendShading_t * const *shading;
    unsigned shadingCount;
} angelyssContactMesh_t;

#define NEKO_BLEND_PHASE_WIDTH 3.15f
#define OVA_TAUNT_MAX_SHADE_VERTICES 32

typedef struct ovaIntegratedTaunt_s {
	const byte *file, *entries;
	uint32_t length, entryCount, blockBytes, vertexCount, surfaceCount;
	uint32_t stockFrames, samples, frameMsec, gestureCount;
	uint32_t offensiveSamples, offensiveMsec, offensiveBytes;
	vec3_t mins, maxs;
	const nekoBlendMesh_t *nekoBlend;
	const angelyssContactMesh_t *angelyssContact;
} ovaIntegratedTaunt_t;

static ID_INLINE uint32_t OVA_TauntReadU32(const byte *bytes) {
	return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
		((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static ID_INLINE uint32_t OVA_TauntFingerprint(const byte *stock, uint32_t length) {
	uint32_t hash = 2166136261u;
	while (length--) hash = (hash ^ *stock++) * 16777619u;
	return hash;
}

static ID_INLINE qboolean OVA_TauntFileOpen(ovaIntegratedTaunt_t *out, const byte *file, uint32_t length,
		const byte *stock, uint32_t stockBytes, uint32_t stockFrames,
		const uint32_t *surfaceVertices, uint32_t surfaceCount) {
	ovaIntegratedTaunt_t atlas = { 0 };
	uint32_t axis, vertices, offset, version, i, last = 0;

	if (length < OVA_TAUNT_HEADER_BYTES || length > OVA_TAUNT_FILE_MAX ||
		memcmp(file, "OVAT", 4) ||
		OVA_TauntReadU32(file + 8) != stockBytes ||
		!stockFrames || stockFrames > OVA_TAUNT_MAX_STOCK_FRAMES ||
		OVA_TauntReadU32(file + 16) != stockFrames ||
		!surfaceCount || surfaceCount > OVA_TAUNT_MAX_SURFACES ||
		OVA_TauntReadU32(file + 28) != surfaceCount) return qfalse;

	version = OVA_TauntReadU32(file + 4);
	if (version != 1 && version != 2 && version != 3 && version != 4) return qfalse;
	atlas.gestureCount = (version == 2 || version == 4) ? OVA_TAUNT_LIVE_GESTURES : OVA_TAUNT_GESTURES;

	atlas.samples = OVA_TauntReadU32(file + 20);
	atlas.frameMsec = OVA_TauntReadU32(file + 24);
	atlas.entryCount = OVA_TauntReadU32(file + 32);
	atlas.blockBytes = OVA_TauntReadU32(file + 36);
	if (atlas.samples < 3 || atlas.samples > OVA_TAUNT_MAX_SAMPLES ||
		atlas.frameMsec < 8 || atlas.frameMsec > 200 || atlas.samples * atlas.frameMsec > 2294 ||
		!atlas.entryCount || atlas.entryCount > stockFrames * atlas.gestureCount ||
		atlas.entryCount % atlas.gestureCount) return qfalse;

	offset = OVA_TAUNT_HEADER_BYTES + 4 * surfaceCount;
	if (offset + OVA_TAUNT_ENTRY_BYTES * atlas.entryCount > length) return qfalse;
	for (i = 0; i < surfaceCount; ++i) {
		vertices = OVA_TauntReadU32(file + OVA_TAUNT_HEADER_BYTES + i * 4);
		if (vertices != surfaceVertices[i] || vertices > OVA_TAUNT_MAX_VERTICES - atlas.vertexCount)
			return qfalse;
		atlas.vertexCount += vertices;
	}
	if (!atlas.vertexCount || atlas.blockBytes != (atlas.samples - 2) *
		(OVA_TAUNT_TAG_BYTES + OVA_TAUNT_POINT_BYTES * atlas.vertexCount)) return qfalse;

	for (axis = 0; axis < 3; ++axis) {
		uint32_t bits = OVA_TauntReadU32(file + 40 + axis * 4);
		memcpy(&atlas.mins[axis], &bits, sizeof(bits));
		bits = OVA_TauntReadU32(file + 52 + axis * 4);
		memcpy(&atlas.maxs[axis], &bits, sizeof(bits));
		if (!(atlas.mins[axis] >= -512.0f && atlas.maxs[axis] <= 512.0f &&
			atlas.mins[axis] <= atlas.maxs[axis])) return qfalse;
	}

	/* Versions 3 and 4 add the independently authored Offensive cadence after the surface counts. */
	atlas.offensiveSamples = atlas.samples;
	atlas.offensiveMsec = atlas.frameMsec;
	if (version >= 3) {
		if (offset + 8 + OVA_TAUNT_ENTRY_BYTES * atlas.entryCount > length) return qfalse;
		atlas.offensiveSamples = OVA_TauntReadU32(file + offset);
		atlas.offensiveMsec = OVA_TauntReadU32(file + offset + 4);
		if (atlas.offensiveSamples < 3 || atlas.offensiveSamples > OVA_TAUNT_MAX_SAMPLES ||
			atlas.offensiveMsec < 8 || atlas.offensiveMsec > 200 ||
			atlas.offensiveSamples * atlas.offensiveMsec > 2294) return qfalse;
		offset += 8;
	}
	atlas.offensiveBytes = (atlas.offensiveSamples - 2) *
		(OVA_TAUNT_TAG_BYTES + OVA_TAUNT_POINT_BYTES * atlas.vertexCount);
	atlas.entries = file + offset;
	offset += OVA_TAUNT_ENTRY_BYTES * atlas.entryCount;
	for (i = 0; i < atlas.entryCount; ++i) {
		const byte *entry = atlas.entries + i * OVA_TAUNT_ENTRY_BYTES;
		uint32_t frame = OVA_TauntReadU32(entry);
		uint32_t kind = OVA_TauntReadU32(entry + 4);
		uint32_t span = OVA_TauntReadU32(entry + 12);
		if (frame >= stockFrames || kind != i % atlas.gestureCount ||
			(i && (kind ? frame != last : frame <= last)) ||
			OVA_TauntReadU32(entry + 8) != offset || !span || span > length - offset)
			return qfalse;
		offset += span;
		last = frame;
	}
	if (offset != length || OVA_TauntFingerprint(stock, stockBytes) != OVA_TauntReadU32(file + 12)) return qfalse;

	atlas.file = file;
	atlas.length = length;
	atlas.stockFrames = stockFrames;
	atlas.surfaceCount = surfaceCount;
	*out = atlas;
	return qtrue;
}

static ID_INLINE qboolean OVA_TauntDecodeBlock(const ovaIntegratedTaunt_t *atlas, uint32_t stockFrame,
		uint32_t gesture, byte *dest, uint32_t capacity) {
	uint32_t low = 0, high = atlas->entryCount / atlas->gestureCount;

	const uint32_t blockBytes = gesture == 0 ? atlas->offensiveBytes : atlas->blockBytes;
	if (capacity < blockBytes || stockFrame >= atlas->stockFrames || gesture >= atlas->gestureCount)
		return qfalse;
	while (low < high) {
		uint32_t mid = low + (high - low) / 2;
		const byte *group = atlas->entries + mid * atlas->gestureCount * OVA_TAUNT_ENTRY_BYTES;
		uint32_t frame = OVA_TauntReadU32(group);
		if (stockFrame == frame) {
			const byte *entry = group + gesture * OVA_TAUNT_ENTRY_BYTES;
			uint32_t srcBytes = OVA_TauntReadU32(entry + 12);
			uint32_t destBytes = blockBytes;
			return puff(dest, &destBytes, (byte *)atlas->file + OVA_TauntReadU32(entry + 8), &srcBytes) == 0 &&
				destBytes == blockBytes && srcBytes == OVA_TauntReadU32(entry + 12);
		}
		if (stockFrame < frame) high = mid;
		else low = mid + 1;
	}
	return qfalse;
}

/* Reconstruct one vertex from a validated block. The first and last gesture
 * samples are the unmodified stock vertex and need no decoded data. */
static ID_INLINE void OVA_TauntSamplePoint(uint32_t samples, const byte *block,
		uint32_t surfaceFirstVertex, uint32_t surfaceVertices, uint32_t vertex,
		uint32_t sample, const uint16_t stock[4], uint16_t point[4]) {
	uint32_t lane, lanes, base, axis;
	const uint32_t inner = samples - 2;
	if (!sample || sample >= samples - 1) {
		memcpy(point, stock, OVA_TAUNT_POINT_BYTES);
		return;
	}
	lanes = inner * surfaceVertices;
	base = inner * (OVA_TAUNT_TAG_BYTES + surfaceFirstVertex * OVA_TAUNT_POINT_BYTES);
	base += vertex * inner + sample - 1;
	for (axis = 0; axis < 4; ++axis) {
		lane = base + (axis * 2) * lanes;
		point[axis] = (uint16_t)(block[lane] | ((uint32_t)block[lane + lanes] << 8));
	}
	for (axis = 0; axis < 3; ++axis) point[axis] += stock[axis];
	point[3] ^= stock[3];
}

/* Tags contain twelve little-endian floats in stock MD3 order. The
 * caller supplies the stock tag for the two exact neutral endpoints. */
static ID_INLINE qboolean OVA_TauntSampleTag(uint32_t samples, const byte *block,
        uint32_t sample, const float stock[12], float tag[12]) {
    uint32_t component;
    if (!sample || sample >= samples - 1) {
        memcpy(tag, stock, OVA_TAUNT_TAG_BYTES);
        return qtrue;
    }
    block += (sample - 1) * OVA_TAUNT_TAG_BYTES;
    for (component = 0; component < 12; ++component) {
        uint32_t bits = OVA_TauntReadU32(block + component * 4);
        const float limit = component < 3 ? 512.0f : 1.001f;
        memcpy(&tag[component], &bits, sizeof(bits));
        if (!(tag[component] >= -limit && tag[component] <= limit)) return qfalse;
    }
    return qtrue;
}

/* Interpolate corresponding samples of two stock frames. The tag's
 * rotation rows are normalized by the caller after interpolation. */
static ID_INLINE void OVA_TauntInterpolatePose(const float *oldStart, const float *oldEnd,
        const float *start, const float *end, uint32_t count, float stockFraction,
        float gestureFraction, float *result) {
    uint32_t component;
    for (component = 0; component < count; ++component) {
        const float before = oldStart[component] +
            gestureFraction * (oldEnd[component] - oldStart[component]);
        const float after = start[component] +
            gestureFraction * (end[component] - start[component]);
        result[component] = before + stockFraction * (after - before);
    }
}

#endif
