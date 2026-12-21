/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_RENDER_BUDGET_H
#define OVA_RENDER_BUDGET_H

/* Conservative ceiling for the AA attachments alone. Leave capacity for the
 * rest of the frame, textures, capture staging and the desktop compositor. */
static ID_INLINE int OVA_SafeMultisampleCount( int requested, int supported, int width, int height,
	unsigned bytesPerSample, uint64_t budget ) {
	uint64_t pixels;
	int samples;
	if ( width <= 0 || height <= 0 || !bytesPerSample || requested < 2 || supported < 2 )
		return 0;
	pixels = (uint64_t)width * height;
	samples = MIN( MIN( requested, supported ), 8 );
	return MIN( samples, (int)MIN( budget / bytesPerSample / pixels, 8 ) ) & ~1;
}

#define OVA_MSAA_BUDGET (UINT64_C(192) * 1024 * 1024)

#endif
