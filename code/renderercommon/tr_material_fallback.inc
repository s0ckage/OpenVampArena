/* GL2 material stages declare their type before their image. Keep the base
 * color stage on renderers that do not consume the auxiliary material data.
 */
static qboolean R_LegacyMaterialStage( const char **text, const char **firstToken, qboolean *skip ) {
	const char *type;

	*firstToken = COM_ParseExt( text, qtrue );
	if ( Q_stricmp( *firstToken, "stage" ) )
		return qtrue;

	type = COM_ParseExt( text, qfalse );
	*firstToken = NULL;
	if ( !Q_stricmp( type, "diffuseMap" ) )
		return qtrue;

	if ( Q_stricmp( type, "normalMap" ) && Q_stricmp( type, "bumpMap" ) &&
		 Q_stricmp( type, "normalParallaxMap" ) && Q_stricmp( type, "bumpParallaxMap" ) &&
		 Q_stricmp( type, "specularMap" ) && Q_stricmp( type, "pbrMap" ) &&
		 Q_stricmp( type, "ambientOcclusionMap" ) )
		return qfalse;

	*skip = qtrue;
	return SkipBracedSection( text, 1 );
}
