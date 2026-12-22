/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_PLAYER_FX_H
#define OVA_PLAYER_FX_H

/* The MD3 loaders lowercase surface names and strip LOD suffixes. These
 * quads carry additive light below the boots. The solid player mesh and
 * its outline end at the sole. */
static shader_t *R_PlayerSurfaceOverride( shader_t *material, const char *model,
                                         const char *surface, int ordinal, qhandle_t skinHandle ) {
	shader_t *glow;
	if ( surface[0] != 'l' ) return material;
	if ( !strcmp( surface, "l_jet" ) ) {
		if ( Q_stricmp( model, "models/players/ayumi/lower.md3" ) ) return material;
	} else if ( !strcmp( surface, "l_skatel" ) || !strcmp( surface, "l_skater" ) ) {
		if ( Q_stricmp( model, "ova/ql/models/players/slash/lower.md3" ) ) return material;
	} else {
		return material;
	}

	/* Submit the skin's light once with the body. A shell, outline or
	 * powerup must neither redraw the light nor fill the carrier quad. */
	if ( skinHandle <= 0 || skinHandle >= tr.numSkins ||
	     ( Q_stricmp( material->name, "ova/player/fullbrightV2" ) &&
	       Q_stricmp( material->name, "ova/player/darkToneV2" ) &&
	       Q_stricmp( material->name, "ova/player/brightToneV2" ) ) )
		return NULL;

	glow = R_MeshSkinShader( R_GetSkinByHandle( skinHandle ), ordinal, surface, NULL );
	return glow && !glow->defaultShader && glow->sort >= SS_BLEND0 ? glow : NULL;
}
#endif
