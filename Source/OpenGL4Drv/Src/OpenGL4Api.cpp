/*=============================================================================
	OpenGL4Api.cpp: resolves the OpenGL entry points of OpenGL4Drv.
=============================================================================*/

#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
#include <emscripten/html5_webgl.h>
#else
#include "SDL.h"
#endif

#include "OpenGL4Api.h"

FGL4Api GL4;

static void* GL4GetProc( const char* Name )
{
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
	// The viewport makes the worker's context through Emscripten, not SDL.
	return (void*)emscripten_webgl_get_proc_address( Name );
#else
	return SDL_GL_GetProcAddress( Name );
#endif
}

const char* FGL4Api::Load()
{
	const char* Missing = NULL;

	#define GL4_PROC(Ret,Name,Parms) \
		*(void**)&Name = GL4GetProc( "gl" #Name ); \
		if( !Name && !Missing ) \
			Missing = "gl" #Name;
	GL4_PROCS(GL4_PROC)
	#undef GL4_PROC

	*(void**)&MaxShaderCompilerThreads = GL4GetProc( "glMaxShaderCompilerThreadsKHR" );
	if( !MaxShaderCompilerThreads )
		*(void**)&MaxShaderCompilerThreads = GL4GetProc( "glMaxShaderCompilerThreadsARB" );

	return Missing;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
