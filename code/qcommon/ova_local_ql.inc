/* SPDX-License-Identifier: GPL-2.0-or-later */

/* The optional client mount never enters the regular PK3 search or reference
 * lists. Its index contains only the presentation paths supported here. */
#define QL_ARCHIVE_ENTRIES 32768
#define QL_ASSET_BYTES (32 * 1024 * 1024)
#define QL_BONES_LOD_ROOT "ova/ql/lods/bones/"
#define QL_WEAPON_MATERIAL_ROOT QL_MATERIAL_ROOT "wmat/"

static qboolean FS_QLNameSafe( const char *name ) {
	const char *p;

	if ( !*name || name[0] == '/' ||
		strlen( name ) >= MAX_QPATH || strstr( name, ".." ) || strstr( name, "//" ) || strstr( name, "/./" ) ) {
		return qfalse;
	}
	for ( p = name; *p; p++ ) {
		if ( !Q_isalpha( *p ) && !(*p >= '0' && *p <= '9') && !strchr( "/_.-", *p ) ) {
			return qfalse;
		}
	}

	return qtrue;
}

static const char *qlImageExt[] = { "tga", "png", "jpg", "jpeg", "dds" };

static qboolean FS_QLMaterialScript( const char *name ) {
    return !strcmp(name,QL_PLAYER_SHADER_FILE) || !strcmp(name,QL_ROCKET_SHADER_FILE) ||
        (!strcmp(name,"scripts/models3.shader") || !strcmp(name,"scripts/gfx.shader"));
}

static qboolean FS_QLMaterialAsset( const char *name ) {
	if ( FS_QLMaterialScript(name) ) return qtrue;
	return ( !strcmp(name,"gfx/damage/bullet_mrk.jpg") || !strncmp( name, "models/players/", 15 ) ||
        !strncmp(name,"models/ammo/rocket/",sizeof("models/ammo/rocket/")-1) ||
        !strncmp(name,"models/powerups/pop.",sizeof("models/powerups/pop.")-1) ||
        !strncmp(name,"models/powerups/pop2.",sizeof("models/powerups/pop2.")-1) ||
        !strncmp(name,"models/weapons2/",sizeof("models/weapons2/")-1) ||
		!strncmp( name, "textures/effects/", sizeof( "textures/effects/" ) - 1 ) ||
		!strncmp( name, "textures/sfx/", sizeof( "textures/sfx/" ) - 1 ) ||
		!strncmp( name, "textures/base_floor/techfloor2.", sizeof( "textures/base_floor/techfloor2." ) - 1 ) ||
		!strncmp( name, "models/mapobjects/bitch/hologirl2.", sizeof( "models/mapobjects/bitch/hologirl2." ) - 1 ) ) &&
		FS_HasExt( name, qlImageExt, ARRAY_LEN( qlImageExt ) );
}

static qboolean FS_QLWorldShader( const char *name, unsigned long size ) {
	return size <= QL_PLAYER_SHADER_MAX_BYTES && !strncmp( name, "scripts/", sizeof( "scripts/" ) - 1 ) &&
		!strchr( name + sizeof( "scripts/" ) - 1, '/' ) && FS_IsExt( name, ".shader", strlen( name ) ) &&
		strcmp(name,QL_PLAYER_SHADER_FILE);
}

static qboolean FS_QLWorldAssetName( const char *name, unsigned long size ) {
	if ( !strcmp( name, "models/players/ranger/ranger_statue.png" ) ||
		!strcmp( name, "models/players/ranger/ranger_h_statue.png" ) ) {
		return FS_HasExt( name, qlImageExt, ARRAY_LEN( qlImageExt ) ) != NULL;
	}
	if ( FS_QLWorldShader( name, size ) ) return qtrue;
	if ( !strncmp( name, "textures/", 9 ) || !strncmp( name, "env/", 4 ) ||
		!strncmp( name, "levelshots/", 11 ) ) {
		return FS_HasExt( name, qlImageExt, ARRAY_LEN( qlImageExt ) ) != NULL;
	}
	if ( !strncmp( name, "models/mapobjects/", sizeof( "models/mapobjects/" ) - 1 ) ) {
		return FS_HasExt( name, qlImageExt, ARRAY_LEN( qlImageExt ) ) ||
			FS_IsExt( name, ".md3", strlen( name ) ) || FS_IsExt( name, ".skin", strlen( name ) );
	}
	/* Map ambient sounds use both shared and map-specific directories. The
	 * world lookup requires a local map or a matching stock BSP CRC. */
	if ( !strncmp( name, "sound/", 6 ) || !strncmp( name, "music/", 6 ) ) {
		return FS_IsExt( name, ".ogg", strlen( name ) ) || FS_IsExt( name, ".wav", strlen( name ) );
	}
	return !strncmp( name, "maps/", 5 ) && !strchr( name + 5, '/' ) &&
		( FS_IsExt( name, ".bsp", strlen( name ) ) || FS_IsExt( name, ".aas", strlen( name ) ) );
}

static qboolean FS_QLAssetName( const char *name, unsigned long size ) {
	const char *p;

	if ( !size || size > QL_ASSET_BYTES || !FS_QLNameSafe( name ) ) {
		return qfalse;
	}

	if ( FS_QLMaterialAsset( name ) ) {
		return !FS_QLMaterialScript(name) || size <= QL_PLAYER_SHADER_MAX_BYTES;
	}
	if ( FS_QLWorldAssetName( name, size ) ) return qtrue;

	if ( !strncmp( name, "models/players/", 15 ) ) {
		p = strrchr( name, '/' ) + 1;
		if ( !strcmp( p, "animation.cfg" ) ) {
			return size < 20000;
		}
		if ( FS_IsExt( p, ".skin", strlen( p ) ) ) {
			return size <= 64 * 1024;
		}
		return FS_IsExt( p, ".md3", strlen( p ) );
	}
	if ( !strncmp( name, "models/weapons2/", 16 ) || !strncmp( name, "models/ammo/", 12 ) ||
		!strcmp( name, "models/powerups/pop.md3" ) ) {
		return FS_IsExt( name, ".md3", strlen( name ) ) || FS_HasExt( name, qlImageExt, ARRAY_LEN( qlImageExt ) );
	}
	return qfalse;
}

static fileInPack_t *FS_FindQLAsset( const pack_t *pak, const char *name ) {
	fileInPack_t *entry;
	for ( entry = pak->hashTable[FS_HashFileName( name, pak->hashSize )]; entry; entry = entry->next ) {
		if ( !FS_FilenameCompare( entry->name, name ) ) {
			return entry;
		}
	}
	return NULL;
}

/* Identify a usable stock archive without making one character or weapon
 * a prerequisite for all other presentation assets. */
static qboolean FS_QLHasCompletePlayer( const pack_t *pak ) {
	static const char root[] = "models/players/";
	static const char animation[] = "/animation.cfg";
	char modelPart[MAX_QPATH];
	int i;

	for ( i = 0; i < pak->numfiles; i++ ) {
		const char *name = pak->buildBuffer[i].name;
		const char *model, *leaf;
		int prefixLength;

		if ( strncmp( name, root, sizeof( root ) - 1 ) ) continue;
		model = name + sizeof( root ) - 1;
		leaf = strchr( model, '/' );
		if ( !leaf || leaf == model || strcmp( leaf, animation ) ) continue;
		prefixLength = leaf - name;
		Com_sprintf( modelPart, sizeof( modelPart ), "%.*s/lower.md3", prefixLength, name );
		if ( !FS_FindQLAsset( pak, modelPart ) ) continue;
		Com_sprintf( modelPart, sizeof( modelPart ), "%.*s/upper.md3", prefixLength, name );
		if ( !FS_FindQLAsset( pak, modelPart ) ) continue;
		Com_sprintf( modelPart, sizeof( modelPart ), "%.*s/head.md3", prefixLength, name );
		if ( FS_FindQLAsset( pak, modelPart ) ) return qtrue;
	}
	return qfalse;
}

static qboolean FS_QLWeaponLODName( const char *name, size_t length ) {
    return length > 7 && FS_HasQLPrefix( name, "ova/ql/models/weapons2/" ) &&
        ( FS_IsExt( name, "_h0.md3", length ) || FS_IsExt( name, "_h1.md3", length ) ||
          FS_IsExt( name, "_h2.md3", length ) );
}

static qboolean FS_QLHQEntry( const pack_t *stock, const char *name, const unz_file_info *file, const char *binding ) {
	char stockName[MAX_QPATH], expected[64];
	const fileInPack_t *entry;
	size_t len = strlen( name );

	if ( !file->uncompressed_size || file->uncompressed_size > QL_ASSET_BYTES ||
		!FS_QLNameSafe( name ) ||
        !( FS_IsExt( name, "_hq.md3", len ) || FS_QLWeaponLODName( name, len ) ) ) {
		return qfalse;
	}
	if ( !strncmp( name, "ova/ql/models/weapons2/", 23 ) ) {
		name += 7;
		len -= 7;
	} else if ( strncmp( name, "models/players/", 15 ) ) {
		return qfalse;
	}

	Com_sprintf( stockName, sizeof( stockName ), "%.*s.md3", (int)len - 7, name );
	entry = FS_FindQLAsset( stock, stockName );
	if ( !entry ) {
		return qfalse;
	}
	Com_sprintf( expected, sizeof( expected ), "ova-hq-v1:%08lx:%lu", (unsigned long)entry->localCRC, entry->size );
	return !strcmp( expected, binding ) && strlen( expected ) == file->size_file_comment;
}

static qboolean FS_QLWeaponMaterialEntry( const pack_t *stock, const char *name,
	const unz_file_info *file, const char *binding ) {
	const char *weapon, *leaf;
	char model[MAX_QPATH], expected[64];
	const fileInPack_t *source;
	int length;

	if ( !FS_HasQLPrefix( name, QL_WEAPON_MATERIAL_ROOT ) || !FS_QLNameSafe( name ) ||
		!file->uncompressed_size || file->uncompressed_size > 1024 * 1024 )
		return qfalse;
	weapon = name + sizeof( QL_WEAPON_MATERIAL_ROOT ) - 1;
	leaf = strchr( weapon, '/' );
	if ( !leaf || leaf == weapon || strchr( leaf + 1, '/' ) ||
		!( FS_IsExt( leaf, ".shader", strlen( leaf ) ) ||
		   FS_IsExt( leaf, "_n.tga", strlen( leaf ) ) ||
		   FS_IsExt( leaf, "_s.tga", strlen( leaf ) ) ||
		   FS_IsExt( leaf, "_p.tga", strlen( leaf ) ) ||
		   FS_IsExt( leaf, "_a.tga", strlen( leaf ) ) ) )
		return qfalse;
	length = leaf - weapon;
	Com_sprintf( model, sizeof( model ), "models/weapons2/%.*s/%.*s.md3", length, weapon, length, weapon );
	source = FS_FindQLAsset( stock, model );
	if ( !source ) return qfalse;
	Com_sprintf( expected, sizeof( expected ), "ova-wm-v1:%08lx:%lu", (unsigned long)source->localCRC, source->size );
	return !strcmp( expected, binding ) && strlen( expected ) == file->size_file_comment;
}

static qboolean FS_QLBonesLODEntry( const pack_t *stock, const char *name, const char *binding,
                                      unsigned long length ) {
	const char *leaf = name + sizeof( QL_BONES_LOD_ROOT ) - 1;
	const char *part;
	const fileInPack_t *entry;
	char key[MAX_QPATH], expected[64];

	if ( !strcmp( leaf, "upper_2.md3" ) || !strcmp( leaf, "upper_taunt_2.md3" ) ) {
		part = "upper";
	} else if ( !strcmp( leaf, "lower_2.md3" ) ) {
		part = "lower";
	} else if ( !strcmp( leaf, "head_2.md3" ) ) {
		part = "head";
	} else {
		return qfalse;
	}
	Com_sprintf( key, sizeof( key ), "models/players/bones/%s_2.md3", part );
	if ( FS_FindQLAsset( stock, key ) ) return qfalse;
	Com_sprintf( key, sizeof( key ), "models/players/bones/%s_1.md3", part );
	entry = FS_FindQLAsset( stock, key );
	if ( !entry ) return qfalse;
	Com_sprintf( expected, sizeof( expected ), "ova-ql-lod-v1:%08lx:%lu",
		(unsigned long)entry->localCRC, entry->size );
	return !strcmp( binding, expected ) && strlen( expected ) == length;
}

static qboolean FS_QLTauntEntry( const pack_t *stock, const char *name, const unz_file_info *file,
                                    const char *binding ) {
	const char *relative;
	const char *suffix;
	const char *lod;
	const char *part = "upper";
	const fileInPack_t *entry;
	char stockName[MAX_QPATH], expected[64];

	if ( !FS_QLNameSafe( name ) || !file->uncompressed_size || file->uncompressed_size > QL_ASSET_BYTES ) {
		return qfalse;
	}
	if ( !strncmp( name, QL_BONES_LOD_ROOT, sizeof( QL_BONES_LOD_ROOT ) - 1 ) ) {
		return FS_QLBonesLODEntry( stock, name, binding, file->size_file_comment );
	}
	if ( strncmp( name, QL_TAUNT_ROOT, sizeof( QL_TAUNT_ROOT ) - 1 ) ) return qfalse;
	relative = name + sizeof( QL_TAUNT_ROOT ) - 1;
	suffix = strchr( relative, '/' );
	if ( !suffix || suffix == relative ) return qfalse;

	if ( !strcmp( suffix, "/upper_taunt.cfg" ) ) {
		if ( file->uncompressed_size >= 256 ) return qfalse;
		lod = "";
	} else if ( !strcmp( suffix, "/upper_taunt.md3" ) || !strcmp( suffix, "/upper_taunt_hq.md3" ) ) {
		lod = "";
	} else if ( !strcmp( suffix, "/upper_taunt_1.md3" ) ) {
		lod = "_1";
	} else if ( !strcmp( suffix, "/upper_taunt_2.md3" ) ) {
		lod = "_2";
	} else if ( !strcmp( suffix, "/lower_dance.md3" ) || !strcmp( suffix, "/lower_dance_hq.md3" ) ) {
		part = "lower";
		lod = "";
	} else if ( !strcmp( suffix, "/lower_dance_1.md3" ) ) {
		part = "lower";
		lod = "_1";
	} else if ( !strcmp( suffix, "/lower_dance_2.md3" ) ) {
		part = "lower";
		lod = "_2";
	} else {
		return qfalse;
	}
	Com_sprintf( stockName, sizeof( stockName ), "models/players/%.*s/%s%s.md3",
		(int)(suffix - relative), relative, part, lod );
	entry = FS_FindQLAsset( stock, stockName );
	if ( !entry ) return qfalse;
	Com_sprintf( expected, sizeof( expected ), "ova-taunt-v1:%08lx:%lu",
		(unsigned long)entry->localCRC, entry->size );
	return !strcmp( expected, binding ) && strlen( expected ) == file->size_file_comment;
}

/* Authorization is independent of local installation discovery and cache validation.
 * A production Steam provider can return VERIFIED only for an authenticated session. */
qlAccess_t FS_QLAccess( void ) {
#if defined(DEDICATED) || defined(OVA_DISABLE_LOCAL_QL)
	return QL_ACCESS_DENIED;
#elif defined(OVA_QL_OWNER_TEST) && OVA_QL_OWNER_TEST
	return QL_ACCESS_OWNER_TEST;
#else
	return QL_ACCESS_LOCAL_IMPORT;
#endif
}

static qboolean fs_qlCachesSuspended = qtrue;
static qboolean fs_qlMapsEnabled;
static qboolean fs_qlLocalMapActive;
static qboolean fs_qlStockMaterials;
static qboolean fs_qlSupplement;
#define OVA_SUPPLEMENT_PREFIX "ova-mat-"

qboolean FS_QLWorldReady( void ) {
	return FS_QLAccess() != QL_ACCESS_DENIED && fs_localQL &&
		(!fs_qlCachesSuspended || fs_qlMapsEnabled);
}

qboolean FS_QLAssetsReady( void ) {
	return !fs_qlCachesSuspended && FS_QLAccess() != QL_ACCESS_DENIED &&
		fs_localQL && fs_localQLTaunts;
}

qboolean FS_QLHQPlayersReady( void ) {
	return FS_QLAssetsReady() && fs_localQLHQ;
}

static qboolean FS_QLValidateBsp( const void *data, unsigned int size ) {
	const dheader_t *header = data;
	unsigned int i;
	const unsigned int headerSize = sizeof( *header ) + sizeof( lump_t );

	if ( size < headerSize || LittleLong( header->ident ) != BSP_IDENT ||
		LittleLong( header->version ) != BSP_QL_VERSION ) {
		return qfalse;
	}
	// Version 47 retains the seventeen world lumps and adds advertisements.
	for ( i = 0; i <= HEADER_LUMPS; ++i ) {
		const lump_t *lump = (const lump_t *)((const byte *)data +
			offsetof( dheader_t, lumps ) + i * sizeof( lump_t ));
		unsigned int offset = LittleLong( lump->fileofs );
		unsigned int length = LittleLong( lump->filelen );
		if ( offset > size || length > size - offset || ( length && offset < headerSize ) )
			return qfalse;
	}
	return qtrue;
}

qboolean FS_QLLocalMapAvailable( const char *mapname ) {
	char path[MAX_QPATH];
	const size_t prefixLength = sizeof( OVA_QL_LOCAL_MAP_PREFIX ) - 1;

	if ( !FS_QLWorldReady() || !FS_HasQLPrefix( mapname, OVA_QL_LOCAL_MAP_PREFIX ) ||
		!FS_QLNameSafe( mapname ) || strchr( mapname, '/' ) ||
		strlen( mapname ) + sizeof( "maps/.bsp" ) > MAX_QPATH ) {
		return qfalse;
	}
	Com_sprintf( path, sizeof( path ), "maps/%s.bsp", mapname + prefixLength );
	return FS_FindQLAsset( fs_localQL, path ) != NULL;
}

void FS_SetQLLocalMapActive( qboolean active ) {
	fs_qlLocalMapActive = active;
}

qboolean FS_QLLocalMapActive( void ) {
	return fs_qlLocalMapActive;
}

/* Downloaded world material lookups stay inside the Pure-accepted BSP's own PK3. */
static int FS_OpenMapWorldAsset( const char *name, fileHandle_t *file, qboolean uniqueFILE ) {
	char path[MAX_ZPATH];
	fileInPack_t *entry;
	if ( !Q_stricmp(name, "scripts/ova_active_mapworld.shader") )
		Q_strncpyz(path, "mw/world.shader", sizeof(path));
	else {
		if ( !FS_HasExt(name, qlImageExt, ARRAY_LEN(qlImageExt)) &&
			!FS_IsExt(name, ".wav", strlen(name)) && !FS_IsExt(name, ".ogg", strlen(name)) &&
			!FS_IsExt(name, ".md3", strlen(name)) && !FS_IsExt(name, ".skin", strlen(name)) ) return -1;
		if ( Com_sprintf(path, sizeof(path), "mw/%s", name) >= sizeof(path) ) return -1;
	}
	entry = FS_FindQLAsset(fs_mapWorldPak, path);
	if ( !entry ) return -1;
	return file ? FS_OpenFileInPak(file, fs_mapWorldPak, entry, uniqueFILE || fs_mapWorldPak->handleUsed > 0) : entry->size;
}

/* Vote previews can use images from another installed, Pure-approved map
 * or the player's prepared base game installation. Prefer normal files. */
static int FS_OpenVoteLevelshot( const char *name, fileHandle_t *file, qboolean uniqueFILE ) {
	const char *leaf, *ext;
	char world[MAX_ZPATH], bsp[MAX_QPATH];
	searchpath_t *search;
	fileInPack_t *entry;

	if ( !FS_HasQLPrefix( name, "levelshots/" ) || !FS_QLNameSafe( name ) )
		return -1;
	leaf = name + sizeof( "levelshots/" ) - 1;
	ext = strrchr( leaf, '.' );
	if ( !ext || ext == leaf || strchr( leaf, '/' ) ||
	     !FS_HasExt( name, qlImageExt, ARRAY_LEN( qlImageExt ) ) )
		return -1;
	if ( Com_sprintf( world, sizeof( world ), "mw/%s", name ) >= sizeof( world ) ||
	     Com_sprintf( bsp, sizeof( bsp ), "maps/%.*s.bsp", (int)(ext - leaf), leaf ) >= sizeof( bsp ) )
		return -1;
	for ( search = fs_searchpaths; search; search = search->next ) {
		pack_t *pak = search->pack;
		if ( !pak || Q_stricmpn( pak->pakBasename, "map_qlstock_", 12 ) ||
		     !FS_PakIsPure( pak ) || !FS_FindQLAsset( pak, bsp ) )
			continue;
		entry = FS_FindQLAsset( pak, world );
		if ( entry )
			return file ? FS_OpenFileInPak( file, pak, entry, uniqueFILE || pak->handleUsed > 0 ) : entry->size;
	}

	if ( !FS_QLWorldReady() ) return -1;
	entry = FS_FindQLAsset( fs_localQL, name );
	return !entry ? -1 : !file ? entry->size :
		FS_OpenFileInPak( file, fs_localQL, entry, uniqueFILE || fs_localQL->handleUsed > 0 );
}

/* Missing visual resources only. Never supply a BSP, gamecode, sound,
 * configuration or executable from the optional provider. */
static int FS_OpenMapSupplement( const char *name, fileHandle_t *file, qboolean uniqueFILE ) {
	fileInPack_t *entry;
	char path[MAX_QPATH];
	const char *lookup = name;
	if ( FS_HasQLPrefix( name, "levelshots/" ) )
		return FS_OpenVoteLevelshot( name, file, uniqueFILE );
	if ( !fs_qlSupplement || !FS_QLWorldReady() || !FS_QLNameSafe(name) ) return -1;
	if ( FS_HasQLPrefix(name, "scripts/" OVA_SUPPLEMENT_PREFIX) ) {
		Com_sprintf(path, sizeof(path), "scripts/%s", name + sizeof("scripts/" OVA_SUPPLEMENT_PREFIX) - 1);
		if ( !FS_QLWorldShader(path, 0) ) return -1;
		lookup = path;
	} else if ( !(FS_HasQLPrefix(name, "textures/") || FS_HasQLPrefix(name, "env/") ||
			FS_HasQLPrefix(name, "models/mapobjects/")) ||
			!FS_HasExt(name, qlImageExt, ARRAY_LEN(qlImageExt)) ) {
		return -1;
	}
	entry = FS_FindQLAsset(fs_localQL, lookup);
	if ( !entry || !FS_QLWorldAssetName(lookup, entry->size) ) return -1;
	return file ? FS_OpenFileInPak(file, fs_localQL, entry, uniqueFILE || fs_localQL->handleUsed > 0) : entry->size;
}

qboolean FS_SelectQLStockMaterials( const char *mapname, qboolean supplement ) {
	char path[MAX_QPATH];
	fileHandle_t file;
	fileInPack_t *stock;
	int length;
	fs_mapWorldPak = NULL;
	fs_qlStockMaterials = qfalse;
	fs_qlSupplement = qfalse;
	if ( !mapname || !FS_QLNameSafe(mapname) || strchr(mapname, '/') ||
		strlen(mapname) + sizeof("maps/.bsp") > sizeof(path) ) return qfalse;
	Com_sprintf(path, sizeof(path), "maps/%s.bsp", mapname);
	length = FS_FOpenFileRead(path, &file, qtrue);
	if ( length < 0 ) return qfalse;
	if ( fsh[file].pak && !Q_stricmpn(fsh[file].pak->pakBasename, "map_qlstock_", 12) &&
		FS_FindQLAsset(fsh[file].pak, "mw/world.shader") ) fs_mapWorldPak = fsh[file].pak;
	if ( !fs_mapWorldPak && FS_QLWorldReady() && fsh[file].pak ) {
		stock = FS_FindQLAsset(fs_localQL,path);
		if ( stock && (unsigned int)length == stock->size )
			fs_qlStockMaterials = ((unz_s *)fsh[file].handleFiles.file.z)->cur_file_info.crc == stock->localCRC;
		if ( supplement && !stock && !fs_qlLocalMapActive &&
			!Q_stricmpn(fsh[file].pak->pakBasename, "map_", 4) &&
			!FS_OVAPrivateQLPackage(fsh[file].pak->pakBasename) &&
			FS_PakIsPure(fsh[file].pak) )
			fs_qlSupplement = qtrue;
	}
	FS_FCloseFile(file);
	if ( fs_mapWorldPak || fs_qlStockMaterials )
		Com_Printf("Using %s world materials for %s\n", fs_mapWorldPak ? "downloaded" : "local Steam", mapname);
	return fs_qlStockMaterials;
}

static int FS_ListLocalQLMaps( char *buffer, int size ) {
	int i, count = 0;
	const size_t prefixLength = sizeof( OVA_QL_LOCAL_MAP_PREFIX ) - 1;

	if ( !FS_QLWorldReady() ) return 0;
	for ( i = 0; i < fs_localQL->numfiles; ++i ) {
		const char *name = fs_localQL->buildBuffer[i].name;
		const char *leaf = name + 5;
		size_t length;

		if ( strncmp( name, "maps/", 5 ) || !FS_IsExt( name, ".bsp", strlen( name ) ) ||
			strchr( leaf, '/' ) ) {
			continue;
		}
		length = prefixLength + strlen( leaf ) + 1;
		if ( 5 + length > MAX_QPATH ) continue;
		if ( length + 1 > size ) break;
		Com_sprintf( buffer, size, "%s%s", OVA_QL_LOCAL_MAP_PREFIX, leaf );
		buffer += length;
		size -= length;
		*buffer = 0;
		++count;
	}
	return count;
}

static fileInPack_t *FS_FindLocalQLWorldAsset( const char *name ) {
	char path[MAX_QPATH];
	const char *leaf;
	fileInPack_t *entry;

	if ( !FS_QLWorldReady() || !FS_QLNameSafe( name ) ) return NULL;
	if ( FS_HasQLPrefix( name, "levelshots/" OVA_QL_LOCAL_MAP_PREFIX ) ) {
		leaf = name + sizeof( "levelshots/" OVA_QL_LOCAL_MAP_PREFIX ) - 1;
		if ( strchr( leaf, '/' ) ) return NULL;
		Com_sprintf( path, sizeof( path ), "levelshots/%s", leaf );
	} else {
		if ( !fs_qlLocalMapActive && !fs_qlStockMaterials ) return NULL;
		if ( FS_HasQLPrefix( name, "maps/" OVA_QL_LOCAL_MAP_PREFIX ) ) {
			if ( !fs_qlLocalMapActive ) return NULL;
			leaf = name + sizeof( "maps/" OVA_QL_LOCAL_MAP_PREFIX ) - 1;
			if ( strchr( leaf, '/' ) ||
				( !FS_IsExt( leaf, ".bsp", strlen( leaf ) ) && !FS_IsExt( leaf, ".aas", strlen( leaf ) ) ) ) {
				return NULL;
			}
			Com_sprintf( path, sizeof( path ), "maps/%s", leaf );
		} else {
			// Never substitute an unqualified OA BSP or bot navigation file.
			if ( FS_HasQLPrefix( name, "maps/" ) ) return NULL;
			Q_strncpyz( path, name, sizeof( path ) );
		}
	}
	if ( !FS_QLAssetsReady() && (FS_HasQLPrefix( path, "sound/player/" ) ||
	     FS_HasQLPrefix( path, "sound/weapons/" ) || FS_HasQLPrefix( path, "sound/feedback/" )) ) return NULL;
	entry = FS_FindQLAsset( fs_localQL, path );
	return entry && FS_QLWorldAssetName( path, entry->size ) ? entry : NULL;
}

/* Match only decorative images observed in the local QL inventory. The
 * original shader still supplies lighting, blend modes and cloth deformation. */
static const char *FS_QLBrandingReplacement( const char *name ) {
#define OVA_BRANDING "gfx/openvamparena/branding/"
	static const struct { const char *from, *to; } images[] = {
		{ "textures/base_wall/comp3text.tga", OVA_BRANDING "sign_128x128.tga" },
		{ "textures/base_wall/comp3textb.tga", OVA_BRANDING "sign_128x128.tga" },
		{ "textures/base_wall/main_q3abanner.tga", OVA_BRANDING "sign_256x64.tga" },
		{ "textures/base_wall/protobanner.tga", OVA_BRANDING "cloth_128x256.tga" },
		{ "textures/base_wall/protobanner_ow.tga", OVA_BRANDING "cloth_128x128.tga" },
		{ "textures/ct_1997/banner_01.tga", OVA_BRANDING "cloth_128x512.tga" },
		{ "textures/ct_1997/banner_02.tga", OVA_BRANDING "cloth_128x256.tga" },
		{ "textures/ct_ragnarok/curse_banner.tga", OVA_BRANDING "cloth_opaque_128x512.tga" },
		{ "textures/proto2/ql_logo.jpg", OVA_BRANDING "logo_512x256.jpg" },
		{ "textures/proto2/ql_logo_glow.jpg", OVA_BRANDING "logo_glow_512x256.jpg" },
		{ "textures/proto2/ql_logo_glow2.jpg", OVA_BRANDING "logo_glow_256x128.jpg" },
		{ "textures/ql/flat_logo_decal.tga", OVA_BRANDING "logo_decal_512x512.tga" },
		{ "textures/se_gothic/repent_banner_01.tga", OVA_BRANDING "cloth_128x256.tga" },
	};
#undef OVA_BRANDING
	size_t i;
	if ( !fs_qlLocalMapActive || !FS_QLWorldReady() ) return NULL;
	if ( FS_HasQLPrefix( name, OVA_QL_WORLD_IMAGE_PREFIX ) )
		name += sizeof(OVA_QL_WORLD_IMAGE_PREFIX) - 1;
	for ( i = 0; i < ARRAY_LEN(images); ++i )
		if ( !Q_stricmp(name, images[i].from) ) return images[i].to;
	return NULL;
}

static int FS_OpenLocalQLAsset( const char *name, fileHandle_t *file, qboolean uniqueFILE ) {
	pack_t *pak = FS_HasQLPrefix(name, "ova/ql/models/weapons2/") ? fs_localQLWeapons : fs_localQLHQ;
	fileInPack_t *entry = NULL;
	if ( !FS_QLWorldReady() ) return -1;
	if ( !FS_HasQLPrefix( name, "ova/ql/" ) ) {
		if ( !fs_qlLocalMapActive && !fs_qlStockMaterials && !FS_HasQLPrefix( name, "levelshots/" OVA_QL_LOCAL_MAP_PREFIX ) )
			return -1;
		pak = fs_localQL;
		entry = FS_FindLocalQLWorldAsset( name );
		return !entry ? -1 : !file ? entry->size : FS_OpenFileInPak( file, pak, entry, uniqueFILE || pak->handleUsed > 0 );
	}
	if ( !FS_QLAssetsReady() &&
	     !(FS_HasQLPrefix( name, OVA_QL_WORLD_IMAGE_PREFIX ) && (fs_qlLocalMapActive || fs_qlStockMaterials)) ) return -1;
	if ( pak && ( FS_IsExt( name, "_hq.md3", strlen( name ) ) ||
                    FS_QLWeaponLODName( name, strlen( name ) ) ) ) {
		entry = FS_FindQLAsset( pak, name );
		/* Existing private caches bind player companions by stock path. */
		if ( !entry && FS_HasQLPrefix( name, "ova/ql/models/players/" ) )
			entry = FS_FindQLAsset( pak, name + 7 );
	}

	if ( FS_HasQLPrefix( name, QL_TAUNT_ROOT ) || FS_HasQLPrefix( name, QL_BONES_LOD_ROOT ) ) {
		pak = fs_localQLTaunts;
		entry = pak ? FS_FindQLAsset( pak, name ) : NULL;
	} else if ( FS_HasQLPrefix(name, OVA_QL_WORLD_IMAGE_PREFIX) ) {
		pak = fs_localQL;
		name += sizeof(OVA_QL_WORLD_IMAGE_PREFIX) - 1;
		if (!FS_QLWorldReady() || !FS_QLNameSafe(name) ||
		    !FS_HasExt(name, qlImageExt, ARRAY_LEN(qlImageExt)) ||
		    !(FS_HasQLPrefix(name, "textures/") || FS_HasQLPrefix(name, "env/") ||
		      FS_HasQLPrefix(name, "models/mapobjects/"))) return -1;
		entry = FS_FindQLAsset(pak, name);
		/* Legacy maps reference material names that have no identically named
		 * image in QL. Use the local diffuse layer only on the missing-image path. */
		if (!entry) {
			static const struct { const char *material, *image; } fallback[] = {
				{ "textures/gothic_door/archxiandm1dblack", "textures/gothic_door/archxiandm1dblack_pot.jpg" },
				{ "textures/gothic_light/pentagram_light1_10K", "textures/gothic_light/pentagram_light1.jpg" },
				{ "textures/sfx/xflame1", "textures/sfx/flame1.jpg" },
				{ "textures/sfx/flame1_hell", "textures/sfx/flame1.jpg" },
				{ "models/mapobjects/lamplight_y", "textures/effects/envmapmach.jpg" }
			};
			int i;
			for (i = 0; i < ARRAY_LEN(fallback); ++i) {
				size_t n = strlen(fallback[i].material);
				if (!Q_stricmpn(name, fallback[i].material, n) && name[n] == '.' &&
				    !Q_stricmp(name + n, strrchr(fallback[i].image, '.'))) {
					entry = FS_FindQLAsset(pak, fallback[i].image);
					break;
				}
			}
		}
	} else if ( FS_HasQLPrefix( name, QL_WEAPON_MATERIAL_ROOT ) ) {
		pak = fs_localQLWeaponMaterials;
		entry = pak ? FS_FindQLAsset( pak, name ) : NULL;
	} else if ( FS_HasQLPrefix( name, QL_MATERIAL_ROOT ) ) {
		pak = fs_localQL;
		name += sizeof( QL_MATERIAL_ROOT ) - 1;
		entry = FS_QLMaterialAsset( name ) ? FS_FindQLAsset( pak, name ) : NULL;
	} else if ( !entry ) {
		pak = fs_localQL;
		name += 7;
		if ( Q_stricmpn( name, "models/", 7 ) && Q_stricmpn( name, "sound/", 6 ) ) return -1;
		if ( !Q_stricmpn( name, "models/mapobjects/", sizeof( "models/mapobjects/" ) - 1 ) ) return -1;
		entry = FS_FindQLAsset( pak, name );
	}
	if ( !entry ) {
		return -1;
	}
	if ( !file ) {
		return entry->size;
	}
	return FS_OpenFileInPak( file, pak, entry, uniqueFILE || pak->handleUsed > 0 );
}

typedef enum {
	QL_ARCHIVE_STOCK,
	QL_ARCHIVE_HQ,
	QL_ARCHIVE_TAUNTS,
	QL_ARCHIVE_WEAPON_MATERIALS
} qlArchiveKind_t;

static pack_t *FS_IndexQLArchive( const char *path, const pack_t *stock, qlArchiveKind_t kind ) {
	unz_global_info info;
	unz_file_info file;
	unzFile zip;
	pack_t *pak;
	char name[MAX_QPATH], binding[64];
	char *names;
	unsigned int i, hashSize;
	int next;
	FILE *archive = Sys_QLFileOpen( path );
	long bytes;

	if ( !archive ) return NULL;
	if ( fseek( archive, 0, SEEK_END ) || (bytes = ftell( archive )) <= 0 || bytes > 0x7fffffff ||
		fseek( archive, 0, SEEK_SET ) ) {
		fclose( archive );
		return NULL;
	}
	zip = unzOpenStream( archive );
	if ( !zip ) {
		return NULL;
	}
	if ( unzGetGlobalInfo( zip, &info ) != UNZ_OK || !info.number_entry ||
		info.number_entry > ( stock ? 512 : QL_ARCHIVE_ENTRIES ) || unzGoToFirstFile( zip ) != UNZ_OK ) {
		unzClose( zip );
		return NULL;
	}

	hashSize = FS_PakHashSize( info.number_entry );
	pak = Z_TagMalloc( sizeof( *pak ) + hashSize * sizeof( *pak->hashTable ) +
		info.number_entry * ( sizeof( *pak->buildBuffer ) + MAX_QPATH ) + strlen( path ) + 1, TAG_PACK );
	Com_Memset( pak, 0, sizeof( *pak ) + hashSize * sizeof( *pak->hashTable ) );
	pak->handle = zip;
	pak->index = -1;
	pak->hashSize = hashSize;
	pak->hashTable = (fileInPack_t **)( pak + 1 );
	pak->buildBuffer = (fileInPack_t *)( pak->hashTable + hashSize );
	names = (char *)( pak->buildBuffer + info.number_entry );
	pak->pakFilename = names + info.number_entry * MAX_QPATH;
	pak->pakBasename = kind == QL_ARCHIVE_TAUNTS ? "Quake Live taunt cache" :
		stock ? "Quake Live HQ cache" : "Quake Live";
	strcpy( pak->pakFilename, path );

	for ( i = 0; i < info.number_entry; i++ ) {
		fileInPack_t *entry;
		long hash;

		if ( unzGetCurrentFileInfo( zip, &file, name, sizeof( name ), NULL, 0,
			stock ? binding : NULL, stock ? sizeof( binding ) : 0 ) != UNZ_OK ) {
			FS_FreePak( pak );
			return NULL;
		}
		if ( file.size_filename < sizeof( name ) && file.size_filename == strlen( name ) &&
			!( file.flag & 1 ) && ( file.compression_method == 0 || file.compression_method == 8 ) &&
			!strchr( name, '\\' ) && !strchr( name, ':' ) ) {
			FS_ConvertFilename( name );
			qboolean eligible = qfalse;
			if ( !stock ) {
				eligible = FS_QLAssetName( name, file.uncompressed_size ) && !FS_FindQLAsset( pak, name );
			} else if ( file.size_file_comment < sizeof( binding ) && !FS_FindQLAsset( pak, name ) ) {
				if ( kind == QL_ARCHIVE_WEAPON_MATERIALS )
					eligible = FS_QLWeaponMaterialEntry( stock, name, &file, binding );
				else
					eligible = kind == QL_ARCHIVE_TAUNTS ? FS_QLTauntEntry( stock, name, &file, binding ) :
						FS_QLHQEntry( stock, name, &file, binding );
			}
			if ( eligible ) {
				entry = &pak->buildBuffer[pak->numfiles++];
				entry->name = names;
				strcpy( names, name );
				names += file.size_filename + 1;
				entry->size = file.uncompressed_size;
				entry->localCRC = file.crc;
				unzGetCurrentFileInfoPosition( zip, &entry->pos );
				hash = FS_HashFileName( name, hashSize );
				entry->next = pak->hashTable[hash];
				pak->hashTable[hash] = entry;
			}
		}
		next = unzGoToNextFile( zip );
		if ( i + 1 < info.number_entry && next != UNZ_OK ) {
			FS_FreePak( pak );
			return NULL;
		}
	}
	if ( !pak->numfiles || ( !stock && !FS_QLHasCompletePlayer( pak ) ) ) {
		FS_FreePak( pak );
		return NULL;
	}
	return pak;
}

static qboolean FS_QLStockEntryHasHeader( unzFile zip, const char *name, const char *magic ) {
	unz_file_info entry;
	char header[4];
	int length;
	int result;

	if ( unzLocateFile( zip, name, 2 ) != UNZ_OK ||
		unzGetCurrentFileInfo( zip, &entry, NULL, 0, NULL, 0, NULL, 0 ) != UNZ_OK ||
		entry.uncompressed_size < sizeof( header ) || unzOpenCurrentFile( zip ) != UNZ_OK )
		return qfalse;

	length = unzReadCurrentFile( zip, header, sizeof( header ) );
	result = unzCloseCurrentFile( zip );
	return length == sizeof( header ) && result == UNZ_OK && !memcmp( header, magic, sizeof( header ) );
}

qboolean FS_QLStockArchiveReadable( const char *path ) {
	unz_global_info info;
	unz_file_info marker;
	byte buffer[8192];
	unzFile zip = unzOpenStream( Sys_QLFileOpen( path ) );
	qboolean readable = qfalse;

	if ( !zip ) return qfalse;
	if ( unzGetGlobalInfo( zip, &info ) == UNZ_OK && info.number_entry <= QL_ARCHIVE_ENTRIES &&
		unzGoToFirstFile( zip ) == UNZ_OK &&
		unzLocateFile( zip, "models/players/sarge/animation.cfg", 2 ) == UNZ_OK &&
		unzGetCurrentFileInfo( zip, &marker, NULL, 0, NULL, 0, NULL, 0 ) == UNZ_OK &&
		marker.uncompressed_size > 0 && marker.uncompressed_size <= sizeof( buffer ) &&
		marker.compressed_size <= 2 * sizeof( buffer ) &&
		unzOpenCurrentFile( zip ) == UNZ_OK ) {
		const int bytes = unzReadCurrentFile( zip, buffer, (unsigned)marker.uncompressed_size );
		const int result = unzCloseCurrentFile( zip );
		readable = bytes == (int)marker.uncompressed_size && result == UNZ_OK &&
			FS_QLStockEntryHasHeader( zip, "models/players/sarge/lower.md3", "IDP3" ) &&
			FS_QLStockEntryHasHeader( zip, "maps/campgrounds.bsp", "IBSP" );
	}
	unzClose( zip );
	return readable;
}

static qboolean FS_QLCheckInstallation( const char *root, char *installation, int size ) {
	static const char suffix[] = "/baseq3/pak00.pk3";
	char path[MAX_OSPATH];

#ifdef _WIN32
	if ( strlen( root ) < 3 || !Q_isalpha( root[0] ) || root[1] != ':' ||
		( root[2] != '/' && root[2] != '\\' ) ) return qfalse;
#else
	if ( root[0] != '/' ) return qfalse;
#endif
	if ( strlen( root ) + sizeof( suffix ) > size ||
		Com_sprintf( path, sizeof( path ), "%s%s", root, suffix ) >= sizeof( path ) )
		return qfalse;
#ifdef _WIN32
	{
		char *separator;
		for ( separator = path; *separator; ++separator )
			if ( *separator == '\\' ) *separator = '/';
	}
#endif
	if ( Q_stristr( path, "/steamapps/workshop/" ) || !FS_QLStockArchiveReadable( path ) ) return qfalse;
	Q_strncpyz( installation, root, size );
	return qtrue;
}

qboolean FS_QLInstallation( char *installation, int size ) {
	char detected[MAX_OSPATH];

#ifdef _WIN32
	if ( Sys_QLConfiguredPath( "fs_qlPath", detected, sizeof( detected ) ) &&
		FS_QLCheckInstallation( detected, installation, size ) ) return qtrue;
#else
	if ( FS_QLCheckInstallation( Cvar_VariableString( "fs_qlPath" ), installation, size ) ) return qtrue;
#endif
	if ( Sys_QLReadSelection( detected, sizeof( detected ) ) &&
		FS_QLCheckInstallation( detected, installation, size ) ) return qtrue;
	return Sys_QuakeLivePath( detected, sizeof( detected ) ) &&
		FS_QLCheckInstallation( detected, installation, size );
}

qboolean FS_QLSelectInstallation( const char *path ) {
	char validated[MAX_OSPATH];

	if ( !FS_QLCheckInstallation( path, validated, sizeof( validated ) ) ||
		!Sys_QLSaveSelection( validated ) ) return qfalse;
	Cvar_Set( "fs_qlPath", "" );
	return qtrue;
}

void FS_QLSuspendCaches( qboolean suspend ) {
	fs_qlCachesSuspended = suspend;
	/* Reopen a stock archive replaced in place between preparations. */
	if ( fs_localQL && !fs_localQL->handleUsed ) {
		FS_FreePak( fs_localQL );
		fs_localQL = NULL;
	}
	FS_UpdateLocalQLAssets();
}

static void FS_RefreshLocalQLMount( void ) {
	char root[MAX_OSPATH], path[MAX_OSPATH];
	const char *mode = Cvar_VariableString( "ova_assetMode" );
	const qboolean players = !fs_qlCachesSuspended && !Q_stricmp( mode, "ql" );
	const qboolean maps = !Q_stricmp( mode, "ql" ) && Cvar_VariableIntegerValue( "ova_localQLMaps" ) != 0;
	qboolean installed;

	if ( ( fs_localQL && fs_localQL->handleUsed ) || ( fs_localQLHQ && fs_localQLHQ->handleUsed ) ||
		( fs_localQLWeapons && fs_localQLWeapons->handleUsed ) || ( fs_localQLTaunts && fs_localQLTaunts->handleUsed ) ||
		( fs_localQLWeaponMaterials && fs_localQLWeaponMaterials->handleUsed ) ) {
		return;
	}
	fs_qlMapsEnabled = maps;
	/* Refresh replaced caches at renderer startup. */
	if ( fs_localQLTaunts ) {
		FS_FreePak( fs_localQLTaunts );
		fs_localQLTaunts = NULL;
	}
	if ( fs_localQLWeapons ) {
		FS_FreePak( fs_localQLWeapons );
		fs_localQLWeapons = NULL;
	}
	if ( fs_localQLWeaponMaterials ) {
		FS_FreePak( fs_localQLWeaponMaterials );
		fs_localQLWeaponMaterials = NULL;
	}
	if ( fs_localQLHQ ) {
		FS_FreePak( fs_localQLHQ );
		fs_localQLHQ = NULL;
	}
	if ( FS_QLAccess() == QL_ACCESS_DENIED || (!players && !maps) ) {
		if ( FS_QLAccess() == QL_ACCESS_DENIED && !Q_stricmp( mode, "ql" ) )
			Cvar_Set( "ova_assetMode", "oa" );
		if ( fs_localQL ) {
			FS_FreePak( fs_localQL );
			fs_localQL = NULL;
		}
		return;
	}

	installed = FS_QLInstallation( root, sizeof( root ) );
	if ( installed ) {
		Com_sprintf( path, sizeof( path ), "%s/baseq3/pak00.pk3", root );
		FS_ReplaceSeparators( path );
		if ( fs_localQL && strcmp( fs_localQL->pakFilename, path ) ) {
			FS_FreePak( fs_localQL );
			fs_localQL = NULL;
		}
		if ( !fs_localQL ) {
			fs_localQL = FS_IndexQLArchive( path, NULL, QL_ARCHIVE_STOCK );
			if ( fs_localQL ) {
				Com_Printf( "OVA: local Steam assets mounted (%i entries)\n", fs_localQL->numfiles );
			}
		}
		if ( !players ) return;
		if ( fs_localQL && Sys_QLCachePath( root, sizeof( root ) ) ) {
			Com_sprintf( path, sizeof( path ), "%s/players-lod3.pk3", root );
			FS_ReplaceSeparators( path );
			if ( Cvar_VariableIntegerValue( "cl_qlHQReady" ) )
				fs_localQLHQ = FS_IndexQLArchive( path, fs_localQL, QL_ARCHIVE_HQ );
			if ( fs_localQLHQ ) {
				Com_Printf( "OVA: local Steam HQ cache mounted (%i models)\n", fs_localQLHQ->numfiles );
			}
			Com_sprintf(path, sizeof(path), "%s/weapons-lod3.pk3", root);
			FS_ReplaceSeparators(path);
			if (Cvar_VariableIntegerValue("cl_qlHQReady"))
				fs_localQLWeapons = FS_IndexQLArchive(path, fs_localQL, QL_ARCHIVE_HQ);
			Com_sprintf( path, sizeof( path ), "%s/taunts-v1.pk3", root );
			FS_ReplaceSeparators( path );
			fs_localQLTaunts = FS_IndexQLArchive( path, fs_localQL, QL_ARCHIVE_TAUNTS );
			if ( fs_localQLTaunts ) {
				Com_Printf( "OVA: local Steam taunt cache mounted (%i entries)\n", fs_localQLTaunts->numfiles );
				Com_sprintf( path, sizeof( path ), "%s/weapons-materials-v1.pk3", root );
				FS_ReplaceSeparators( path );
				fs_localQLWeaponMaterials = FS_IndexQLArchive( path, fs_localQL, QL_ARCHIVE_WEAPON_MATERIALS );
				if ( fs_localQLWeaponMaterials )
					Com_Printf( "OVA: local Steam weapon materials mounted (%i entries)\n",
						fs_localQLWeaponMaterials->numfiles );
			}
			/* HQ is an optional local upgrade. Stock QL and taunts are a usable mount. */
			if ( fs_localQLTaunts ) return;
			if (fs_localQLWeapons) {
				FS_FreePak(fs_localQLWeapons);
				fs_localQLWeapons = NULL;
			}
			if ( fs_localQLHQ ) {
				FS_FreePak( fs_localQLHQ );
				fs_localQLHQ = NULL;
			}
		}
	}
	/* A failed player import must not leave an old map-only mount active
	 * after falling back to bundled assets. Explicit map-only jobs stay valid. */
	if ( players ) fs_qlMapsEnabled = qfalse;
	if ( fs_localQL && (players || !maps || !installed) ) {
		FS_FreePak( fs_localQL );
		fs_localQL = NULL;
	}
	if ( !players ) return;
	Cvar_Set( "ova_assetMode", "oa" );
	Com_Printf( "OVA: local Steam assets unavailable, using OpenArena\n" );
}

void FS_UpdateLocalQLAssets( void ) {
	FS_RefreshLocalQLMount();
	Cvar_SetIntegerValue( "ova_qlWorldReady", FS_QLWorldReady() );
}
