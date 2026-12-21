/* Local Steam player and rocket materials, shared by all renderers.
 * Keep their definitions separate from the ordinary map shader index. */
#define QL_MATERIAL_FILE "ova/ql/materials/scripts/models_players.shader"
#define QL_MATERIAL_PREFIX "ova/ql/materials/"
#define QL_MATERIAL_BUCKETS 256
#define QL_MATERIAL_LIMIT 1024
#define QL_MATERIAL_MAX_BYTES (256 * 1024)

typedef struct {
	const char *name;
	const char *body;
	int next;
} qlMaterial_t;

static qlMaterial_t qlMaterials[QL_MATERIAL_LIMIT];
static int qlMaterialHeads[QL_MATERIAL_BUCKETS];
static int qlMaterialCount;
static qboolean qlMaterialIndexAvailable;
static void R_LoadQLMaterials(void);
static int R_LoadQLMaterialFile( const char *file, int count );

static qboolean R_IsRocketExhaust(const char *name) {
    return !Q_stricmp(name,"ova/rflame1") || !Q_stricmp(name,"ova/rflame2") ||
        !Q_stricmp(name,"ova/rthrust") || !Q_stricmp(name,"ova/ql/models/ammo/rocket/rockflar") ||
        !Q_stricmp(name,"ova/ql/models/ammo/rocket/rockfls1") || !Q_stricmp(name,"ova/ql/models/ammo/rocket/rockfls2");
}
static qboolean R_QLPlayerMaterial( const char *name ) {
	return !Q_stricmp(name,"gfx/damage/bullet_mrk") || !Q_stricmpn( name, "models/players/", sizeof( "models/players/" ) - 1 ) ||
        !Q_stricmp(name,"models/powerups/pop") || !Q_stricmp(name,"models/powerups/pop2") ||
        !Q_stricmpn(name,"models/weapons2/",sizeof("models/weapons2/")-1) ||
        !Q_stricmpn(name,"models/ammo/rocket/",sizeof("models/ammo/rocket/")-1);
}

static const char *R_FindQLMaterial( const char *name ) {
	int index;

	if ( Q_stricmpn( name, "ova/ql/", 7 ) || !R_QLPlayerMaterial( name + 7 ) ) {
		return NULL;
	}
	/* The private provider can finish validating after renderer startup. */
	if (!qlMaterialIndexAvailable && ri.FS_ReadFile(QL_MATERIAL_FILE, NULL) > 0) {
		R_LoadQLMaterials();
	}
	name += 7;
#ifdef OVA_QL_ADVANCED_WEAPON_MATERIALS
	if ( r_weaponEnhancement->integer && r_lodbias->integer <= -2 && !Q_stricmpn( name, "models/weapons2/", 16 ) &&
		strlen( name + 16 ) + sizeof( QL_MATERIAL_PREFIX "wmat/.shader" ) <= MAX_QPATH ) {
		char file[MAX_QPATH];
		Com_sprintf( file, sizeof( file ), QL_MATERIAL_PREFIX "wmat/%s.shader", name + 16 );
		qlMaterialCount = R_LoadQLMaterialFile( file, qlMaterialCount );
	}
#endif
	for ( index = qlMaterialHeads[generateHashValue( name, QL_MATERIAL_BUCKETS )];
		index; index = qlMaterials[index - 1].next ) {
		const qlMaterial_t *material = &qlMaterials[index - 1];
		const char *p = material->name;
		if ( !Q_stricmp( COM_ParseExt( &p, qtrue ), name ) ) return material->body;
	}
	return NULL;
}

/* The normal parser also accepts global sky controls and video maps.
 * Local player materials only use surface and image-stage commands. */
static qboolean R_QLMaterialCommand( const char *token, qboolean stage ) {
	static const char *const surfaceCommands[] = {
		"polygonOffset", "cull", "deformVertexes", "nopicmip", "novlcollapse", "sort", "surfaceparm"
	};
	static const char *const stageCommands[] = {
		"alphaFunc", "alphaGen", "animMap", "blendFunc", "clampmap",
		"depthWrite", "map", "rgbGen", "tcGen", "tcMod", "stage"
	};
	const char *const *commands = stage ? stageCommands : surfaceCommands;
	int i, count = stage ? ARRAY_LEN( stageCommands ) : ARRAY_LEN( surfaceCommands );

	for ( i = 0; i < count; ++i )
		if ( !Q_stricmp( token, commands[i] ) ) return qtrue;
	return qfalse;
}

static int R_LoadQLMaterialFile( const char *file, int count ) {
	void *buffer = NULL;
	char *text;
	const char *p;
	int size;

	size = ri.FS_ReadFile( file, NULL );
	if ( size <= 0 || size > QL_MATERIAL_MAX_BYTES ) return count;
	if ( ri.FS_ReadFile( file, &buffer ) != size ) {
		if ( buffer ) ri.FS_FreeFile( buffer );
		return count;
	}
	if ( memchr( buffer, 0, size ) ) {
		ri.FS_FreeFile( buffer );
		return count;
	}
	text = ri.Hunk_Alloc( size + 1, h_low );
	Com_Memcpy( text, buffer, size + 1 );
	ri.FS_FreeFile( buffer );
	p = text;

	while ( p && *p && count < QL_MATERIAL_LIMIT ) {
		const char *name = p;
		const char *token = COM_ParseExt( &p, qtrue );
		const char *body = p;
		int hash = -1;

		if ( !*token ) break;
		if ( R_QLPlayerMaterial( token ) && strlen( token ) < MAX_QPATH )
			hash = generateHashValue( token, QL_MATERIAL_BUCKETS );
		if ( strcmp( COM_ParseExt( &p, qtrue ), "{" ) ) break;
		if ( !SkipBracedSection( &p, 1 ) ) break;
		if ( hash >= 0 ) {
			qlMaterials[count].name = name;
			qlMaterials[count].body = body;
			qlMaterials[count].next = qlMaterialHeads[hash];
			qlMaterialHeads[hash] = ++count;
		}
	}

	return count;
}

static void R_LoadQLMaterials(void) {
    int count;
    Com_Memset(qlMaterialHeads,0,sizeof(qlMaterialHeads));
    qlMaterialIndexAvailable = ri.FS_ReadFile(QL_MATERIAL_FILE,NULL)>0;
    count=R_LoadQLMaterialFile(QL_MATERIAL_FILE,0);
    count=R_LoadQLMaterialFile("ova/ql/materials/scripts/gfx.shader",count);
    count=R_LoadQLMaterialFile("ova/ql/materials/scripts/models.shader",count);
    qlMaterialCount=R_LoadQLMaterialFile("ova/ql/materials/scripts/models3.shader",count);
    ri.Printf(PRINT_DEVELOPER,"OVA: indexed %d local Steam model materials\n",qlMaterialCount);
}

static const char *R_QLStageImage( const char *name, qboolean local, char path[MAX_QPATH] ) {
	if ( !local ) return name;
	if ( strlen( name ) + sizeof( QL_MATERIAL_PREFIX ) > MAX_QPATH ) return "";
	Com_sprintf( path, MAX_QPATH, "%s%s", QL_MATERIAL_PREFIX, name );
	return path;
}
