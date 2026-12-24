/*=============================================================================
	OpenGL4Api.h: the OpenGL types, constants and entry points OpenGL4Drv uses.

	Only what OpenGL 4.1 core (the newest version macOS has), OpenGL ES 3.0 and
	WebGL 2 share.
=============================================================================*/

#ifndef HEADER_OPENGL4API
#define HEADER_OPENGL4API

#include <stddef.h>

#if defined(_WIN32) && !defined(__CYGWIN__)
#define GL4APIENTRY __stdcall
#else
#define GL4APIENTRY
#endif

/*-----------------------------------------------------------------------------
	Types.
-----------------------------------------------------------------------------*/

typedef unsigned int	GLenum;
typedef unsigned char	GLboolean;
typedef unsigned int	GLbitfield;
typedef int				GLint;
typedef int				GLsizei;
typedef unsigned char	GLubyte;
typedef unsigned int	GLuint;
typedef float			GLfloat;
typedef char			GLchar;
typedef ptrdiff_t		GLintptr;
typedef ptrdiff_t		GLsizeiptr;
typedef struct FGL4Sync*	GLsync;

/*-----------------------------------------------------------------------------
	Constants.
-----------------------------------------------------------------------------*/

#define GL_FALSE							0
#define GL_TRUE								1
#define GL_NO_ERROR							0
#define GL_INVALID_ENUM						0x0500
#define GL_INVALID_VALUE					0x0501
#define GL_INVALID_OPERATION				0x0502
#define GL_OUT_OF_MEMORY					0x0505
#define GL_INVALID_FRAMEBUFFER_OPERATION	0x0506

#define GL_POINTS							0x0000
#define GL_LINES							0x0001
#define GL_TRIANGLES						0x0004
#define GL_TRIANGLE_STRIP					0x0005
#define GL_TRIANGLE_FAN						0x0006

#define GL_DEPTH_BUFFER_BIT					0x00000100
#define GL_STENCIL_BUFFER_BIT				0x00000400
#define GL_COLOR_BUFFER_BIT					0x00004000

#define GL_ZERO								0
#define GL_ONE								1
#define GL_SRC_COLOR						0x0300
#define GL_ONE_MINUS_SRC_COLOR				0x0301
#define GL_SRC_ALPHA						0x0302
#define GL_ONE_MINUS_SRC_ALPHA				0x0303
#define GL_DST_ALPHA						0x0304
#define GL_ONE_MINUS_DST_ALPHA				0x0305
#define GL_DST_COLOR						0x0306
#define GL_ONE_MINUS_DST_COLOR				0x0307
#define GL_SRC_ALPHA_SATURATE				0x0308

#define GL_LEQUAL							0x0203
#define GL_ALWAYS							0x0207

#define GL_FRONT							0x0404
#define GL_BACK								0x0405
#define GL_CULL_FACE						0x0B44
#define GL_DEPTH_TEST						0x0B71
#define GL_BLEND							0x0BE2
#define GL_DITHER							0x0BD0
#define GL_SCISSOR_TEST						0x0C11
#define GL_POLYGON_OFFSET_FILL				0x8037
#define GL_MULTISAMPLE						0x809D
#define GL_PROGRAM_POINT_SIZE				0x8642
#define GL_FRAMEBUFFER_SRGB					0x8DB9
#define GL_SRGB								0x8C40
#define GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING	0x8210

#define GL_UNPACK_ALIGNMENT					0x0CF5
#define GL_PACK_ALIGNMENT					0x0D05

#define GL_UNSIGNED_BYTE					0x1401
#define GL_UNSIGNED_SHORT					0x1403
#define GL_FLOAT							0x1406

#define GL_RGBA								0x1908
#define GL_BGRA								0x80E1
#define GL_RGBA8							0x8058
#define GL_DEPTH_COMPONENT24				0x81A6
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT	0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT	0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT	0x83F3
#define GL_TEXTURE_ASTC_DECODE_PRECISION_EXT	0x8F69

#define GL_SYNC_STATUS						0x9114
#define GL_SYNC_GPU_COMMANDS_COMPLETE		0x9117
#define GL_SIGNALED							0x9119

#define GL_VENDOR							0x1F00
#define GL_RENDERER							0x1F01
#define GL_VERSION							0x1F02
#define GL_EXTENSIONS						0x1F03
#define GL_NUM_EXTENSIONS					0x821D
#define GL_SHADING_LANGUAGE_VERSION			0x8B8C

#define GL_TEXTURE_2D						0x0DE1
#define GL_TEXTURE_CUBE_MAP					0x8513
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X		0x8515
#define GL_TEXTURE_CUBE_MAP_SEAMLESS		0x884F
#define GL_TEXTURE0							0x84C0
#define GL_NEAREST							0x2600
#define GL_LINEAR							0x2601
#define GL_LINEAR_MIPMAP_NEAREST			0x2701
#define GL_LINEAR_MIPMAP_LINEAR				0x2703
#define GL_TEXTURE_MAG_FILTER				0x2800
#define GL_TEXTURE_MIN_FILTER				0x2801
#define GL_TEXTURE_WRAP_S					0x2802
#define GL_TEXTURE_WRAP_T					0x2803
#define GL_TEXTURE_WRAP_R					0x8072
#define GL_TEXTURE_MAX_LEVEL				0x813D
#define GL_TEXTURE_MAX_ANISOTROPY_EXT		0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT	0x84FF
#define GL_REPEAT							0x2901
#define GL_CLAMP_TO_EDGE					0x812F

#define GL_MAX_TEXTURE_SIZE					0x0D33
#define GL_MAX_TEXTURE_IMAGE_UNITS			0x8872
#define GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS	0x8B4D
#define GL_SAMPLE_BUFFERS					0x80A8
#define GL_SAMPLES							0x80A9

#define GL_ARRAY_BUFFER						0x8892
#define GL_ELEMENT_ARRAY_BUFFER				0x8893
#define GL_STREAM_DRAW						0x88E0
#define GL_STATIC_DRAW						0x88E4
#define GL_DYNAMIC_DRAW						0x88E8

#define GL_FRAGMENT_SHADER					0x8B30
#define GL_VERTEX_SHADER					0x8B31
#define GL_COMPILE_STATUS					0x8B81
#define GL_LINK_STATUS						0x8B82
#define GL_COMPLETION_STATUS_KHR			0x91B1

#define GL_FRAMEBUFFER						0x8D40
#define GL_RENDERBUFFER						0x8D41
#define GL_COLOR_ATTACHMENT0				0x8CE0
#define GL_DEPTH_ATTACHMENT					0x8D00
#define GL_FRAMEBUFFER_COMPLETE				0x8CD5

// The texture stages' operations and sources, which the material code describes a pass with (the values of
// GL_ARB_texture_env_combine and GL_ATI_texture_env_combine3). They name GLSL for the program generator and
// never reach the GL.
#define GL_ADD								0x0104
#define GL_TEXTURE							0x1702
#define GL_REPLACE							0x1E01
#define GL_MODULATE							0x2100
#define GL_SUBTRACT							0x84E7
#define GL_ADD_SIGNED						0x8574
#define GL_INTERPOLATE						0x8575
#define GL_CONSTANT							0x8576
#define GL_PRIMARY_COLOR					0x8577
#define GL_PREVIOUS							0x8578
#define GL_DOT3_RGB							0x86AE
#define GL_DOT3_RGBA						0x86AF
#define GL_MODULATE_ADD_ATI					0x8744
#define GL_MODULATE_SIGNED_ADD_ATI			0x8745
#define GL_MODULATE_SUBTRACT_ATI			0x8746

/*-----------------------------------------------------------------------------
	Entry points.
-----------------------------------------------------------------------------*/

// GL4_PROC(return type, name without "gl", parameters): every supported context has them all.
#define GL4_PROCS(GL4_PROC) \
	GL4_PROC(void,		ActiveTexture,				(GLenum)) \
	GL4_PROC(void,		AttachShader,				(GLuint,GLuint)) \
	GL4_PROC(void,		BindBuffer,					(GLenum,GLuint)) \
	GL4_PROC(void,		BindFramebuffer,			(GLenum,GLuint)) \
	GL4_PROC(void,		BindRenderbuffer,			(GLenum,GLuint)) \
	GL4_PROC(void,		BindSampler,				(GLuint,GLuint)) \
	GL4_PROC(void,		BindTexture,				(GLenum,GLuint)) \
	GL4_PROC(void,		BindVertexArray,			(GLuint)) \
	GL4_PROC(void,		BlendFunc,					(GLenum,GLenum)) \
	GL4_PROC(void,		BufferData,					(GLenum,GLsizeiptr,const void*,GLenum)) \
	GL4_PROC(void,		BufferSubData,				(GLenum,GLintptr,GLsizeiptr,const void*)) \
	GL4_PROC(GLenum,	CheckFramebufferStatus,		(GLenum)) \
	GL4_PROC(void,		Clear,						(GLbitfield)) \
	GL4_PROC(void,		ClearColor,					(GLfloat,GLfloat,GLfloat,GLfloat)) \
	GL4_PROC(void,		ClearDepthf,				(GLfloat)) \
	GL4_PROC(void,		ClearStencil,				(GLint)) \
	GL4_PROC(void,		CompileShader,				(GLuint)) \
	GL4_PROC(void,		CompressedTexImage2D,		(GLenum,GLint,GLenum,GLsizei,GLsizei,GLint,GLsizei,const void*)) \
	GL4_PROC(GLuint,	CreateProgram,				(void)) \
	GL4_PROC(GLuint,	CreateShader,				(GLenum)) \
	GL4_PROC(void,		CullFace,					(GLenum)) \
	GL4_PROC(void,		DeleteBuffers,				(GLsizei,const GLuint*)) \
	GL4_PROC(void,		DeleteFramebuffers,			(GLsizei,const GLuint*)) \
	GL4_PROC(void,		DeleteProgram,				(GLuint)) \
	GL4_PROC(void,		DeleteRenderbuffers,		(GLsizei,const GLuint*)) \
	GL4_PROC(void,		DeleteSamplers,				(GLsizei,const GLuint*)) \
	GL4_PROC(void,		DeleteShader,				(GLuint)) \
	GL4_PROC(void,		DeleteSync,					(GLsync)) \
	GL4_PROC(void,		DeleteTextures,				(GLsizei,const GLuint*)) \
	GL4_PROC(void,		DeleteVertexArrays,			(GLsizei,const GLuint*)) \
	GL4_PROC(void,		DepthFunc,					(GLenum)) \
	GL4_PROC(void,		DepthMask,					(GLboolean)) \
	GL4_PROC(void,		Disable,					(GLenum)) \
	GL4_PROC(void,		DisableVertexAttribArray,	(GLuint)) \
	GL4_PROC(void,		DrawArrays,					(GLenum,GLint,GLsizei)) \
	GL4_PROC(void,		DrawElements,				(GLenum,GLsizei,GLenum,const void*)) \
	GL4_PROC(void,		Enable,						(GLenum)) \
	GL4_PROC(void,		EnableVertexAttribArray,	(GLuint)) \
	GL4_PROC(GLsync,	FenceSync,					(GLenum,GLbitfield)) \
	GL4_PROC(void,		Finish,						(void)) \
	GL4_PROC(void,		FramebufferRenderbuffer,	(GLenum,GLenum,GLenum,GLuint)) \
	GL4_PROC(void,		FramebufferTexture2D,		(GLenum,GLenum,GLenum,GLuint,GLint)) \
	GL4_PROC(void,		GenBuffers,					(GLsizei,GLuint*)) \
	GL4_PROC(void,		GenFramebuffers,			(GLsizei,GLuint*)) \
	GL4_PROC(void,		GenRenderbuffers,			(GLsizei,GLuint*)) \
	GL4_PROC(void,		GenSamplers,				(GLsizei,GLuint*)) \
	GL4_PROC(void,		GenTextures,				(GLsizei,GLuint*)) \
	GL4_PROC(void,		GenVertexArrays,			(GLsizei,GLuint*)) \
	GL4_PROC(GLenum,	GetError,					(void)) \
	GL4_PROC(void,		GetFloatv,					(GLenum,GLfloat*)) \
	GL4_PROC(void,		GetFramebufferAttachmentParameteriv, (GLenum,GLenum,GLenum,GLint*)) \
	GL4_PROC(void,		GetIntegerv,				(GLenum,GLint*)) \
	GL4_PROC(void,		GetProgramInfoLog,			(GLuint,GLsizei,GLsizei*,GLchar*)) \
	GL4_PROC(void,		GetProgramiv,				(GLuint,GLenum,GLint*)) \
	GL4_PROC(void,		GetShaderInfoLog,			(GLuint,GLsizei,GLsizei*,GLchar*)) \
	GL4_PROC(void,		GetShaderiv,				(GLuint,GLenum,GLint*)) \
	GL4_PROC(const GLubyte*, GetString,				(GLenum)) \
	GL4_PROC(const GLubyte*, GetStringi,			(GLenum,GLuint)) \
	GL4_PROC(void,		GetSynciv,					(GLsync,GLenum,GLsizei,GLsizei*,GLint*)) \
	GL4_PROC(GLint,		GetUniformLocation,			(GLuint,const GLchar*)) \
	GL4_PROC(void,		LinkProgram,				(GLuint)) \
	GL4_PROC(void,		PixelStorei,				(GLenum,GLint)) \
	GL4_PROC(void,		PolygonOffset,				(GLfloat,GLfloat)) \
	GL4_PROC(void,		ReadPixels,					(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)) \
	GL4_PROC(void,		RenderbufferStorage,		(GLenum,GLenum,GLsizei,GLsizei)) \
	GL4_PROC(void,		SamplerParameterf,			(GLuint,GLenum,GLfloat)) \
	GL4_PROC(void,		SamplerParameteri,			(GLuint,GLenum,GLint)) \
	GL4_PROC(void,		Scissor,					(GLint,GLint,GLsizei,GLsizei)) \
	GL4_PROC(void,		ShaderSource,				(GLuint,GLsizei,const GLchar* const*,const GLint*)) \
	GL4_PROC(void,		TexImage2D,					(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) \
	GL4_PROC(void,		TexParameteri,				(GLenum,GLenum,GLint)) \
	GL4_PROC(void,		TexSubImage2D,				(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,const void*)) \
	GL4_PROC(void,		Uniform1f,					(GLint,GLfloat)) \
	GL4_PROC(void,		Uniform1fv,					(GLint,GLsizei,const GLfloat*)) \
	GL4_PROC(void,		Uniform1i,					(GLint,GLint)) \
	GL4_PROC(void,		Uniform4iv,					(GLint,GLsizei,const GLint*)) \
	GL4_PROC(void,		Uniform4fv,					(GLint,GLsizei,const GLfloat*)) \
	GL4_PROC(void,		UniformMatrix3fv,			(GLint,GLsizei,GLboolean,const GLfloat*)) \
	GL4_PROC(void,		UniformMatrix4fv,			(GLint,GLsizei,GLboolean,const GLfloat*)) \
	GL4_PROC(void,		UseProgram,					(GLuint)) \
	GL4_PROC(void,		VertexAttrib4f,				(GLuint,GLfloat,GLfloat,GLfloat,GLfloat)) \
	GL4_PROC(void,		VertexAttribPointer,		(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*)) \
	GL4_PROC(void,		Viewport,					(GLint,GLint,GLsizei,GLsizei))

//
//	FGL4Api: the entry points of the current context.
//
struct FGL4Api
{
	#define GL4_PROC(Ret,Name,Parms) Ret (GL4APIENTRY *Name) Parms;
	GL4_PROCS(GL4_PROC)
	// KHR_parallel_shader_compile's thread count; NULL without it (WebGL's has none).
	GL4_PROC(void,		MaxShaderCompilerThreads,	(GLuint))
	#undef GL4_PROC

	// Load: resolves the entry points of the current context; the name of a missing one, or NULL.
	const char* Load();
};

extern FGL4Api GL4;

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
