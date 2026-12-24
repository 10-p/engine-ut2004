/*=============================================================================
	OpenGL4Programs.h: the GLSL programs OpenGL4Drv draws every pass with.

	A program does what a material pass's texture stages describe: the stages'
	coordinates (a vertex stream's, or generated from the position, the normal or
	the reflection), their combiners in order, vertex lighting, linear distance
	fog and the alpha test. The source is GLSL 4.10 core or GLSL ES 3.00.

	A kind of pass gets a program of its own the first time it is drawn. The
	driver builds it in the background; until it is ready the general program,
	built with the mode, draws the pass: it reads the stages from uniforms and
	gives the same picture.
=============================================================================*/

#ifndef HEADER_OPENGL4PROGRAMS
#define HEADER_OPENGL4PROGRAMS

class UOpenGL4RenderDevice;

#define GL4_MAX_STAGES		8
#define GL4_MAX_TEXCOORDS	8
#define GL4_MAX_LIGHTS		8

// The vertex attributes' locations, the same in every program.
enum EGL4Attribute
{
	GL4ATTR_Position	= 0,
	GL4ATTR_Normal		= 1,
	GL4ATTR_Color		= 2,
	GL4ATTR_TexCoord0	= 3,
	GL4ATTR_Color2		= GL4ATTR_TexCoord0 + GL4_MAX_TEXCOORDS,	// lit vertices: what their light is multiplied with, and their alpha
	GL4ATTR_Max
};

enum EGL4Target
{
	GL4T_2D				= 0,
	GL4T_Cube			= 1
};

// Where a stage's texture coordinates come from.
enum EGL4CoordSource
{
	GL4CS_None			= 0,	// no stream has them
	GL4CS_Stream		= 1,	// a vertex stream's texture coordinates
	GL4CS_Position		= 2,	// the vertex position; the stage's matrix takes it to world or camera space
	GL4CS_Normal		= 3,	// the camera-space normal
	GL4CS_Reflection	= 4		// the camera-space reflection vector, per fragment
};

// Passes that are not a chain of combiners.
enum EGL4PixelShader
{
	GL4PS_None			= 0,
	GL4PS_Terrain3Layer	= 1,
	GL4PS_Terrain4Layer	= 2,
	GL4PS_Layers		= 3		// a chain of combiners for each layer (FGL4StageKey::NewLayer), each blended over those before
};

// How a list of points is drawn (FGL4ProgramKey::Points).
enum EGL4Points
{
	GL4PT_Scaled		= 1,	// their size falls with the distance (FGL4PassUniforms::PointScale)
	GL4PT_Sprites		= 2		// each is textured from corner to corner
};

//
//	FGL4StageKey: what one texture stage does.
//
struct FGL4StageKey
{
	_WORD	ColorOp,
			AlphaOp;
	_WORD	ColorSource[3],		// Arg1, Arg2, Arg0
			AlphaSource[3];
	_WORD	ColorOperand[3],
			AlphaOperand[3];
	BYTE	ColorScale,
			AlphaScale,
			Target,				// EGL4Target
			CoordSource,		// EGL4CoordSource
			CoordStream,		// GL4CS_Stream: which texture coordinates
			CoordSize,			// GL4CS_Stream: their components
			HasMatrix,
			Projected,			// 0, or the component (3 or 4) the coordinates are divided by
			Bicubic,			// the lightmap: cubic B-spline read
			NewLayer,			// GL4PS_Layers: the first stage of a layer
			Pad[2];
};

//
//	FGL4ProgramKey: a pass. Zero-filled before it is set, so it compares as bytes.
//
struct FGL4ProgramKey
{
	BYTE			NumStages,
					PixelShader,	// EGL4PixelShader
					Lighting,
					Fog,
					AlphaTest,
					Points,			// EGL4Points
					Pad[2];
	FGL4StageKey	Stages[GL4_MAX_STAGES];
};

//
//	FGL4Source: a growing ANSI string.
//
class FGL4Source
{
public:
	TArray<ANSICHAR> Text;

	FGL4Source() { Text.AddItem(0); }
	void Add( const ANSICHAR* S );
	void Addf( const ANSICHAR* Fmt, ... );
	const ANSICHAR* Str() const { return &Text(0); }
};

// The arguments a combiner operation reads; 0 for an unknown one.
INT GL4NumArguments( DWORD Op );

// The vertex and fragment shader of a key; 0 when a stage names an operation or a source that has no GLSL here.
UBOOL GL4BuildSources( const FGL4ProgramKey& Key, UBOOL IsES, FGL4Source& Vertex, FGL4Source& Fragment );

// The general program, which draws any key.
void GL4BuildGeneralSources( UBOOL IsES, FGL4Source& Vertex, FGL4Source& Fragment );

//
//	FGL4TransformUniforms, FGL4LightUniforms: the values every program shares. Revision changes with them; a
//	program uploads them when the revision it holds is another one.
//
struct FGL4TransformUniforms
{
	DWORD	Revision;
	FMatrix	LocalToCamera,
			LocalToScreen;
	FLOAT	NormalMatrix[9];	// columns; the inverse transpose of LocalToCamera's rotation and scale
};

struct FGL4LightUniforms
{
	DWORD	Revision;
	INT		NumLights;
	FPlane	Ambient;
	FPlane	Position[GL4_MAX_LIGHTS],		// camera space; W 0: a direction
			Diffuse[GL4_MAX_LIGHTS],
			Attenuation[GL4_MAX_LIGHTS],	// constant, linear, quadratic; W: 1 / (inner - outer cone's cosine)
			Spot[GL4_MAX_LIGHTS];			// camera-space direction; W: the outer cone's cosine, -2 for no spot
};

//
//	FGL4PassUniforms: the values of one pass.
//
struct FGL4PassUniforms
{
	FMatrix	TexMatrix[GL4_MAX_STAGES];
	FLOAT	LodBias[GL4_MAX_STAGES];
	FPlane	TFactor,
			FogColor,
			FogRange,			// X: the end, Y: 1 / (end - start)
			PointScale;			// W / sqrt(X + Y*d + Z*d*d) pixels at the distance d
	FLOAT	AlphaRef;
};

//
//	FGL4Program: a linked program and the uniform values it holds.
//
struct FGL4Program
{
	FGL4ProgramKey		Key;
	DWORD				Hash;
	FGL4Program*		HashNext;
	GLuint				Program,		// 0: its sources did not compile or link
						Shaders[2];		// while it is built
	GLsync				Fence;			// behind its link, without KHR_parallel_shader_compile
	UBOOL				Ready;			// linked, its uniforms located
	DOUBLE				StartTime;
	INT					PollFrame;		// the frame that last asked whether it is ready

	GLint				LocalToScreenLoc,
						LocalToCameraLoc,
						NormalMatrixLoc,
						TexMatrixLoc,
						LodBiasLoc,
						TFactorLoc,
						FogColorLoc,
						FogRangeLoc,
						AlphaRefLoc,
						PointScaleLoc,
						NumLightsLoc,
						AmbientLoc,
						LightPositionLoc,
						LightDiffuseLoc,
						LightAttenuationLoc,
						LightSpotLoc,
						StageOpsLoc,	// the general program's
						StageCoordsLoc,
						PassFlagsLoc;

	DWORD				TransformRevision,
						LightRevision;
	UBOOL				PassValid;		// Pass holds what the program's uniforms do
	FGL4PassUniforms	Pass;

	// The program is current; uploads what differs from the values it holds.
	void SetTransforms( const FGL4TransformUniforms& Transforms );
	void SetLights( const FGL4LightUniforms& Lights );
	void SetPass( const FGL4PassUniforms& Values );
	// The general program: the pass it draws.
	void SetKey( const FGL4ProgramKey& NewKey );
};

//
//	FGL4ProgramCache: one per device.
//
class FGL4ProgramCache
{
public:
	enum { HASH_SIZE = 256 };

	FGL4Program*	Hash[HASH_SIZE];
	FGL4Program*	General;
	FGL4Program*	Building;		// on the web: the last build started in play
	INT				NumPrograms,
					FinishFrame,	// the last frame that took a finished program
					NumPending;
	DOUBLE			FinishTime,		// what taking them has cost that frame, in seconds
					LastBuild;		// without KHR_parallel_shader_compile: when the last one was started in play

	FGL4ProgramCache();
	~FGL4ProgramCache();

	// Init: builds the general program, in the background with KHR_parallel_shader_compile. If it fails, a pass waits
	// for its own.
	void Init( UOpenGL4RenderDevice* RenDev );

	// Find: the program that draws a key now, its own or the general one; NULL for a key without GLSL.
	FGL4Program* Find( UOpenGL4RenderDevice* RenDev, const FGL4ProgramKey& Key );

	// Empty: forgets every program, and deletes the GL's when their context lives.
	void Empty( UBOOL ContextLives );

private:
	void Start( UOpenGL4RenderDevice* RenDev, FGL4Program* P, const FGL4Source& Vertex, const FGL4Source& Fragment );
	void Finish( UOpenGL4RenderDevice* RenDev, FGL4Program* P );
	UBOOL Poll( UOpenGL4RenderDevice* RenDev, FGL4Program* P, UBOOL Loading );
};

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
