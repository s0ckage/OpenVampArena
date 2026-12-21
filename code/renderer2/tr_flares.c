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
// tr_flares.c

#include "tr_local.h"
#include "tr_dsa.h"

/*
=============================================================================

LIGHT FLARES

A light flare is an effect that takes place inside the eye when bright light
sources are visible.  The size of the flare relative to the screen is nearly
constant, irrespective of distance, but the intensity should be proportional to the
projected area of the light source.

A surface that has been flagged as having a light flare will calculate the depth
buffer value that its midpoint should have when the surface is added.

After all opaque surfaces have been rendered, the depth buffer is read back for
each flare in view.  If the point has not been obscured by a closer surface, the
flare should be drawn.

Surfaces that have a repeated texture should never be flagged as flaring, because
there will only be a single flare added at the midpoint of the polygon.

To prevent abrupt popping, the intensity of the flare is interpolated up and
down as it changes visibility.  This involves scene to scene state, unlike almost
all other aspects of the renderer, and is complicated by the fact that a single
frame may have multiple scenes.

RB_RenderFlares() will be called once per view (twice in a mirrored scene, potentially
up to five or more times in a frame with 3D status bar icons).

=============================================================================
*/


// flare states maintain visibility over multiple frames for fading
// layers: view, mirror, menu
typedef struct flare_s {
	struct		flare_s	*next;		// for active chain

	int			addedFrame;

	qboolean	inPortal;				// true if in a portal view of the scene
	int			frameSceneNum;
	void		*surface;
	int			fogNum;

	float fadeLevel;
    int			fadeTime;
	qboolean atlasTested;
	int atlasFrame, atlasTime;

	qboolean	visible;			// state of last test
	float		drawIntensity;		// may be non 0 even if !visible due to fading

	int			windowX, windowY;
	float		eyeZ;

	vec3_t		origin;
	vec3_t		color;
} flare_t;

#define		MAX_FLARES		OVA_FLARE_VISIBILITY_SLOTS

float rb_flareMaskSlot = -1.0f;

flare_t		r_flareStructs[MAX_FLARES];
flare_t		*r_activeFlares, *r_inactiveFlares;

static float flareCoeff;
static int flareAtlasFrame = -1;

/*
==================
R_SetFlareCoeff
==================
*/
static void R_SetFlareCoeff( void ) {

	if(r_flareCoeff->value == 0.0f)
		flareCoeff = atof(FLARE_STDCOEFF);
	else
		flareCoeff = r_flareCoeff->value;
}

/*
==================
R_ClearFlares
==================
*/
void R_ClearFlares( void ) {
	int		i;

	Com_Memset( r_flareStructs, 0, sizeof( r_flareStructs ) );
	r_activeFlares = NULL;
	flareAtlasFrame = -1;
	r_inactiveFlares = NULL;

	for ( i = 0 ; i < MAX_FLARES ; i++ ) {
		r_flareStructs[i].next = r_inactiveFlares;
		r_inactiveFlares = &r_flareStructs[i];
	}

	R_SetFlareCoeff();
}


/*
==================
RB_AddFlare

This is called at surface tesselation time
==================
*/
void RB_AddFlare( void *surface, int fogNum, vec3_t point, vec3_t color, vec3_t normal ) {
	int				i;
	flare_t			*f;
	vec3_t			local;
	float			d = 1;
	vec4_t			eye, clip, normalized, window;

	if ( !r_flares->integer || !r_flareStrength->integer )
		return;

	backEnd.pc.c_flareAdds++;

	if(normal && (normal[0] || normal[1] || normal[2]))
	{
		VectorSubtract( backEnd.viewParms.or.origin, point, local );
		VectorNormalizeFast(local);
		d = DotProduct(local, normal);

		// If the viewer is behind the flare don't add it.
		if(d < 0)
			return;
	}

	// if the point is off the screen, don't bother adding it
	// calculate screen coordinates and depth
	R_TransformModelToClip( point, backEnd.or.modelMatrix, 
		backEnd.viewParms.projectionMatrix, eye, clip );

	// check to see if the point is completely off screen
	for ( i = 0 ; i < 3 ; i++ ) {
		if ( clip[i] >= clip[3] || clip[i] <= -clip[3] ) {
			return;
		}
	}

	R_TransformClipToWindow( clip, &backEnd.viewParms, normalized, window );

	if ( window[0] < 0 || window[0] >= backEnd.viewParms.viewportWidth
		|| window[1] < 0 || window[1] >= backEnd.viewParms.viewportHeight ) {
		return;	// shouldn't happen, since we check the clip[] above, except for FP rounding
	}

	// see if a flare with a matching surface, scene, and view exists
	for ( f = r_activeFlares ; f ; f = f->next ) {
		if ( f->surface == surface && f->frameSceneNum == backEnd.viewParms.frameSceneNum
			&& f->inPortal == backEnd.viewParms.isPortal ) {
			break;
		}
	}

	// allocate a new one
	if (!f ) {
		if ( !r_inactiveFlares ) {
			// the list is completely full
			return;
		}
		f = r_inactiveFlares;
		r_inactiveFlares = r_inactiveFlares->next;
		f->next = r_activeFlares;
		r_activeFlares = f;

		f->surface = surface;
		f->frameSceneNum = backEnd.viewParms.frameSceneNum;
		f->inPortal = backEnd.viewParms.isPortal;
		f->addedFrame = -1;
		f->atlasTested = qfalse;
	}

	if ( f->addedFrame != backEnd.viewParms.frameCount - 1 ) {
		f->visible = qfalse;
		f->fadeLevel = 0.0f;
        f->fadeTime = backEnd.refdef.time - 2000;
	}

	f->addedFrame = backEnd.viewParms.frameCount;
	f->fogNum = fogNum;

	VectorCopy(point, f->origin);
	VectorCopy( color, f->color );

	// fade the intensity of the flare down as the
	// light surface turns away from the viewer
	VectorScale( f->color, d, f->color ); 

	// save info needed to test
	f->windowX = backEnd.viewParms.viewportX + window[0];
	f->windowY = backEnd.viewParms.viewportY + window[1];

	f->eyeZ = eye[2];
}

/*
==================
RB_AddDlightFlares
==================
*/
void RB_AddDlightFlares( void ) {
	dlight_t		*l;
	int				i, j, k;
	fog_t			*fog = NULL;

	if ( !r_flares->integer || !r_flareStrength->integer ) {
		return;
	}

	l = backEnd.refdef.dlights;

	if(tr.world)
		fog = tr.world->fogs;

	for (i=0 ; i<backEnd.refdef.num_dlights ; i++, l++) {

		if(fog)
		{
			// find which fog volume the light is in 
			for ( j = 1 ; j < tr.world->numfogs ; j++ ) {
				fog = &tr.world->fogs[j];
				for ( k = 0 ; k < 3 ; k++ ) {
					if ( l->origin[k] < fog->bounds[0][k] || l->origin[k] > fog->bounds[1][k] ) {
						break;
					}
				}
				if ( k == 3 ) {
					break;
				}
			}
			if ( j == tr.world->numfogs ) {
				j = 0;
			}
		}
		else
			j = 0;

		RB_AddFlare( (void *)l, j, l->origin, l->color, NULL );
	}
}

/*
===============================================================================

FLARE BACK END

===============================================================================
*/

/*
==================
RB_TestFlare
==================
*/
static void RB_TestFlare( flare_t *f ) {
	float			depth;
	qboolean		visible;
	float			fade;
	float			screenZ;
	FBO_t           *oldFbo;

	backEnd.pc.c_flareTests++;
	f->atlasTested = qfalse;

	// doing a readpixels is as good as doing a glFinish(), so
	// don't bother with another sync
	glState.finishCalled = qfalse;

	// if we're doing multisample rendering, read from the correct FBO
	oldFbo = glState.currentFBO;
	if (tr.msaaResolveFbo)
	{
		FBO_Bind(tr.msaaResolveFbo);
	}

	// read back the z buffer contents
	qglReadPixels( f->windowX, f->windowY, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth );

	// if we're doing multisample rendering, switch to the old FBO
	if (tr.msaaResolveFbo)
	{
		FBO_Bind(oldFbo);
	}

	screenZ = backEnd.viewParms.projectionMatrix[14] / 
		( ( 2*depth - 1 ) * backEnd.viewParms.projectionMatrix[11] - backEnd.viewParms.projectionMatrix[10] );

	visible = ( -f->eyeZ - -screenZ ) < 24;

	/* Keep occlusion history separate from the per-view submission flag.
     * Reversing a fade must never reset the lamp to full intensity. */
    {
        int dt = backEnd.refdef.time - f->fadeTime;
        float step;
        if (dt < 0) { dt = 1; f->fadeLevel = 0.0f; }
        if (!f->fadeLevel && !f->visible && visible) dt = 1;
        if (dt > 100) dt = 100;
        step = dt * 0.001f * r_flareFade->value;
        fade = f->fadeLevel + (visible ? step : -step);
        if (fade < 0.0f) fade = 0.0f;
        if (fade > 1.0f) fade = 1.0f;
        f->fadeLevel = fade;
        f->fadeTime = backEnd.refdef.time;
        f->visible = visible;
    }
    f->drawIntensity = fade;
}


/*
==================
RB_RenderFlare
==================
*/
static void RB_RenderFlare( flare_t *f ) {
	float			size;
	vec3_t			color;
	int				iColor[3];
	float distance, intensity, factor;
	byte fogFactors[3] = {255, 255, 255};

	backEnd.pc.c_flareRenders++;

	// We don't want too big values anyways when dividing by distance.
	if(f->eyeZ > -1.0f)
		distance = 1.0f;
	else
		distance = -f->eyeZ;

	// calculate the flare size..
	size = backEnd.viewParms.viewportWidth * ( r_flareSize->value/640.0f + 8 / distance );

/*
 * This is an alternative to intensity scaling. It changes the size of the flare on screen instead
 * with growing distance. See in the description at the top why this is not the way to go.
	// size will change ~ 1/r.
	size = backEnd.viewParms.viewportWidth * (r_flareSize->value / (distance * -2.0f));
*/

/*
 * As flare sizes stay nearly constant with increasing distance we must decrease the intensity
 * to achieve a reasonable visual result. The intensity is ~ (size^2 / distance^2) which can be
 * got by considering the ratio of
 * (flaresurface on screen) : (Surface of sphere defined by flare origin and distance from flare)
 * An important requirement is:
 * intensity <= 1 for all distances.
 *
 * The formula used here to compute the intensity is as follows:
 * intensity = flareCoeff * size^2 / (distance + size*sqrt(flareCoeff))^2
 * As you can see, the intensity will have a max. of 1 when the distance is 0.
 * The coefficient flareCoeff will determine the falloff speed with increasing distance.
 */

	factor = distance + size * sqrt(flareCoeff);
	
	intensity = flareCoeff * size * size / (factor * factor);

	VectorScale(f->color, f->drawIntensity * intensity * (r_flareStrength->integer * .01f), color);

	// Calculations for fogging
	if(tr.world && f->fogNum > 0 && f->fogNum < tr.world->numfogs)
	{
		tess.numVertexes = 1;
		VectorCopy(f->origin, tess.xyz[0]);
		tess.fogNum = f->fogNum;
	
		RB_CalcModulateColorsByFog(fogFactors);
		
		// We don't need to render the flare if colors are 0 anyways.
		if(!(fogFactors[0] || fogFactors[1] || fogFactors[2]))
			return;
	}

	iColor[0] = color[0] * fogFactors[0] * 257;
	iColor[1] = color[1] * fogFactors[1] * 257;
	iColor[2] = color[2] * fogFactors[2] * 257;
	
	RB_BeginSurface( tr.flareShader, f->fogNum, 0 );

	// FIXME: use quadstamp?
	tess.xyz[tess.numVertexes][0] = f->windowX - size;
	tess.xyz[tess.numVertexes][1] = f->windowY - size;
	tess.texCoords[tess.numVertexes][0] = 0;
	tess.texCoords[tess.numVertexes][1] = 0;
	tess.color[tess.numVertexes][0] = iColor[0];
	tess.color[tess.numVertexes][1] = iColor[1];
	tess.color[tess.numVertexes][2] = iColor[2];
	tess.color[tess.numVertexes][3] = 65535;
	tess.numVertexes++;

	tess.xyz[tess.numVertexes][0] = f->windowX - size;
	tess.xyz[tess.numVertexes][1] = f->windowY + size;
	tess.texCoords[tess.numVertexes][0] = 0;
	tess.texCoords[tess.numVertexes][1] = 1;
	tess.color[tess.numVertexes][0] = iColor[0];
	tess.color[tess.numVertexes][1] = iColor[1];
	tess.color[tess.numVertexes][2] = iColor[2];
	tess.color[tess.numVertexes][3] = 65535;
	tess.numVertexes++;

	tess.xyz[tess.numVertexes][0] = f->windowX + size;
	tess.xyz[tess.numVertexes][1] = f->windowY + size;
	tess.texCoords[tess.numVertexes][0] = 1;
	tess.texCoords[tess.numVertexes][1] = 1;
	tess.color[tess.numVertexes][0] = iColor[0];
	tess.color[tess.numVertexes][1] = iColor[1];
	tess.color[tess.numVertexes][2] = iColor[2];
	tess.color[tess.numVertexes][3] = 65535;
	tess.numVertexes++;

	tess.xyz[tess.numVertexes][0] = f->windowX + size;
	tess.xyz[tess.numVertexes][1] = f->windowY - size;
	tess.texCoords[tess.numVertexes][0] = 1;
	tess.texCoords[tess.numVertexes][1] = 0;
	tess.color[tess.numVertexes][0] = iColor[0];
	tess.color[tess.numVertexes][1] = iColor[1];
	tess.color[tess.numVertexes][2] = iColor[2];
	tess.color[tess.numVertexes][3] = 65535;
	tess.numVertexes++;

	tess.indexes[tess.numIndexes++] = 0;
	tess.indexes[tess.numIndexes++] = 1;
	tess.indexes[tess.numIndexes++] = 2;
	tess.indexes[tess.numIndexes++] = 0;
	tess.indexes[tess.numIndexes++] = 2;
	tess.indexes[tess.numIndexes++] = 3;

	RB_EndSurface();
}

/*
==================
RB_RenderFlares

Because flares are simulating an occular effect, they should be drawn after
everything (all views) in the entire frame has been drawn.

Because of the way portals use the depth buffer to mark off areas, the
needed information would be lost after each view, so we are forced to draw
flares after each view.

The resulting artifact is that flares in mirrors or portals don't dim properly
when occluded by something in the main view, and portal flares that should
extend past the portal edge will be overwritten.
==================
*/

static qboolean RB_CanUseFlareVisibilityMask(qboolean depthResolved)
{
	int i;

	/* Only the main scene's depth is available in renderDepthImage. Preserve
	 * the previous path for auxiliary targets and unusual flare materials. */
	if (!tr.flareVisibilityShader.program || !tr.flareVisibilityFbo || !tr.flareHistoryFbo ||
	    flareAtlasFrame == backEnd.viewParms.frameCount ||
	    !(r_flareFade->value >= 0.02f && r_flareFade->value <= 1000.0f) ||
	    !tr.renderFbo || glState.currentFBO != tr.renderFbo ||
	    backEnd.viewParms.targetFbo || backEnd.viewParms.isPortal ||
	    (backEnd.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_OVA_ARENA_REPLAY)) ||
	    backEnd.viewParms.stereoFrame != STEREO_CENTER ||
	    backEnd.viewParms.viewportX || backEnd.viewParms.viewportY ||
	    backEnd.viewParms.viewportWidth != tr.renderFbo->width ||
	    backEnd.viewParms.viewportHeight != tr.renderFbo->height ||
	    (tr.msaaResolveFbo && !depthResolved) ||
	    glState.vertexAnimation || glState.boneAnimation ||
	    tr.flareShader->numDeforms || tr.flareShader->fogPass)
		return qfalse;
	for (i = 0; i < tr.flareShader->numUnfoggedPasses; ++i) {
		const shaderStage_t *stage = tr.flareShader->stages[i];
		if (stage->glslShaderGroup == tr.lightallShader &&
		    ((stage->glslShaderIndex & ~LIGHTDEF_USE_TCGEN_AND_TCMOD) ||
		     !tr.flareLightallShader[!!(stage->glslShaderIndex & LIGHTDEF_USE_TCGEN_AND_TCMOD)].program))
			return qfalse;
	}
	return qtrue;
}

static void RB_DrawFlareVisibilityMask(flare_t *const *flares, int count)
{
	const viewParms_t *view = &backEnd.viewParms;
	const image_t *depth = tr.renderDepthImage;
	FBO_t *scene = glState.currentFBO;
	const vec4_t depthProjection = {view->projectionMatrix[14], view->projectionMatrix[11],
	                                view->projectionMatrix[10], (float)((unsigned)backEnd.refdef.time & 65535U)};
	const vec4_t fade = {r_flareFade->value * 0.001f, 1.0f / OVA_FLARE_VISIBILITY_SLOTS, 0, 0};
	int i;

	/* Each backend frame writes at most one atlas and keys it by flare-pool
	 * identity. Gaps, rewinds and recycled identities restart the fade.
	 * Write exactly the slots that the subsequent composite uses. The
	 * destination has no depth attachment, so the scene depth is never sampled
	 * from the same framebuffer it is attached to. */
	{
		FBO_t *previous = tr.flareVisibilityFbo;
		image_t *previousImage = tr.flareVisibilityImage;
		tr.flareVisibilityFbo = tr.flareHistoryFbo;
		tr.flareVisibilityImage = tr.flareHistoryImage;
		tr.flareHistoryFbo = previous;
		tr.flareHistoryImage = previousImage;
	}
	flareAtlasFrame = view->frameCount;
	FBO_Bind(tr.flareVisibilityFbo);
	qglViewport(0, 0, OVA_FLARE_VISIBILITY_SLOTS, 1);
	qglScissor(0, 0, OVA_FLARE_VISIBILITY_SLOTS, 1);
	GL_State(GLS_DEPTHTEST_DISABLE);
	GL_Cull(CT_TWO_SIDED);
	GLSL_BindProgram(&tr.flareVisibilityShader);
	GLSL_SetUniformVec4(&tr.flareVisibilityShader, UNIFORM_VIEWINFO, depthProjection);
	GLSL_SetUniformVec4(&tr.flareVisibilityShader, UNIFORM_COLOR, fade);
	GL_BindToTMU(tr.renderDepthImage, TB_COLORMAP);
	GL_BindToTMU(tr.flareHistoryImage, TB_FLARE_VISIBILITY);

	tess.numVertexes = tess.numIndexes = tess.firstIndex = 0;
	for (i = 0; i < count; ++i) {
		flare_t *f = flares[i];
		const int slot = f - r_flareStructs;
		const qboolean hasHistory = f->atlasTested && f->atlasFrame == view->frameCount - 1 &&
			backEnd.refdef.time >= f->atlasTime && (unsigned)backEnd.refdef.time - (unsigned)f->atlasTime < 1000U;
		const float left = -1.0f + (2.0f * slot) / OVA_FLARE_VISIBILITY_SLOTS;
		const float right = -1.0f + (2.0f * (slot + 1)) / OVA_FLARE_VISIBILITY_SLOTS;
		const float u = (f->windowX + 0.5f) / depth->width;
		const float v = (f->windowY + 0.5f) / depth->height;
		const int first = tess.numVertexes;
		int j;

		VectorSet(tess.xyz[first], left, -1.0f, f->eyeZ);
		VectorSet(tess.xyz[first + 1], right, -1.0f, f->eyeZ);
		VectorSet(tess.xyz[first + 2], right, 1.0f, f->eyeZ);
		VectorSet(tess.xyz[first + 3], left, 1.0f, f->eyeZ);
		for (j = 0; j < 4; ++j)
			VectorSet2(tess.texCoords[first + j], hasHistory ? u : -u, v);
		f->atlasTested = qtrue;
		f->atlasFrame = view->frameCount;
		f->atlasTime = backEnd.refdef.time;
		tess.numVertexes += 4;
		tess.indexes[tess.numIndexes++] = first;
		tess.indexes[tess.numIndexes++] = first + 1;
		tess.indexes[tess.numIndexes++] = first + 2;
		tess.indexes[tess.numIndexes++] = first;
		tess.indexes[tess.numIndexes++] = first + 2;
		tess.indexes[tess.numIndexes++] = first + 3;
	}
	RB_UpdateTessVao(ATTR_POSITION | ATTR_TEXCOORD, qfalse);
	R_DrawElements(tess.numIndexes, tess.firstIndex);
	tess.numVertexes = tess.numIndexes = tess.firstIndex = 0;

	FBO_Bind(scene);
	qglViewport(view->viewportX, view->viewportY, view->viewportWidth, view->viewportHeight);
	qglScissor(view->viewportX, view->viewportY, view->viewportWidth, view->viewportHeight);
}

void RB_RenderFlares(qboolean depthResolved) {
	flare_t		*f;
	flare_t		**prev;
	qboolean	draw, useMask;
	flare_t *maskFlares[MAX_FLARES];
	int maskCount = 0;
	mat4_t    oldmodelview, oldprojection, matrix;

	if ( !r_flares->integer || !r_flareStrength->integer ) {
		if ( r_activeFlares )
			R_ClearFlares();
		return;
	}

	if ( backEnd.isHyperspace ) {
		return;
	}

	if(r_flareCoeff->modified)
	{
		R_SetFlareCoeff();
		r_flareCoeff->modified = qfalse;
	}

	// Reset currentEntity to world so that any previously referenced entities
	// don't have influence on the rendering of these flares (i.e. RF_ renderer flags).
	backEnd.currentEntity = &tr.worldEntity;
	backEnd.or = backEnd.viewParms.world;

//	RB_AddDlightFlares();

	useMask = RB_CanUseFlareVisibilityMask(depthResolved);
	if (r_gl2FlareVisibilityMask->integer && r_activeFlares &&
	    r_speeds->integer == 6 && !useMask)
		ri.Printf(PRINT_DEVELOPER, "flareMask fallback: program=%d atlas=%d mainFbo=%d target=%d portal=%d world=%d msaa=%d resolved=%d vertex=%d bone=%d deform=%d fogPass=%d lightall=%d\n",
			!!tr.flareVisibilityShader.program, !!tr.flareVisibilityFbo,
			!!tr.renderFbo && glState.currentFBO == tr.renderFbo, !!backEnd.viewParms.targetFbo,
			backEnd.viewParms.isPortal, !(backEnd.refdef.rdflags & RDF_NOWORLDMODEL),
			!!tr.msaaResolveFbo, depthResolved, !!glState.vertexAnimation,
			!!glState.boneAnimation, tr.flareShader->numDeforms, tr.flareShader->fogPass,
			tr.flareShader->numUnfoggedPasses && tr.flareShader->stages[0]->glslShaderGroup == tr.lightallShader);
	// Keep GPU-tested sources in the same order as their visibility slots.
	draw = qfalse;
	prev = &r_activeFlares;
	while ( ( f = *prev ) != NULL ) {
		// throw out any flares that weren't added last frame
		if ( f->addedFrame < backEnd.viewParms.frameCount - 1 ) {
			*prev = f->next;
			f->next = r_inactiveFlares;
			r_inactiveFlares = f;
			continue;
		}

		// don't draw any here that aren't from this scene / portal
		f->drawIntensity = 0;
		if ( f->frameSceneNum == backEnd.viewParms.frameSceneNum
			&& f->inPortal == backEnd.viewParms.isPortal ) {
			if (useMask) {
				if (f->addedFrame == backEnd.viewParms.frameCount) {
					f->drawIntensity = 1.0f;
					maskFlares[maskCount++] = f;
				}
			} else {
				RB_TestFlare( f );
			}
			if ( f->drawIntensity ) {
				draw = qtrue;
			} else {
				// this flare has completely faded out, so remove it from the chain
				*prev = f->next;
				f->next = r_inactiveFlares;
				r_inactiveFlares = f;
				continue;
			}
		}

		prev = &f->next;
	}

	if ( !draw ) {
		return;		// none visible
	}

	if (maskCount) RB_DrawFlareVisibilityMask(maskFlares, maskCount);

	Mat4Copy(glState.projection, oldprojection);
	Mat4Copy(glState.modelview, oldmodelview);
	Mat4Identity(matrix);
	GL_SetModelviewMatrix(matrix);
	Mat4Ortho( backEnd.viewParms.viewportX, backEnd.viewParms.viewportX + backEnd.viewParms.viewportWidth,
	               backEnd.viewParms.viewportY, backEnd.viewParms.viewportY + backEnd.viewParms.viewportHeight,
	               -99999, 99999, matrix );
	GL_SetProjectionMatrix(matrix);

	for ( f = r_activeFlares ; f ; f = f->next ) {
		if ( f->frameSceneNum == backEnd.viewParms.frameSceneNum
			&& f->inPortal == backEnd.viewParms.isPortal
			&& f->drawIntensity ) {
			if (useMask) rb_flareMaskSlot = (f - r_flareStructs + 0.5f) / OVA_FLARE_VISIBILITY_SLOTS;
			RB_RenderFlare( f );
			rb_flareMaskSlot = -1.0f;
		}
	}

	GL_SetProjectionMatrix(oldprojection);
	GL_SetModelviewMatrix(oldmodelview);
	if (maskCount)
		GL_BindMultiTexture(GL_TEXTURE0 + TB_FLARE_VISIBILITY, GL_TEXTURE_2D, 0);
}





