/* Render a consistent three-quarter view in the cached arena page. MD3
 * normals let the studio lighting follow the actual shape of each head. */
typedef struct {
	float x, y, depth, s, t, diffuse, sheen;
} arenaPortraitVertex_t;

static const vec3_t arenaPortraitForward = { 0.9563f, 0.2924f, 0.0f };
static const vec3_t arenaPortraitRight = { -0.2924f, 0.9563f, 0.0f };

static void R_ArenaPortraitBox( int rect[4], const vec3_t u, const vec3_t v ) {
	const refEntity_t *p = &arenaPage.portrait;
	vec3_t lo, hi, point;
	Com_Memset( rect, 0, 4 * sizeof(rect[0]) );
	if ( !p->hModel ) return;
	R_ModelBounds( p->hModel, lo, hi );
	VectorMA( p->origin, lo[1], p->axis[1], point );
	VectorMA( point, hi[2], p->axis[2], point );
	rect[0] = R_ArenaCoordinate( point, u, 0, ARENA_WIDTH );
	rect[1] = R_ArenaCoordinate( point, v, 1, ARENA_HEIGHT );
	VectorMA( p->origin, hi[1], p->axis[1], point );
	VectorMA( point, lo[2], p->axis[2], point );
	rect[2] = R_ArenaCoordinate( point, u, 0, ARENA_WIDTH );
	rect[3] = R_ArenaCoordinate( point, v, 1, ARENA_HEIGHT );
}

static void R_ArenaSampleSkin( const byte *image, int width, int height, float s, float t, float color[4] ) {
	float sx = (s - floorf(s)) * width, sy = (t - floorf(t)) * height;
	const int x = MIN(width - 1, (int)sx), y = MIN(height - 1, (int)sy);
	const int nextX = x == width - 1 ? 0 : x + 1;
	const int nextY = y == height - 1 ? 0 : y + 1;
	const byte *a = image + (y * width + x) * 4;
	const byte *b = image + (y * width + nextX) * 4;
	const byte *c = image + (nextY * width + x) * 4;
	const byte *d = image + (nextY * width + nextX) * 4;
	int i;
	sx -= x;
	sy -= y;
	for ( i = 0; i < 4; ++i ) {
		float top = a[i] + sx * (b[i] - a[i]);
		float bottom = c[i] + sx * (d[i] - c[i]);
		color[i] = top + sy * (bottom - top);
	}
}

static qboolean R_ArenaPortraitTriangle( const arenaPortraitVertex_t *a,
	const arenaPortraitVertex_t *b, const arenaPortraitVertex_t *c, const byte *texture, int w, int h,
	float depth[ARENA_HEIGHT][ARENA_WIDTH], const byte tone[4] ) {
	float dx = b->x - a->x, dy = b->y - a->y, ex = c->x - a->x, ey = c->y - a->y;
	float area = dx * ey - dy * ex;
	int x, y, left, right, top, bottom;
	qboolean painted = qfalse;
	if ( fabs(area) < 0.001f ) return qfalse;
	left = MAX(0, (int)floorf(MIN(a->x, MIN(b->x, c->x))));
	right = MIN(ARENA_WIDTH, (int)ceilf(MAX(a->x, MAX(b->x, c->x))));
	top = MAX(0, (int)floorf(MIN(a->y, MIN(b->y, c->y))));
	bottom = MIN(ARENA_HEIGHT, (int)ceilf(MAX(a->y, MAX(b->y, c->y))));
	for ( y = top; y < bottom; ++y ) {
		for ( x = left; x < right; ++x ) {
			float px = x + 0.5f - a->x, py = y + 0.5f - a->y;
			float bweight = (px * ey - py * ex) / area;
			float cweight = (dx * py - dy * px) / area;
			float aweight = 1.0f - bweight - cweight;
			float z, s, t, diffuse, sheen;
			float src[4];
			byte *dst;
			int col;
			if ( aweight < 0 || bweight < 0 || cweight < 0 ) continue;
			z = aweight * a->depth + bweight * b->depth + cweight * c->depth;
			if ( z <= depth[y][x] ) continue;
			s = aweight * a->s + bweight * b->s + cweight * c->s;
			t = aweight * a->t + bweight * b->t + cweight * c->t;
			R_ArenaSampleSkin( texture, w, h, s, t, src );
			if ( src[3] < 96 ) continue;
			depth[y][x] = z;
			dst = arenaCanvas[y][x];
			diffuse = aweight * a->diffuse + bweight * b->diffuse + cweight * c->diffuse;
			sheen = aweight * a->sheen + bweight * b->sheen + cweight * c->sheen;
			if ( tone[3] ) {
				float luma = (src[0] * .2126f + src[1] * .7152f + src[2] * .0722f);
				/* Lift the bright material while retaining the texture's facial detail
				 * and letting the directional light carry the shadows. */
				float lit = (120.0f + luma * .90f) * diffuse;
				for ( col = 0; col < 3; ++col )
					dst[col] = MIN(255.0f, lit * (.64f + .36f * tone[col] / 255.0f) + sheen);
			} else {
				for ( col = 0; col < 3; ++col ) dst[col] = MIN(255.0f, src[col] * diffuse + sheen);
			}
			painted = qtrue;
		}
	}
	return painted;
}

static const image_t *R_ArenaPortraitMaterial( const char *name, qhandle_t shader ) {
	const skin_t *skin = R_GetSkinByHandle( arenaPage.portrait.customSkin );
	const shader_t *material = R_GetShaderByHandle( shader );
	int i;
	for ( i = 0; skin && i < skin->numSurfaces; ++i ) {
		if ( !Q_stricmp(skin->surfaces[i].name, name) ) {
			material = skin->surfaces[i].shader;
			break;
		}
	}
	if ( material->remappedShader ) material = material->remappedShader;
	for ( i = 0; i < MAX_SHADER_STAGES && material->stages[i]; ++i ) {
		const textureBundle_t *bundle = &material->stages[i]->bundle[0];
		const image_t *image = bundle->image[0];
		if ( image && image->imgName[0] != '*' ) return image;
	}
	return NULL;
}

static qboolean R_ArenaPaintPortrait( const int rect[4], const byte tone[4] ) {
	static float depth[ARENA_HEIGHT][ARENA_WIDTH];
	static arenaPortraitVertex_t points[MD3_MAX_VERTS];
	const model_t *model;
	vec3_t lo, hi, center, span;
	float scale, width, centerX, centerY;
	int i, j, x, y, surfaces;
	qboolean painted = qfalse;
#ifdef OVA_ARENA_GL2
	const mdvSurface_t *mesh;
#else
	const md3Surface_t *mesh;
#endif
	if ( !arenaPage.portrait.hModel || rect[2] <= rect[0] || rect[3] <= rect[1] ) return qfalse;
	model = R_GetModelByHandle( arenaPage.portrait.hModel );
	if ( model->type != MOD_MESH ) return qfalse;
#ifdef OVA_ARENA_GL2
	if ( !model->mdv[0] ) return qfalse;
	mesh = model->mdv[0]->surfaces;
	surfaces = model->mdv[0]->numSurfaces;
#else
	if ( !model->md3[0] ) return qfalse;
	mesh = (const md3Surface_t *)((const byte *)model->md3[0] + model->md3[0]->ofsSurfaces);
	surfaces = model->md3[0]->numSurfaces;
#endif
	R_ModelBounds( arenaPage.portrait.hModel, lo, hi );
	VectorSubtract( hi, lo, span );
	width = fabs(arenaPortraitRight[0]) * span[0] + arenaPortraitRight[1] * span[1];
	if ( width <= 0 || span[2] <= 0 ) return qfalse;
	VectorAdd( hi, lo, center );
	VectorScale( center, .5f, center );
	centerX = (rect[0] + rect[2]) * .5f;
	centerY = (rect[1] + rect[3]) * .5f;
	scale = .96f * MIN((rect[2] - rect[0]) / width, (rect[3] - rect[1]) / span[2]);
	for ( y = MAX(0, rect[1]); y < MIN(ARENA_HEIGHT, rect[3]); ++y )
		for ( x = MAX(0, rect[0]); x < MIN(ARENA_WIDTH, rect[2]); ++x ) depth[y][x] = -FLT_MAX;
	for ( i = 0; i < surfaces; ++i ) {
		const image_t *image;
		byte *texture = NULL;
		int w = 0, h = 0, count, number;
#ifdef OVA_ARENA_GL2
		const mdvVertex_t *verts = mesh->verts;
		const mdvSt_t *uv = mesh->st;
		number = mesh->numShaderIndexes ? mesh->shaderIndexes[0] : 0;
		count = mesh->numIndexes / 3;
#else
		const md3XyzNormal_t *verts = (const md3XyzNormal_t *)((const byte *)mesh + mesh->ofsXyzNormals);
		const md3St_t *uv = (const md3St_t *)((const byte *)mesh + mesh->ofsSt);
		const md3Shader_t *sh = (const md3Shader_t *)((const byte *)mesh + mesh->ofsShaders);
		const md3Triangle_t *triangles = (const md3Triangle_t *)((const byte *)mesh + mesh->ofsTriangles);
		number = mesh->numShaders ? sh->shaderIndex : 0;
		count = mesh->numTriangles;
#endif
		image = R_ArenaPortraitMaterial( mesh->name, number );
		if ( image ) texture = R_OVAArenaReadImage( image->imgName, &w, &h );
		if ( texture && w > 0 && h > 0 && mesh->numVerts <= ARRAY_LEN(points) ) {
			for ( j = 0; j < mesh->numVerts; ++j ) {
				static const vec3_t keyLight = {.76f, -.42f, .49f};
				static const vec3_t fillLight = {.38f, .78f, .47f};
				static const vec3_t halfLight = {.93f, -.07f, .33f};
				const unsigned normal = (unsigned short)verts[j].normal;
				const unsigned lat = (normal >> 8) * (FUNCTABLE_SIZE / 256);
				const unsigned lng = (normal & 255) * (FUNCTABLE_SIZE / 256);
				const unsigned quarter = FUNCTABLE_SIZE / 4;
				const unsigned mask = FUNCTABLE_SIZE - 1;
				vec3_t xyz, n;
				float highlight;
				VectorSet( xyz, verts[j].xyz[0] * MD3_XYZ_SCALE, verts[j].xyz[1] * MD3_XYZ_SCALE,
				           verts[j].xyz[2] * MD3_XYZ_SCALE );
				VectorSubtract( xyz, center, xyz );
				VectorSet( n, tr.sinTable[(lat + quarter) & mask] * tr.sinTable[lng],
				           tr.sinTable[lat] * tr.sinTable[lng], tr.sinTable[(lng + quarter) & mask] );
				points[j].x = centerX + DotProduct(xyz, arenaPortraitRight) * scale;
				points[j].y = centerY - xyz[2] * scale;
				points[j].depth = DotProduct( xyz, arenaPortraitForward );
				points[j].diffuse = .51f + .42f * MAX(0.0f, DotProduct(n, keyLight)) +
				                    .12f * MAX(0.0f, DotProduct(n, fillLight));
				highlight = MAX(0.0f, DotProduct(n, halfLight));
				highlight *= highlight;
				highlight *= highlight;
				points[j].sheen = (tone[3] ? 24.0f : 11.0f) * highlight * highlight;
				points[j].s = uv[j].st[0];
				points[j].t = uv[j].st[1];
			}
			for ( j = 0; j < count; ++j ) {
#ifdef OVA_ARENA_GL2
				int a = mesh->indexes[3*j], b = mesh->indexes[3*j+1], c = mesh->indexes[3*j+2];
#else
				int a = triangles[j].indexes[0], b = triangles[j].indexes[1], c = triangles[j].indexes[2];
#endif
				if ( (unsigned)a >= (unsigned)mesh->numVerts || (unsigned)b >= (unsigned)mesh->numVerts ||
				     (unsigned)c >= (unsigned)mesh->numVerts ) continue;
				if ( !isfinite(points[a].s + points[a].t + points[b].s + points[b].t + points[c].s + points[c].t) )
					continue;
				painted |= R_ArenaPortraitTriangle( &points[a], &points[b], &points[c], texture, w, h, depth, tone );
			}
		}
		if ( texture ) ri.Free( texture );
#ifdef OVA_ARENA_GL2
		++mesh;
#else
		mesh = (const md3Surface_t *)((const byte *)mesh + mesh->ofsEnd);
#endif
	}
	return painted;
}
