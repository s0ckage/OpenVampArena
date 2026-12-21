/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
#include "tr_local.h"
#include "../renderercommon/ova_fast_sky_color.h"
#include "../renderercommon/ova_camera_motion.h"
#include "../renderercommon/ova_dof_optics.h"
#define GL_TRACE_TRAILING_2D
#define GL_TRACE_WORLD_SPLIT
#include "../renderercommon/tr_gl_trace.inc"
#include "tr_fbo.h"
#include "tr_dsa.h"

backEndData_t	*backEndData;
backEndState_t	backEnd;


static float	s_flipMatrix[16] = {
	// convert from our coordinate system (looking down X)
	// to OpenGL's coordinate system (looking down -Z)
	0, 0, -1, 0,
	-1, 0, 0, 0,
	0, 1, 0, 0,
	0, 0, 0, 1
};


/*
** GL_BindToTMU
*/
void GL_BindToTMU( image_t *image, int tmu )
{
	GLuint texture = (tmu == TB_COLORMAP) ? tr.defaultImage->texnum : 0;
	GLenum target = GL_TEXTURE_2D;

	if (image)
	{
		if (image->flags & IMGFLAG_CUBEMAP)
			target = GL_TEXTURE_CUBE_MAP;

		image->frameUsed = tr.frameCount;
		texture = image->texnum;
	}
	else
	{
		ri.Printf(PRINT_WARNING, "GL_BindToTMU: NULL image\n");
	}

	GL_BindMultiTexture(GL_TEXTURE0_ARB + tmu, target, texture);
}


/*
** GL_Cull
*/
void GL_Cull( int cullType ) {
	if ( glState.faceCulling == cullType ) {
		return;
	}

	if ( cullType == CT_TWO_SIDED ) 
	{
		qglDisable( GL_CULL_FACE );
	} 
	else 
	{
		qboolean cullFront = (cullType == CT_FRONT_SIDED);

		if ( glState.faceCulling == CT_TWO_SIDED )
			qglEnable( GL_CULL_FACE );

		if ( glState.faceCullFront != cullFront )
			qglCullFace( cullFront ? GL_FRONT : GL_BACK );

		glState.faceCullFront = cullFront;
	}

	glState.faceCulling = cullType;
}

/*
** GL_State
**
** This routine is responsible for setting the most commonly changed state
** in Q3.
*/
void GL_State( unsigned long stateBits )
{
	unsigned long diff = stateBits ^ glState.glStateBits;

	if ( !diff )
	{
		return;
	}

	//
	// check depthFunc bits
	//
	if ( diff & GLS_DEPTHFUNC_BITS )
	{
		if ( stateBits & GLS_DEPTHFUNC_EQUAL )
		{
			qglDepthFunc( GL_EQUAL );
		}
		else if ( stateBits & GLS_DEPTHFUNC_GREATER)
		{
			qglDepthFunc( GL_GREATER );
		}
		else
		{
			qglDepthFunc( GL_LEQUAL );
		}
	}

	//
	// check blend bits
	//
	if ( diff & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) )
	{
		uint32_t oldState = glState.glStateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS );
		uint32_t newState = stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS );
		uint32_t storedState = glState.storedGlState & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS );

		if (oldState == 0)
		{
			qglEnable( GL_BLEND );
		}
		else if (newState == 0)
		{
			qglDisable( GL_BLEND );
		}

		if (newState != 0 && storedState != newState)
		{
			GLenum srcFactor = GL_ONE, dstFactor = GL_ONE;

			glState.storedGlState &= ~( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS );
			glState.storedGlState |= newState;

			switch ( stateBits & GLS_SRCBLEND_BITS )
			{
			case GLS_SRCBLEND_ZERO:
				srcFactor = GL_ZERO;
				break;
			case GLS_SRCBLEND_ONE:
				srcFactor = GL_ONE;
				break;
			case GLS_SRCBLEND_DST_COLOR:
				srcFactor = GL_DST_COLOR;
				break;
			case GLS_SRCBLEND_ONE_MINUS_DST_COLOR:
				srcFactor = GL_ONE_MINUS_DST_COLOR;
				break;
			case GLS_SRCBLEND_SRC_ALPHA:
				srcFactor = GL_SRC_ALPHA;
				break;
			case GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA:
				srcFactor = GL_ONE_MINUS_SRC_ALPHA;
				break;
			case GLS_SRCBLEND_DST_ALPHA:
				srcFactor = GL_DST_ALPHA;
				break;
			case GLS_SRCBLEND_ONE_MINUS_DST_ALPHA:
				srcFactor = GL_ONE_MINUS_DST_ALPHA;
				break;
			case GLS_SRCBLEND_ALPHA_SATURATE:
				srcFactor = GL_SRC_ALPHA_SATURATE;
				break;
			default:
				ri.Error( ERR_DROP, "GL_State: invalid src blend state bits" );
				break;
			}

			switch ( stateBits & GLS_DSTBLEND_BITS )
			{
			case GLS_DSTBLEND_ZERO:
				dstFactor = GL_ZERO;
				break;
			case GLS_DSTBLEND_ONE:
				dstFactor = GL_ONE;
				break;
			case GLS_DSTBLEND_SRC_COLOR:
				dstFactor = GL_SRC_COLOR;
				break;
			case GLS_DSTBLEND_ONE_MINUS_SRC_COLOR:
				dstFactor = GL_ONE_MINUS_SRC_COLOR;
				break;
			case GLS_DSTBLEND_SRC_ALPHA:
				dstFactor = GL_SRC_ALPHA;
				break;
			case GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA:
				dstFactor = GL_ONE_MINUS_SRC_ALPHA;
				break;
			case GLS_DSTBLEND_DST_ALPHA:
				dstFactor = GL_DST_ALPHA;
				break;
			case GLS_DSTBLEND_ONE_MINUS_DST_ALPHA:
				dstFactor = GL_ONE_MINUS_DST_ALPHA;
				break;
			default:
				ri.Error( ERR_DROP, "GL_State: invalid dst blend state bits" );
				break;
			}

			qglBlendFunc( srcFactor, dstFactor );
		}
	}

	//
	// check depthmask
	//
	if ( diff & GLS_DEPTHMASK_TRUE )
	{
		if ( stateBits & GLS_DEPTHMASK_TRUE )
		{
			qglDepthMask( GL_TRUE );
		}
		else
		{
			qglDepthMask( GL_FALSE );
		}
	}

	//
	// fill/line mode
	//
	if ( diff & GLS_POLYMODE_LINE )
	{
		if ( stateBits & GLS_POLYMODE_LINE )
		{
			qglPolygonMode( GL_FRONT_AND_BACK, GL_LINE );
		}
		else
		{
			qglPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
		}
	}

	//
	// depthtest
	//
	if ( diff & GLS_DEPTHTEST_DISABLE )
	{
		if ( stateBits & GLS_DEPTHTEST_DISABLE )
		{
			qglDisable( GL_DEPTH_TEST );
		}
		else
		{
			qglEnable( GL_DEPTH_TEST );
		}
	}

	glState.glStateBits = stateBits;
}


void GL_SetProjectionMatrix(mat4_t matrix)
{
	Mat4Copy(matrix, glState.projection);
	Mat4Multiply(glState.projection, glState.modelview, glState.modelviewProjection);	
}


void GL_SetModelviewMatrix(mat4_t matrix)
{
	Mat4Copy(matrix, glState.modelview);
	Mat4Multiply(glState.projection, glState.modelview, glState.modelviewProjection);	
}


/*
================
RB_Hyperspace

A player has predicted a teleport, but hasn't arrived yet
================
*/
static void RB_Hyperspace( void ) {
	float		c;

	if ( !backEnd.isHyperspace ) {
		// do initialization shit
	}

	if ( r_teleporterFlash->integer == 0 ) {
		c = 0.0; // fade to black
	} else {
		c = ( backEnd.refdef.time & 255 ) / 255.0f; // fade to white
	}
	qglClearColor( c, c, c, 1 );
	qglClear( GL_COLOR_BUFFER_BIT );
	qglClearColor(0.0f, 0.0f, 0.0f, 1.0f);

	backEnd.isHyperspace = qtrue;
}


static void SetViewportAndScissor( void ) {
	GL_SetProjectionMatrix( backEnd.viewParms.projectionMatrix );

	// set the window clipping
	qglViewport( backEnd.viewParms.viewportX, backEnd.viewParms.viewportY, 
		backEnd.viewParms.viewportWidth, backEnd.viewParms.viewportHeight );
	qglScissor( backEnd.viewParms.viewportX, backEnd.viewParms.viewportY, 
		backEnd.viewParms.viewportWidth, backEnd.viewParms.viewportHeight );
}

/* Keep the viewport established by the preceding 2D draw. Map the
 * portrait's clip coordinates to its rectangle inside that viewport. */
static void RB_SetPortraitProjection( void ) {
	const viewParms_t *view = &backEnd.viewParms;
	const FBO_t *fbo = glState.currentFBO;
	const float invWidth = 1.0f / (fbo ? fbo->width : glConfig.vidWidth);
	const float invHeight = 1.0f / (fbo ? fbo->height : glConfig.vidHeight);
	const float scaleX = view->viewportWidth * invWidth;
	const float scaleY = view->viewportHeight * invHeight;
	const float centerX = (2 * view->viewportX + view->viewportWidth) * invWidth - 1;
	const float centerY = (2 * view->viewportY + view->viewportHeight) * invHeight - 1;
	mat4_t matrix;
	int i;
	for ( i = 0; i < 16; i += 4 ) {
		matrix[i] = scaleX * view->projectionMatrix[i] + centerX * view->projectionMatrix[i + 3];
		matrix[i + 1] = scaleY * view->projectionMatrix[i + 1] + centerY * view->projectionMatrix[i + 3];
		matrix[i + 2] = view->projectionMatrix[i + 2];
		matrix[i + 3] = view->projectionMatrix[i + 3];
	}
	GL_SetProjectionMatrix( matrix );
	qglScissor( view->viewportX, view->viewportY, view->viewportWidth, view->viewportHeight );
}

/* Clearing tiny rectangles in the main depth buffer can force a full
 * attachment decompress. A viewport-sized depth draw preserves the color
 * buffer and writes the same far depth, including all covered MSAA samples. */
static void RB_ClearPortraitDepth( void ) {
	mat4_t identity;
	shaderProgram_t *shader = &tr.textureColorShader;

	Mat4Identity( identity );
	GL_Cull( CT_TWO_SIDED );
	qglColorMask( GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE );
	qglDepthFunc( GL_ALWAYS );
	GL_BindToTMU( tr.whiteImage, TB_COLORMAP );
	GLSL_BindProgram( shader );
	GLSL_SetUniformMat4( shader, UNIFORM_MODELVIEWPROJECTIONMATRIX, identity );
	GLSL_SetUniformVec4( shader, UNIFORM_COLOR, colorWhite );
	R_BindVao( tr.portraitDepthVao );
	R_DrawElements( 6, 0 );
	qglDepthFunc( GL_LEQUAL );
	qglColorMask( !backEnd.colorMask[0], !backEnd.colorMask[1],
		!backEnd.colorMask[2], !backEnd.colorMask[3] );
}

/* Scan only the consecutive scoreboard views. Any overlap or change of
 * framebuffer falls back to the ordinary per-view depth clear. */
static int RB_ScoreboardDepthBounds( const drawSurfsCommand_t *first, int bounds[4], qboolean *sharedViewport ) {
	const drawSurfsCommand_t *cmd = first;
	const viewParms_t *view = &first->viewParms;
	int count = 0;

	bounds[0] = view->viewportX;
	bounds[1] = view->viewportY;
	bounds[2] = view->viewportX + view->viewportWidth;
	bounds[3] = view->viewportY + view->viewportHeight;
	while ( count < 16 && cmd->commandId == RC_DRAW_SURFS &&
		(cmd->refdef.rdflags & (RDF_OVA_SCOREBOARD_PORTRAIT | RDF_OVA_PORTRAIT |
			RDF_NOWORLDMODEL | RDF_HYPERSPACE)) ==
			(RDF_OVA_SCOREBOARD_PORTRAIT | RDF_OVA_PORTRAIT | RDF_NOWORLDMODEL) &&
		cmd->viewParms.targetFbo == first->viewParms.targetFbo ) {
		const viewParms_t *v = &cmd->viewParms;
		const int right = v->viewportX + v->viewportWidth;
		const int top = v->viewportY + v->viewportHeight;
		const drawSurfsCommand_t *prior = first;
		int i;
		if ( v->viewportWidth <= 0 || v->viewportHeight <= 0 ) return 0;
		if ( v->isPortal || v->stereoFrame != STEREO_CENTER ||
			(v->flags & (VPF_DEPTHSHADOW | VPF_SHADOWMAP | VPF_DEPTHCLAMP)) ) *sharedViewport = qfalse;
		for ( i = 0; i < count; ++i ) {
			const viewParms_t *p = &prior->viewParms;
			if ( v->viewportX < p->viewportX + p->viewportWidth && right > p->viewportX &&
				v->viewportY < p->viewportY + p->viewportHeight && top > p->viewportY ) return 0;
			prior = PADP( prior + 1, sizeof(void *) );
		}
		bounds[0] = MIN( bounds[0], v->viewportX );
		bounds[1] = MIN( bounds[1], v->viewportY );
		bounds[2] = MAX( bounds[2], right );
		bounds[3] = MAX( bounds[3], top );
		count++;
		cmd = PADP( cmd + 1, sizeof(void *) );
	}
	return count;
}

static qboolean RB_CanReusePortraitViewport( const int bounds[4] ) {
	const FBO_t *target = backEnd.viewParms.targetFbo;
	int width, height;

	if ( !backEnd.projection2D || backEnd.last2DFBO != glState.currentFBO ||
		r_externalGLSL->integer || r_showtris->integer || r_shownormals->integer ||
		r_debugSurface->integer ) return qfalse;

	if ( glRefConfig.framebufferObject && !target && !backEnd.framePostProcessed )
		target = tr.renderFbo;
	if ( target != glState.currentFBO ) return qfalse;

	width = target ? target->width : glConfig.vidWidth;
	height = target ? target->height : glConfig.vidHeight;
	return bounds[0] >= 0 && bounds[1] >= 0 && bounds[2] <= width && bounds[3] <= height;
}

/*
=================
RB_BeginDrawingView

Any mirrored or portaled views have already been drawn, so prepare
to actually render the visible surfaces for this view
=================
*/
static void RB_BeginDrawingView( qboolean clearDepth, const int *groupBounds, qboolean sharedViewport ) {
	int clearBits = 0;

	// sync with gl if needed
	if ( r_finish->integer == 1 && !glState.finishCalled ) {
		qglFinish ();
		glState.finishCalled = qtrue;
	}
	if ( r_finish->integer == 0 ) {
		glState.finishCalled = qtrue;
	}

	// we will need to change the projection matrix before drawing
	// 2D images again
	backEnd.projection2D = qfalse;

	if (glRefConfig.framebufferObject)
	{
		FBO_t *fbo = backEnd.viewParms.targetFbo;

		// FIXME: HUGE HACK: render to the screen fbo if we've already postprocessed the frame and aren't drawing more world
		// drawing more world check is in case of double renders, such as skyportals
		if (fbo == NULL && !(backEnd.framePostProcessed && (backEnd.refdef.rdflags & RDF_NOWORLDMODEL)))
			fbo = tr.renderFbo;

		if (tr.renderCubeFbo && fbo == tr.renderCubeFbo)
		{
			cubemap_t *cubemap = &tr.cubemaps[backEnd.viewParms.targetFboCubemapIndex];
			FBO_AttachImage(fbo, cubemap->image, GL_COLOR_ATTACHMENT0_EXT, backEnd.viewParms.targetFboLayer);
		}

		FBO_Bind(fbo);
	}

	//
	// set the modelview matrix for the viewer
	//
	if ( !sharedViewport ) SetViewportAndScissor();

	// ensures that depth writes are enabled for the depth clear
	GL_State( GLS_DEFAULT );
	// clear relevant buffers
	clearBits = GL_DEPTH_BUFFER_BIT;

	if ( r_measureOverdraw->integer || r_shadows->integer == 2 )
	{
		clearBits |= GL_STENCIL_BUFFER_BIT;
	}
	if ( r_fastsky->integer && !( backEnd.refdef.rdflags & RDF_NOWORLDMODEL ) )
	{
		const float *sky = R_FastSkyColor( r_fastskyColor );
		qglClearColor( sky[0], sky[1], sky[2], 1.0f );
		qglClear( GL_COLOR_BUFFER_BIT );
		qglClearColor( 0.0f, 0.0f, 0.0f, 1.0f );
	}

	// clear to black for cube maps
	if ( (tr.renderCubeFbo && backEnd.viewParms.targetFbo == tr.renderCubeFbo) ||
		 (backEnd.refdef.rdflags & RDF_OVA_ARENA_REPLAY) )
	{
		clearBits |= GL_COLOR_BUFFER_BIT;
	}

	if ( groupBounds ) {
		const int x = groupBounds[0], y = groupBounds[1];
		const int w = groupBounds[2] - x, h = groupBounds[3] - y;
		if ( !sharedViewport ) qglViewport( x, y, w, h );
		qglScissor( x, y, w, h );
		RB_ClearPortraitDepth();
		if ( !sharedViewport ) SetViewportAndScissor();
	} else if ( clearDepth ) {
		if ( clearBits == GL_DEPTH_BUFFER_BIT &&
			(backEnd.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_OVA_PORTRAIT | RDF_HYPERSPACE)) ==
				(RDF_NOWORLDMODEL | RDF_OVA_PORTRAIT) )
			RB_ClearPortraitDepth();
		else
			qglClear( clearBits );
	}

	if ( sharedViewport ) RB_SetPortraitProjection();

	if ( ( backEnd.refdef.rdflags & RDF_HYPERSPACE ) )
	{
		RB_Hyperspace();
		return;
	}
	else
	{
		backEnd.isHyperspace = qfalse;
	}

	// we will only draw a sun if there was sky rendered in this view
	backEnd.skyRenderedThisView = qfalse;

	// clip to the plane of the portal
	if ( backEnd.viewParms.isPortal ) {
#if 0
		float	plane[4];
		GLdouble	plane2[4];

		plane[0] = backEnd.viewParms.portalPlane.normal[0];
		plane[1] = backEnd.viewParms.portalPlane.normal[1];
		plane[2] = backEnd.viewParms.portalPlane.normal[2];
		plane[3] = backEnd.viewParms.portalPlane.dist;

		plane2[0] = DotProduct (backEnd.viewParms.or.axis[0], plane);
		plane2[1] = DotProduct (backEnd.viewParms.or.axis[1], plane);
		plane2[2] = DotProduct (backEnd.viewParms.or.axis[2], plane);
		plane2[3] = DotProduct (plane, backEnd.viewParms.or.origin) - plane[3];
#endif
		GL_SetModelviewMatrix( s_flipMatrix );
	}
}


/*
==================
RB_RenderDrawSurfList
==================
*/
static drawSurf_t playerIcons[MAX_REFENTITIES];
static int numPlayerIcons;
static qboolean deferPlayerIcons;

static void RB_RenderDrawSurfList( drawSurf_t *drawSurfs, int numDrawSurfs ) {
	shader_t		*shader, *oldShader;
	int				fogNum, oldFogNum;
	int				entityNum, oldEntityNum;
	int				dlighted, oldDlighted;
	int				pshadowed, oldPshadowed;
	int             cubemapIndex, oldCubemapIndex;
	qboolean		depthRange, oldDepthRange, isCrosshair, wasCrosshair;
	const qboolean	depthFill = backEnd.depthFill;
	int				i;
	drawSurf_t		*drawSurf;
	unsigned int	oldSort;
	double			originalTime;
	FBO_t*			fbo = NULL;

	// save original time for entity shader offsets
	originalTime = backEnd.refdef.floatTime;

	fbo = glState.currentFBO;

	// draw everything
	oldEntityNum = -1;
	backEnd.currentEntity = &tr.worldEntity;
	oldShader = NULL;
	oldFogNum = -1;
	oldDepthRange = qfalse;
	wasCrosshair = qfalse;
	oldDlighted = qfalse;
	oldPshadowed = qfalse;
	oldCubemapIndex = -1;
	oldSort = ~0U;
	shader = NULL;

	backEnd.pc.c_surfaces += numDrawSurfs;

	for (i = 0, drawSurf = drawSurfs ; i < numDrawSurfs ; i++, drawSurf++) {
		if ( drawSurf->sort == oldSort && drawSurf->cubemapIndex == oldCubemapIndex) {
			// fast path, same as previous sort
			rb_surfaceTable[ *drawSurf->surface ]( drawSurf->surface );
			continue;
		}
		R_DecomposeSort( drawSurf->sort, &entityNum, &shader, &fogNum, &dlighted, &pshadowed );
        if ( deferPlayerIcons && entityNum != REFENTITYNUM_WORLD &&
             (backEnd.refdef.entities[entityNum].e.renderfx & RF_OVA_PLAYER_ICON) &&
             numPlayerIcons < (int)ARRAY_LEN(playerIcons) ) {
            playerIcons[numPlayerIcons++] = *drawSurf;
            continue;
        }
		if ( depthFill && shader ) {
			// The sort key groups shaders in ascending sort order.
			if ( shader->sort > SS_OPAQUE )
				break;
			if ( shader->sort < SS_OPAQUE )
				continue;
		}
		oldSort = drawSurf->sort;
		cubemapIndex = drawSurf->cubemapIndex;

		//
		// change the tess parameters if needed
		// a "entityMergable" shader is a shader that can have surfaces from separate
		// entities merged into a single batch, like smoke and blood puff sprites
		if ( shader != NULL && ( shader != oldShader || fogNum != oldFogNum || dlighted != oldDlighted || pshadowed != oldPshadowed || cubemapIndex != oldCubemapIndex
			|| ( entityNum != oldEntityNum && !shader->entityMergable ) ) ) {
			if (oldShader != NULL) {
				RB_EndSurface();
			}
			RB_BeginSurface( shader, fogNum, cubemapIndex );
			backEnd.pc.c_surfBatches++;
			oldShader = shader;
			oldFogNum = fogNum;
			oldDlighted = dlighted;
			oldPshadowed = pshadowed;
			oldCubemapIndex = cubemapIndex;
		}

		//
		// change the modelview matrix if needed
		//
		if ( entityNum != oldEntityNum ) {
			depthRange = isCrosshair = qfalse;

			if ( entityNum != REFENTITYNUM_WORLD ) {
				backEnd.currentEntity = &backEnd.refdef.entities[entityNum];

				if ( backEnd.currentEntity->intShaderTime )
					backEnd.refdef.floatTime = originalTime - (double)backEnd.currentEntity->e.shaderTime.i * 0.001;
				else
					backEnd.refdef.floatTime = originalTime - backEnd.currentEntity->e.shaderTime.f;

				// we have to reset the shaderTime as well otherwise image animations start
				// from the wrong frame
				tess.shaderTime = backEnd.refdef.floatTime - tess.shader->timeOffset;

				// set up the transformation matrix
				R_RotateForEntity( backEnd.currentEntity, &backEnd.viewParms, &backEnd.or );

				// set up the dynamic lighting if needed
				if ( backEnd.currentEntity->needDlights ) {
					R_TransformDlights( backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or );
				}

				if(backEnd.currentEntity->e.renderfx & RF_DEPTHHACK)
				{
					// hack the depth range to prevent view model from poking into walls
					depthRange = qtrue;
					
					if(backEnd.currentEntity->e.renderfx & RF_CROSSHAIR)
						isCrosshair = qtrue;
				}
			} else {
				backEnd.currentEntity = &tr.worldEntity;
				backEnd.refdef.floatTime = originalTime;
				backEnd.or = backEnd.viewParms.world;
				// we have to reset the shaderTime as well otherwise image animations on
				// the world (like water) continue with the wrong frame
				tess.shaderTime = backEnd.refdef.floatTime - tess.shader->timeOffset;
				R_TransformDlights( backEnd.refdef.num_dlights, backEnd.refdef.dlights, &backEnd.or );
			}

			GL_SetModelviewMatrix( backEnd.or.modelMatrix );

			//
			// change depthrange. Also change projection matrix so first person weapon does not look like coming
			// out of the screen.
			//
			if (oldDepthRange != depthRange || wasCrosshair != isCrosshair)
			{
				if (depthRange)
				{
					if(backEnd.viewParms.stereoFrame != STEREO_CENTER)
					{
						if(isCrosshair)
						{
							if(oldDepthRange)
							{
								// was not a crosshair but now is, change back proj matrix
								GL_SetProjectionMatrix( backEnd.viewParms.projectionMatrix );
							}
						}
						else
						{
							viewParms_t temp = backEnd.viewParms;

							R_SetupProjection(&temp, r_znear->value, 0, qfalse);

							GL_SetProjectionMatrix( temp.projectionMatrix );
						}
					}

					if(!oldDepthRange)
						qglDepthRange (0, 0.3);
				}
				else
				{
					if(!wasCrosshair && backEnd.viewParms.stereoFrame != STEREO_CENTER)
					{
						GL_SetProjectionMatrix( backEnd.viewParms.projectionMatrix );
					}

					qglDepthRange (0, 1);
				}

				oldDepthRange = depthRange;
				wasCrosshair = isCrosshair;
			}

			oldEntityNum = entityNum;
		}

		// add the triangles for this surface
		rb_surfaceTable[ *drawSurf->surface ]( drawSurf->surface );
	}

	backEnd.refdef.floatTime = originalTime;

	// draw the contents of the last shader batch
	if (oldShader != NULL) {
		RB_EndSurface();
	}

	if (glRefConfig.framebufferObject)
		FBO_Bind(fbo);

	// go back to the world modelview matrix

	GL_SetModelviewMatrix( backEnd.viewParms.world.modelMatrix );

	qglDepthRange (0, 1);
}


/*
============================================================================

RENDER BACK END FUNCTIONS

============================================================================
*/

/*
================
RB_SetGL2D

================
*/
static void	RB_SetGL2D (void) {
	mat4_t matrix;
	int width, height;

	if (backEnd.projection2D && backEnd.last2DFBO == glState.currentFBO)
		return;

	backEnd.projection2D = qtrue;
	backEnd.last2DFBO = glState.currentFBO;

	if (glState.currentFBO)
	{
		width = glState.currentFBO->width;
		height = glState.currentFBO->height;
	}
	else
	{
		width = glConfig.vidWidth;
		height = glConfig.vidHeight;
	}

	// set 2D virtual screen size
	qglViewport( 0, 0, width, height );
	qglScissor( 0, 0, width, height );

	Mat4Ortho(0, width, height, 0, 0, 1, matrix);
	GL_SetProjectionMatrix(matrix);
	Mat4Identity(matrix);
	GL_SetModelviewMatrix(matrix);

	GL_State( GLS_DEPTHTEST_DISABLE |
			  GLS_SRCBLEND_SRC_ALPHA |
			  GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA );

	GL_Cull( CT_TWO_SIDED );

	// set time for 2D shaders
	backEnd.refdef.time = ri.Milliseconds();
	backEnd.refdef.floatTime = backEnd.refdef.time * 0.001;
}


/*
=============
RE_StretchRaw

FIXME: not exactly backend
Stretches a raw 32 bit power of 2 bitmap image over the given screen rectangle.
Used for cinematics.
=============
*/
void RE_StretchRaw( int x, int y, int w, int h, int cols, int rows, byte *data, int client, qboolean dirty ) {
	int			i, j;
	int			start, end;
	vec4_t quadVerts[4];
	vec2_t texCoords[4];

	if ( !tr.registered ) {
		return;
	}
	R_IssuePendingRenderCommands();

	if ( tess.numIndexes ) {
		RB_EndSurface();
	}

	// we definitely want to sync every frame for the cinematics
	qglFinish();

	start = 0;
	if ( r_speeds->integer ) {
		start = ri.Milliseconds();
	}

	// make sure rows and cols are powers of 2
	for ( i = 0 ; ( 1 << i ) < cols ; i++ ) {
	}
	for ( j = 0 ; ( 1 << j ) < rows ; j++ ) {
	}
	if ( ( 1 << i ) != cols || ( 1 << j ) != rows) {
		ri.Error (ERR_DROP, "Draw_StretchRaw: size not a power of 2: %i by %i", cols, rows);
	}

	RE_UploadCinematic (w, h, cols, rows, data, client, dirty);
	GL_BindToTMU(tr.scratchImage[client], TB_COLORMAP);

	if ( r_speeds->integer ) {
		end = ri.Milliseconds();
		ri.Printf( PRINT_ALL, "qglTexSubImage2D %i, %i: %i msec\n", cols, rows, end - start );
	}

	// FIXME: HUGE hack
	if (glRefConfig.framebufferObject)
	{
		FBO_Bind(backEnd.framePostProcessed ? NULL : tr.renderFbo);
	}

	RB_SetGL2D();

	VectorSet4(quadVerts[0], x,     y,     0.0f, 1.0f);
	VectorSet4(quadVerts[1], x + w, y,     0.0f, 1.0f);
	VectorSet4(quadVerts[2], x + w, y + h, 0.0f, 1.0f);
	VectorSet4(quadVerts[3], x,     y + h, 0.0f, 1.0f);

	VectorSet2(texCoords[0], 0.5f / cols,          0.5f / rows);
	VectorSet2(texCoords[1], (cols - 0.5f) / cols, 0.5f / rows);
	VectorSet2(texCoords[2], (cols - 0.5f) / cols, (rows - 0.5f) / rows);
	VectorSet2(texCoords[3], 0.5f / cols,          (rows - 0.5f) / rows);

	GLSL_BindProgram(&tr.textureColorShader);
	
	GLSL_SetUniformMat4(&tr.textureColorShader, UNIFORM_MODELVIEWPROJECTIONMATRIX, glState.modelviewProjection);
	GLSL_SetUniformVec4(&tr.textureColorShader, UNIFORM_COLOR, colorWhite);

	RB_InstantQuad2(quadVerts, texCoords);
}

void RE_UploadCinematic (int w, int h, int cols, int rows, byte *data, int client, qboolean dirty) {
	GLuint texture;

	if (!tr.scratchImage[client])
	{
		ri.Printf(PRINT_WARNING, "RE_UploadCinematic: scratch images not initialized\n");
		return;
	}

	texture = tr.scratchImage[client]->texnum;

	// if the scratchImage isn't in the format we want, specify it as a new texture
	if ( cols != tr.scratchImage[client]->width || rows != tr.scratchImage[client]->height ) {
		tr.scratchImage[client]->width = tr.scratchImage[client]->uploadWidth = cols;
		tr.scratchImage[client]->height = tr.scratchImage[client]->uploadHeight = rows;
		qglTextureImage2DEXT(texture, GL_TEXTURE_2D, 0, GL_RGB8, cols, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		qglTextureParameterfEXT(texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	} else {
		if (dirty) {
			// otherwise, just subimage upload it so that drivers can tell we are going to be changing
			// it and don't try and do a texture compression
			qglTextureSubImage2DEXT(texture, GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGBA, GL_UNSIGNED_BYTE, data);
		}
	}
}


/*
=============
RB_SetColor

=============
*/
static const void	*RB_SetColor( const void *data ) {
	const setColorCommand_t	*cmd;

	cmd = (const setColorCommand_t *)data;

	backEnd.color2D[0] = cmd->color[0] * 255;
	backEnd.color2D[1] = cmd->color[1] * 255;
	backEnd.color2D[2] = cmd->color[2] * 255;
	backEnd.color2D[3] = cmd->color[3] * 255;

	return (const void *)(cmd + 1);
}

/*
=============
RB_StretchPic
=============
*/
static const void *RB_StretchPic ( const void *data ) {
	const stretchPicCommand_t	*cmd;
	shader_t *shader;
	int		numVerts, numIndexes;

	cmd = (const stretchPicCommand_t *)data;

	// FIXME: HUGE hack
	if (glRefConfig.framebufferObject)
		FBO_Bind(backEnd.framePostProcessed ? NULL : tr.renderFbo);

	RB_SetGL2D();

	shader = cmd->shader;
	if ( !tess.numIndexes || shader != tess.shader ) {
		if ( tess.numIndexes ) {
			RB_EndSurface();
		}
		backEnd.currentEntity = &backEnd.entity2D;
		RB_BeginSurface( shader, 0, 0 );
	}

	RB_CHECKOVERFLOW( 4, 6 );
	numVerts = tess.numVertexes;
	numIndexes = tess.numIndexes;

	tess.numVertexes += 4;
	tess.numIndexes += 6;

	tess.indexes[ numIndexes ] = numVerts + 3;
	tess.indexes[ numIndexes + 1 ] = numVerts + 0;
	tess.indexes[ numIndexes + 2 ] = numVerts + 2;
	tess.indexes[ numIndexes + 3 ] = numVerts + 2;
	tess.indexes[ numIndexes + 4 ] = numVerts + 0;
	tess.indexes[ numIndexes + 5 ] = numVerts + 1;

	{
		uint16_t color[4];

		VectorScale4(backEnd.color2D, 257, color);

		VectorCopy4(color, tess.color[ numVerts ]);
		VectorCopy4(color, tess.color[ numVerts + 1]);
		VectorCopy4(color, tess.color[ numVerts + 2]);
		VectorCopy4(color, tess.color[ numVerts + 3 ]);
	}

	tess.xyz[ numVerts ][0] = cmd->x;
	tess.xyz[ numVerts ][1] = cmd->y;
	tess.xyz[ numVerts ][2] = 0;

	tess.texCoords[ numVerts ][0] = cmd->s1;
	tess.texCoords[ numVerts ][1] = cmd->t1;

	tess.xyz[ numVerts + 1 ][0] = cmd->x + cmd->w;
	tess.xyz[ numVerts + 1 ][1] = cmd->y;
	tess.xyz[ numVerts + 1 ][2] = 0;

	tess.texCoords[ numVerts + 1 ][0] = cmd->s2;
	tess.texCoords[ numVerts + 1 ][1] = cmd->t1;

	tess.xyz[ numVerts + 2 ][0] = cmd->x + cmd->w;
	tess.xyz[ numVerts + 2 ][1] = cmd->y + cmd->h;
	tess.xyz[ numVerts + 2 ][2] = 0;

	tess.texCoords[ numVerts + 2 ][0] = cmd->s2;
	tess.texCoords[ numVerts + 2 ][1] = cmd->t2;

	tess.xyz[ numVerts + 3 ][0] = cmd->x;
	tess.xyz[ numVerts + 3 ][1] = cmd->y + cmd->h;
	tess.xyz[ numVerts + 3 ][2] = 0;

	tess.texCoords[ numVerts + 3 ][0] = cmd->s1;
	tess.texCoords[ numVerts + 3 ][1] = cmd->t2;

	return (const void *)(cmd + 1);
}


/*
=============
RB_DrawSurfs

=============
*/
/* SSAO samples the resolved depth directly. Keep the nearest filter
 * for the shadow mask, sun rays and other depth readers. */
static void RB_SetRenderDepthFilter( GLenum filter ) {
	qglTextureParameteriEXT(tr.renderDepthImage->texnum, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	qglTextureParameteriEXT(tr.renderDepthImage->texnum, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

static void RB_PublishEffect(qboolean *previous, qboolean active, const char *cvar)
{
	if (*previous != active) {
		*previous = active;
		ri.Cvar_SetValue(cvar, active);
	}
}

static const drawSurfsCommand_t *playerMotionDrawCommand;
static int playerMotionDrawFrame = -1;

static const void *RB_DrawSurfs( const void *data, int *groupRemaining, qboolean *sharedViewport, qboolean tracePasses ) {
	const drawSurfsCommand_t	*cmd;
	qboolean isShadowView;
	qboolean portraitView, primaryWorld, traceWorld;
	int groupBounds[4];
	const int *clearBounds = NULL;
	qboolean flareDepthResolved = qfalse;

	// finish any 2D drawing if needed
	if ( tess.numIndexes ) {
		RB_EndSurface();
	}

	cmd = (const drawSurfsCommand_t *)data;

	backEnd.refdef = cmd->refdef;
	backEnd.viewParms = cmd->viewParms;
    if (!(cmd->refdef.rdflags & (RDF_NOWORLDMODEL | RDF_HYPERSPACE | RDF_OVA_ARENA_REPLAY)) &&
        !cmd->viewParms.isPortal && !cmd->viewParms.targetFbo && cmd->viewParms.stereoFrame == STEREO_CENTER) {
        playerMotionDrawCommand = cmd;
        playerMotionDrawFrame = cmd->viewParms.frameCount;
    }


	isShadowView = !!(backEnd.viewParms.flags & VPF_DEPTHSHADOW);
	portraitView = (cmd->refdef.rdflags & (RDF_OVA_PORTRAIT | RDF_NOWORLDMODEL)) ==
		(RDF_OVA_PORTRAIT | RDF_NOWORLDMODEL);
	primaryWorld = !(cmd->refdef.rdflags & RDF_NOWORLDMODEL) &&
		!isShadowView && !(cmd->viewParms.flags & VPF_SHADOWMAP) &&
		!cmd->viewParms.isPortal && !cmd->viewParms.targetFbo;
	traceWorld = tracePasses && primaryWorld && cmd->viewParms.stereoFrame == STEREO_CENTER;

	if ( !*groupRemaining && (cmd->refdef.rdflags & RDF_OVA_SCOREBOARD_PORTRAIT) &&
		!r_measureOverdraw->integer && r_shadows->integer != 2 ) {
		qboolean shared = qtrue;
		const int count = RB_ScoreboardDepthBounds( cmd, groupBounds, &shared );
		if ( count > 1 ) {
			*groupRemaining = count;
			clearBounds = groupBounds;
			*sharedViewport = shared && RB_CanReusePortraitViewport( groupBounds );
		}
	}
	RB_BeginDrawingView( !*groupRemaining, clearBounds, *groupRemaining && *sharedViewport );
	if ( *groupRemaining ) --*groupRemaining;

	if (glRefConfig.framebufferObject && (backEnd.viewParms.flags & VPF_DEPTHCLAMP) && glRefConfig.depthClamp)
	{
		qglEnable(GL_DEPTH_CLAMP);
	}

	if (glRefConfig.framebufferObject && !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL) && (r_depthPrepass->integer || isShadowView))
	{
		FBO_t *oldFbo = glState.currentFBO;
		vec4_t viewInfo;

		VectorSet4(viewInfo, backEnd.viewParms.zFar / r_znear->value, backEnd.viewParms.zFar, 0.0, 0.0);

		if ( traceWorld ) RB_GLTracePass( FRAME_TRACE_GL2_DEPTH, qfalse );
		backEnd.depthFill = qtrue;
		qglColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		RB_RenderDrawSurfList( cmd->drawSurfs, cmd->numDrawSurfs );
		qglColorMask(!backEnd.colorMask[0], !backEnd.colorMask[1], !backEnd.colorMask[2], !backEnd.colorMask[3]);
		backEnd.depthFill = qfalse;

		if (!isShadowView)
		{
			const qboolean sunShadow = r_sunlightMode->integer &&
				(backEnd.viewParms.flags & VPF_USESUNLIGHT);
			const qboolean ssao = r_postProcess->integer && r_ssao->integer && r_ssaoStrength->integer && tr.screenSsaoFbo &&
				!backEnd.viewParms.targetFbo && !backEnd.isHyperspace && !r_fullbright->integer &&
				!r_lightmap->integer && (tr.renderFbo || !glRefConfig.intelGraphics);
			const qboolean sunRays = r_postProcess->integer && r_drawSunRays->integer && tr.sunRaysFbo;
			const qboolean filteredShadowDepth = tr.hdrDepthFbo && sunShadow && r_shadowBlur->integer;
			const qboolean depthTexture = sunShadow || ssao || sunRays;

			/* Only resolve or copy depth for passes that sample it. Flares
			 * also read the MSAA resolve buffer later in this view. */
			if (tr.msaaResolveFbo && (depthTexture || (r_flares->integer && r_flareStrength->integer)))
			{
				// If we're using multisampling, resolve the depth first
				FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
				flareDepthResolved = qtrue;
			}
			else if (tr.renderFbo == NULL && tr.renderDepthImage && depthTexture)
			{
				// If we're rendering directly to the screen, copy the depth to a texture
				// This is incredibly slow on Intel Graphics, so just skip it on there
				if (!glRefConfig.intelGraphics)
					qglCopyTextureSubImage2DEXT(tr.renderDepthImage->texnum, GL_TEXTURE_2D, 0, 0, 0, 0, 0, glConfig.vidWidth, glConfig.vidHeight);
			}

			if (filteredShadowDepth)
			{
				// need the depth in a texture we can do GL_LINEAR sampling on, so copy it to an HDR image
				vec4_t srcTexCoords;

				VectorSet4(srcTexCoords, 0.0f, 0.0f, 1.0f, 1.0f);

				FBO_BlitFromTexture(tr.renderDepthImage, srcTexCoords, NULL, tr.hdrDepthFbo, NULL, NULL, NULL, 0);
			}

			if (sunShadow)
			{
				vec4_t quadVerts[4];
				vec2_t texCoords[4];
				vec4_t box;

				FBO_Bind(tr.screenShadowFbo);

				box[0] = backEnd.viewParms.viewportX      * tr.screenShadowFbo->width / (float)glConfig.vidWidth;
				box[1] = backEnd.viewParms.viewportY      * tr.screenShadowFbo->height / (float)glConfig.vidHeight;
				box[2] = backEnd.viewParms.viewportWidth  * tr.screenShadowFbo->width / (float)glConfig.vidWidth;
				box[3] = backEnd.viewParms.viewportHeight * tr.screenShadowFbo->height / (float)glConfig.vidHeight;

				qglViewport(box[0], box[1], box[2], box[3]);
				qglScissor(box[0], box[1], box[2], box[3]);

				box[0] = backEnd.viewParms.viewportX / (float)glConfig.vidWidth;
				box[1] = backEnd.viewParms.viewportY / (float)glConfig.vidHeight;
				box[2] = box[0] + backEnd.viewParms.viewportWidth / (float)glConfig.vidWidth;
				box[3] = box[1] + backEnd.viewParms.viewportHeight / (float)glConfig.vidHeight;

				texCoords[0][0] = box[0]; texCoords[0][1] = box[3];
				texCoords[1][0] = box[2]; texCoords[1][1] = box[3];
				texCoords[2][0] = box[2]; texCoords[2][1] = box[1];
				texCoords[3][0] = box[0]; texCoords[3][1] = box[1];

				box[0] = -1.0f;
				box[1] = -1.0f;
				box[2] = 1.0f;
				box[3] = 1.0f;

				VectorSet4(quadVerts[0], box[0], box[3], 0, 1);
				VectorSet4(quadVerts[1], box[2], box[3], 0, 1);
				VectorSet4(quadVerts[2], box[2], box[1], 0, 1);
				VectorSet4(quadVerts[3], box[0], box[1], 0, 1);

				GL_State(GLS_DEPTHTEST_DISABLE);

				GLSL_BindProgram(&tr.shadowmaskShader);

				GL_BindToTMU(tr.renderDepthImage, TB_COLORMAP);

				if (r_shadowCascadeZFar->integer != 0)
				{
					GL_BindToTMU(tr.sunShadowDepthImage[0], TB_SHADOWMAP);
					GL_BindToTMU(tr.sunShadowDepthImage[1], TB_SHADOWMAP2);
					GL_BindToTMU(tr.sunShadowDepthImage[2], TB_SHADOWMAP3);
					GL_BindToTMU(tr.sunShadowDepthImage[3], TB_SHADOWMAP4);

					GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP, backEnd.refdef.sunShadowMvp[0]);
					GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP2, backEnd.refdef.sunShadowMvp[1]);
					GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP3, backEnd.refdef.sunShadowMvp[2]);
					GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP4, backEnd.refdef.sunShadowMvp[3]);
				}
				else
				{
					GL_BindToTMU(tr.sunShadowDepthImage[3], TB_SHADOWMAP);
					GLSL_SetUniformMat4(&tr.shadowmaskShader, UNIFORM_SHADOWMVP, backEnd.refdef.sunShadowMvp[3]);
				}

				GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWORIGIN, backEnd.refdef.vieworg);
				{
					vec3_t viewVector;

					float zmax = backEnd.viewParms.zFar;
					float ymax = zmax * tan(backEnd.viewParms.fovY * M_PI / 360.0f);
					float xmax = zmax * tan(backEnd.viewParms.fovX * M_PI / 360.0f);

					VectorScale(backEnd.refdef.viewaxis[0], zmax, viewVector);
					GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWFORWARD, viewVector);
					VectorScale(backEnd.refdef.viewaxis[1], xmax, viewVector);
					GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWLEFT, viewVector);
					VectorScale(backEnd.refdef.viewaxis[2], ymax, viewVector);
					GLSL_SetUniformVec3(&tr.shadowmaskShader, UNIFORM_VIEWUP, viewVector);

					GLSL_SetUniformVec4(&tr.shadowmaskShader, UNIFORM_VIEWINFO, viewInfo);
				}

				RB_InstantQuad2(quadVerts, texCoords); //, color, shaderProgram, invTexRes);

				if (r_shadowBlur->integer)
				{
					viewInfo[2] = 1.0f / (float)(tr.screenScratchFbo->width);
					viewInfo[3] = 1.0f / (float)(tr.screenScratchFbo->height);

					FBO_Bind(tr.screenScratchFbo);

					GLSL_BindProgram(&tr.depthBlurShader[0]);

					GL_BindToTMU(tr.screenShadowImage, TB_COLORMAP);
					GL_BindToTMU(tr.hdrDepthImage, TB_LIGHTMAP);

					GLSL_SetUniformVec4(&tr.depthBlurShader[0], UNIFORM_VIEWINFO, viewInfo);

					RB_InstantQuad2(quadVerts, texCoords);

					FBO_Bind(tr.screenShadowFbo);

					GLSL_BindProgram(&tr.depthBlurShader[1]);

					GL_BindToTMU(tr.screenScratchImage, TB_COLORMAP);
					GL_BindToTMU(tr.hdrDepthImage, TB_LIGHTMAP);

					GLSL_SetUniformVec4(&tr.depthBlurShader[1], UNIFORM_VIEWINFO, viewInfo);

					RB_InstantQuad2(quadVerts, texCoords);
				}
			}

			if (ssao)
			{
				vec4_t quadVerts[4];
				vec2_t texCoords[4];

				RB_SetRenderDepthFilter(GL_NEAREST);

				viewInfo[2] = tan(backEnd.viewParms.fovX * M_PI / 360.0f);
				viewInfo[3] = tan(backEnd.viewParms.fovY * M_PI / 360.0f);

				FBO_Bind(tr.quarterFbo[0]);

				qglViewport(0, 0, tr.quarterFbo[0]->width, tr.quarterFbo[0]->height);
				qglScissor(0, 0, tr.quarterFbo[0]->width, tr.quarterFbo[0]->height);

				VectorSet4(quadVerts[0], -1,  1, 0, 1);
				VectorSet4(quadVerts[1],  1,  1, 0, 1);
				VectorSet4(quadVerts[2],  1, -1, 0, 1);
				VectorSet4(quadVerts[3], -1, -1, 0, 1);

				texCoords[0][0] = 0; texCoords[0][1] = 1;
				texCoords[1][0] = 1; texCoords[1][1] = 1;
				texCoords[2][0] = 1; texCoords[2][1] = 0;
				texCoords[3][0] = 0; texCoords[3][1] = 0;

				GL_State( GLS_DEPTHTEST_DISABLE );

				GLSL_BindProgram(&tr.ssaoShader);

				GL_BindToTMU(tr.renderDepthImage, TB_COLORMAP);

				GLSL_SetUniformVec4(&tr.ssaoShader, UNIFORM_VIEWINFO, viewInfo);
				{
					const vec4_t amount = {r_ssaoStrength->integer * .01f,
						1.0f / tr.renderDepthImage->width, 1.0f / tr.renderDepthImage->height, 0};
					GLSL_SetUniformVec4(&tr.ssaoShader, UNIFORM_COLOR, amount);
				}

				RB_InstantQuad2(quadVerts, texCoords); //, color, shaderProgram, invTexRes);


				viewInfo[2] = 1.0f / (float)(tr.quarterImage[0]->width);
				viewInfo[3] = 1.0f / (float)(tr.quarterImage[0]->height);

				FBO_Bind(tr.quarterFbo[1]);

				qglViewport(0, 0, tr.quarterFbo[1]->width, tr.quarterFbo[1]->height);
				qglScissor(0, 0, tr.quarterFbo[1]->width, tr.quarterFbo[1]->height);

				GLSL_BindProgram(&tr.depthBlurShader[0]);

				GL_BindToTMU(tr.quarterImage[0],  TB_COLORMAP);
				GL_BindToTMU(tr.renderDepthImage, TB_LIGHTMAP);

				GLSL_SetUniformVec4(&tr.depthBlurShader[0], UNIFORM_VIEWINFO, viewInfo);

				RB_InstantQuad2(quadVerts, texCoords); //, color, shaderProgram, invTexRes);


				FBO_Bind(tr.screenSsaoFbo);

				qglViewport(0, 0, tr.screenSsaoFbo->width, tr.screenSsaoFbo->height);
				qglScissor(0, 0, tr.screenSsaoFbo->width, tr.screenSsaoFbo->height);

				GLSL_BindProgram(&tr.depthBlurShader[1]);

				GL_BindToTMU(tr.quarterImage[1],  TB_COLORMAP);
				GL_BindToTMU(tr.renderDepthImage, TB_LIGHTMAP);

				GLSL_SetUniformVec4(&tr.depthBlurShader[1], UNIFORM_VIEWINFO, viewInfo);


				RB_InstantQuad2(quadVerts, texCoords); //, color, shaderProgram, invTexRes);
				RB_SetRenderDepthFilter(GL_NEAREST);
				GL_BindToTMU(tr.screenSsaoImage, TB_SSAO);
				VectorSet2(backEnd.ssaoUvScale, 1.0f / tr.renderDepthImage->width,
					1.0f / tr.renderDepthImage->height);
			}
		}

		// reset viewport and scissor
		FBO_Bind(oldFbo);
		SetViewportAndScissor();
		if ( traceWorld ) RB_GLTracePass( FRAME_TRACE_GL2_DEPTH, qtrue );
	}

	if (glRefConfig.framebufferObject && (backEnd.viewParms.flags & VPF_DEPTHCLAMP) && glRefConfig.depthClamp)
	{
		qglDisable(GL_DEPTH_CLAMP);
	}

	if (!isShadowView)
	{
		if ( traceWorld ) RB_GLTraceWorldBoundary( GL_TRACE_WORLD_BEGIN );
		backEnd.specularMapDrawn = qfalse;
		if (primaryWorld)
			backEnd.ssrMaterialDrawn = qfalse;
		backEnd.ssrMaterialCapture = primaryWorld && tr.renderFbo && glState.currentFBO == tr.renderFbo &&
			tr.postEffectsShader.program && glRefConfig.textureFloat &&
			qglBindFragDataLocation && qglDrawBuffers && qglClearBufferfv &&
			(glRefConfig.glslMajorVersion > 1 || (glRefConfig.glslMajorVersion == 1 && glRefConfig.glslMinorVersion >= 30)) &&
			cmd->viewParms.stereoFrame == STEREO_CENTER &&
			r_postProcess->integer && r_screenSpaceReflections->integer && r_screenSpaceReflectionStrength->integer &&
			!r_fullbright->integer && !r_lightmap->integer;
        if (primaryWorld) {
            numPlayerIcons = 0;
            deferPlayerIcons = glState.currentFBO == tr.renderFbo && tr.renderFbo && tr.renderDepthImage &&
                r_postProcess->integer && r_screenSpaceReflections->integer && r_screenSpaceReflectionStrength->integer &&
                !backEnd.isHyperspace && !r_fullbright->integer && !r_lightmap->integer &&
                tr.postEffectsShader.program && FBO_PostEffects();
        }
		RB_RenderDrawSurfList( cmd->drawSurfs, cmd->numDrawSurfs );
        deferPlayerIcons = qfalse;
		backEnd.ssrMaterialCapture = qfalse;
		if (primaryWorld) {
			RB_PublishEffect(&tr.ssaoActive, backEnd.ssaoUvScale[0] > 0.0f, "r_gl2SsaoActive");
			RB_PublishEffect(&tr.specularMapActive, backEnd.specularMapDrawn, "r_gl2SpecularMapActive");
		}
		VectorSet2(backEnd.ssaoUvScale, 0.0f, 0.0f);
		if ( traceWorld ) RB_GLTraceWorldBoundary( GL_TRACE_WORLD_SURFACES_END );

		/* Portraits are isolated HUD views. Keep the world's sun-ray
		 * framebuffer and flare state associated with its own view. */
		if (portraitView)
			return (const void *)(cmd + 1);

		if (r_drawSun->integer)
		{
			RB_DrawSun( 0.1f, tr.sunShader );
		}

		if (glRefConfig.framebufferObject && r_postProcess->integer &&
			r_drawSunRays->integer && r_sunRayStrength->integer &&
			backEnd.skyRenderedThisView && tr.sunRaysFbo &&
			VectorLengthSquared(tr.sunLight) > 0.0f)
		{
			FBO_t *oldFbo = glState.currentFBO;
			FBO_Bind(tr.sunRaysFbo);
			
			qglClearColor( 0.0f, 0.0f, 0.0f, 1.0f );
			qglClear( GL_COLOR_BUFFER_BIT );

			/* The current depth-tested sun mask provides occlusion for the rays. */
			RB_DrawSun(0.3f, tr.sunFlareShader);

			FBO_Bind(oldFbo);
		}

		// darken down any stencil shadows
		RB_ShadowFinish();		

		// add light flares on lights that aren't obscured
		RB_RenderFlares(flareDepthResolved);
		if ( traceWorld ) RB_GLTraceWorldBoundary( GL_TRACE_WORLD_END );
	}

	if (glRefConfig.framebufferObject && tr.renderCubeFbo && backEnd.viewParms.targetFbo == tr.renderCubeFbo)
	{
		cubemap_t *cubemap = &tr.cubemaps[backEnd.viewParms.targetFboCubemapIndex];

		FBO_Bind(NULL);
		if (cubemap && cubemap->image)
			qglGenerateTextureMipmapEXT(cubemap->image->texnum, GL_TEXTURE_CUBE_MAP);
	}

	return (const void *)(cmd + 1);
}


/*
=============
RB_DrawBuffer

=============
*/
static const void	*RB_DrawBuffer( const void *data ) {
	const drawBufferCommand_t	*cmd;

	cmd = (const drawBufferCommand_t *)data;

	// finish any 2D drawing if needed
	if(tess.numIndexes)
		RB_EndSurface();

	if (glRefConfig.framebufferObject)
		FBO_Bind(NULL);

	qglDrawBuffer( cmd->buffer );

	// clear screen for debugging
	if ( r_clear->integer ) {
		qglClearColor( 1, 0, 0.5, 1 );
		qglClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
	}

	return (const void *)(cmd + 1);
}

/*
===============
RB_ShowImages

Draw all the images to the screen, on top of whatever
was there.  This is used to test for texture thrashing.

Also called by RE_EndRegistration
===============
*/
void RB_ShowImages( void ) {
	int		i;
	image_t	*image;
	float	x, y, w, h;
	int		start, end;

	RB_SetGL2D();

	qglClear( GL_COLOR_BUFFER_BIT );

	qglFinish();

	start = ri.Milliseconds();

	for ( i=0 ; i<tr.numImages ; i++ ) {
		image = tr.images[i];

		w = glConfig.vidWidth / 20;
		h = glConfig.vidHeight / 15;
		x = i % 20 * w;
		y = i / 20 * h;

		// show in proportional size in mode 2
		if ( r_showImages->integer == 2 ) {
			w *= image->uploadWidth / 512.0f;
			h *= image->uploadHeight / 512.0f;
		}

		{
			vec4_t quadVerts[4];

			GL_BindToTMU(image, TB_COLORMAP);

			VectorSet4(quadVerts[0], x, y, 0, 1);
			VectorSet4(quadVerts[1], x + w, y, 0, 1);
			VectorSet4(quadVerts[2], x + w, y + h, 0, 1);
			VectorSet4(quadVerts[3], x, y + h, 0, 1);

			RB_InstantQuad(quadVerts);
		}
	}

	qglFinish();

	end = ri.Milliseconds();
	ri.Printf( PRINT_ALL, "%i msec to draw all images\n", end - start );

}

/*
=============
RB_ColorMask

=============
*/
static const void *RB_ColorMask(const void *data)
{
	const colorMaskCommand_t *cmd = data;

	// finish any 2D drawing if needed
	if(tess.numIndexes)
		RB_EndSurface();

	if (glRefConfig.framebufferObject)
	{
		// reverse color mask, so 0 0 0 0 is the default
		backEnd.colorMask[0] = !cmd->rgba[0];
		backEnd.colorMask[1] = !cmd->rgba[1];
		backEnd.colorMask[2] = !cmd->rgba[2];
		backEnd.colorMask[3] = !cmd->rgba[3];
	}

	qglColorMask(cmd->rgba[0], cmd->rgba[1], cmd->rgba[2], cmd->rgba[3]);
	
	return (const void *)(cmd + 1);
}

/*
=============
RB_ClearDepth

=============
*/
static const void *RB_ClearDepth(const void *data)
{
	const clearDepthCommand_t *cmd = data;
	
	// finish any 2D drawing if needed
	if(tess.numIndexes)
		RB_EndSurface();

	// texture swapping test
	if (r_showImages->integer)
		RB_ShowImages();

	if (glRefConfig.framebufferObject)
	{
		if (!tr.renderFbo || backEnd.framePostProcessed)
		{
			FBO_Bind(NULL);
		}
		else
		{
			FBO_Bind(tr.renderFbo);
		}
	}

	qglClear(GL_DEPTH_BUFFER_BIT);

	// if we're doing MSAA, clear the depth texture for the resolve buffer
	if (tr.msaaResolveFbo)
	{
		FBO_Bind(tr.msaaResolveFbo);
		qglClear(GL_DEPTH_BUFFER_BIT);
	}

	
	return (const void *)(cmd + 1);
}


/*
=============
RB_SwapBuffers

=============
*/
static void RB_ResolvePresentation( qboolean tracePasses ) {
	if (glRefConfig.framebufferObject && !backEnd.framePostProcessed && tr.renderFbo)
	{
		if ( tracePasses ) RB_GLTracePass( FRAME_TRACE_GL2_SWAP_BLIT, qfalse );
		if (tr.msaaResolveFbo && r_hdr->integer)
		{
			// Resolve HDR samples before blitting to the default framebuffer.
			FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
			FBO_FastBlit(tr.msaaResolveFbo, NULL, NULL, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}
		else
		{
			FBO_FastBlit(tr.renderFbo, NULL, NULL, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}
		if ( tracePasses ) RB_GLTracePass( FRAME_TRACE_GL2_SWAP_BLIT, qtrue );
	}
}

static const void *RB_BeginCaptureOverlay( const void *data, qboolean tracePasses ) {
	const swapBuffersCommand_t *cmd = data;

	if ( tess.numIndexes ) RB_EndSurface();
	RB_ResolvePresentation( tracePasses );
	if ( glRefConfig.framebufferObject ) FBO_Bind( NULL );
	RB_TakeVideoFrame( &cmd->capture );
	backEnd.framePostProcessed = qtrue;
	backEnd.projection2D = qfalse;
	return cmd + 1;
}

static const void	*RB_SwapBuffers( const void *data, qboolean tracePasses, qboolean traceTrailing2D ) {
	const swapBuffersCommand_t	*cmd;

	// finish any 2D drawing if needed
	if ( tess.numIndexes ) {
		RB_EndSurface();
	}

	if ( traceTrailing2D ) RB_GLTracePass( FRAME_TRACE_GL2_TRAILING_2D, qtrue );

	// texture swapping test
	if ( r_showImages->integer ) {
		RB_ShowImages();
	}

	cmd = (const swapBuffersCommand_t *)data;

	// we measure overdraw by reading back the stencil buffer and
	// counting up the number of increments that have happened
	if ( r_measureOverdraw->integer ) {
		int i;
		long sum = 0;
		unsigned char *stencilReadback;

		stencilReadback = ri.Hunk_AllocateTempMemory( glConfig.vidWidth * glConfig.vidHeight );
		qglReadPixels( 0, 0, glConfig.vidWidth, glConfig.vidHeight, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, stencilReadback );

		for ( i = 0; i < glConfig.vidWidth * glConfig.vidHeight; i++ ) {
			sum += stencilReadback[i];
		}

		backEnd.pc.c_overDraw += sum;
		ri.Hunk_FreeTempMemory( stencilReadback );
	}

	RB_ResolvePresentation( tracePasses );

	if ( !glState.finishCalled ) {
		qglFinish();
	}

//	GLimp_LogComment( "***************** RB_SwapBuffers *****************\n\n\n" );

	/* Resolve first, then read the same back buffer that will be presented. */
	if ( cmd->capture.captureBuffer ) {
		if ( glRefConfig.framebufferObject ) FBO_Bind( NULL );
		RB_TakeVideoFrame( &cmd->capture );
	}
	RB_EndTessStreamFrame();
	RB_GLTraceEnd();
	ri.GLimp_EndFrame();

	backEnd.framePostProcessed = qfalse;
	backEnd.projection2D = qfalse;

	return (const void *)(cmd + 1);
}

/*
=============
RB_CapShadowMap

=============
*/
static const void *RB_CapShadowMap(const void *data)
{
	const capShadowmapCommand_t *cmd = data;

	// finish any 2D drawing if needed
	if(tess.numIndexes)
		RB_EndSurface();

	if (cmd->map != -1)
	{
		if (cmd->cubeSide != -1)
		{
			if (tr.shadowCubemaps[cmd->map])
			{
				qglCopyTextureSubImage2DEXT(tr.shadowCubemaps[cmd->map]->texnum, GL_TEXTURE_CUBE_MAP_POSITIVE_X + cmd->cubeSide, 0, 0, 0, backEnd.refdef.x, glConfig.vidHeight - ( backEnd.refdef.y + PSHADOW_MAP_SIZE ), PSHADOW_MAP_SIZE, PSHADOW_MAP_SIZE);
			}
		}
		else
		{
			if (tr.pshadowMaps[cmd->map])
			{
				qglCopyTextureSubImage2DEXT(tr.pshadowMaps[cmd->map]->texnum, GL_TEXTURE_2D, 0, 0, 0, backEnd.refdef.x, glConfig.vidHeight - (backEnd.refdef.y + PSHADOW_MAP_SIZE), PSHADOW_MAP_SIZE, PSHADOW_MAP_SIZE);
			}
		}
	}

	return (const void *)(cmd + 1);
}


/*
=============
RB_PostProcess

=============
*/
static qboolean RB_PlayerModelMoving(const trRefEntity_t *entity)
{
    return entity->hasPreviousPlayerTransform &&
        (!VectorCompare(entity->previousPlayerOrigin, entity->e.origin) ||
         !VectorCompare(entity->previousPlayerAxis[0], entity->e.axis[0]) ||
         !VectorCompare(entity->previousPlayerAxis[1], entity->e.axis[1]) ||
         !VectorCompare(entity->previousPlayerAxis[2], entity->e.axis[2]));
}

static qboolean playerVelocityTess;
static qboolean playerVelocityDrew;

qboolean RB_PlayerVelocityTess(void)
{
    shaderProgram_t *program = &tr.playerVelocityShader;
    if (!playerVelocityTess)
        return qfalse;
    if (tess.useInternalVao)
        RB_UpdateTessVao(ATTR_POSITION, qfalse);
    GLSL_SetUniformFloat(program, UNIFORM_VERTEXLERP,
        glState.vertexAnimation ? glState.vertexAttribsInterpolation : 0.0f);
    R_DrawElements(tess.numIndexes, tess.firstIndex);
    tess.numIndexes = tess.numVertexes = 0;
    playerVelocityDrew = qtrue;
    return qtrue;
}

static qboolean RB_RasterPlayerVelocity(const postProcessCommand_t *cmd, const viewParms_t *previousView)
{
    const trRefEntity_t *savedEntity = backEnd.currentEntity;
    const drawSurfsCommand_t *drawCommand;
    shaderProgram_t *program = &tr.playerVelocityShader;
    FBO_t *savedFbo = glState.currentFBO;
    FBO_t *target;
    static const vec4_t clear = {0, 0, 0, 0};
    int i;

    if (!program->program || !qglClearBufferfv || playerMotionDrawFrame != cmd->viewParms.frameCount ||
        cmd->viewParms.viewportX || cmd->viewParms.viewportY || !tr.renderFbo ||
        cmd->viewParms.viewportWidth != tr.renderFbo->width || cmd->viewParms.viewportHeight != tr.renderFbo->height)
        return qfalse;
    for (i = 0; i < backEnd.refdef.num_entities; ++i)
        if (RB_PlayerModelMoving(&backEnd.refdef.entities[i]))
            break;
    if (i == backEnd.refdef.num_entities || !(target = FBO_PlayerVelocity()))
        return qfalse;

    drawCommand = playerMotionDrawCommand;
    FBO_Bind(target);
    qglClearBufferfv(GL_COLOR, 0, clear);
    GL_State(GLS_DEPTHFUNC_EQUAL);
    GL_Cull(CT_TWO_SIDED);
    GLSL_BindProgram(program);
    playerVelocityTess = qtrue;
    playerVelocityDrew = qfalse;
    for (i = 0; i < drawCommand->numDrawSurfs; ++i) {
        drawSurf_t *draw = &drawCommand->drawSurfs[i];
        int entityNum, fogNum, dlightMap, pshadowMap;
        shader_t *shader;
        const shaderStage_t *stage;
        const trRefEntity_t *entity;
        trRefEntity_t previousEntity;
        orientationr_t model;
        mat4_t currentMvp, previousStaticMvp, previousModelMvp;
        if (*draw->surface != SF_MDV && *draw->surface != SF_VAO_MDVMESH)
            continue;
        R_DecomposeSort(draw->sort, &entityNum, &shader, &fogNum, &dlightMap, &pshadowMap);
        if (entityNum == REFENTITYNUM_WORLD || shader->sort != SS_OPAQUE || shader->remappedShader ||
            shader->polygonOffset || shader->numDeforms || shader == tr.shadowShader)
            continue;
        stage = shader->stages[0];
        if (!stage || !(stage->stateBits & GLS_DEPTHMASK_TRUE) || (stage->stateBits & (GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS | GLS_ATEST_BITS)))
            continue;
        entity = &backEnd.refdef.entities[entityNum];
        if (!RB_PlayerModelMoving(entity))
            continue;

        previousEntity.e.reType = RT_MODEL;
        previousEntity.e.nonNormalizedAxes = entity->e.nonNormalizedAxes;
        VectorCopy(entity->previousPlayerOrigin, previousEntity.e.origin);
        Com_Memcpy(previousEntity.e.axis, entity->previousPlayerAxis, sizeof(previousEntity.e.axis));
        R_RotateForEntity(entity, &cmd->viewParms, &model);
        Mat4Multiply(cmd->viewParms.projectionMatrix, model.modelMatrix, currentMvp);
        R_RotateForEntity(entity, previousView, &model);
        Mat4Multiply(previousView->projectionMatrix, model.modelMatrix, previousStaticMvp);
        R_RotateForEntity(&previousEntity, previousView, &model);
        Mat4Multiply(previousView->projectionMatrix, model.modelMatrix, previousModelMvp);

        backEnd.currentEntity = entity;
        glState.vertexAnimation = qfalse;
        GLSL_SetUniformMat4(program, UNIFORM_MODELVIEWPROJECTIONMATRIX, currentMvp);
        GLSL_SetUniformMat4(program, UNIFORM_MODELMATRIX, previousStaticMvp);
        GLSL_SetUniformMat4(program, UNIFORM_PREVIOUSMODELPROJECTION, previousModelMvp);
        RB_BeginSurface(shader, fogNum, 0);
        rb_surfaceTable[*draw->surface](draw->surface);
        RB_EndSurface();
    }
    playerVelocityTess = qfalse;
    glState.vertexAnimation = qfalse;
    backEnd.currentEntity = savedEntity;
    if (playerVelocityDrew && tr.playerVelocityResolveFbo)
        FBO_FastBlit(target, NULL, tr.playerVelocityResolveFbo, NULL, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    FBO_Bind(savedFbo);
    return playerVelocityDrew;
}

static void RB_CameraMotion(const postProcessCommand_t *cmd, mat4_t transform, vec3_t projection)
{
    static ovaCameraMotion_t history;
    const viewParms_t *view = &cmd->viewParms;
    const int64_t sampledAt = ri.Microseconds();
    const int64_t elapsed = sampledAt - history.sampledAt;
    const int64_t sceneElapsed = (int64_t)cmd->refdef.time - history.time;
    const qboolean cut = (cmd->refdef.rdflags & RDF_OVA_CAMERA_CUT) != 0;
    if ((cmd->refdef.rdflags & (RDF_HYPERSPACE | RDF_OVA_ARENA_REPLAY)) ||
        view->isPortal || view->stereoFrame != STEREO_CENTER) {
        history.sampledAt = 0;
        projection[2] = 0;
        return;
    }

    if (!cut && r_motionBlurExposureMs->value > 0 &&
        (int64_t)view->frameCount - history.previous.frameCount == 1 &&
        history.sampledAt > 0 && elapsed > 0 && elapsed <= 50000 && sceneElapsed >= 0 && sceneElapsed <= 50 &&
        view->projectionMatrix[0] == history.previous.projectionMatrix[0] &&
        view->projectionMatrix[5] == history.previous.projectionMatrix[5]) {
        const viewParms_t previous = history.previous;
        const qboolean stationary = VectorCompare(view->or.origin, previous.or.origin) &&
            VectorCompare(view->or.axis[0], previous.or.axis[0]) && VectorCompare(view->or.axis[1], previous.or.axis[1]);
        OVA_CameraMotion(&history, view, cmd->refdef.time, sampledAt, r_motionBlurExposureMs->value, cut, transform, projection);
        if ((stationary || projection[2] > 0.0f) && RB_RasterPlayerVelocity(cmd, &previous)) {
            if (stationary) {
                transform[0] = transform[5] = transform[10] = transform[15] = 1.0f;
                projection[2] = r_motionBlurExposureMs->value * 1000.0f / elapsed;
            }
            projection[2] = -projection[2];
        }
    } else {
        OVA_CameraMotion(&history, view, cmd->refdef.time, sampledAt, r_motionBlurExposureMs->value, cut, transform, projection);
    }
}

static void RB_PublishPostEffects(qboolean effects, qboolean motion, qboolean toneMap, qboolean reflection, qboolean haze)
{
	RB_PublishEffect(&tr.dofActive, effects && r_depthOfField->integer && r_depthOfFieldStrength->integer, "r_gl2DepthOfFieldActive");
	RB_PublishEffect(&tr.motionBlurActive, effects && motion, "r_gl2MotionBlurActive");
	RB_PublishEffect(&tr.colorGradeActive, effects && r_colorGrade->integer &&
		(r_colorGrade->integer < 3 || r_cinemaStrength->integer), "r_gl2ColorGradeActive");
	RB_PublishEffect(&tr.sharpeningActive, effects && r_adaptiveSharpening->integer && r_sharpenStrength->integer, "r_gl2SharpeningActive");
	RB_PublishEffect(&tr.toneMapActive, toneMap, "r_gl2ToneMapActive");
	RB_PublishEffect(&tr.reflectionActive, effects && reflection, "r_gl2ReflectionsActive");
	RB_PublishEffect(&tr.depthHazeActive, effects && haze, "r_gl2DepthHazeActive");
}

static qboolean RB_HdrBloom(FBO_t *srcFbo, ivec4_t srcBox, ivec4_t dstBox)
{
	shaderProgram_t *shader = &tr.hdrBloomShader;
	FBO_t *glow, *scratch;
	ivec4_t glowBox;
	vec4_t settings, bounds, add;

	if (!r_bloom->integer || r_bloomStrength->value <= 0.0f || !shader->program)
		return qfalse;
	if (!FBO_HdrBloomTargets()) return qfalse;

	glow = tr.hdrBloomFbo[0];
	scratch = tr.hdrBloomFbo[1];
	VectorSet4(glowBox, 0, 0, glow->width, glow->height);
	VectorSet4(bounds, (float)srcBox[0] / srcFbo->width, (float)srcBox[1] / srcFbo->height,
		(float)(srcBox[0] + srcBox[2]) / srcFbo->width,
		(float)(srcBox[1] + srcBox[3]) / srcFbo->height);
	GLSL_BindProgram(shader);
	VectorSet4(settings, r_bloomThreshold->value, 0.0f, 0.0f, 0.0f);
	GLSL_SetUniformVec4(shader, UNIFORM_VIEWINFO, settings);
	/* Explicit rectangles keep the extraction and blur in framebuffer coordinates. */
	FBO_Blit(srcFbo, srcBox, NULL, glow, glowBox, shader, bounds, 0);
	VectorSet4(settings, 0.0f, 1.0f, 0.0f, 0.0f);
	GLSL_SetUniformVec4(shader, UNIFORM_VIEWINFO, settings);
	FBO_Blit(glow, glowBox, NULL, scratch, glowBox, shader, NULL, 0);
	VectorSet4(settings, 0.0f, 0.0f, 1.0f, 0.0f);
	GLSL_SetUniformVec4(shader, UNIFORM_VIEWINFO, settings);
	FBO_Blit(scratch, glowBox, NULL, glow, glowBox, shader, NULL, 0);

	VectorSet4(add, r_bloomStrength->value, r_bloomStrength->value, r_bloomStrength->value, 0);
	FBO_Blit(glow, glowBox, NULL, srcFbo, dstBox, NULL, add, GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE);
	return qtrue;
}

static const void *RB_PostProcess(const void *data, qboolean tracePasses)
{
	const postProcessCommand_t *cmd = data;
	const qboolean worldView = !(cmd->refdef.rdflags & RDF_NOWORLDMODEL);
	FBO_t *srcFbo;
	ivec4_t srcBox, dstBox;
	qboolean autoExposure, tracePost, postDepth, toneMap;
	qboolean postEffects = qfalse, motion = qfalse, reflection = qfalse, haze = qfalse;
	const qboolean dof = r_depthOfField->integer && r_depthOfFieldStrength->integer;
	mat4_t motionTransform;
	vec3_t motionProjection;

	// finish any 2D drawing if needed
	if(tess.numIndexes)
		RB_EndSurface();

	if (!glRefConfig.framebufferObject || !r_postProcess->integer)
	{
		if (worldView) {
			RB_PublishEffect(&tr.ssrMaterialActive, qfalse, "r_gl2SsrMaterialActive");
			RB_PublishEffect(&tr.bloomActive, qfalse, "r_gl2BloomActive");
			RB_PublishPostEffects(qfalse, qfalse, qfalse, qfalse, qfalse);
		}
		return (const void *)(cmd + 1);
	}

	if (cmd)
	{
		backEnd.refdef = cmd->refdef;
		backEnd.viewParms = cmd->viewParms;
	}

	tracePost = tracePasses && cmd->viewParms.stereoFrame == STEREO_CENTER;
	if ( tracePost ) RB_GLTracePass( FRAME_TRACE_GL2_POST, qfalse );
	srcFbo = tr.renderFbo;
	if ((dof || r_motionBlur->integer || r_colorGrade->integer || r_depthHaze->integer ||
	     r_adaptiveSharpening->integer || r_screenSpaceReflections->integer) && tr.postEffectsShader.program &&
	    !(cmd->refdef.rdflags & RDF_NOWORLDMODEL) && cmd->viewParms.zFar > r_znear->value) {
		if (r_motionBlur->integer && r_motionBlurStrength->integer) {
			RB_CameraMotion(cmd, motionTransform, motionProjection);
			motion = motionProjection[2] != 0.0f;
		}
		reflection = r_screenSpaceReflections->integer && r_screenSpaceReflectionStrength->integer &&
			!backEnd.isHyperspace &&
			!r_fullbright->integer && !r_lightmap->integer &&
			cmd->viewParms.projectionMatrix[0] > 0.0f && cmd->viewParms.projectionMatrix[5] > 0.0f;
		haze = !r_depthOfField->integer && r_depthHaze->integer && r_depthHazeStrength->integer &&
			r_depthHazeDensity->value > 0.0f && !backEnd.isHyperspace && !r_fullbright->integer && !r_lightmap->integer;
		postEffects = (dof || motion || reflection || haze || r_colorGrade->integer ||
			r_adaptiveSharpening->integer) && FBO_PostEffects();
	}
	postDepth = (postEffects && (dof || motion || reflection || haze)) || (worldView && numPlayerIcons);
	if (tr.msaaResolveFbo)
	{
		FBO_FastBlit(tr.renderFbo, NULL, tr.msaaResolveFbo, NULL,
			GL_COLOR_BUFFER_BIT | (postDepth ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);
		srcFbo = tr.msaaResolveFbo;
	}

	dstBox[0] = backEnd.viewParms.viewportX;
	dstBox[1] = backEnd.viewParms.viewportY;
	dstBox[2] = backEnd.viewParms.viewportWidth;
	dstBox[3] = backEnd.viewParms.viewportHeight;

	srcBox[0] = backEnd.viewParms.viewportX;
	srcBox[1] = backEnd.viewParms.viewportY;
	srcBox[2] = backEnd.viewParms.viewportWidth;
	srcBox[3] = backEnd.viewParms.viewportHeight;

	if (worldView && !(srcFbo && postEffects && reflection))
		RB_PublishEffect(&tr.ssrMaterialActive, qfalse, "r_gl2SsrMaterialActive");
	if (srcFbo && postEffects)
	{
		vec4_t bounds, viewInfo, effects;
		const int focusMode = cmd->refdef.rdflags & RDF_OVA_RACE_VIEW ? -1 : 1;
		VectorSet4(bounds, (float)srcBox[0] / srcFbo->width, (float)srcBox[1] / srcFbo->height,
			(float)(srcBox[0] + srcBox[2]) / srcFbo->width, (float)(srcBox[1] + srcBox[3]) / srcFbo->height);
		VectorSet4(viewInfo, r_znear->value, cmd->viewParms.zFar, haze ? r_depthHazeStrength->integer * .01f : 0,
			reflection ? r_screenSpaceReflectionStrength->integer * .01f : 0);
		if (postDepth) GL_BindToTMU(tr.renderDepthImage, TB_LIGHTMAP);
		GLSL_BindProgram(&tr.postEffectsShader);
		GLSL_SetUniformVec4(&tr.postEffectsShader, UNIFORM_VIEWINFO, viewInfo);
		VectorSet4(effects, dof ? focusMode * (r_depthOfFieldStrength->integer + 256 * r_chromaticAberrationStrength->integer) : 0,
			motion ? r_motionBlurStrength->integer * .01f : 0,
			r_adaptiveSharpening->integer ? r_sharpenStrength->integer * .01f : 0,
			r_colorGrade->integer >= 3 ? 2.0f * (r_colorGrade->integer - 2) + r_cinemaStrength->integer * .01f :
			(r_colorGrade->integer == 2 ? -1 : r_colorGrade->integer == 1));
		GLSL_SetUniformVec4(&tr.postEffectsShader, UNIFORM_POSTEFFECTS, effects);
		if (dof) {
			vec3_t lens;
			const unsigned optics = OVA_DofOpticsCode( r_dofFocalLength->value, r_dofFStop->value );
			const int focusUnits = OVA_DofFocusUnits( r_dofFocusDistance->integer,
				ri.Cvar_VariableIntegerValue( "ova_graphicsPreset" ), focusMode < 0 );
			VectorSet(lens, focusUnits, r_dofTransitionDistance->value,
				optics ? (optics + 31U) * (1.0f / 128.0f) : 1.0f);
			GLSL_SetUniformVec3(&tr.postEffectsShader, UNIFORM_DOFSETTINGS, lens);
		}
		if (haze) {
			vec3_t atmosphere;
			VectorSet(atmosphere, r_depthHazeStart->value, r_depthHazeEnd->value, r_depthHazeDensity->value);
			GLSL_SetUniformVec3(&tr.postEffectsShader, UNIFORM_HAZESETTINGS, atmosphere);
		}
		if (motion) {
            if (motionProjection[2] < 0.0f)
                GL_BindToTMU(tr.playerVelocityImage, TB_NORMALMAP);
			GLSL_SetUniformMat4(&tr.postEffectsShader, UNIFORM_MODELMATRIX, motionTransform);
		} else if (reflection || haze) {
			VectorSet(motionProjection, cmd->viewParms.projectionMatrix[0],
				cmd->viewParms.projectionMatrix[5], 0.0f);
		}
		if (motion || reflection || haze)
			GLSL_SetUniformVec3(&tr.postEffectsShader, UNIFORM_VIEWORIGIN, motionProjection);
		if (reflection) {
			vec4_t inputs = { 0 };
			vec3_t up;
			if (backEnd.ssrMaterialDrawn) {
				if (tr.msaaResolveFbo)
					FBO_ResolveSsrMaterial();
				GL_BindToTMU(tr.ssrMaterialImage, TB_SPECULARMAP);
				inputs[0] = tr.msaaResolveFbo ? 2.0f : 1.0f;
				if (tr.ssrProbeImage) {
					GL_BindToTMU(tr.ssrProbeImage, TB_DELUXEMAP);
					inputs[2] = tr.ssrProbeContribution ? 2.0f : 1.0f;
				}
				if (tr.ssrNormalImage) {
					GL_BindToTMU(tr.ssrNormalImage, TB_CUBEMAP);
					inputs[3] = 1.0f;
				}
			}
			if (worldView && tr.ssaoActive && tr.screenSsaoImage &&
				cmd->viewParms.stereoFrame == STEREO_CENTER) {
				GL_BindToTMU(tr.screenSsaoImage, TB_SSAO);
				inputs[1] = 1.0f;
			}
			RB_PublishEffect(&tr.ssrMaterialActive, inputs[0] > 0.0f, "r_gl2SsrMaterialActive");
			GLSL_SetUniformVec4(&tr.postEffectsShader, UNIFORM_ENABLETEXTURES, inputs);
			const vec3_t *axis = cmd->viewParms.or.axis;
			VectorSet(up, -axis[1][2], axis[2][2], axis[0][2]);
			GLSL_SetUniformVec3(&tr.postEffectsShader, UNIFORM_LOCALVIEWORIGIN, up);
		}
		FBO_Blit(srcFbo, srcBox, NULL, tr.postEffectsFbo, dstBox, &tr.postEffectsShader, bounds, 0);
		srcFbo = tr.postEffectsFbo;
	}

    if (worldView && numPlayerIcons) {
        /* Reuse the resolved world depth for ordinary sprite occlusion.
         * Attach it after sampling, then detach before the next post pass. */
        FBO_t *iconFbo = srcFbo;
        FBO_Bind(iconFbo);
        if (postEffects) FBO_AttachImage(iconFbo,tr.renderDepthImage,GL_DEPTH_ATTACHMENT,0);
        SetViewportAndScissor();
        backEnd.projection2D = qfalse;
        RB_RenderDrawSurfList(playerIcons,numPlayerIcons);
        if (postEffects)
            qglNamedFramebufferTexture2DEXT(iconFbo->frameBuffer,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
        numPlayerIcons = 0;
    }

	toneMap = srcFbo && r_hdr->integer && (r_toneMap->integer || r_forceToneMap->integer);
	if (worldView) {
		RB_PublishEffect(&tr.bloomActive, srcFbo && RB_HdrBloom(srcFbo, srcBox, dstBox), "r_gl2BloomActive");
		RB_PublishPostEffects(srcFbo && postEffects, motion, toneMap, reflection, haze);
	}

	if (srcFbo)
	{
		if (toneMap)
		{
			autoExposure = r_autoExposure->integer || r_forceAutoExposure->integer;
			RB_ToneMap(srcFbo, srcBox, NULL, dstBox, autoExposure);
		}
		else if (!r_hdr->integer || r_cameraExposure->value == 0.0f)
		{
			// Preserve LDR brightness when the framebuffer only resolves MSAA.
			FBO_FastBlit(srcFbo, srcBox, NULL, dstBox, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		}
		else
		{
			vec4_t color;

			color[0] =
			color[1] =
			color[2] = pow(2, r_cameraExposure->value); //exp2(r_cameraExposure->value);
			color[3] = 1.0f;

			FBO_Blit(srcFbo, srcBox, NULL, NULL, dstBox, NULL, color, 0);
		}
	}

	if (r_drawSunRays->integer && r_sunRayStrength->integer && tr.sunRaysFbo)
		RB_SunRays(NULL, srcBox, NULL, dstBox);

	RB_BokehBlur(NULL, srcBox, NULL, dstBox, backEnd.refdef.blurFactor);

	/* A shader blit restores its source framebuffer. Capture and overlay
	 * commands must read the presented image on the default framebuffer. */
	FBO_Bind(NULL);
	backEnd.framePostProcessed = qtrue;

	if ( tracePost ) RB_GLTracePass( FRAME_TRACE_GL2_POST, qtrue );
	return (const void *)(cmd + 1);
}

// FIXME: put this function declaration elsewhere
void R_SaveDDS(const char *filename, byte *pic, int width, int height, int depth);

/*
=============
RB_ExportCubemaps

=============
*/
static const void *RB_ExportCubemaps(const void *data)
{
	const exportCubemapsCommand_t *cmd = data;

	// finish any 2D drawing if needed
	if (tess.numIndexes)
		RB_EndSurface();

	if (!glRefConfig.framebufferObject || !tr.world || tr.numCubemaps == 0)
	{
		// do nothing
		ri.Printf(PRINT_ALL, "Nothing to export!\n");
		return (const void *)(cmd + 1);
	}

	if (cmd)
	{
		FBO_t *oldFbo = glState.currentFBO;
		int sideSize = r_cubemapSize->integer * r_cubemapSize->integer * 4;
		byte *cubemapPixels = ri.Malloc(sideSize * 6);
		int i, j;

		FBO_Bind(tr.renderCubeFbo);

		for (i = 0; i < tr.numCubemaps; i++)
		{
			char filename[MAX_QPATH];
			cubemap_t *cubemap = &tr.cubemaps[i];
			byte *p = cubemapPixels;

			for (j = 0; j < 6; j++)
			{
				FBO_AttachImage(tr.renderCubeFbo, cubemap->image, GL_COLOR_ATTACHMENT0_EXT, j);
				qglReadPixels(0, 0, r_cubemapSize->integer, r_cubemapSize->integer, GL_RGBA, GL_UNSIGNED_BYTE, p);
				p += sideSize;
			}

			if (cubemap->name[0])
			{
				COM_StripExtension(cubemap->name, filename, MAX_QPATH);
				Q_strcat(filename, MAX_QPATH, ".dds");
			}
			else
			{
				Com_sprintf(filename, MAX_QPATH, "cubemaps/%s/%03d.dds", tr.world->baseName, i);
			}

			R_SaveDDS(filename, cubemapPixels, r_cubemapSize->integer, r_cubemapSize->integer, 6);
			ri.Printf(PRINT_ALL, "Saved cubemap %d as %s\n", i, filename);
		}

		FBO_Bind(oldFbo);

		ri.Free(cubemapPixels);
	}

	return (const void *)(cmd + 1);
}


/*
====================
RB_ExecuteRenderCommands
====================
*/
void RB_ExecuteRenderCommands( const void *data ) {
	int		t1, t2;
	int		portraitGroupRemaining = 0;
	qboolean portraitSharedViewport = qfalse;
	qboolean portraitTrace = qfalse, trailing2D = qfalse;
	const qboolean tracePortraits = r_frameTraceScoreboard->integer && ri.FrameTraceToken( qtrue );
	const qboolean traceLeading2D = tracePortraits && r_frameTraceScoreboard->integer >= 2;
	const qboolean tracePasses = tracePortraits && r_frameTraceScoreboard->integer >= 3;

	ri.FrameTraceMark( FRAME_TRACE_RENDER_BACKEND_BEGIN );
	RB_GLTraceBegin();

	t1 = ri.Milliseconds ();

	while ( 1 ) {
		data = PADP(data, sizeof(void *));

		switch ( *(const int *)data ) {
		case RC_SET_COLOR:
			data = RB_SetColor( data );
			break;
		case RC_STRETCH_PIC:
			if ( traceLeading2D ) RB_GLTraceLeading2D( qtrue );
			if ( tracePasses && !trailing2D ) {
				RB_GLTracePass( FRAME_TRACE_GL2_TRAILING_2D, qfalse );
				trailing2D = qtrue;
			}
			data = RB_StretchPic( data );
			break;
		case RC_DRAW_SURFS:
			if ( trailing2D ) {
				RB_GLTraceResetPass( FRAME_TRACE_GL2_TRAILING_2D );
				trailing2D = qfalse;
			}
			if ( tracePortraits && !portraitTrace && RB_IsScoreboardPortrait( data ) ) {
				// Flush the preceding 2D batch before timing the portraits.
				if ( tess.numIndexes ) RB_EndSurface();
				RB_GLTracePortraits( qfalse );
				portraitTrace = qtrue;
			} else if ( traceLeading2D && !portraitTrace ) {
				RB_GLTraceLeading2D( qfalse );
			}
			data = RB_DrawSurfs( data, &portraitGroupRemaining, &portraitSharedViewport, tracePasses );
			if ( portraitTrace && !RB_IsScoreboardPortrait( PADP( data, sizeof(void *) ) ) ) {
				RB_GLTracePortraits( qtrue );
				portraitTrace = qfalse;
			}
			break;
		case RC_DRAW_BUFFER:
			data = RB_DrawBuffer( data );
			break;
		case RC_CAPTURE_OVERLAY:
			data = RB_BeginCaptureOverlay( data, tracePasses );
			break;
		case RC_SWAP_BUFFERS:
			data = RB_SwapBuffers( data, tracePasses, trailing2D );
			break;
		case RC_SCREENSHOT:
			data = RB_TakeScreenshotCmd( data );
			break;
		case RC_COLORMASK:
			data = RB_ColorMask(data);
			break;
		case RC_CLEARDEPTH:
			data = RB_ClearDepth(data);
			break;
		case RC_CAPSHADOWMAP:
			data = RB_CapShadowMap(data);
			break;
		case RC_POSTPROCESS:
			if ( trailing2D ) {
				RB_GLTraceResetPass( FRAME_TRACE_GL2_TRAILING_2D );
				trailing2D = qfalse;
			}
			if ( traceLeading2D ) RB_GLTraceLeading2D( qfalse );
			data = RB_PostProcess(data, tracePasses);
			break;
		case RC_EXPORT_CUBEMAPS:
			data = RB_ExportCubemaps(data);
			break;
		case RC_END_OF_LIST:
		default:
			// finish any 2D drawing if needed
			if(tess.numIndexes)
				RB_EndSurface();

			// stop rendering
			t2 = ri.Milliseconds ();
			backEnd.pc.msec = t2 - t1;
			ri.FrameTraceMark( FRAME_TRACE_RENDER_BACKEND_END );
			return;
		}
	}

}
