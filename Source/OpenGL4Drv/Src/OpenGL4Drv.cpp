/*=============================================================================
	OpenGL4Drv.cpp: OpenGL4Drv's package.
=============================================================================*/

#include "OpenGL4Drv.h"
#include "OpenGL4DrvRegister.h"

IMPLEMENT_PACKAGE(OpenGL4Drv);

void RegisterOpenGL4DrvClasses()
{
	UOpenGL4RenderDevice::StaticClass();
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
