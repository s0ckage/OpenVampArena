/* A declared emission layer uses the existing additive draw path. */
static qboolean R_ReadNamedMaterialStage( const char **text, const char *name ) {
	const char *next = *text;
	const char *token = COM_ParseExt( &next, qtrue );
	if ( Q_stricmp( token, "stage" ) )
		return qfalse;
	token = COM_ParseExt( &next, qfalse );
	if ( Q_stricmp( token, name ) )
		return qfalse;
	*text = next;
	return qtrue;
}

#define EMISSIVE_BLEND_BITS (GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE)
#define EMISSIVE_REPLACED_BITS (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS | GLS_DEPTHMASK_TRUE)
