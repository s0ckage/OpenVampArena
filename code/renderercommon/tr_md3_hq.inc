/* The names inside stock QL weapon MD3s are relative to their original PK3.
 * Resolve those material images through the same namespace as the model. */
static shader_t *R_MD3Material( const char *model, const char *material ) {
	if ( !Q_stricmpn( model, "ova/ql/", 7 ) &&
		!Q_stricmpn( material, "models/", 7 ) &&
		strlen( material ) + 7 < MAX_QPATH ) {
		char path[MAX_QPATH];
		shader_t *shader;

		Com_sprintf( path, sizeof( path ), "ova/ql/%s", material );
		shader = R_FindShader( path, LIGHTMAP_NONE, qtrue );
		if ( !shader->defaultShader ) {
			return shader;
		}
	}
	return R_FindShader( material, LIGHTMAP_NONE, qtrue );
}

static qboolean R_MD3Span( int offset, int count, size_t width, int end ) {
	return offset >= 0 && offset <= end && count >= 0 &&
		(size_t)count <= ( (size_t)end - offset ) / width;
}

/* Stock view hands can use tags alone. Some OpenArena models also keep
 * an empty named surface for a skin slot. Companions require actual meshes. */
static qboolean R_MD3LayoutValid( const md3Header_t *model, int size, qboolean allowEmptyGeometry ) {
	int frames, tags, surfaces, end, offset, tagOffset, i;
	const byte *bytes = (const byte *)model;
	const md3Tag_t *tag;

	if ( size < (int)sizeof( *model ) || LittleLong( model->ident ) != MD3_IDENT ||
		LittleLong( model->version ) != MD3_VERSION ) {
		return qfalse;
	}
	frames = LittleLong( model->numFrames );
	tags = LittleLong( model->numTags );
	surfaces = LittleLong( model->numSurfaces );
	end = LittleLong( model->ofsEnd );
	offset = LittleLong( model->ofsSurfaces );
	tagOffset = LittleLong( model->ofsTags );

	if ( frames < 1 || frames > MD3_MAX_FRAMES || tags < 0 || tags > MD3_MAX_TAGS ||
		surfaces < 0 || surfaces > MD3_MAX_SURFACES || ( !surfaces && ( !allowEmptyGeometry || !tags ) ) ||
		end > size || offset > end ||
		LittleLong( model->ofsFrames ) < (int)sizeof( *model ) ||
		LittleLong( model->ofsFrames ) % 4 || tagOffset % 4 ||
		!R_MD3Span( LittleLong( model->ofsFrames ), frames, sizeof( md3Frame_t ), tagOffset ) ||
		!R_MD3Span( tagOffset, frames * tags, sizeof( md3Tag_t ), offset ) ) {
		return qfalse;
	}
	tag = (const md3Tag_t *)( bytes + tagOffset );
	for ( i = 0; i < frames * tags; ++i, ++tag ) {
		if ( !memchr( tag->name, '\0', sizeof( tag->name ) ) ) {
			return qfalse;
		}
	}

	for ( i = 0; i < surfaces; i++ ) {
		const md3Surface_t *surface;
		const md3Triangle_t *triangles;
		const md3Shader_t *shaders;
		int length, vertices, triangleCount, shaderCount, triangleOffset, shaderOffset, tableEnd, j, k;

		if ( !R_MD3Span( offset, 1, sizeof( *surface ), end ) || offset % 4 ) {
			return qfalse;
		}
		surface = (const md3Surface_t *)( bytes + offset );
		length = LittleLong( surface->ofsEnd );
		vertices = LittleLong( surface->numVerts );
		triangleCount = LittleLong( surface->numTriangles );
		shaderCount = LittleLong( surface->numShaders );
		triangleOffset = LittleLong( surface->ofsTriangles );
		shaderOffset = LittleLong( surface->ofsShaders );
		tableEnd = LittleLong( surface->ofsSt );
		if ( LittleLong( surface->ident ) != MD3_IDENT || LittleLong( surface->numFrames ) != frames ||
			!memchr( surface->name, '\0', sizeof( surface->name ) ) ||
			length < (int)sizeof( *surface ) || length > end - offset ||
			vertices < 0 || vertices >= SHADER_MAX_VERTEXES ||
			triangleCount < 0 || triangleCount >= SHADER_MAX_INDEXES / 3 ||
			( ( !vertices || !triangleCount ) && ( !allowEmptyGeometry || vertices || triangleCount ) ) ||
			shaderCount < 0 || shaderCount > MD3_MAX_SHADERS ||
			triangleOffset < (int)sizeof( *surface ) || shaderOffset < (int)sizeof( *surface ) ||
			triangleOffset > tableEnd || shaderOffset > tableEnd || tableEnd > LittleLong( surface->ofsXyzNormals ) || triangleOffset % 4 || shaderOffset % 4 ||
			tableEnd % 4 || LittleLong( surface->ofsXyzNormals ) % 2 ||
			( triangleOffset == shaderOffset && triangleCount && shaderCount ) ||
			!R_MD3Span( triangleOffset, triangleCount, sizeof( *triangles ),
				triangleOffset < shaderOffset ? shaderOffset : tableEnd ) ||
			!R_MD3Span( shaderOffset, shaderCount, sizeof( *shaders ),
				shaderOffset < triangleOffset ? triangleOffset : tableEnd ) ||
			!R_MD3Span( tableEnd, vertices, sizeof( md3St_t ), LittleLong( surface->ofsXyzNormals ) ) ||
			!R_MD3Span( LittleLong( surface->ofsXyzNormals ), frames * vertices, sizeof( md3XyzNormal_t ), length ) ) {
			return qfalse;
		}
		triangles = (const md3Triangle_t *)( (const byte *)surface + LittleLong( surface->ofsTriangles ) );
		for ( j = 0; j < triangleCount; j++ ) {
			for ( k = 0; k < 3; k++ ) {
				const int index = LittleLong( triangles[j].indexes[k] );
				if ( index < 0 || index >= vertices ) {
					return qfalse;
				}
			}
		}
		shaders = (const md3Shader_t *)( (const byte *)surface + LittleLong( surface->ofsShaders ) );
		for ( j = 0; j < shaderCount; j++ ) {
			if ( !memchr( shaders[j].name, '\0', sizeof( shaders[j].name ) ) ) {
				return qfalse;
			}
		}
		offset += length;
	}

	return offset == end;
}

static qboolean R_MD3CompanionValid( const md3Header_t *model, int size ) {
	return R_MD3LayoutValid( model, size, qfalse );
}

static qboolean R_HQMD3Compatible( const md3Header_t *hq, int size, const md3Header_t *stock, int stockSize ) {
	int tags, stockOffset;

	if ( !R_MD3CompanionValid( hq, size ) || stockSize < (int)sizeof( *stock ) ||
		LittleLong( stock->ident ) != MD3_IDENT || LittleLong( stock->version ) != MD3_VERSION ||
		hq->numFrames != stock->numFrames || hq->numTags != stock->numTags ) {
		return qfalse;
	}
	tags = LittleLong( hq->numFrames ) * LittleLong( hq->numTags );
	stockOffset = LittleLong( stock->ofsTags );
	return R_MD3Span( stockOffset, tags, sizeof( md3Tag_t ), stockSize ) &&
		!memcmp( (const byte *)hq + LittleLong( hq->ofsTags ), (const byte *)stock + stockOffset,
			tags * sizeof( md3Tag_t ) );
}


#define OVA_STOCK_LOD_ROOT "ova/player-lods/"

static qboolean R_IsOAPlayerMD3(const char *name) {
	return !Q_stricmpn( name, "models/players/", sizeof( "models/players/" ) - 1 );
}

/* Compatible stock LODs take precedence. Read extra lower detail levels on
 * model registration only when the selected quality can actually use them. */
static int R_ReadGeneratedPlayerLOD(const char *model, char *path, size_t pathSize, void **buffer) {
	char generated[MAX_QPATH], source[MAX_QPATH];
	void *stock = NULL;
	int size, stockSize;
	qboolean valid;
	size_t len = strlen(path);

	if (r_lodbias->integer <= -2) return -1;
	if (R_IsOAPlayerMD3(model)) {
		if (sizeof(OVA_STOCK_LOD_ROOT) + len > sizeof(generated)) return -1;
		Com_sprintf(generated, sizeof(generated), OVA_STOCK_LOD_ROOT "%s", path);
		Q_strncpyz(source, model, sizeof(source));
	} else if (!Q_stricmpn(model, "ova/ql/models/players/bones/", sizeof("ova/ql/models/players/bones/") - 1) ||
	           !Q_stricmpn(model, "ova/ql/taunts/bones/", sizeof("ova/ql/taunts/bones/") - 1)) {
		const char *leaf = strrchr(path, '/');
		if (!leaf || len < 6 || len >= sizeof(source) || Q_stricmp(path + len - 6, "_2.md3"))
			return -1;
		Com_sprintf(generated, sizeof(generated), "ova/ql/lods/bones/%s", leaf + 1);
		Q_strncpyz(source, path, sizeof(source));
		source[len - 5] = '1';
	} else {
		return -1;
	}

	size = ri.FS_ReadFile(generated, buffer);
	if (!*buffer) return -1;
	stockSize = ri.FS_ReadFile(source, &stock);
	valid = stock && R_HQMD3Compatible(*buffer, size, stock, stockSize);
	if (stock) ri.FS_FreeFile(stock);
	if (!valid) {
		ri.Printf(PRINT_WARNING, "Incompatible player LOD: %s\n", generated);
		ri.FS_FreeFile(*buffer);
		*buffer = NULL;
		return -1;
	}
	Q_strncpyz(path, generated, pathSize);
	ri.Printf(PRINT_DEVELOPER, "MD3 reduced LOD loaded: %s\n", generated);
	return size;
}

static int R_ReadMD3LOD(const char *name, char *path, size_t pathSize, int primaryFrames, void **buffer) {
	int size = ri.FS_ReadFile( path, buffer );
	if ( *buffer && primaryFrames > 0 && size >= (int)sizeof( md3Header_t ) &&
		 LittleLong( ((const md3Header_t *)*buffer)->numFrames ) != primaryFrames ) {
		ri.Printf( PRINT_DEVELOPER, "MD3 LOD animation table differs from primary: %s\n", path );
		ri.FS_FreeFile( *buffer );
		*buffer = NULL;
	}
	if ( !*buffer ) {
		size = R_ReadGeneratedPlayerLOD( name, path, pathSize, buffer );
	}
	return size;
}

static qboolean R_IsLocalWeaponMD3( const char *name ) {
	return !Q_stricmpn( name, "ova/ql/models/weapons2/", sizeof( "ova/ql/models/weapons2/" ) - 1 ) ||
        !Q_stricmpn( name, "models/ova/oa/", sizeof( "models/ova/oa/" ) - 1 ) ||
        !Q_stricmpn( name, "models/ova/weapons/", sizeof( "models/ova/weapons/" ) - 1 );
}

static struct ovaIntegratedTaunt_s *R_RegisterIntegratedTaunt(const char *name,
	const md3Header_t *stock, int stockSize);

#include "tr_player_stability.inc"

static qboolean R_RegisterHQMD3( model_t *mod, const char *name ) {
	char stem[MAX_QPATH], path[MAX_QPATH];
	void *hq = NULL, *stock = NULL;
	int size, stockSize;
	qboolean loaded = qfalse;

	if ( ( mod->qlWeaponLods ? ( !r_weaponEnhancement->integer || r_lodbias->integer > -2 ) : r_lodbias->integer > -3 ) ||
		( Q_stricmpn( name, "models/players/", 15 ) &&
		  Q_stricmpn( name, "ova/ql/models/players/", sizeof( "ova/ql/models/players/" ) - 1 ) &&
		  !mod->qlWeaponLods &&
		  Q_stricmpn( name, "ova/ql/taunts/", sizeof( "ova/ql/taunts/" ) - 1 ) ) ||
		strlen( name ) + 3 >= sizeof( path ) || Q_stricmp( COM_GetExtension( name ), "md3" ) ) {
		return qfalse;
	}
	COM_StripExtension( name, stem, sizeof( stem ) );
	Com_sprintf( path, sizeof( path ), "%s_hq.md3", stem );
	size = ri.FS_ReadRendererFile( path, &hq, 64 * 1024 * 1024 );
	if ( !hq ) {
		return qfalse;
	}
	stockSize = ri.FS_ReadRendererFile( name, &stock, 64 * 1024 * 1024 );
	if ( stock && R_HQMD3Compatible( hq, size, stock, stockSize ) ) {
		mod->integratedTaunts[MD3_HQ_LOD] = R_RegisterIntegratedTaunt( path, hq, size );
        if (R_MD3LayoutValid(stock, stockSize, qtrue))
            R_StabilizePlayer(name, hq, stock);
        loaded = R_LoadMD3( mod, MD3_HQ_LOD, hq, size, path );
	}
	if ( stock ) {
		ri.Free( stock );
	}
	ri.Free( hq );
	if ( loaded ) {
		ri.Printf( PRINT_DEVELOPER, "MD3 HQ loaded: %s for %s\n", path, name );
	} else {
		ri.Printf( PRINT_WARNING, "MD3 HQ rejected: %s; using stock LODs\n", path );
	}
	return loaded;
}
