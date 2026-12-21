/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_SSR_MATERIALS_H
#define OVA_SSR_MATERIALS_H

/* Call during shader registration, never per draw. */
static ID_INLINE qboolean OVA_SsrMaterialWord(const char *path, const char *words)
{
	const char *start, *word, *end;
	size_t length;

	if (!path || !*words)
		return qfalse;

	while (*path) {
		while (!Q_isalpha((unsigned char)*path)) {
			if (!*path)
				return qfalse;
			++path;
		}
		start = path;
		do {
			++path;
		} while (Q_isalpha((unsigned char)*path));
		length = path - start;
		for (word = words; *word; word = *end ? end + 1 : end) {
			end = strchr(word, ' ');
			if (!end)
				end = word + strlen(word);
			if ((size_t)(end - word) == length && !Q_stricmpn(start, word, length))
				return qtrue;
		}
	}
	return qfalse;
}

/* Stock flags are secondary to a specific shader or diffuse image name. */
static ID_INLINE qboolean OVA_SsrMaterialProfile(const char *shader, const char *diffuse,
	int surfaceFlags, vec3_t output)
{
	enum {
#define OVA_SSR_PROFILE(name, roughness, reflectivity, metallic, words) OVA_SSR_ID_ ## name,
#include "ova_ssr_materials.def"
#undef OVA_SSR_PROFILE
	};
	static const struct {
		vec3_t material;
		const char *words;
	} profiles[] = {
#define OVA_SSR_PROFILE(name, roughness, reflectivity, metallic, words) { { roughness, reflectivity, metallic }, words },
#include "ova_ssr_materials.def"
#undef OVA_SSR_PROFILE
	};
	static const struct {
		int profile;
		const char *shader;
	} overrides[] = {
#define OVA_SSR_OVERRIDE(profile, shader) { OVA_SSR_ID_ ## profile, shader },
#include "ova_ssr_material_overrides.def"
#undef OVA_SSR_OVERRIDE
	};
	int i;
	for (i = 0; i < ARRAY_LEN(overrides); ++i) {
		if (shader && !Q_stricmp(shader, overrides[i].shader)) {
			VectorCopy(profiles[overrides[i].profile].material, output);
			return qtrue;
		}
	}
	for (i = 0; i < ARRAY_LEN(profiles); ++i) {
		if (OVA_SsrMaterialWord(shader, profiles[i].words) ||
			OVA_SsrMaterialWord(diffuse, profiles[i].words)) {
			VectorCopy(profiles[i].material, output);
			return qtrue;
		}
	}
	if (surfaceFlags & SURF_METALSTEPS) {
		/* A metal footsteps flag identifies unpolished stock metal. */
		VectorCopy(profiles[OVA_SSR_ID_metal].material, output);
		return qtrue;
	}
	VectorCopy(profiles[OVA_SSR_ID_unknown].material, output);
	return qfalse;
}

#endif
