/*=============================================================================
	OpenGL4DrvRegister.h: what the launcher needs of OpenGL4Drv, without its GL declarations.
=============================================================================*/

#ifndef HEADER_OPENGL4DRVREGISTER
#define HEADER_OPENGL4DRVREGISTER

// Registers the package's classes (the static link's AUTO_INITIALIZE_REGISTRANTS).
void RegisterOpenGL4DrvClasses();

#define AUTO_INITIALIZE_REGISTRANTS_OPENGL4DRV RegisterOpenGL4DrvClasses();

#endif
