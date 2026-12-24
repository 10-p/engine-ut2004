/*=============================================================================
	OpenGL4RenderDevice.h: the OpenGL 4.1 / OpenGL ES 3.0 render device class.
=============================================================================*/

#ifndef HEADER_OPENGL4RENDERDEVICE
#define HEADER_OPENGL4RENDERDEVICE

const float GL4DefaultMipBias = -0.5f;

// GLTest's: every pass waits for its own program; the GPU is taken for one without S3TC, or without ASTC as well.
extern UBOOL GGL4TestWait, GGL4TestNoS3TC, GGL4TestNoASTC;

#ifndef OPENGL4DRV_API
#define OPENGL4DRV_API DLL_IMPORT
#endif

//
//	UOpenGL4RenderDevice
//
class OPENGL4DRV_API UOpenGL4RenderDevice : public URenderDevice
{
	DECLARE_CLASS(UOpenGL4RenderDevice,URenderDevice,CLASS_Config,OpenGL4Drv);
public:

	FGL4RenderInterface			RenderInterface;

	// Resource management.
	FGL4Resource*				ResourceList;
	FGL4Resource*				ResourceHash[4096];
	// One for each level of the state stack: a texture that draws while a material is set (a scripted one) does so
	// between the outer draw's SetDynamicStream and its DrawPrimitive.
	FGL4VertexStream*			DynamicVertexStreams[GL4_MAX_STATESTACKDEPTH];
	FGL4IndexBuffer*			DynamicIndexBuffers[GL4_MAX_STATESTACKDEPTH];
	FGL4QuadIndexBuffer			DE_QuadIndexBuffer;
	FGL4DynVertStream			DE_DynamicVertexStream;
	FGL4ProgramCache			Programs;

	UViewport*					LockedViewport;
	INT							FrameCounter,
								LockedHeight;		// the frame's; a shadow's render changes the viewport's own meanwhile

	// Configuration.
	FLOAT						DetailTexMipBias,
								LevelOfAnisotropy;
	UBOOL						UseTrilinear,
								UseVSync,
								ReduceMouseLag,		// a frame waits for the GPU before it is shown
								UseRenderTargets,
								UseHardwareGamma,
								UseBicubicLightmaps,
								UseOpenGLES,		// ask for an OpenGL ES 3.0 context on the desktop too
								UseGeneralShader;	// draw every pass with the general program, and build no other
	INT							MaxTextureUnits,
								NumAASamples;		// MSAA sample count; 0 = off

	// The context.
	UBOOL						ValidContext,
								IsES,				// OpenGL ES or WebGL: GLSL ES, no BGRA uploads
								SupportsDXT,				// DXT textures stay compressed, as they are or in TranscodeFormat
								SupportsASTCPrecision,		// EXT_texture_compression_astc_decode_mode
								SupportsParallelBuilds;		// KHR_parallel_shader_compile
	GLenum						TranscodeFormat;			// what DXT textures are transcoded to without S3TC (GL4Transcode.h), or 0
	INT							NumTextureUnits,
								MaxTextureSize;
	FRenderCaps					RenderCaps;

	// Objects that live as long as the mode.
	GLuint						NullTextureID,
								NullCubeID,
								VertexArray,
								Samplers[16];		// bit 0: mipmaps, bit 1: clamp U, bit 2: clamp V, bit 3: anisotropic

	// What the GL has bound.
	GLuint						BoundFramebuffer,
								BoundProgram,
								BoundTexture[GL4_MAX_STAGES*2][2],	// 2D, cube
								BoundSampler[GL4_MAX_STAGES*2],
								BoundBuffer[2];				// vertices, indices
	INT							ActiveUnit;
	DWORD						EnabledAttributes;
	GLenum						BlendSrc,
								BlendDest,
								DepthFunc,
								CullFace;					// 0: none
	UBOOL						DepthWrites;

	UOpenGL4RenderDevice();
	void StaticConstructor();

	// URenderDevice interface.
	virtual UBOOL Init();
	virtual void Exit(UViewport* Viewport);
	virtual UBOOL SetRes(UViewport* Viewport,INT NewX,INT NewY,UBOOL Fullscreen,INT ColorBytes=0,UBOOL bSaveSize=true);
	virtual void Flush(UViewport* Viewport);
	virtual void FlushResource(QWORD CacheId);
	virtual UBOOL ResourceCached(QWORD CacheId);
	virtual void UpdateGamma(UViewport* Viewport);
	virtual void RestoreGamma();
	virtual UBOOL Exec(const TCHAR* Cmd,FOutputDevice& Ar);
	virtual FRenderInterface* Lock(UViewport* Viewport,BYTE* HitData,INT* HitSize);
	virtual void Unlock(FRenderInterface* RI);
	virtual void Present(UViewport* Viewport);
	virtual void ReadPixels(UViewport* Viewport,FColor* Pixels,UBOOL Flipped=0);
	virtual void SetEmulationMode(EHardwareEmulationMode Mode) {}
	virtual FRenderCaps* GetRenderCaps();

	// GetCachedResource - Finds the cached copy of the given resource.  Returns NULL if failure.
	FGL4Resource* GetCachedResource(QWORD CacheId);

	// Scratch: a buffer of at least Size bytes, valid until the next call.
	void* Scratch(INT Size);

	// UploadBGRA: uploads FColors to the texture bound to Target of unit 0; Create gives the level its storage.
	void UploadBGRA(GLenum Target,INT Level,INT X,INT Y,INT Width,INT Height,const void* Data,UBOOL Create);

	// Binding, without the calls that change nothing.
	void BindTexture(INT Unit,GLenum Target,GLuint Texture);	// leaves the unit active, for an upload
	void UseTexture(INT Unit,GLenum Target,GLuint Texture) { if( BoundTexture[Unit][Target == GL_TEXTURE_CUBE_MAP ? 1 : 0] != Texture ) BindTexture( Unit, Target, Texture ); }
	void BindSampler(INT Unit,UBOOL Mips,UBOOL Anisotropic,UBOOL ClampU,UBOOL ClampV);
	void BindFramebuffer(GLuint Framebuffer);
	void UseProgram(GLuint Program);
	void EnableAttributes(DWORD Attributes);
	void DeleteTexture(GLuint Texture);
	void DeleteFramebuffer(GLuint Framebuffer);
	void BindBuffer(GLenum Target,GLuint Buffer);
	void DeleteBuffer(GLuint Buffer);
	void SetBlendFunc(GLenum Src,GLenum Dest);
	void SetDepthFunc(GLenum Func);
	void SetDepthMask(UBOOL Writes);
	void SetCullFace(GLenum Face);

private:
	TArray<BYTE>				ScratchBuffer,
								SwizzleBuffer;

	UBOOL InitContext();
	// The texture units a pass may take: the option's, which every supported context has.
	INT UseTextureUnits() const { return Clamp( MaxTextureUnits < 1 ? 8 : MaxTextureUnits, 2, GL4_MAX_STAGES ); }
	void UnSetRes();
	UBOOL FindExt(const char* Name);
	void GLError(const TCHAR* Tag);
};

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
