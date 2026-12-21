#ifndef OVA_DOF_OPTICS_H
#define OVA_DOF_OPTICS_H

/* Preserve manual focus. Zero delegates to the shader's map defaults
 * except in Cinema (preset 2), where both modes keep 15% more depth sharp. */
static inline int OVA_DofFocusUnits( int manual, int preset, int race ) {
	if ( manual || preset != 2 ) return manual;
	return race ? 644 : 442;
}

/* Relative thin-lens CoC amplitude for focus distances large compared with
 * the focal length, keeping sensor size and framing fixed. Quantize for the
 * Vulkan push block so both renderers apply the same optical response. */
static inline unsigned OVA_DofOpticsCode( float focalLength, float fStop ) {
	const float relativeLength = focalLength / 50.0f;
	const float amplitude = relativeLength * relativeLength * ( 4.0f / fStop );
	const int steps = (int)( Com_Clamp( 0.25f, 2.0f, amplitude ) * 128.0f + 0.5f );
	return steps == 128 ? 0U : (unsigned)( steps - 31 );
}

#endif
