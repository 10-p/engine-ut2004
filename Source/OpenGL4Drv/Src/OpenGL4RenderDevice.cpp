/*=============================================================================
	OpenGL4RenderDevice.cpp: the OpenGL 4.1 / OpenGL ES 3.0 render device.
=============================================================================*/

#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
// Before the engine headers: this pulls in <time.h>, whose clock() UnFile.h's clock(Timer) macro would mangle.
#include <emscripten/html5_webgl.h>
#endif

#include "OpenGL4Drv.h"
#include <string.h>
#include <stdlib.h>

IMPLEMENT_CLASS(UOpenGL4RenderDevice);

UBOOL GGL4TestWait = 0, GGL4TestNoS3TC = 0, GGL4TestNoASTC = 0;

UOpenGL4RenderDevice::UOpenGL4RenderDevice()
:	RenderInterface(this)
{
	LockedViewport	= NULL;
	ValidContext	= 0;
}

//
// UOpenGL4RenderDevice::StaticConstructor
//
void UOpenGL4RenderDevice::StaticConstructor()
{
	guard(UOpenGL4RenderDevice::StaticConstructor);

	new(GetClass(),TEXT("DetailTexMipBias"),	RF_Public)UFloatProperty( CPP_PROPERTY(DetailTexMipBias		), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("LevelOfAnisotropy"),	RF_Public)UFloatProperty( CPP_PROPERTY(LevelOfAnisotropy	), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseTrilinear"),		RF_Public)UBoolProperty ( CPP_PROPERTY(UseTrilinear			), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseVSync"),			RF_Public)UBoolProperty ( CPP_PROPERTY(UseVSync				), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("ReduceMouseLag"),		RF_Public)UBoolProperty ( CPP_PROPERTY(ReduceMouseLag		), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseRenderTargets"),	RF_Public)UBoolProperty ( CPP_PROPERTY(UseRenderTargets		), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseHardwareGamma"),	RF_Public)UBoolProperty ( CPP_PROPERTY(UseHardwareGamma		), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseBicubicLightmaps"),	RF_Public)UBoolProperty ( CPP_PROPERTY(UseBicubicLightmaps	), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseOpenGLES"),			RF_Public)UBoolProperty ( CPP_PROPERTY(UseOpenGLES			), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("UseGeneralShader"),	RF_Public)UBoolProperty ( CPP_PROPERTY(UseGeneralShader		), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("MaxTextureUnits"),		RF_Public)UIntProperty  ( CPP_PROPERTY(MaxTextureUnits		), TEXT("Options"), CPF_Config );
	new(GetClass(),TEXT("NumAASamples"),		RF_Public)UIntProperty  ( CPP_PROPERTY(NumAASamples			), TEXT("Options"), CPF_Config );

	// The compiled defaults, for an ini without this device's section; the ini wins.
	DetailTextures		= 1;
	DetailTexMipBias	= 0.f;
	LevelOfAnisotropy	= 16.f;		// clamped to the GPU's maximum
	UseTrilinear		= 1;
	UseVSync			= 0;
	ReduceMouseLag		= 0;
	UseRenderTargets	= 1;
	UseHardwareGamma	= 0;		// the ramp is the display's, not the game's
	UseBicubicLightmaps	= 1;
	UseOpenGLES			= 0;
	UseGeneralShader	= 0;
	MaxTextureUnits		= 8;
	NumAASamples		= 4;

	unguard;
}

//
// UOpenGL4RenderDevice::Init
//
UBOOL UOpenGL4RenderDevice::Init()
{
	guard(UOpenGL4RenderDevice::Init);

	debugf( TEXT("Initializing OpenGL4Drv...") );

	GIsOpenGL						= 1;
	GIsPixomatic					= 0;
	SupportsCubemaps				= 1;
	SupportsZBIAS					= 1;
	SupportsRenderToTextureRGBA8888	= UseRenderTargets;
	SupportsRenderToTextureRGB565	= UseRenderTargets;
	SupportsRenderToTextureNPOT		= UseRenderTargets;
	GGPUVendorID					= 0xEEEE;
	GGPUDeviceID					= 0;
	return 1;

	unguard;
}

//
// UOpenGL4RenderDevice::Exit
//
void UOpenGL4RenderDevice::Exit(UViewport* Viewport)
{
	guard(UOpenGL4RenderDevice::Exit);

	Flush( Viewport );
	UnSetRes();
	RestoreGamma();

	unguard;
}

//
// UOpenGL4RenderDevice::FindExt
//
UBOOL UOpenGL4RenderDevice::FindExt(const char* Name)
{
	GLint Count = 0;
	GL4.GetIntegerv( GL_NUM_EXTENSIONS, &Count );
	for( GLint i=0; i<Count; i++ )
	{
		const char* Extension = (const char*)GL4.GetStringi( GL_EXTENSIONS, i );
		if( Extension && strcmp( Extension, Name ) == 0 )
			return 1;
	}
	return 0;
}

//
// UOpenGL4RenderDevice::GLError
//
void UOpenGL4RenderDevice::GLError(const TCHAR* Tag)
{
	// At most a few: a lost context may report errors for ever.
	for( INT i=0; i<8; i++ )
	{
		const GLenum Error = GL4.GetError();
		if( Error == GL_NO_ERROR )
			break;
		debugf( NAME_Warning, TEXT("OpenGL4 error: 0x%04x (%s)"), (INT)Error, Tag );
	}
}

//
// UOpenGL4RenderDevice::SetRes
//
UBOOL UOpenGL4RenderDevice::SetRes(UViewport* Viewport,INT NewX,INT NewY,UBOOL Fullscreen,INT ColorBytes,UBOOL bSaveSize)
{
	guard(UOpenGL4RenderDevice::SetRes);

	if( LockedViewport )
		appErrorf( TEXT("Can't change resolution while render device is locked!") );
	debugf( TEXT("Enter SetRes: %dx%d Fullscreen %d"), NewX, NewY, Fullscreen );

	Flush( Viewport );
	UnSetRes();

	// The viewport makes the context (4.1 core, or ES 3.0) with these.
	NumAASamples = Max( NumAASamples, 0 );
	SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 24 );
	SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
	SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, NumAASamples > 1 ? 1 : 0 );
	SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, NumAASamples > 1 ? NumAASamples : 0 );
	if( !Viewport->ResizeViewport( BLIT_OpenGL | (Fullscreen ? BLIT_Fullscreen : 0), NewX, NewY ) )
		return 0;
	if( !InitContext() )
		return 0;

	GL4.Viewport( 0, 0, Viewport->SizeX, Viewport->SizeY );
	GL4.Scissor( 0, 0, Viewport->SizeX, Viewport->SizeY );
	Viewport->PendingFrame = 0;
	UpdateGamma( Viewport );
	GLError( TEXT("SetRes") );
	return 1;

	unguard;
}

//
// UOpenGL4RenderDevice::InitContext - the entry points, limits and permanent state of the current context.
//
UBOOL UOpenGL4RenderDevice::InitContext()
{
	guard(UOpenGL4RenderDevice::InitContext);

	const char* Missing = GL4.Load();
	if( Missing )
	{
		debugf( NAME_Warning, TEXT("OpenGL4: the context has no %s"), appFromAnsi(Missing) );
		return 0;
	}

	const char* Version = (const char*)GL4.GetString( GL_VERSION );
	if( !Version )
		return 0;
	IsES = strncmp( Version, "OpenGL ES", 9 ) == 0;
	const char*	Digits	= Version + strcspn( Version, "0123456789" );
	const FLOAT	Number	= atof( Digits );
	if( Number < (IsES ? 2.99f : 4.09f) )
	{
		debugf( NAME_Warning, TEXT("OpenGL4: needs OpenGL 4.1 or OpenGL ES 3.0; the context is %s"), appFromAnsi(Version) );
		return 0;
	}

	debugf( TEXT("OpenGL4: GL_VENDOR   : %s"), appFromAnsi((const ANSICHAR*)GL4.GetString(GL_VENDOR)) );
	debugf( TEXT("OpenGL4: GL_RENDERER : %s"), appFromAnsi((const ANSICHAR*)GL4.GetString(GL_RENDERER)) );
	debugf( TEXT("OpenGL4: GL_VERSION  : %s"), appFromAnsi(Version) );
	appSprintf( GMachineVideo, TEXT("%s"), appFromAnsi((const ANSICHAR*)GL4.GetString(GL_RENDERER)) );

	GL4.GetIntegerv( GL_MAX_TEXTURE_SIZE, &MaxTextureSize );
	GL4.GetIntegerv( GL_MAX_TEXTURE_IMAGE_UNITS, &NumTextureUnits );
	NumTextureUnits = Min( NumTextureUnits, UseTextureUnits() );

	// One extension on the desktop and most ES drivers; ANGLE and WebGL have their own names.
	const UBOOL SupportsS3TC = !GGL4TestNoS3TC
							&& (FindExt( "GL_EXT_texture_compression_s3tc" )
							||	FindExt( "GL_WEBGL_compressed_texture_s3tc" )
							||	(FindExt( "GL_ANGLE_texture_compression_dxt3" ) && FindExt( "GL_ANGLE_texture_compression_dxt5" )));
	TranscodeFormat = 0;
	if( !SupportsS3TC )
	{
		// OpenGL ES 3.0 has ETC2, but WebGL 2 only by its extension.
#ifdef __EMSCRIPTEN__
		const UBOOL HasETC2 = FindExt( "GL_WEBGL_compressed_texture_etc" );
#else
		const UBOOL HasETC2 = IsES;
#endif
		TranscodeFormat = GL4TranscodeFormat(
			!GGL4TestNoASTC && (FindExt( "GL_KHR_texture_compression_astc_ldr" ) || FindExt( "GL_WEBGL_compressed_texture_astc" )),
			HasETC2 );
	}
	SupportsDXT				= SupportsS3TC || TranscodeFormat;
	SupportsASTCPrecision	= TranscodeFormat == GL4_ASTC_4x4 && FindExt( "GL_EXT_texture_compression_astc_decode_mode" );
	UseCompressedLightmaps &= SupportsDXT;

	FLOAT Anisotropy = 1.f;
	if( FindExt( "GL_EXT_texture_filter_anisotropic" ) || FindExt( "GL_ARB_texture_filter_anisotropic" ) )
	{
		GL4.GetFloatv( GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &Anisotropy );
		Anisotropy = Clamp( LevelOfAnisotropy, 1.f, Anisotropy );
	}

	GLint Samples = 0;
	GL4.GetIntegerv( GL_SAMPLES, &Samples );
	if( !IsES && Samples )
		GL4.Enable( GL_MULTISAMPLE );

	// OpenGL ES 3.0 always filters across a cube map's edges and takes a point's size from the program.
	if( !IsES )
	{
		GL4.Enable( GL_TEXTURE_CUBE_MAP_SEAMLESS );
		GL4.Enable( GL_PROGRAM_POINT_SIZE );
	}

#ifndef __EMSCRIPTEN__
	// The window may be an sRGB one. OpenGL encodes what is written to it when asked to; OpenGL ES does unless told
	// not to, and the game's colors are encoded already.
	if( IsES )
	{
		GLint Encoding = 0;
		GL4.BindFramebuffer( GL_FRAMEBUFFER, 0 );
		GL4.GetFramebufferAttachmentParameteriv( GL_FRAMEBUFFER, GL_BACK, GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING, &Encoding );
		if( Encoding == GL_SRGB )
		{
			if( FindExt( "GL_EXT_sRGB_write_control" ) )
				GL4.Disable( GL_FRAMEBUFFER_SRGB );
			else
				debugf( NAME_Warning, TEXT("OpenGL4: the window is an sRGB one and the context cannot write to it unencoded: the picture is too bright") );
		}
	}
#endif

	// The driver builds programs on threads of its own and says when one is ready.
	SupportsParallelBuilds = FindExt( "GL_KHR_parallel_shader_compile" ) || FindExt( "GL_ARB_parallel_shader_compile" );
	if( SupportsParallelBuilds && GL4.MaxShaderCompilerThreads )
		GL4.MaxShaderCompilerThreads( 0xffffffff );

	debugf( TEXT("OpenGL4: %s, %i texture units, S3TC %s, anisotropy %i, %i samples, lightmap filter %s, background shader builds %s"),
		IsES ? TEXT("GLSL ES 3.00") : TEXT("GLSL 4.10"), NumTextureUnits, SupportsS3TC ? TEXT("yes")
			: TranscodeFormat == GL4_ASTC_4x4	? TEXT("no (textures are transcoded to ASTC 4x4)")
			: TranscodeFormat					? TEXT("no (textures are transcoded to ETC2)") : TEXT("no (textures are decompressed)"),
		appRound(Anisotropy), Samples, UseBicubicLightmaps ? TEXT("bicubic") : TEXT("bilinear"),
		SupportsParallelBuilds ? TEXT("in parallel") : TEXT("one at a time") );

#ifndef __EMSCRIPTEN__
	SDL_GL_SetSwapInterval( !GIsBenchmarking && UseVSync ? 1 : 0 );
#endif

	// Nothing is bound in a mode that starts; the context may be the last one's.
	ActiveUnit			= -1;
	BoundFramebuffer	= 0;
	BoundProgram		= 0;
	EnabledAttributes	= 0;
	appMemzero( BoundTexture, sizeof(BoundTexture) );
	appMemzero( BoundSampler, sizeof(BoundSampler) );
	GL4.BindFramebuffer( GL_FRAMEBUFFER, 0 );
	GL4.UseProgram( 0 );
	GL4.BindBuffer( GL_ARRAY_BUFFER, 0 );
	appMemzero( BoundBuffer, sizeof(BoundBuffer) );
	RenderInterface.CommittedArrays.NumStreams = INDEX_NONE;

	GL4.GenVertexArrays( 1, &VertexArray );
	GL4.BindVertexArray( VertexArray );
	GL4.VertexAttrib4f( GL4ATTR_Normal, 0.f, 0.f, 1.f, 0.f );
	GL4.VertexAttrib4f( GL4ATTR_Color2, 1.f, 1.f, 1.f, 1.f );

	GL4.GenSamplers( ARRAY_COUNT(Samplers), Samplers );
	for( INT i=0; i<ARRAY_COUNT(Samplers); i++ )
	{
		GL4.SamplerParameteri( Samplers[i], GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		GL4.SamplerParameteri( Samplers[i], GL_TEXTURE_MIN_FILTER, !(i & 1) ? GL_LINEAR : UseTrilinear ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST );
		GL4.SamplerParameteri( Samplers[i], GL_TEXTURE_WRAP_S, (i & 2) ? GL_CLAMP_TO_EDGE : GL_REPEAT );
		GL4.SamplerParameteri( Samplers[i], GL_TEXTURE_WRAP_T, (i & 4) ? GL_CLAMP_TO_EDGE : GL_REPEAT );
		GL4.SamplerParameteri( Samplers[i], GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE );
		if( (i & 8) && Anisotropy > 1.f )
			GL4.SamplerParameterf( Samplers[i], GL_TEXTURE_MAX_ANISOTROPY_EXT, Anisotropy );
	}

	// The texture of a stage that has none.
	const DWORD Black = 0;
	GL4.PixelStorei( GL_UNPACK_ALIGNMENT, 4 );
	GL4.PixelStorei( GL_PACK_ALIGNMENT, 4 );
	GL4.GenTextures( 1, &NullTextureID );
	BindTexture( 0, GL_TEXTURE_2D, NullTextureID );
	UploadBGRA( GL_TEXTURE_2D, 0, 0, 0, 1, 1, &Black, 1 );
	GL4.TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0 );

	GL4.GenTextures( 1, &NullCubeID );
	BindTexture( GL4_MAX_STAGES, GL_TEXTURE_CUBE_MAP, NullCubeID );
	for( INT Face=0; Face<6; Face++ )
		UploadBGRA( GL_TEXTURE_CUBE_MAP_POSITIVE_X + Face, 0, 0, 0, 1, 1, &Black, 1 );
	GL4.TexParameteri( GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, 0 );

	GL4.Enable( GL_DEPTH_TEST );
	GL4.DepthMask( GL_TRUE );
	GL4.DepthFunc( GL_LEQUAL );
	GL4.Enable( GL_BLEND );
	GL4.BlendFunc( GL_ONE, GL_ZERO );
	GL4.Enable( GL_POLYGON_OFFSET_FILL );
	GL4.PolygonOffset( 0.f, 0.f );
	GL4.Enable( GL_SCISSOR_TEST );
	GL4.Disable( GL_DITHER );
	GL4.Disable( GL_CULL_FACE );
	DepthWrites	= 1;
	DepthFunc	= GL_LEQUAL;
	BlendSrc	= GL_ONE;
	BlendDest	= GL_ZERO;
	CullFace	= 0;

	ValidContext = 1;
	Programs.Init( this );
	return 1;

	unguard;
}

//
// UOpenGL4RenderDevice::UnSetRes
//
void UOpenGL4RenderDevice::UnSetRes()
{
	guard(UOpenGL4RenderDevice::UnSetRes);

	RenderInterface.CurrentProgram = NULL;
	UBOOL ContextLives = ValidContext;
#ifndef __EMSCRIPTEN__
	// A window closed before the mode is set again took its context and every object along.
	ContextLives = ContextLives && SDL_GL_GetCurrentContext() != NULL;
#endif
	Programs.Empty( ContextLives );
	if( ContextLives )
	{
		UseProgram( 0 );
		GL4.DeleteTextures( 1, &NullTextureID );
		GL4.DeleteTextures( 1, &NullCubeID );
		GL4.DeleteSamplers( ARRAY_COUNT(Samplers), Samplers );
		GL4.DeleteVertexArrays( 1, &VertexArray );
	}
	ValidContext = 0;

	unguard;
}

//
// UOpenGL4RenderDevice::GetCachedResource
//
FGL4Resource* UOpenGL4RenderDevice::GetCachedResource(QWORD CacheId)
{
	for( FGL4Resource* Resource=ResourceHash[GetResourceHashIndex(CacheId)]; Resource; Resource=Resource->HashNext )
		if( Resource->CacheId == CacheId )
			return Resource;
	return NULL;
}

void UOpenGL4RenderDevice::FlushResource(QWORD CacheId)
{
	guard(UOpenGL4RenderDevice::FlushResource);

	FGL4Resource* Resource = GetCachedResource( CacheId );
	if( Resource )
		delete Resource;

	unguard;
}

UBOOL UOpenGL4RenderDevice::ResourceCached(QWORD CacheId)
{
	return GetCachedResource( CacheId ) != NULL;
}

//
// UOpenGL4RenderDevice::Flush
//
void UOpenGL4RenderDevice::Flush(UViewport* Viewport)
{
	guard(UOpenGL4RenderDevice::Flush);

	appMemzero( DynamicVertexStreams, sizeof(DynamicVertexStreams) );
	appMemzero( DynamicIndexBuffers, sizeof(DynamicIndexBuffers) );
	while( ResourceList )
		delete ResourceList;
	PrecacheOnFlip = 1;

	unguard;
}

/*-----------------------------------------------------------------------------
	Uploads and binding.
-----------------------------------------------------------------------------*/

void* UOpenGL4RenderDevice::Scratch(INT Size)
{
	if( ScratchBuffer.Num() < Size )
	{
		ScratchBuffer.Empty();
		ScratchBuffer.Add( Max( 65536, Size + Size / 2 ) );
	}
	return &ScratchBuffer(0);
}

void UOpenGL4RenderDevice::UploadBGRA(GLenum Target,INT Level,INT X,INT Y,INT Width,INT Height,const void* Data,UBOOL Create)
{
	guard(UOpenGL4RenderDevice::UploadBGRA);

	GLenum Format = GL_BGRA;
	if( IsES )
	{
		// OpenGL ES 3.0 and WebGL 2 take RGBA only.
		const INT Size = Width * Height * 4;
		if( SwizzleBuffer.Num() < Size )
		{
			SwizzleBuffer.Empty();
			SwizzleBuffer.Add( Size );
		}
		const BYTE*	Src		= (const BYTE*)Data;
		BYTE*		Dest	= &SwizzleBuffer(0);
		for( INT i=0; i<Size; i+=4 )
		{
			Dest[i+0] = Src[i+2];
			Dest[i+1] = Src[i+1];
			Dest[i+2] = Src[i+0];
			Dest[i+3] = Src[i+3];
		}
		Data	= Dest;
		Format	= GL_RGBA;
	}
	if( Create )
		GL4.TexImage2D( Target, Level, GL_RGBA8, Width, Height, 0, Format, GL_UNSIGNED_BYTE, Data );
	else
		GL4.TexSubImage2D( Target, Level, X, Y, Width, Height, Format, GL_UNSIGNED_BYTE, Data );

	unguard;
}

void UOpenGL4RenderDevice::BindTexture(INT Unit,GLenum Target,GLuint Texture)
{
	if( ActiveUnit != Unit )
	{
		GL4.ActiveTexture( GL_TEXTURE0 + Unit );
		ActiveUnit = Unit;
	}
	GLuint& Bound = BoundTexture[Unit][Target == GL_TEXTURE_CUBE_MAP ? 1 : 0];
	if( Bound != Texture )
	{
		GL4.BindTexture( Target, Texture );
		Bound = Texture;
		// An upload in the middle of a pass's setup takes unit 0 from the pass that is current.
		if( Unit == 0 && RenderInterface.CurrentState )
			RenderInterface.CurrentState->CurrentMaterialState = NULL;
	}
}

void UOpenGL4RenderDevice::BindSampler(INT Unit,UBOOL Mips,UBOOL Anisotropic,UBOOL ClampU,UBOOL ClampV)
{
	const GLuint Sampler = Samplers[(Mips ? 1 : 0) | (ClampU ? 2 : 0) | (ClampV ? 4 : 0) | (Anisotropic ? 8 : 0)];
	if( BoundSampler[Unit] != Sampler )
	{
		GL4.BindSampler( Unit, Sampler );
		BoundSampler[Unit] = Sampler;
	}
}

void UOpenGL4RenderDevice::BindFramebuffer(GLuint Framebuffer)
{
	if( BoundFramebuffer != Framebuffer )
	{
		GL4.BindFramebuffer( GL_FRAMEBUFFER, Framebuffer );
		BoundFramebuffer = Framebuffer;
	}
}

void UOpenGL4RenderDevice::UseProgram(GLuint Program)
{
	if( BoundProgram != Program )
	{
		GL4.UseProgram( Program );
		BoundProgram = Program;
	}
}

void UOpenGL4RenderDevice::EnableAttributes(DWORD Attributes)
{
	const DWORD Changed = Attributes ^ EnabledAttributes;
	for( INT i=0; i<GL4ATTR_Max; i++ )
	{
		if( !(Changed & (1 << i)) )
			continue;
		if( Attributes & (1 << i) )
			GL4.EnableVertexAttribArray( i );
		else
		{
			GL4.DisableVertexAttribArray( i );
			if( i == GL4ATTR_Normal )
				GL4.VertexAttrib4f( i, 0.f, 0.f, 1.f, 0.f );
			else if( i == GL4ATTR_Color2 )
				GL4.VertexAttrib4f( i, 1.f, 1.f, 1.f, 1.f );
		}
	}
	EnabledAttributes = Attributes;
}

void UOpenGL4RenderDevice::DeleteTexture(GLuint Texture)
{
	// The GL unbinds a texture it deletes.
	for( INT Unit=0; Unit<GL4_MAX_STAGES*2; Unit++ )
		for( INT i=0; i<2; i++ )
			if( BoundTexture[Unit][i] == Texture )
				BoundTexture[Unit][i] = 0;
	GL4.DeleteTextures( 1, &Texture );
}

void UOpenGL4RenderDevice::DeleteFramebuffer(GLuint Framebuffer)
{
	if( BoundFramebuffer == Framebuffer )
		BindFramebuffer( 0 );
	GL4.DeleteFramebuffers( 1, &Framebuffer );
}

void UOpenGL4RenderDevice::BindBuffer(GLenum Target,GLuint Buffer)
{
	GLuint& Bound = BoundBuffer[Target == GL_ELEMENT_ARRAY_BUFFER ? 1 : 0];
	if( Bound != Buffer )
	{
		GL4.BindBuffer( Target, Buffer );
		Bound = Buffer;
	}
}

void UOpenGL4RenderDevice::DeleteBuffer(GLuint Buffer)
{
	// The GL unbinds a buffer it deletes, and a new one may get its name.
	for( INT i=0; i<2; i++ )
		if( BoundBuffer[i] == Buffer )
			BoundBuffer[i] = 0;
	RenderInterface.CommittedArrays.NumStreams = INDEX_NONE;
	GL4.DeleteBuffers( 1, &Buffer );
}

void UOpenGL4RenderDevice::SetBlendFunc(GLenum Src,GLenum Dest)
{
	if( BlendSrc != Src || BlendDest != Dest )
	{
		GL4.BlendFunc( Src, Dest );
		BlendSrc	= Src;
		BlendDest	= Dest;
	}
}

void UOpenGL4RenderDevice::SetDepthFunc(GLenum Func)
{
	if( DepthFunc != Func )
	{
		GL4.DepthFunc( Func );
		DepthFunc = Func;
	}
}

void UOpenGL4RenderDevice::SetDepthMask(UBOOL Writes)
{
	Writes = Writes ? 1 : 0;
	if( DepthWrites != Writes )
	{
		GL4.DepthMask( Writes ? GL_TRUE : GL_FALSE );
		DepthWrites = Writes;
	}
}

void UOpenGL4RenderDevice::SetCullFace(GLenum Face)
{
	if( CullFace == Face )
		return;
	if( !Face )
		GL4.Disable( GL_CULL_FACE );
	else
	{
		if( !CullFace )
			GL4.Enable( GL_CULL_FACE );
		GL4.CullFace( Face );
	}
	CullFace = Face;
}

/*-----------------------------------------------------------------------------
	Gamma.
-----------------------------------------------------------------------------*/

// The display's ramp before the first change.
static _WORD GGL4OriginalGammaRamp[3][256];
static UBOOL GGL4OriginalGammaSaved = 0;

void UOpenGL4RenderDevice::UpdateGamma(UViewport* Viewport)
{
	guard(UOpenGL4RenderDevice::UpdateGamma);

	if( !UseHardwareGamma || ParseParam(appCmdLine(),TEXT("NOGAMMA")) )
		return;

	const FLOAT	Gamma		= Viewport->GetOuterUClient()->Gamma,
				Brightness	= Viewport->GetOuterUClient()->Brightness,
				Contrast	= Viewport->GetOuterUClient()->Contrast;
	_WORD Ramp[256];
	for( INT i=0; i<256; i++ )
		Ramp[i] = Clamp<INT>( appRound( (Contrast+0.5f)*appPow(i/255.f,1.0f/Gamma)*65535.f + (Brightness-0.5f)*32768.f - Contrast*32768.f + 16384.f ), 0, 65535 );

	SDL_Window* Window = (SDL_Window*)Viewport->GetWindow();
	if( !GGL4OriginalGammaSaved )
		GGL4OriginalGammaSaved = SDL_GetWindowGammaRamp( Window, GGL4OriginalGammaRamp[0], GGL4OriginalGammaRamp[1], GGL4OriginalGammaRamp[2] ) == 0;
	SDL_SetWindowGammaRamp( Window, Ramp, Ramp, Ramp );

	unguard;
}

void UOpenGL4RenderDevice::RestoreGamma()
{
	guard(UOpenGL4RenderDevice::RestoreGamma);

	SDL_Window* Window = UseHardwareGamma && GGL4OriginalGammaSaved ? SDL_GetKeyboardFocus() : NULL;
	if( Window )
		SDL_SetWindowGammaRamp( Window, GGL4OriginalGammaRamp[0], GGL4OriginalGammaRamp[1], GGL4OriginalGammaRamp[2] );

	unguard;
}

/*-----------------------------------------------------------------------------
	Frames.
-----------------------------------------------------------------------------*/

FRenderInterface* UOpenGL4RenderDevice::Lock(UViewport* Viewport,BYTE* HitData,INT* HitSize)
{
	guard(UOpenGL4RenderDevice::Lock);

	check( ValidContext );
	check( Viewport );
	FrameCounter++;
	LockedViewport	= Viewport;
	LockedHeight	= Viewport->SizeY;
	BindFramebuffer( 0 );
	GL4.Viewport( 0, 0, Viewport->SizeX, Viewport->SizeY );
	GL4.Scissor( 0, 0, Viewport->SizeX, Viewport->SizeY );
	RenderInterface.Locked( Viewport, HitData, HitSize );
	return &RenderInterface;

	unguard;
}

void UOpenGL4RenderDevice::Unlock(FRenderInterface* RI)
{
	guard(UOpenGL4RenderDevice::Unlock);

	RenderInterface.Unlocked();
	LockedViewport = NULL;
	// On the web a glGetError waits for the GPU process.
#ifndef __EMSCRIPTEN__
	GLError( TEXT("Unlock") );
#endif

	unguard;
}

void UOpenGL4RenderDevice::Present(UViewport* Viewport)
{
	guard(UOpenGL4RenderDevice::Present);

	if( ReduceMouseLag && !GIsBenchmarking )
		GL4.Finish();
#if defined(__EMSCRIPTEN__) && defined(__EMSCRIPTEN_PTHREADS__)
	// The viewport makes the context with explicitSwapControl.
	emscripten_webgl_commit_frame();
#else
	SDL_GL_SwapWindow( (SDL_Window*)Viewport->GetWindow() );
#endif

	unguard;
}

void UOpenGL4RenderDevice::ReadPixels(UViewport* Viewport,FColor* Pixels,UBOOL Flipped)
{
	guard(UOpenGL4RenderDevice::ReadPixels);

	if( !Viewport || !Pixels )
		return;
	const INT SizeX = Viewport->SizeX, SizeY = Viewport->SizeY;
	GL4.ReadPixels( 0, 0, SizeX, SizeY, GL_RGBA, GL_UNSIGNED_BYTE, Pixels );
	BYTE* Bytes = (BYTE*)Pixels;
	for( INT i=0; i<SizeX*SizeY; i++ )
		Exchange( Bytes[i*4+0], Bytes[i*4+2] );
	if( !Flipped )
		for( INT Y=0; Y<SizeY/2; Y++ )
			for( INT X=0; X<SizeX; X++ )
				Exchange( Pixels[X+Y*SizeX], Pixels[X+(SizeY-1-Y)*SizeX] );

	unguard;
}

FRenderCaps* UOpenGL4RenderDevice::GetRenderCaps()
{
	RenderCaps.HardwareTL					= 1;
	// A layer takes two texture units (SetTerrainLayers). A level that is loaded before the first mode is set asks too.
	RenderCaps.MaxMergedTerrainLayers		= UseTextureUnits() / 2;
	RenderCaps.PixelShaderVersion			= 0;
	return &RenderCaps;
}

//
// UOpenGL4RenderDevice::Exec
//
UBOOL UOpenGL4RenderDevice::Exec(const TCHAR* Cmd,FOutputDevice& Ar)
{
	guard(UOpenGL4RenderDevice::Exec);

	if( ParseCommand(&Cmd,TEXT("RESOURCES")) )
	{
		INT Count[3] = {0,0,0}, Bytes[3] = {0,0,0};
		for( FGL4Resource* Resource=ResourceList; Resource; Resource=Resource->NextResource )
		{
			const INT Kind = Resource->GetTexture() ? 0 : Resource->GetVertexStream() ? 1 : 2;
			Count[Kind]++;
			Bytes[Kind] += Resource->CalculateFootprint();
		}
		Ar.Logf( TEXT("OpenGL4 resources: %i textures (%i bytes), %i vertex streams (%i bytes), %i index buffers (%i bytes), %i programs"),
			Count[0], Bytes[0], Count[1], Bytes[1], Count[2], Bytes[2], Programs.NumPrograms );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("NEARCLIP")) )
	{
		if( *Cmd )
			NEAR_CLIPPING_PLANE = appAtof( Cmd );
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("SUPPORTEDRESOLUTION")) )
	{
		// The window manager validates the modes.
		INT Width = 0, Height = 0, BitDepth = 0;
		const UBOOL Supported = Parse(Cmd,TEXT("WIDTH="),Width) && Parse(Cmd,TEXT("HEIGHT="),Height) && Parse(Cmd,TEXT("BITDEPTH="),BitDepth);
		Ar.Logf( TEXT("%u"), Supported );
		return 1;
	}
	return 0;

	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
