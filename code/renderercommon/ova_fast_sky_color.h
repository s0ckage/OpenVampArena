/*
 * OpenVampArena fast sky color. This file is licensed with the renderer.
 * The historical default uses the original float RGB values.
 */
static const float *R_FastSkyColor( const cvar_t *color ) {
	static int modification = -1;
	static vec4_t rgba = { 0.35f, 0.45f, 0.55f, 1.0f };

	if ( modification != color->modificationCount ) {
		const char *value = color->string;
		modification = color->modificationCount;
		VectorSet( rgba, 0.35f, 0.45f, 0.55f );
		if ( strlen( value ) == 8 && value[0] == '0' &&
		     (value[1] == 'x' || value[1] == 'X') &&
		     strspn( value + 2, "0123456789abcdefABCDEF" ) == 6 &&
		     Q_stricmp( value, "0x59738C" ) ) {
			unsigned long rgb = strtoul( value + 2, NULL, 16 );
			VectorSet( rgba, ((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f,
				(rgb & 255) / 255.0f );
		}
	}
	return rgba;
}
