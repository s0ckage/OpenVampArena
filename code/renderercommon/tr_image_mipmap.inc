/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Disk materials can request the same pixels with or without mipmaps.
 * Keep both uploads so shader registration order cannot pick the filter. */
static qboolean R_CanUseMipmapVariant( const char *name, imgFlags_t cachedFlags, imgFlags_t flags ) {
	return name[0] != '*' && tr.numImages < MAX_DRAWIMAGES &&
		( cachedFlags ^ flags ) == IMGFLAG_MIPMAP;
}
