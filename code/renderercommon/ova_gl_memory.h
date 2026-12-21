/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_GL_MEMORY_H
#define OVA_GL_MEMORY_H

#include "ova_render_budget.h"

#ifndef GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX
#define GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049
#endif
#ifndef GL_RENDERBUFFER_FREE_MEMORY_ATI
#define GL_RENDERBUFFER_FREE_MEMORY_ATI 0x87FD
#endif

/* These optional GL values are estimates in KiB. -1 means no estimate.
 * ATI exposes distinct pools. Use the local renderbuffer pool only. */
static ID_INLINE int OVA_GLRenderbufferFreeKiB( qboolean nvx, qboolean ati ) {
	GLint freeKiB[4] = { -1, -1, -1, -1 };
	if ( nvx ) qglGetIntegerv( GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, freeKiB );
	if ( freeKiB[0] < 0 && ati ) qglGetIntegerv( GL_RENDERBUFFER_FREE_MEMORY_ATI, freeKiB );
	ri.Cvar_SetValue( "r_ovaRenderbufferFreeMiB", freeKiB[0] > 0 ? freeKiB[0] / 1024 : 0 );
	return freeKiB[0];
}

static ID_INLINE uint64_t OVA_GLMultisampleBudget( int freeKiB ) {
	return freeKiB < 0 ? OVA_MSAA_BUDGET : MIN( OVA_MSAA_BUDGET, (uint64_t)freeKiB * 1024 / 3 );
}

static ID_INLINE qboolean OVA_GLVideoMemoryAvailable( int freeKiB, int width, int height, qboolean starting ) {
	const uint64_t required = (uint64_t)width * height * 8 + 16 * UINT64_C(1024) * 1024;
	qboolean available;
	if ( freeKiB < 0 ) return qtrue;
	available = (uint64_t)freeKiB * 1024 >= required;
	if ( starting || !available )
		ri.Printf( PRINT_DEVELOPER, "OpenGL MP4 memory check: %.1f MiB available, %.1f MiB requested with reserve.\n",
			freeKiB / 1024.0, required / 1048576.0 );
	return available;
}

#endif
