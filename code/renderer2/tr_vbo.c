/*
===========================================================================
Copyright (C) 2007-2009 Robert Beckebans <trebor_7@users.sourceforge.net>

This file is part of XreaL source code.

XreaL source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

XreaL source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with XreaL source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// tr_vbo.c
#include "tr_local.h"

static vao_t *hudStreamVao;

enum { TESS_STREAM_PAGES = 3, TESS_STREAM_VERTICES = 32768, TESS_STREAM_INDICES = 49152 };
typedef struct {
	GLsync retired;
	qboolean unavailable;
} tessPage_t;
enum { HUD_STREAM_VERTICES = 8192, HUD_STREAM_INDICES = 12288 };
#define HUD_STREAM_ATTRIBUTES (ATTR_POSITION | ATTR_NORMAL | ATTR_TEXCOORD | ATTR_COLOR)

typedef struct {
	vao_t *vao;
	byte *mapped;
	unsigned int attributes, enabled;
	int vertexCapacity, indexCapacity, vertexes, indexes;
} tessUpload_t;

static struct {
	tessUpload_t world, hud;
	tessPage_t pages[TESS_STREAM_PAGES];
	int page, next;
	qboolean tried;
} tessStream;


void R_VaoPackTangent(int16_t *out, vec4_t v)
{
	out[0] = v[0] * 32767.0f + (v[0] > 0.0f ? 0.5f : -0.5f);
	out[1] = v[1] * 32767.0f + (v[1] > 0.0f ? 0.5f : -0.5f);
	out[2] = v[2] * 32767.0f + (v[2] > 0.0f ? 0.5f : -0.5f);
	out[3] = v[3] * 32767.0f + (v[3] > 0.0f ? 0.5f : -0.5f);
}

void R_VaoPackNormal(int16_t *out, vec3_t v)
{
	out[0] = v[0] * 32767.0f + (v[0] > 0.0f ? 0.5f : -0.5f);
	out[1] = v[1] * 32767.0f + (v[1] > 0.0f ? 0.5f : -0.5f);
	out[2] = v[2] * 32767.0f + (v[2] > 0.0f ? 0.5f : -0.5f);
	out[3] = 0;
}

void R_VaoPackColor(uint16_t *out, const vec4_t c)
{
	out[0] = c[0] * 65535.0f + 0.5f;
	out[1] = c[1] * 65535.0f + 0.5f;
	out[2] = c[2] * 65535.0f + 0.5f;
	out[3] = c[3] * 65535.0f + 0.5f;
}

void R_VaoUnpackTangent(vec4_t v, const int16_t *pack)
{
	v[0] = pack[0] / 32767.0f;
	v[1] = pack[1] / 32767.0f;
	v[2] = pack[2] / 32767.0f;
	v[3] = pack[3] / 32767.0f;
}

void R_VaoUnpackNormal(vec3_t v, int16_t *pack)
{
	v[0] = pack[0] / 32767.0f;
	v[1] = pack[1] / 32767.0f;
	v[2] = pack[2] / 32767.0f;
}


void Vao_SetVertexPointers(vao_t *vao)
{
	int attribIndex;

	// set vertex pointers
	for (attribIndex = 0; attribIndex < ATTR_INDEX_COUNT; attribIndex++)
	{
		uint32_t attribBit = 1 << attribIndex;
		vaoAttrib_t *vAtb = &vao->attribs[attribIndex];

		if (vAtb->enabled)
		{
			qglVertexAttribPointer(attribIndex, vAtb->count, vAtb->type, vAtb->normalized, vAtb->stride, BUFFER_OFFSET(vAtb->offset));
			if (glRefConfig.vertexArrayObject || !(glState.vertexAttribsEnabled & attribBit))
				qglEnableVertexAttribArray(attribIndex);

			if (!glRefConfig.vertexArrayObject || vao == tess.vao)
				glState.vertexAttribsEnabled |= attribBit;
		}
		else
		{
			// don't disable vertex attribs when using vertex array objects
			// Vao_SetVertexPointers is only called during init when using VAOs, and vertex attribs start disabled anyway
			if (!glRefConfig.vertexArrayObject && (glState.vertexAttribsEnabled & attribBit))
				qglDisableVertexAttribArray(attribIndex);

			if (!glRefConfig.vertexArrayObject || vao == tess.vao)
				glState.vertexAttribsEnabled &= ~attribBit;
		}
	}
}

/*
============
R_CreateVao
============
*/
vao_t *R_CreateVao(const char *name, byte *vertexes, int vertexesSize, byte *indexes, int indexesSize, vaoUsage_t usage)
{
	vao_t          *vao;
	int				glUsage;

	switch (usage)
	{
		case VAO_USAGE_STATIC:
			glUsage = GL_STATIC_DRAW;
			break;

		case VAO_USAGE_DYNAMIC_SHARED:
		case VAO_USAGE_DYNAMIC:
			glUsage = GL_DYNAMIC_DRAW;
			break;

		default:
			Com_Error(ERR_FATAL, "bad vaoUsage_t given: %i", usage);
			return NULL;
	}

	if(strlen(name) >= MAX_QPATH)
	{
		ri.Error(ERR_DROP, "R_CreateVao: \"%s\" is too long", name);
	}

	if ( tr.numVaos == MAX_VAOS ) {
		ri.Error( ERR_DROP, "R_CreateVao: MAX_VAOS hit");
	}

	R_IssuePendingRenderCommands();

	vao = tr.vaos[tr.numVaos] = ri.Hunk_Alloc(sizeof(*vao), h_low);
	tr.numVaos++;

	memset(vao, 0, sizeof(*vao));

	Q_strncpyz(vao->name, name, sizeof(vao->name));


	if (glRefConfig.vertexArrayObject)
	{
		qglGenVertexArrays(1, &vao->vao);
		qglBindVertexArray(vao->vao);
	}


	vao->vertexesSize = vertexesSize;

	qglGenBuffers(1, &vao->vertexesVBO);

	qglBindBuffer(GL_ARRAY_BUFFER, vao->vertexesVBO);
	vao->indexesSize = indexesSize;
	if (usage == VAO_USAGE_DYNAMIC_SHARED)
	{
		qglBufferData(GL_ARRAY_BUFFER, vertexesSize + indexesSize, NULL, glUsage);
		vao->indexesIBO = vao->vertexesVBO;
		qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, vao->indexesIBO);
	}
	else
	{
		qglBufferData(GL_ARRAY_BUFFER, vertexesSize, vertexes, glUsage);
		qglGenBuffers(1, &vao->indexesIBO);
		qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, vao->indexesIBO);
		qglBufferData(GL_ELEMENT_ARRAY_BUFFER, indexesSize, indexes, glUsage);
	}


	glState.currentVao = vao;

	GL_CheckErrors();

	return vao;
}

/*
 * BSP vertices and indices are immutable after map loading. Upload each
 * surface once and keep its index range for material batches built per view.
 */
static srfBspSurface_t *R_WorldVaoSurface(const msurface_t *surface)
{
	switch (*surface->data)
	{
		case SF_FACE:
		case SF_GRID:
		case SF_TRIANGLES:
			return (srfBspSurface_t *)surface->data;
		default:
			return NULL;
	}
}

void R_CreateWorldVao(world_t *world)
{
	int i, j, vertexBase, indexBase;
	int64_t numVerts = 0, numIndexes = 0;
	srfVert_t *verts;
	glIndex_t *indexes;
	vao_t *vao;
	static const struct {
		int index, count, offset;
		GLenum type;
		GLboolean normalized;
	} layout[] = {
		{ ATTR_INDEX_POSITION,       3, offsetof(srfVert_t, xyz),      GL_FLOAT,          GL_FALSE },
		{ ATTR_INDEX_TEXCOORD,       2, offsetof(srfVert_t, st),       GL_FLOAT,          GL_FALSE },
		{ ATTR_INDEX_LIGHTCOORD,     2, offsetof(srfVert_t, lightmap), GL_FLOAT,          GL_FALSE },
		{ ATTR_INDEX_NORMAL,         4, offsetof(srfVert_t, normal),   GL_SHORT,          GL_TRUE },
		{ ATTR_INDEX_TANGENT,        4, offsetof(srfVert_t, tangent),  GL_SHORT,          GL_TRUE },
		{ ATTR_INDEX_LIGHTDIRECTION, 4, offsetof(srfVert_t, lightdir), GL_SHORT,          GL_TRUE },
		{ ATTR_INDEX_COLOR,          4, offsetof(srfVert_t, color),    GL_UNSIGNED_SHORT, GL_TRUE },
	};

	for (i = 0; i < world->numsurfaces; ++i)
	{
		const srfBspSurface_t *surface = R_WorldVaoSurface(&world->surfaces[i]);
		if (surface && surface->numVerts > 0 && surface->numIndexes > 0)
		{
			numVerts += surface->numVerts;
			numIndexes += surface->numIndexes;
		}
	}

	if (!numIndexes)
		return;
	if (numVerts > INT_MAX / sizeof(*verts) || numIndexes > INT_MAX / sizeof(*indexes))
		ri.Error(ERR_DROP, "World geometry exceeds the GL2 buffer size limit");

	verts = ri.Malloc(numVerts * sizeof(*verts));
	indexes = ri.Malloc(numIndexes * sizeof(*indexes));
	vertexBase = 0;
	indexBase = 0;

	for (i = 0; i < world->numsurfaces; ++i)
	{
		srfBspSurface_t *surface = R_WorldVaoSurface(&world->surfaces[i]);
		if (!surface || surface->numVerts <= 0 || surface->numIndexes <= 0)
			continue;

		surface->firstWorldIndex = indexBase;
		Com_Memcpy(verts + vertexBase, surface->verts, surface->numVerts * sizeof(*verts));
		for (j = 0; j < surface->numIndexes; ++j)
			indexes[indexBase++] = vertexBase + surface->indexes[j];
		vertexBase += surface->numVerts;
	}

	vao = R_CreateVao("World geometry", (byte *)verts, vertexBase * sizeof(*verts),
		(byte *)indexes, indexBase * sizeof(*indexes), VAO_USAGE_STATIC);
	ri.Free(indexes);
	ri.Free(verts);

	for (i = 0; i < ARRAY_LEN(layout); ++i)
	{
		vaoAttrib_t *attr = &vao->attribs[layout[i].index];
		attr->enabled = 1;
		attr->count = layout[i].count;
		attr->type = layout[i].type;
		attr->normalized = layout[i].normalized;
		attr->offset = layout[i].offset;
		attr->stride = sizeof(srfVert_t);
	}

	Vao_SetVertexPointers(vao);
	world->vao = vao;
}

/*
============
R_BindVao
============
*/
void R_BindVao(vao_t * vao)
{
	if(!vao)
	{
		//R_BindNullVao();
		ri.Error(ERR_DROP, "R_BindVao: NULL vao");
		return;
	}

	if(glState.currentVao != vao)
	{
		glState.currentVao = vao;

		glState.vertexAttribsInterpolation = 0;
		glState.vertexAnimation = qfalse;
		backEnd.pc.c_vaoBinds++;

		if (glRefConfig.vertexArrayObject)
		{
			qglBindVertexArray(vao->vao);

			// Intel Graphics doesn't save GL_ELEMENT_ARRAY_BUFFER binding with VAO binding.
			if (glRefConfig.intelGraphics || vao == tess.vao)
				qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, vao->indexesIBO);

			// The streaming VAOs upload through GL_ARRAY_BUFFER.
			if (vao == tess.vao || vao == hudStreamVao || vao == tessStream.world.vao || vao == tessStream.hud.vao)
				qglBindBuffer(GL_ARRAY_BUFFER, vao->vertexesVBO);
		}
		else
		{
			qglBindBuffer(GL_ARRAY_BUFFER, vao->vertexesVBO);
			qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, vao->indexesIBO);

			// tess VAO doesn't have vertex pointers set until data is uploaded
			if (vao != tess.vao)
				Vao_SetVertexPointers(vao);
		}
	}
}

/*
============
R_BindNullVao
============
*/
void R_BindNullVao(void)
{
//	GLimp_LogComment("--- R_BindNullVao ---\n");

	if(glState.currentVao)
	{
		if (glRefConfig.vertexArrayObject)
		{
			qglBindVertexArray(0);

			// why you no save GL_ELEMENT_ARRAY_BUFFER binding, Intel?
			if (1) qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
		}
		else
		{
			qglBindBuffer(GL_ARRAY_BUFFER, 0);
			qglBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
		}
		glState.currentVao = NULL;
	}

	GL_CheckErrors();
}


static void R_InitPortraitDepthVao( void ) {
	float vertices[][5] = {
		{ -1, -1, 1, 0, 0 }, { 1, -1, 1, 1, 0 },
		{ 1, 1, 1, 1, 1 }, { -1, 1, 1, 0, 1 }
	};
	glIndex_t indexes[] = { 0, 1, 2, 0, 2, 3 };
	vao_t *vao = R_CreateVao( "HUD portrait depth", (byte *)vertices, sizeof(vertices),
		(byte *)indexes, sizeof(indexes), VAO_USAGE_STATIC );
	vaoAttrib_t *position = &vao->attribs[ATTR_INDEX_POSITION];
	vaoAttrib_t *texcoord = &vao->attribs[ATTR_INDEX_TEXCOORD];

	position->enabled = texcoord->enabled = 1;
	position->type = texcoord->type = GL_FLOAT;
	position->count = 3;
	texcoord->count = 2;
	position->stride = texcoord->stride = sizeof(vertices[0]);
	texcoord->offset = 3 * sizeof(float);
	Vao_SetVertexPointers( vao );
	tr.portraitDepthVao = vao;
}

/* The HUD uses position, normal, UV and color from the same tessellation arrays as
 * the general uploader. Its index region follows those attribute planes. */
static void R_InitHudStreamVao( int indexesSize )
{
	static const int attributes[] = { ATTR_INDEX_POSITION, ATTR_INDEX_NORMAL, ATTR_INDEX_TEXCOORD, ATTR_INDEX_COLOR };
	int i, offset = 0, vertexesSize = 0;

	hudStreamVao = NULL;
	if (!glRefConfig.vertexArrayObject || !qglMapBufferRange || !qglUnmapBuffer)
		return;

	for (i = 0; i < ARRAY_LEN(attributes); ++i)
		vertexesSize += tess.vao->attribs[attributes[i]].stride * SHADER_MAX_VERTEXES;
	hudStreamVao = R_CreateVao("HUD stream", NULL, vertexesSize, NULL, indexesSize,
		VAO_USAGE_DYNAMIC_SHARED);

	for (i = 0; i < ARRAY_LEN(attributes); ++i)
	{
		vaoAttrib_t *attribute = &hudStreamVao->attribs[attributes[i]];
		*attribute = tess.vao->attribs[attributes[i]];
		attribute->offset = offset;
		offset += attribute->stride * SHADER_MAX_VERTEXES;
	}
	Vao_SetVertexPointers(hudStreamVao);
}

/* Static attribute planes address all pages. Local batch indices remain unchanged. */
static void R_InitPersistentTessUpload(tessUpload_t *upload, const char *name,
	unsigned int attributes, int pageVertexes, int pageIndexes)
{
	const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
	const int totalVertexes = TESS_STREAM_PAGES * pageVertexes;
	const int indexBytes = TESS_STREAM_PAGES * pageIndexes * sizeof(glIndex_t);
	int i, vertexBytes = 0;
	vao_t *vao;

	/* User shaders can depend on batch-local gl_VertexID values. */
	if (r_externalGLSL->integer || !glRefConfig.vertexArrayObject ||
		!qglMapBufferRange || !qglUnmapBuffer || !qglBufferStorage || !qglFenceSync || !qglClientWaitSync || !qglDeleteSync ||
		!qglDrawElementsBaseVertex)
		return;

	/* Reserve the VAO through the existing renderer registry. */
	vao = R_CreateVao(name, NULL, 0, NULL, 0, VAO_USAGE_DYNAMIC_SHARED);
	for (i = 0; i < ATTR_INDEX_COUNT; ++i)
	{
		vaoAttrib_t *attribute = &vao->attribs[i];
		if (!(attributes & (1u << i)) || !tess.vao->attribs[i].enabled)
			continue;
		*attribute = tess.vao->attribs[i];
		attribute->offset = vertexBytes;
		vertexBytes += attribute->stride * totalVertexes;
		upload->attributes |= 1u << i;
	}
	qglBufferStorage(GL_ARRAY_BUFFER, vertexBytes + indexBytes, NULL, flags);
	if (qglGetError() == GL_NO_ERROR)
		upload->mapped = qglMapBufferRange(GL_ARRAY_BUFFER, 0, vertexBytes + indexBytes, flags);
	if (!upload->mapped)
	{
		(void)qglGetError();
		ri.Printf(PRINT_WARNING, "Persistent GL2 %s unavailable. Using batch uploads.\n", name);
		return;
	}

	vao->vertexesSize = vertexBytes;
	vao->indexesSize = indexBytes;
	Vao_SetVertexPointers(vao);
	upload->vao = vao;
	upload->vertexCapacity = pageVertexes;
	upload->indexCapacity = pageIndexes;
	upload->enabled = upload->attributes;
	ri.Printf(PRINT_ALL, "GL2 persistent %s: %d bytes\n", name, vertexBytes + indexBytes);
}

static void R_InitTessStream(void)
{
	tessStream.page = -1;
	R_InitPersistentTessUpload(&tessStream.world, "world tess stream",
		ATTR_BITS, TESS_STREAM_VERTICES, TESS_STREAM_INDICES);
	if (tessStream.world.vao)
		R_InitPersistentTessUpload(&tessStream.hud, "HUD tess stream",
			HUD_STREAM_ATTRIBUTES, HUD_STREAM_VERTICES, HUD_STREAM_INDICES);
}

static void R_ShutdownTessStream(void)
{
	int i;
	for (i = 0; i < TESS_STREAM_PAGES; ++i)
		if (tessStream.pages[i].retired)
			qglDeleteSync(tessStream.pages[i].retired);
	if (tessStream.hud.mapped)
	{
		R_BindVao(tessStream.hud.vao);
		qglUnmapBuffer(GL_ARRAY_BUFFER);
	}
	if (tessStream.world.mapped)
	{
		R_BindVao(tessStream.world.vao);
		qglUnmapBuffer(GL_ARRAY_BUFFER);
	}
	Com_Memset(&tessStream, 0, sizeof(tessStream));
}

/*
============
R_InitVaos
============
*/
void R_InitVaos(void)
{
	int             vertexesSize, indexesSize;
	int             offset;

	ri.Printf(PRINT_ALL, "------- R_InitVaos -------\n");

	tr.numVaos = 0;

	vertexesSize  = sizeof(tess.xyz[0]);
	vertexesSize += sizeof(tess.normal[0]);
	vertexesSize += sizeof(tess.tangent[0]);
	vertexesSize += sizeof(tess.color[0]);
	vertexesSize += sizeof(tess.texCoords[0]);
	vertexesSize += sizeof(tess.lightCoords[0]);
	vertexesSize += sizeof(tess.lightdir[0]);
	vertexesSize *= SHADER_MAX_VERTEXES;

	indexesSize = sizeof(tess.indexes[0]) * SHADER_MAX_INDEXES;

	tess.vao = R_CreateVao("tessVertexArray_VAO", NULL, vertexesSize, NULL, indexesSize, VAO_USAGE_DYNAMIC);

	offset = 0;

	tess.vao->attribs[ATTR_INDEX_POSITION      ].enabled = 1;
	tess.vao->attribs[ATTR_INDEX_NORMAL        ].enabled = 1;
	tess.vao->attribs[ATTR_INDEX_TANGENT       ].enabled = 1;
	tess.vao->attribs[ATTR_INDEX_TEXCOORD      ].enabled = 1;
	tess.vao->attribs[ATTR_INDEX_LIGHTCOORD    ].enabled = 1;
	tess.vao->attribs[ATTR_INDEX_COLOR         ].enabled = 1;
	tess.vao->attribs[ATTR_INDEX_LIGHTDIRECTION].enabled = 1;

	tess.vao->attribs[ATTR_INDEX_POSITION      ].count = 3;
	tess.vao->attribs[ATTR_INDEX_NORMAL        ].count = 4;
	tess.vao->attribs[ATTR_INDEX_TANGENT       ].count = 4;
	tess.vao->attribs[ATTR_INDEX_TEXCOORD      ].count = 2;
	tess.vao->attribs[ATTR_INDEX_LIGHTCOORD    ].count = 2;
	tess.vao->attribs[ATTR_INDEX_COLOR         ].count = 4;
	tess.vao->attribs[ATTR_INDEX_LIGHTDIRECTION].count = 4;

	tess.vao->attribs[ATTR_INDEX_POSITION      ].type = GL_FLOAT;
	tess.vao->attribs[ATTR_INDEX_NORMAL        ].type = GL_SHORT;
	tess.vao->attribs[ATTR_INDEX_TANGENT       ].type = GL_SHORT;
	tess.vao->attribs[ATTR_INDEX_TEXCOORD      ].type = GL_FLOAT;
	tess.vao->attribs[ATTR_INDEX_LIGHTCOORD    ].type = GL_FLOAT;
	tess.vao->attribs[ATTR_INDEX_COLOR         ].type = GL_UNSIGNED_SHORT;
	tess.vao->attribs[ATTR_INDEX_LIGHTDIRECTION].type = GL_SHORT;

	tess.vao->attribs[ATTR_INDEX_POSITION      ].normalized = GL_FALSE;
	tess.vao->attribs[ATTR_INDEX_NORMAL        ].normalized = GL_TRUE;
	tess.vao->attribs[ATTR_INDEX_TANGENT       ].normalized = GL_TRUE;
	tess.vao->attribs[ATTR_INDEX_TEXCOORD      ].normalized = GL_FALSE;
	tess.vao->attribs[ATTR_INDEX_LIGHTCOORD    ].normalized = GL_FALSE;
	tess.vao->attribs[ATTR_INDEX_COLOR         ].normalized = GL_TRUE;
	tess.vao->attribs[ATTR_INDEX_LIGHTDIRECTION].normalized = GL_TRUE;

	tess.vao->attribs[ATTR_INDEX_POSITION      ].offset = offset; offset += sizeof(tess.xyz[0])         * SHADER_MAX_VERTEXES;
	tess.vao->attribs[ATTR_INDEX_NORMAL        ].offset = offset; offset += sizeof(tess.normal[0])      * SHADER_MAX_VERTEXES;
	tess.vao->attribs[ATTR_INDEX_TANGENT       ].offset = offset; offset += sizeof(tess.tangent[0])     * SHADER_MAX_VERTEXES;
	tess.vao->attribs[ATTR_INDEX_TEXCOORD      ].offset = offset; offset += sizeof(tess.texCoords[0])   * SHADER_MAX_VERTEXES;
	tess.vao->attribs[ATTR_INDEX_LIGHTCOORD    ].offset = offset; offset += sizeof(tess.lightCoords[0]) * SHADER_MAX_VERTEXES;
	tess.vao->attribs[ATTR_INDEX_COLOR         ].offset = offset; offset += sizeof(tess.color[0])       * SHADER_MAX_VERTEXES;
	tess.vao->attribs[ATTR_INDEX_LIGHTDIRECTION].offset = offset;

	tess.vao->attribs[ATTR_INDEX_POSITION      ].stride = sizeof(tess.xyz[0]);
	tess.vao->attribs[ATTR_INDEX_NORMAL        ].stride = sizeof(tess.normal[0]);
	tess.vao->attribs[ATTR_INDEX_TANGENT       ].stride = sizeof(tess.tangent[0]);
	tess.vao->attribs[ATTR_INDEX_TEXCOORD      ].stride = sizeof(tess.texCoords[0]);
	tess.vao->attribs[ATTR_INDEX_LIGHTCOORD    ].stride = sizeof(tess.lightCoords[0]);
	tess.vao->attribs[ATTR_INDEX_COLOR         ].stride = sizeof(tess.color[0]);
	tess.vao->attribs[ATTR_INDEX_LIGHTDIRECTION].stride = sizeof(tess.lightdir[0]);

	tess.attribPointers[ATTR_INDEX_POSITION]       = tess.xyz;
	tess.attribPointers[ATTR_INDEX_NORMAL]         = tess.normal;
	tess.attribPointers[ATTR_INDEX_TANGENT]        = tess.tangent;
	tess.attribPointers[ATTR_INDEX_TEXCOORD]       = tess.texCoords;
	tess.attribPointers[ATTR_INDEX_LIGHTCOORD]     = tess.lightCoords;
	tess.attribPointers[ATTR_INDEX_COLOR]          = tess.color;
	tess.attribPointers[ATTR_INDEX_LIGHTDIRECTION] = tess.lightdir;

	Vao_SetVertexPointers(tess.vao);
	R_InitHudStreamVao(indexesSize);
	R_InitTessStream();
	R_InitPortraitDepthVao();
	RB_ResetTauntPoseCache();

	R_BindNullVao();

	GL_CheckErrors();
}

/*
============
R_ShutdownVaos
============
*/
void R_ShutdownVaos(void)
{
	int             i;
	vao_t          *vao;

	ri.Printf(PRINT_ALL, "------- R_ShutdownVaos -------\n");

	R_ShutdownTessStream();
	R_BindNullVao();

	for(i = 0; i < tr.numVaos; i++)
	{
		vao = tr.vaos[i];

		if(vao->vao)
			qglDeleteVertexArrays(1, &vao->vao);

		if(vao->vertexesVBO)
		{
			qglDeleteBuffers(1, &vao->vertexesVBO);
		}

		if(vao->indexesIBO && vao->indexesIBO != vao->vertexesVBO)
		{
			qglDeleteBuffers(1, &vao->indexesIBO);
		}
	}

	tr.numVaos = 0;
	hudStreamVao = NULL;
}

/*
============
R_VaoList_f
============
*/
void R_VaoList_f(void)
{
	int             i;
	vao_t          *vao;
	int             vertexesSize = 0;
	int             indexesSize = 0;

	ri.Printf(PRINT_ALL, " size          name\n");
	ri.Printf(PRINT_ALL, "----------------------------------------------------------\n");

	for(i = 0; i < tr.numVaos; i++)
	{
		vao = tr.vaos[i];

		ri.Printf(PRINT_ALL, "%d.%02d MB %s\n", vao->vertexesSize / (1024 * 1024),
				  (vao->vertexesSize % (1024 * 1024)) * 100 / (1024 * 1024), vao->name);

		vertexesSize += vao->vertexesSize;
	}

	for(i = 0; i < tr.numVaos; i++)
	{
		vao = tr.vaos[i];

		ri.Printf(PRINT_ALL, "%d.%02d MB %s\n", vao->indexesSize / (1024 * 1024),
				  (vao->indexesSize % (1024 * 1024)) * 100 / (1024 * 1024), vao->name);

		indexesSize += vao->indexesSize;
	}

	ri.Printf(PRINT_ALL, " %i total VAOs\n", tr.numVaos);
	ri.Printf(PRINT_ALL, " %d.%02d MB total vertices memory\n", vertexesSize / (1024 * 1024),
			  (vertexesSize % (1024 * 1024)) * 100 / (1024 * 1024));
	ri.Printf(PRINT_ALL, " %d.%02d MB total triangle indices memory\n", indexesSize / (1024 * 1024),
			  (indexesSize % (1024 * 1024)) * 100 / (1024 * 1024));
}


static qboolean RB_UpdateHudStreamVao( unsigned int attribBits )
{
	const GLsizeiptr indexBytes = tess.numIndexes * sizeof(tess.indexes[0]);
	byte *mapped;
	int index;

	R_BindVao(hudStreamVao);
	mapped = qglMapBufferRange(GL_ARRAY_BUFFER, 0, hudStreamVao->vertexesSize + indexBytes,
		GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
	if (!mapped)
		return qfalse;

	for (index = 0; index < ATTR_INDEX_COUNT; ++index)
	{
		const vaoAttrib_t *attribute = &hudStreamVao->attribs[index];
		if (attribBits & (1u << index))
			Com_Memcpy(mapped + attribute->offset, tess.attribPointers[index],
				tess.numVertexes * attribute->stride);
	}
	Com_Memcpy(mapped + hudStreamVao->vertexesSize, tess.indexes, indexBytes);
	if (!qglUnmapBuffer(GL_ARRAY_BUFFER))
		return qfalse;

	tess.firstIndex = hudStreamVao->vertexesSize / sizeof(tess.indexes[0]);
	return qtrue;
}

/* Probe once per frame with a zero timeout. Busy pages take the regular upload path. */
static void RB_AcquireTessStreamPage(void)
{
	int i;
	tessStream.tried = qtrue;
	for (i = 0; i < TESS_STREAM_PAGES; ++i)
	{
		const int slot = (tessStream.next + i) % TESS_STREAM_PAGES;
		tessPage_t *page = &tessStream.pages[slot];
		if (page->unavailable)
			continue;
		if (page->retired)
		{
			const GLenum status = qglClientWaitSync(page->retired, 0, 0);
			if (status == GL_WAIT_FAILED)
				page->unavailable = qtrue;
			if (status != GL_ALREADY_SIGNALED && status != GL_CONDITION_SATISFIED)
				continue;
			qglDeleteSync(page->retired);
			page->retired = NULL;
		}
		tessStream.page = slot;
		tessStream.next = (slot + 1) % TESS_STREAM_PAGES;
		return;
	}
}

void RB_EndTessStreamFrame(void)
{
	if (!tessStream.tried)
		return;
	if (tessStream.page >= 0)
	{
		tessPage_t *page = &tessStream.pages[tessStream.page];
		page->retired = qglFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		if (!page->retired)
			page->unavailable = qtrue;
	}
	tessStream.page = -1;
	tessStream.tried = qfalse;
	tessStream.world.vertexes = tessStream.world.indexes = 0;
	tessStream.hud.vertexes = tessStream.hud.indexes = 0;
}

static qboolean RB_StreamTess(tessUpload_t *upload, unsigned int attribBits)
{
	vao_t *vao = upload->vao;
	unsigned int changed;
	int baseVertex, firstIndex, i;

	if (!vao || !attribBits || (attribBits & ~upload->attributes) || tess.firstIndex ||
		tess.numVertexes <= 0 || tess.numVertexes > SHADER_MAX_VERTEXES ||
		tess.numIndexes <= 0 || tess.numIndexes > SHADER_MAX_INDEXES ||
		r_showtris->integer || r_shownormals->integer)
		return qfalse;

	if (!tessStream.tried)
		RB_AcquireTessStreamPage();
	if (tessStream.page < 0 || tess.numVertexes > upload->vertexCapacity - upload->vertexes ||
		tess.numIndexes > upload->indexCapacity - upload->indexes)
		return qfalse;

	baseVertex = tessStream.page * upload->vertexCapacity + upload->vertexes;
	firstIndex = tessStream.page * upload->indexCapacity + upload->indexes;
	R_BindVao(vao);
	changed = upload->enabled ^ attribBits;
	for (i = 0; i < ATTR_INDEX_COUNT; ++i)
	{
		const unsigned int bit = 1u << i;
		const vaoAttrib_t *attribute = &vao->attribs[i];

		if (attribBits & bit)
			Com_Memcpy(upload->mapped + attribute->offset + baseVertex * attribute->stride,
				tess.attribPointers[i], tess.numVertexes * attribute->stride);
		if (changed & bit)
		{
			if (attribBits & bit)
				qglEnableVertexAttribArray(i);
			else
				qglDisableVertexAttribArray(i);
		}
	}
	Com_Memcpy(upload->mapped + vao->vertexesSize + firstIndex * sizeof(tess.indexes[0]),
		tess.indexes, tess.numIndexes * sizeof(tess.indexes[0]));
	upload->enabled = attribBits;
	upload->vertexes += tess.numVertexes;
	upload->indexes += tess.numIndexes;
	tess.streamBaseVertex = baseVertex;
	tess.firstIndex = vao->vertexesSize / sizeof(tess.indexes[0]) + firstIndex;
	return qtrue;
}

qboolean RB_StreamWorldTess(unsigned int attribBits)
{
	if (!RB_StreamTess(&tessStream.world, attribBits))
		return qfalse;
	backEnd.pc.c_dynamicVaoDraws++;
	return qtrue;
}

/*
==============
RB_UpdateTessVao

Adapted from Tess_UpdateVBOs from xreal

Update the default VAO to replace the client side vertex arrays
==============
*/
void RB_UpdateTessVao(unsigned int attribBits, qboolean hud)
{
	int index;
	GLsizeiptr indexBytes;
	byte *mapped = NULL;
	unsigned int active = 0;

	backEnd.pc.c_dynamicVaoDraws++;

	if (tess.numVertexes <= 0 || tess.numVertexes > SHADER_MAX_VERTEXES ||
		tess.numIndexes <= 0 || tess.numIndexes > SHADER_MAX_INDEXES)
		return;

	if (!(attribBits & ATTR_BITS))
		attribBits = ATTR_BITS;

	if (hud && attribBits == HUD_STREAM_ATTRIBUTES)
	{
		if (RB_StreamTess(&tessStream.hud, attribBits))
			return;
		if (hudStreamVao && !tess.firstIndex && !r_showtris->integer &&
			!r_shownormals->integer && RB_UpdateHudStreamVao(attribBits))
			return;
	}

	R_BindVao(tess.vao);

	/* Keep the established vertex layout and replace storage before writing
	 * over any data still in flight. Mapping combines the attribute uploads. */
	if (qglMapBufferRange && qglUnmapBuffer)
		mapped = qglMapBufferRange(GL_ARRAY_BUFFER, 0, tess.vao->vertexesSize,
			GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);

	for (index = 0; index < ATTR_INDEX_COUNT; index++)
	{
		const unsigned int bit = 1u << index;
		const vaoAttrib_t *attribute = &tess.vao->attribs[index];

		if (attribute->enabled && (attribBits & bit))
		{
			active |= bit;
			if (mapped)
				Com_Memcpy(mapped + attribute->offset, tess.attribPointers[index],
					tess.numVertexes * attribute->stride);
			if (!glRefConfig.vertexArrayObject)
				qglVertexAttribPointer(index, attribute->count, attribute->type,
					attribute->normalized, attribute->stride, BUFFER_OFFSET(attribute->offset));
			if (!(glState.vertexAttribsEnabled & bit))
				qglEnableVertexAttribArray(index);
		}
		else if (glState.vertexAttribsEnabled & bit)
		{
			qglDisableVertexAttribArray(index);
		}
	}
	glState.vertexAttribsEnabled = active;

	/* A failed unmap invalidates the store. Re-upload before drawing. */
	if (!mapped || !qglUnmapBuffer(GL_ARRAY_BUFFER))
	{
		qglBufferData(GL_ARRAY_BUFFER, tess.vao->vertexesSize, NULL, GL_DYNAMIC_DRAW);
		for (index = 0; index < ATTR_INDEX_COUNT; index++)
		{
			const vaoAttrib_t *attribute = &tess.vao->attribs[index];
			if (active & (1u << index))
				qglBufferSubData(GL_ARRAY_BUFFER, attribute->offset,
					tess.numVertexes * attribute->stride, tess.attribPointers[index]);
		}
	}

	/* Keep the initialized index store size and invalidate it before
	 * mapping so the driver can recycle storage used by earlier draws. */
	indexBytes = tess.numIndexes * sizeof(tess.indexes[0]);
	if (qglMapBufferRange && qglUnmapBuffer)
	{
		byte *mappedIndexes = qglMapBufferRange(GL_ELEMENT_ARRAY_BUFFER, 0, indexBytes,
			GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
		if (mappedIndexes)
		{
			Com_Memcpy(mappedIndexes, tess.indexes, indexBytes);
			if (qglUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER))
				return;
		}
	}

	qglBufferData(GL_ELEMENT_ARRAY_BUFFER, tess.vao->indexesSize, NULL, GL_STREAM_DRAW);
	qglBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, indexBytes, tess.indexes);
}
