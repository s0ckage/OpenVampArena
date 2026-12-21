// Apply once to the submitted copy. Never darken the stored mark again on
// subsequent frames. Preserve the coverage and timed fade in alpha.
static void R_ToneBloodPool( const char *name, polyVert_t *vertices, int count ) {
	int i;
	if ( Q_stricmpn( name, "ova/blood/", 10 ) ) return;
	if ( Q_stricmpn( name + 10, "wet_pool_", 9 ) &&
	     Q_stricmpn( name + 10, "contact_pool_", 13 ) &&
	     Q_stricmp( name + 10, "contact_smear" ) ) return;
	for ( i = 0; i < count; ++i ) {
		byte *rgb = (byte *)&vertices[i].modulate;
		rgb[0] = (rgb[0] * 135 + 128) >> 8;
		rgb[1] = (rgb[1] * 162 + 128) >> 8;
		rgb[2] = (rgb[2] * 162 + 128) >> 8;
	}
}
