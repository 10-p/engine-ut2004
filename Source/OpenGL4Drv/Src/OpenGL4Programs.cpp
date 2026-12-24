/*=============================================================================
	OpenGL4Programs.cpp: generates, compiles and feeds OpenGL4Drv's GLSL programs.
=============================================================================*/

#include "OpenGL4Drv.h"

#include <stdio.h>
#include <stdarg.h>
#include <string.h>

// How the shaders read a vertex color: FColor::RenderColor gives the GL its R, G, B, A.
#define GL4_VERTEX_COLOR(Name) #Name

/*-----------------------------------------------------------------------------
	FGL4Source.
-----------------------------------------------------------------------------*/

void FGL4Source::Add( const ANSICHAR* S )
{
	INT Length	= (INT)strlen( S );
	INT End		= Text.Num() - 1;
	Text.Add( Length );
	appMemcpy( &Text(End), S, Length + 1 );
}

void FGL4Source::Addf( const ANSICHAR* Fmt, ... )
{
	ANSICHAR Buffer[1024];
	va_list Args;
	va_start( Args, Fmt );
	vsnprintf( Buffer, sizeof(Buffer), Fmt, Args );
	va_end( Args );
	Add( Buffer );
}

/*-----------------------------------------------------------------------------
	Combiners.
-----------------------------------------------------------------------------*/

// The value a source names, as a vec4 expression; NULL for an unknown one.
static const ANSICHAR* GL4SourceName( DWORD Source, INT Stage, INT NumStages, ANSICHAR* Buffer, INT BufferSize )
{
	if( Source == GL_TEXTURE )
		snprintf( Buffer, BufferSize, "T%i", Stage );
	else if( Source >= GL_TEXTURE0 && Source < GL_TEXTURE0 + (DWORD)NumStages )
		snprintf( Buffer, BufferSize, "T%i", (INT)(Source - GL_TEXTURE0) );
	else switch( Source )
	{
	case GL_CONSTANT:		return "TFactor";
	case GL_PRIMARY_COLOR:	return "Primary";
	case GL_PREVIOUS:		return "Prev";
	case GL_ZERO:			return "vec4(0.0)";
	case GL_ONE:			return "vec4(1.0)";
	default:				return NULL;
	}
	return Buffer;
}

// An argument, a source with its operand, as a vec3 (Color) or float expression.
static UBOOL GL4Argument( FGL4Source& Out, DWORD Source, DWORD Operand, UBOOL Color, INT Stage, INT NumStages )
{
	ANSICHAR Buffer[16];
	const ANSICHAR* S = GL4SourceName( Source, Stage, NumStages, Buffer, sizeof(Buffer) );
	if( !S )
		return 0;
	if( Color )
	{
		switch( Operand )
		{
		case GL_SRC_COLOR:				Out.Addf( "%s.rgb", S );			return 1;
		case GL_ONE_MINUS_SRC_COLOR:	Out.Addf( "(1.0 - %s.rgb)", S );	return 1;
		case GL_SRC_ALPHA:				Out.Addf( "vec3(%s.a)", S );		return 1;
		case GL_ONE_MINUS_SRC_ALPHA:	Out.Addf( "vec3(1.0 - %s.a)", S );	return 1;
		}
	}
	else
	{
		switch( Operand )
		{
		case GL_SRC_ALPHA:				Out.Addf( "%s.a", S );				return 1;
		case GL_ONE_MINUS_SRC_ALPHA:	Out.Addf( "(1.0 - %s.a)", S );		return 1;
		}
	}
	return 0;
}

INT GL4NumArguments( DWORD Op )
{
	switch( Op )
	{
	case GL_REPLACE:					return 1;
	case GL_MODULATE:
	case GL_ADD:
	case GL_ADD_SIGNED:
	case GL_SUBTRACT:
	case GL_DOT3_RGB:
	case GL_DOT3_RGBA:					return 2;
	case GL_INTERPOLATE:
	case GL_MODULATE_ADD_ATI:
	case GL_MODULATE_SIGNED_ADD_ATI:
	case GL_MODULATE_SUBTRACT_ATI:		return 3;
	}
	return 0;
}

// One combiner of a stage: "C0 = clamp(...)" (Color) or "A0 = clamp(...)".
static UBOOL GL4Combiner( FGL4Source& Out, const FGL4StageKey& Key, UBOOL Color, INT Stage, INT NumStages )
{
	DWORD			Op			= Color ? Key.ColorOp : Key.AlphaOp;
	const _WORD*	Sources		= Color ? Key.ColorSource : Key.AlphaSource;
	const _WORD*	Operands	= Color ? Key.ColorOperand : Key.AlphaOperand;
	INT				Scale		= Color ? Key.ColorScale : Key.AlphaScale;
	INT				NumArgs		= GL4NumArguments( Op );

	if( !NumArgs || (!Color && (Op == GL_DOT3_RGB || Op == GL_DOT3_RGBA)) )
		return 0;

	FGL4Source A[3];
	for( INT i=0; i<NumArgs; i++ )
		if( !GL4Argument( A[i], Sources[i], Operands[i], Color, Stage, NumStages ) )
			return 0;

	FGL4Source Expr;
	switch( Op )
	{
	case GL_REPLACE:				Expr.Addf( "%s", A[0].Str() ); break;
	case GL_MODULATE:				Expr.Addf( "%s * %s", A[0].Str(), A[1].Str() ); break;
	case GL_ADD:					Expr.Addf( "%s + %s", A[0].Str(), A[1].Str() ); break;
	case GL_ADD_SIGNED:				Expr.Addf( "%s + %s - 0.5", A[0].Str(), A[1].Str() ); break;
	case GL_SUBTRACT:				Expr.Addf( "%s - %s", A[0].Str(), A[1].Str() ); break;
	case GL_DOT3_RGB:
	case GL_DOT3_RGBA:				Expr.Addf( "vec3(4.0 * dot(%s - 0.5, %s - 0.5))", A[0].Str(), A[1].Str() ); break;
	case GL_INTERPOLATE:			Expr.Addf( "mix(%s, %s, %s)", A[1].Str(), A[0].Str(), A[2].Str() ); break;
	case GL_MODULATE_ADD_ATI:		Expr.Addf( "%s * %s + %s", A[0].Str(), A[2].Str(), A[1].Str() ); break;
	case GL_MODULATE_SIGNED_ADD_ATI:Expr.Addf( "%s * %s + %s - 0.5", A[0].Str(), A[2].Str(), A[1].Str() ); break;
	case GL_MODULATE_SUBTRACT_ATI:	Expr.Addf( "%s * %s - %s", A[0].Str(), A[2].Str(), A[1].Str() ); break;
	}

	Out.Addf( "\t%s %s%i = clamp((%s) * %i.0, 0.0, 1.0);\n", Color ? "vec3" : "float", Color ? "C" : "A", Stage, Expr.Str(), Max(Scale,1) );
	return 1;
}

/*-----------------------------------------------------------------------------
	Shaders.
-----------------------------------------------------------------------------*/

static const ANSICHAR GL4LightingSource[] =
	"vec4 VertexLighting(vec3 Position, vec3 Normal, vec3 Emission, vec4 Diffuse)\n"
	"{\n"
	"	vec3 Sum = AmbientColor.rgb;\n"
	"	for( int i=0; i<NumLights; i++ )\n"
	"	{\n"
	"		vec3 ToLight = LightPosition[i].xyz - Position * LightPosition[i].w;\n"
	"		float Distance = max(length(ToLight), 1.0e-6);\n"
	"		vec3 L = ToLight / Distance;\n"
	"		vec4 K = LightAttenuation[i];\n"
	"		float Scale = max(dot(Normal, L), 0.0);\n"
	"		if( LightPosition[i].w != 0.0 )\n"
	"			Scale /= max(K.x + Distance * (K.y + Distance * K.z), 1.0e-6);\n"
	"		if( LightSpot[i].w > -1.5 )\n"
	"			Scale *= clamp((dot(-L, LightSpot[i].xyz) - LightSpot[i].w) * K.w, 0.0, 1.0);\n"
	"		Sum += Scale * LightDiffuse[i].rgb;\n"
	"	}\n"
	"	return vec4(clamp(Emission + Sum * Diffuse.rgb, 0.0, 1.0), Diffuse.a);\n"
	"}\n";

static const ANSICHAR GL4PointSizeSource[] =
	"	float PointDistance = length(Eye);\n"
	"	gl_PointSize = PointScale.w * inversesqrt(max(PointScale.x + PointDistance * (PointScale.y + PointDistance * PointScale.z), 1.0e-12));\n";

// The lightmap as a cubic B-spline from four bilinear taps of its base level; where it is minified, the plain
// lookup (the taps' wider footprint would reach other lightmaps of the atlas).
static const ANSICHAR GL4BicubicSource[] =
	"vec4 LightmapCubic(sampler2D Map, vec2 UV, float Bias)\n"
	"{\n"
	"	vec4 Linear = texture(Map, UV, Bias);\n"
	"	vec2 Size = vec2(textureSize(Map, 0));\n"
	"	if( max(length(dFdx(UV) * Size), length(dFdy(UV) * Size)) * exp2(Bias) > 1.0 )\n"
	"		return Linear;\n"
	"	vec2 St = UV * Size - 0.5;\n"
	"	vec2 I = floor(St);\n"
	"	vec2 F = St - I;\n"
	"	vec2 F2 = F * F;\n"
	"	vec2 F3 = F2 * F;\n"
	"	vec2 W0 = (1.0 - 3.0 * F + 3.0 * F2 - F3) / 6.0;\n"
	"	vec2 W1 = (4.0 - 6.0 * F2 + 3.0 * F3) / 6.0;\n"
	"	vec2 W3 = F3 / 6.0;\n"
	"	vec2 G0 = W0 + W1;\n"
	"	vec2 G1 = 1.0 - G0;\n"
	"	vec2 P0 = (I - 0.5 + W1 / G0) / Size;\n"
	"	vec2 P1 = (I + 1.5 + W3 / G1) / Size;\n"
	"	return G0.y * (G0.x * textureLod(Map, P0, 0.0) + G1.x * textureLod(Map, vec2(P1.x, P0.y), 0.0))\n"
	"	     + G1.y * (G0.x * textureLod(Map, vec2(P0.x, P1.y), 0.0) + G1.x * textureLod(Map, P1, 0.0));\n"
	"}\n";

// A layer over the layers before it, whose color is premultiplied.
static const ANSICHAR GL4OverSource[] =
	"vec4 Over(vec4 Layer, vec4 Below)\n"
	"{\n"
	"	return vec4(mix(Below.rgb, Layer.rgb, Layer.a), Layer.a + Below.a * (1.0 - Layer.a));\n"
	"}\n";

UBOOL GL4BuildSources( const FGL4ProgramKey& Key, UBOOL IsES, FGL4Source& Vertex, FGL4Source& Fragment )
{
	const INT	NumStages	= Key.NumStages;
	UBOOL		Reflection	= 0,
				NeedNormal	= Key.Lighting,
				Matrices	= 0,
				Bicubic		= 0;
	DWORD		Streams		= 0;

	for( INT s=0; s<NumStages; s++ )
	{
		const FGL4StageKey& Stage = Key.Stages[s];
		Reflection	|= Stage.CoordSource == GL4CS_Reflection;
		NeedNormal	|= Stage.CoordSource == GL4CS_Reflection || Stage.CoordSource == GL4CS_Normal;
		Matrices	|= Stage.HasMatrix;
		Bicubic		|= Stage.Bicubic;
		if( Stage.CoordSource == GL4CS_Stream )
			Streams |= 1 << Stage.CoordStream;
	}
	const UBOOL	NeedEye	= Key.Lighting || Key.Fog || Reflection || (Key.Points & GL4PT_Scaled),
				Sprites	= (Key.Points & GL4PT_Sprites) != 0;

	// Vertex shader.
	Vertex.Add( IsES ? "#version 300 es\nprecision highp float;\n" : "#version 410 core\n" );
	Vertex.Addf( "layout(location = %i) in vec3 InPosition;\n", GL4ATTR_Position );
	Vertex.Addf( "layout(location = %i) in vec4 InColor;\n", GL4ATTR_Color );
	if( NeedNormal )
		Vertex.Addf( "layout(location = %i) in vec3 InNormal;\n", GL4ATTR_Normal );
	for( INT i=0; i<GL4_MAX_TEXCOORDS; i++ )
		if( Streams & (1 << i) )
			Vertex.Addf( "layout(location = %i) in vec4 InTexCoord%i;\n", GL4ATTR_TexCoord0 + i, i );
	Vertex.Add( "uniform mat4 LocalToScreen;\n" );
	if( NeedEye )
		Vertex.Add( "uniform mat4 LocalToCamera;\n" );
	if( NeedNormal )
		Vertex.Add( "uniform mat3 NormalMatrix;\n" );
	if( Matrices )
		Vertex.Addf( "uniform mat4 TexMatrix[%i];\n", NumStages );
	if( Key.Lighting )
	{
		Vertex.Addf( "layout(location = %i) in vec4 InColor2;\n", GL4ATTR_Color2 );
		Vertex.Addf(
			"uniform int NumLights;\n"
			"uniform vec4 AmbientColor;\n"
			"uniform vec4 LightPosition[%i];\n"
			"uniform vec4 LightDiffuse[%i];\n"
			"uniform vec4 LightAttenuation[%i];\n"
			"uniform vec4 LightSpot[%i];\n", GL4_MAX_LIGHTS, GL4_MAX_LIGHTS, GL4_MAX_LIGHTS, GL4_MAX_LIGHTS );
		Vertex.Add( GL4LightingSource );
	}
	Vertex.Add( "invariant gl_Position;\nout vec4 Primary;\n" );
	if( Key.Fog )
		Vertex.Add( "out float FogZ;\n" );
	if( Reflection )
		Vertex.Add( "out vec3 EyePosition;\nout vec3 EyeNormal;\n" );
	for( INT s=0; s<NumStages; s++ )
		if( Key.Stages[s].CoordSource != GL4CS_Reflection )
			Vertex.Addf( "out vec4 Coord%i;\n", s );

	if( Key.Points & GL4PT_Scaled )
		Vertex.Add( "uniform vec4 PointScale;\n" );
	Vertex.Add( "void main()\n{\n\tgl_Position = LocalToScreen * vec4(InPosition, 1.0);\n\tgl_PointSize = 1.0;\n" );
	if( NeedEye )
		Vertex.Add( "\tvec3 Eye = (LocalToCamera * vec4(InPosition, 1.0)).xyz;\n" );
	if( Key.Points & GL4PT_Scaled )
		Vertex.Add( GL4PointSizeSource );
	if( NeedNormal )
		Vertex.Add( "\tvec3 Normal = NormalMatrix * InNormal;\n\tNormal /= max(length(Normal), 1.0e-20);\n" );
	Vertex.Add( Key.Lighting ? "\tPrimary = VertexLighting(Eye, Normal, " GL4_VERTEX_COLOR(InColor) ".rgb, " GL4_VERTEX_COLOR(InColor2) ");\n" : "\tPrimary = " GL4_VERTEX_COLOR(InColor) ";\n" );
	// Signed, so that a polygon clipped at the near plane interpolates it correctly.
	if( Key.Fog )
		Vertex.Add( "\tFogZ = Eye.z;\n" );
	if( Reflection )
		Vertex.Add( "\tEyePosition = Eye;\n\tEyeNormal = Normal;\n" );
	for( INT s=0; s<NumStages; s++ )
	{
		const FGL4StageKey& Stage = Key.Stages[s];
		if( Stage.CoordSource == GL4CS_Reflection )
			continue;
		Vertex.Addf( "\tCoord%i = ", s );
		if( Stage.HasMatrix )
			Vertex.Addf( "TexMatrix[%i] * ", s );
		// Direct3D's rule, which the engine's matrices are made for: a two-component coordinate is (u,v,1,0),
		// so its translation is the matrix's third row.
		if( Stage.CoordSource == GL4CS_Stream && Stage.HasMatrix && Stage.CoordSize <= 2 )
			Vertex.Addf( "vec4(InTexCoord%i.xy, 1.0, 0.0);\n", Stage.CoordStream );
		else if( Stage.CoordSource == GL4CS_Stream )
			Vertex.Addf( "InTexCoord%i;\n", Stage.CoordStream );
		else if( Stage.CoordSource == GL4CS_Position )
			Vertex.Add( "vec4(InPosition, 1.0);\n" );
		else if( Stage.CoordSource == GL4CS_Normal )
			Vertex.Add( "vec4(Normal, 1.0);\n" );
		else
			Vertex.Add( "vec4(0.0, 0.0, 0.0, 1.0);\n" );
	}
	Vertex.Add( "}\n" );

	// Fragment shader.
	Fragment.Add( IsES
		? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision mediump sampler2D;\nprecision mediump samplerCube;\n"
		: "#version 410 core\n" );
	Fragment.Add( "in vec4 Primary;\nlayout(location = 0) out vec4 OutColor;\nuniform vec4 TFactor;\n" );
	if( NumStages )
		Fragment.Addf( "uniform float LodBias[%i];\n", NumStages );
	if( Key.AlphaTest )
		Fragment.Add( "uniform float AlphaRef;\n" );
	if( Key.Fog )
		Fragment.Add( "in float FogZ;\nuniform vec4 FogColor;\nuniform vec4 FogRange;\n" );
	if( Reflection )
	{
		Fragment.Add( "in vec3 EyePosition;\nin vec3 EyeNormal;\n" );
		if( Matrices )
			Fragment.Addf( "uniform mat4 TexMatrix[%i];\n", NumStages );
	}
	for( INT s=0; s<NumStages; s++ )
	{
		Fragment.Addf( "uniform %s%i;\n", Key.Stages[s].Target == GL4T_Cube ? "samplerCube Cube" : "sampler2D Tex", s );
		if( Key.Stages[s].CoordSource != GL4CS_Reflection )
			Fragment.Addf( "in vec4 Coord%i;\n", s );
	}
	if( Bicubic )
		Fragment.Add( GL4BicubicSource );
	if( Key.PixelShader == GL4PS_Layers )
		Fragment.Add( GL4OverSource );

	Fragment.Add( "void main()\n{\n" );
	if( Reflection )
		Fragment.Add( "\tvec3 Reflected = reflect(normalize(EyePosition), normalize(EyeNormal));\n" );
	if( Sprites )
		Fragment.Add( "\tvec4 SpriteCoord = vec4(gl_PointCoord, 0.0, 1.0);\n" );
	// All the texels first: a stage may name another stage's texture.
	for( INT s=0; s<NumStages; s++ )
	{
		const FGL4StageKey& Stage = Key.Stages[s];
		ANSICHAR Coord[16];
		snprintf( Coord, sizeof(Coord), "Coord%i", s );
		if( Sprites )
			snprintf( Coord, sizeof(Coord), "SpriteCoord" );
		else if( Stage.CoordSource == GL4CS_Reflection )
		{
			snprintf( Coord, sizeof(Coord), "R%i", s );
			if( Stage.HasMatrix )
				Fragment.Addf( "\tvec4 R%i = TexMatrix[%i] * vec4(Reflected, 1.0);\n", s, s );
			else
				Fragment.Addf( "\tvec4 R%i = vec4(Reflected, 1.0);\n", s );
		}
		if( Stage.Target == GL4T_Cube )
			Fragment.Addf( "\tvec4 T%i = texture(Cube%i, %s.xyz, LodBias[%i]);\n", s, s, Coord, s );
		else
		{
			const ANSICHAR* Divide = Stage.Projected == 3 ? ".z" : ".w";
			Fragment.Addf( "\tvec4 T%i = %s(Tex%i, %s.xy", s, Stage.Bicubic ? "LightmapCubic" : "texture", s, Coord );
			if( Stage.Projected && !Sprites )
				Fragment.Addf( " / %s%s", Coord, Divide );
			Fragment.Addf( ", LodBias[%i]);\n", s );
		}
	}

	const UBOOL Layers = Key.PixelShader == GL4PS_Layers;
	Fragment.Add( "\tvec4 Prev = Primary;\n" );
	if( Layers )
		Fragment.Add( "\tvec4 Merged = vec4(0.0);\n" );
	if( Key.PixelShader != GL4PS_None && !Layers )
	{
		const INT NumLayers = Key.PixelShader == GL4PS_Terrain4Layer ? 4 : 3;
		if( NumStages < NumLayers + 1 )
			return 0;
		Fragment.Add( "\tPrev = T1 * T0.r + T2 * T0.g + T3 * T0.b" );
		if( NumLayers == 4 )
			Fragment.Add( " + T4 * T0.a" );
		Fragment.Add( ";\n\tPrev = clamp(Prev * Primary * 2.0, 0.0, 1.0);\n" );
	}
	else for( INT s=0; s<NumStages; s++ )
	{
		const FGL4StageKey& Stage = Key.Stages[s];
		if( Layers && Stage.NewLayer && s )
			Fragment.Add( "\tMerged = Over(Prev, Merged);\n\tPrev = Primary;\n" );
		if( !GL4Combiner( Fragment, Stage, 1, s, NumStages ) )
			return 0;
		if( Stage.ColorOp == GL_DOT3_RGBA )
			Fragment.Addf( "\tPrev = vec4(C%i, C%i.r);\n", s, s );
		else
		{
			if( !GL4Combiner( Fragment, Stage, 0, s, NumStages ) )
				return 0;
			Fragment.Addf( "\tPrev = vec4(C%i, A%i);\n", s, s );
		}
	}
	if( Layers )
		Fragment.Add( "\tPrev = Over(Prev, Merged);\n" );
	if( Key.AlphaTest )
		Fragment.Add( "\tif( !(Prev.a > AlphaRef) )\n\t\tdiscard;\n" );
	if( Key.Fog )
		Fragment.Addf( "\tPrev.rgb = mix(FogColor.rgb%s, Prev.rgb, clamp((FogRange.x - abs(FogZ)) * FogRange.y, 0.0, 1.0));\n", Layers ? " * Prev.a" : "" );
	Fragment.Add( "\tOutColor = Prev;\n}\n" );
	return 1;
}

/*-----------------------------------------------------------------------------
	The general program.
-----------------------------------------------------------------------------*/

// How it numbers what a key names.
static INT GL4OpIndex( DWORD Op )
{
	switch( Op )
	{
	case GL_REPLACE:					return 0;
	case GL_MODULATE:					return 1;
	case GL_ADD:						return 2;
	case GL_ADD_SIGNED:					return 3;
	case GL_SUBTRACT:					return 4;
	case GL_DOT3_RGB:					return 5;
	case GL_DOT3_RGBA:					return 6;
	case GL_INTERPOLATE:				return 7;
	case GL_MODULATE_ADD_ATI:			return 8;
	case GL_MODULATE_SIGNED_ADD_ATI:	return 9;
	case GL_MODULATE_SUBTRACT_ATI:		return 10;
	}
	return 0;
}

static INT GL4SourceIndex( DWORD Source, INT Stage )
{
	switch( Source )
	{
	case GL_TEXTURE:		return Stage;
	case GL_CONSTANT:		return 8;
	case GL_PRIMARY_COLOR:	return 9;
	case GL_PREVIOUS:		return 10;
	case GL_ONE:			return 12;
	}
	return Source >= GL_TEXTURE0 && Source < GL_TEXTURE0 + GL4_MAX_STAGES ? (INT)(Source - GL_TEXTURE0) : 11;	// 11: zero
}

static INT GL4OperandIndex( DWORD Operand )
{
	return Operand == GL_SRC_COLOR ? 0 : Operand == GL_ONE_MINUS_SRC_COLOR ? 1 : Operand == GL_SRC_ALPHA ? 2 : 3;
}

void GL4BuildGeneralSources( UBOOL IsES, FGL4Source& Vertex, FGL4Source& Fragment )
{
	// StageOps[2*s]: the color combiner, StageOps[2*s+1]: the alpha one: op, source*4+operand of Arg1, Arg2, Arg0
	// packed in bytes, scale, unused. StageCoords[s]: source + 8*stream, 1: has a matrix | 2: (u,v,1,0),
	// divisor (0, 3, 4), 1: cube | 2: bicubic | 4: a new layer. PassFlags: stages, pixel shader, 1: lit | 2: fog |
	// 4: scaled points | 8: point sprites, alpha test.
	Vertex.Add( IsES ? "#version 300 es\nprecision highp float;\nprecision highp int;\n" : "#version 410 core\n" );
	Vertex.Addf( "layout(location = %i) in vec3 InPosition;\nlayout(location = %i) in vec3 InNormal;\nlayout(location = %i) in vec4 InColor;\n",
		GL4ATTR_Position, GL4ATTR_Normal, GL4ATTR_Color );
	for( INT i=0; i<GL4_MAX_TEXCOORDS; i++ )
		Vertex.Addf( "layout(location = %i) in vec4 InTexCoord%i;\n", GL4ATTR_TexCoord0 + i, i );
	Vertex.Addf( "layout(location = %i) in vec4 InColor2;\n", GL4ATTR_Color2 );
	Vertex.Addf(
		"uniform mat4 LocalToScreen;\nuniform mat4 LocalToCamera;\nuniform mat3 NormalMatrix;\nuniform mat4 TexMatrix[%i];\n"
		"uniform ivec4 StageCoords[%i];\nuniform ivec4 PassFlags;\nuniform vec4 PointScale;\n", GL4_MAX_STAGES, GL4_MAX_STAGES );
	Vertex.Addf(
		"uniform int NumLights;\nuniform vec4 AmbientColor;\nuniform vec4 LightPosition[%i];\nuniform vec4 LightDiffuse[%i];\n"
		"uniform vec4 LightAttenuation[%i];\nuniform vec4 LightSpot[%i];\n", GL4_MAX_LIGHTS, GL4_MAX_LIGHTS, GL4_MAX_LIGHTS, GL4_MAX_LIGHTS );
	Vertex.Add( GL4LightingSource );
	Vertex.Add( "invariant gl_Position;\nout vec4 Primary;\nout float FogZ;\nout vec3 EyePosition;\nout vec3 EyeNormal;\n" );
	for( INT s=0; s<GL4_MAX_STAGES; s++ )
		Vertex.Addf( "out vec4 Coord%i;\n", s );
	Vertex.Add( "void main()\n{\n\tgl_Position = LocalToScreen * vec4(InPosition, 1.0);\n\tgl_PointSize = 1.0;\n"
		"\tvec3 Eye = (LocalToCamera * vec4(InPosition, 1.0)).xyz;\n\tif( (PassFlags.z & 4) != 0 )\n\t{\n" );
	Vertex.Add( GL4PointSizeSource );
	Vertex.Add( "\t}\n"
		"\tvec3 Normal = NormalMatrix * InNormal;\n\tNormal /= max(length(Normal), 1.0e-20);\n"
		"\tif( (PassFlags.z & 1) != 0 )\n\t\tPrimary = VertexLighting(Eye, Normal, " GL4_VERTEX_COLOR(InColor) ".rgb, " GL4_VERTEX_COLOR(InColor2) ");\n\telse\n\t\tPrimary = " GL4_VERTEX_COLOR(InColor) ";\n"
		"\tFogZ = Eye.z;\n\tEyePosition = Eye;\n\tEyeNormal = Normal;\n"
		"\tvec4 Source[12];\n\tSource[8] = vec4(0.0, 0.0, 0.0, 1.0);\n\tSource[9] = vec4(InPosition, 1.0);\n\tSource[10] = vec4(Normal, 1.0);\n\tSource[11] = Source[8];\n" );
	for( INT i=0; i<GL4_MAX_TEXCOORDS; i++ )
		Vertex.Addf( "\tSource[%i] = InTexCoord%i;\n", i, i );
	Vertex.Add( "\tvec4 C;\n" );
	for( INT s=0; s<GL4_MAX_STAGES; s++ )
		Vertex.Addf(
			"\tC = Source[StageCoords[%i].x];\n\tif( (StageCoords[%i].y & 2) != 0 )\n\t\tC = vec4(C.xy, 1.0, 0.0);\n"
			"\tif( (StageCoords[%i].y & 1) != 0 )\n\t\tC = TexMatrix[%i] * C;\n\tCoord%i = C;\n", s, s, s, s, s );
	Vertex.Add( "}\n" );

	Fragment.Add( IsES
		? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision mediump sampler2D;\nprecision mediump samplerCube;\n"
		: "#version 410 core\n" );
	Fragment.Addf(
		"in vec4 Primary;\nin float FogZ;\nin vec3 EyePosition;\nin vec3 EyeNormal;\nlayout(location = 0) out vec4 OutColor;\n"
		"uniform vec4 TFactor;\nuniform float LodBias[%i];\nuniform float AlphaRef;\nuniform vec4 FogColor;\nuniform vec4 FogRange;\n"
		"uniform mat4 TexMatrix[%i];\nuniform ivec4 StageOps[%i];\nuniform ivec4 StageCoords[%i];\nuniform ivec4 PassFlags;\n",
		GL4_MAX_STAGES, GL4_MAX_STAGES, GL4_MAX_STAGES*2, GL4_MAX_STAGES );
	for( INT s=0; s<GL4_MAX_STAGES; s++ )
		Fragment.Addf( "uniform sampler2D Tex%i;\nuniform samplerCube Cube%i;\nin vec4 Coord%i;\n", s, s, s );
	Fragment.Add( GL4BicubicSource );
	Fragment.Add( GL4OverSource );
	Fragment.Add(
		"vec4 V[13];\n"
		"vec4 Fetch(sampler2D Map, samplerCube Cube, vec4 C, ivec4 Coords, mat4 Matrix, vec3 Reflected, float Bias)\n"
		"{\n"
		"	if( (PassFlags.z & 8) != 0 )\n"
		"	{\n"
		"		C = vec4(gl_PointCoord, 0.0, 1.0);\n"
		"		Coords.xz = ivec2(8, 0);\n"
		"	}\n"
		"	if( Coords.x == 11 )\n"
		"		C = (Coords.y & 1) != 0 ? Matrix * vec4(Reflected, 1.0) : vec4(Reflected, 1.0);\n"
		"	if( (Coords.w & 1) != 0 )\n"
		"		return texture(Cube, C.xyz, Bias);\n"
		"	vec2 UV = Coords.z == 3 ? C.xy / C.z : Coords.z == 4 ? C.xy / C.w : C.xy;\n"
		"	if( (Coords.w & 2) != 0 )\n"
		"		return LightmapCubic(Map, UV, Bias);\n"
		"	return texture(Map, UV, Bias);\n"
		"}\n"
		"vec4 Argument(int Packed)\n"
		"{\n"
		"	vec4 S = V[(Packed >> 2) & 15];\n"
		"	int Operand = Packed & 3;\n"
		"	return Operand == 0 ? S : Operand == 1 ? 1.0 - S : Operand == 2 ? S.aaaa : 1.0 - S.aaaa;\n"
		"}\n"
		"vec4 Combine(ivec4 Ops)\n"
		"{\n"
		"	vec4 A = Argument(Ops.y), B = Argument(Ops.y >> 8), C = Argument(Ops.y >> 16), R;\n"
		"	int Op = Ops.x;\n"
		"	if( Op == 0 )       R = A;\n"
		"	else if( Op == 1 )  R = A * B;\n"
		"	else if( Op == 2 )  R = A + B;\n"
		"	else if( Op == 3 )  R = A + B - 0.5;\n"
		"	else if( Op == 4 )  R = A - B;\n"
		"	else if( Op <= 6 )  R = vec4(4.0 * dot(A.rgb - 0.5, B.rgb - 0.5));\n"
		"	else if( Op == 7 )  R = mix(B, A, C);\n"
		"	else if( Op == 8 )  R = A * C + B;\n"
		"	else if( Op == 9 )  R = A * C + B - 0.5;\n"
		"	else                R = A * C - B;\n"
		"	return clamp(R * float(Ops.z), 0.0, 1.0);\n"
		"}\n"
		"void main()\n"
		"{\n"
		"	vec3 Reflected = reflect(normalize(EyePosition), normalize(EyeNormal));\n"
		"	V[8] = TFactor;\n	V[9] = Primary;\n	V[10] = Primary;\n	V[11] = vec4(0.0);\n	V[12] = vec4(1.0);\n" );
	for( INT s=0; s<GL4_MAX_STAGES; s++ )
		Fragment.Addf( "\tV[%i] = vec4(0.0);\n\tif( PassFlags.x > %i )\n\t\tV[%i] = Fetch(Tex%i, Cube%i, Coord%i, StageCoords[%i], TexMatrix[%i], Reflected, LodBias[%i]);\n",
			s, s, s, s, s, s, s, s, s );
	Fragment.Add(
		"	vec4 Merged = vec4(0.0);\n"
		"	if( PassFlags.y == 1 || PassFlags.y == 2 )\n"
		"	{\n"
		"		vec4 Layers = V[1] * V[0].r + V[2] * V[0].g + V[3] * V[0].b;\n"
		"		if( PassFlags.y == 2 )\n"
		"			Layers += V[4] * V[0].a;\n"
		"		V[10] = clamp(Layers * Primary * 2.0, 0.0, 1.0);\n"
		"	}\n"
		"	else for( int s=0; s<PassFlags.x; s++ )\n"
		"	{\n"
		"		if( s > 0 && (StageCoords[s].w & 4) != 0 )\n"
		"		{\n"
		"			Merged = Over(V[10], Merged);\n"
		"			V[10] = Primary;\n"
		"		}\n"
		"		vec4 Color = Combine(StageOps[2*s]);\n"
		"		float Alpha = StageOps[2*s].x == 6 ? Color.r : Combine(StageOps[2*s+1]).a;\n"
		"		V[10] = vec4(Color.rgb, Alpha);\n"
		"	}\n"
		"	vec4 Prev = PassFlags.y == 3 ? Over(V[10], Merged) : V[10];\n"
		"	if( PassFlags.w != 0 && !(Prev.a > AlphaRef) )\n"
		"		discard;\n"
		"	if( (PassFlags.z & 2) != 0 )\n"
		"		Prev.rgb = mix(FogColor.rgb * (PassFlags.y == 3 ? Prev.a : 1.0), Prev.rgb, clamp((FogRange.x - abs(FogZ)) * FogRange.y, 0.0, 1.0));\n"
		"	OutColor = Prev;\n"
		"}\n" );
}

/*-----------------------------------------------------------------------------
	FGL4Program.
-----------------------------------------------------------------------------*/

void FGL4Program::SetTransforms( const FGL4TransformUniforms& Transforms )
{
	if( TransformRevision == Transforms.Revision )
		return;
	TransformRevision = Transforms.Revision;
	GL4.UniformMatrix4fv( LocalToScreenLoc, 1, GL_FALSE, &Transforms.LocalToScreen.M[0][0] );
	if( LocalToCameraLoc >= 0 )
		GL4.UniformMatrix4fv( LocalToCameraLoc, 1, GL_FALSE, &Transforms.LocalToCamera.M[0][0] );
	if( NormalMatrixLoc >= 0 )
		GL4.UniformMatrix3fv( NormalMatrixLoc, 1, GL_FALSE, Transforms.NormalMatrix );
}

void FGL4Program::SetLights( const FGL4LightUniforms& Lights )
{
	if( !Key.Lighting || LightRevision == Lights.Revision )
		return;
	LightRevision = Lights.Revision;
	GL4.Uniform1i( NumLightsLoc, Lights.NumLights );
	GL4.Uniform4fv( AmbientLoc, 1, &Lights.Ambient.X );
	if( Lights.NumLights )
	{
		GL4.Uniform4fv( LightPositionLoc,		Lights.NumLights, &Lights.Position[0].X );
		GL4.Uniform4fv( LightDiffuseLoc,		Lights.NumLights, &Lights.Diffuse[0].X );
		GL4.Uniform4fv( LightAttenuationLoc,	Lights.NumLights, &Lights.Attenuation[0].X );
		GL4.Uniform4fv( LightSpotLoc,			Lights.NumLights, &Lights.Spot[0].X );
	}
}

void FGL4Program::SetKey( const FGL4ProgramKey& NewKey )
{
	if( appMemcmp( &Key, &NewKey, sizeof(Key) ) == 0 )
		return;
	Key			= NewKey;
	PassValid	= 0;

	GLint Ops[GL4_MAX_STAGES*2][4], Coords[GL4_MAX_STAGES][4];
	appMemzero( Ops, sizeof(Ops) );
	appMemzero( Coords, sizeof(Coords) );
	for( INT s=0; s<Key.NumStages; s++ )
	{
		const FGL4StageKey& Stage = Key.Stages[s];
		Ops[s*2+0][0] = GL4OpIndex( Stage.ColorOp );
		Ops[s*2+1][0] = GL4OpIndex( Stage.AlphaOp );
		for( INT i=0; i<3; i++ )
		{
			Ops[s*2+0][1] |= (GL4SourceIndex( Stage.ColorSource[i], s ) * 4 + GL4OperandIndex( Stage.ColorOperand[i] )) << (i*8);
			Ops[s*2+1][1] |= (GL4SourceIndex( Stage.AlphaSource[i], s ) * 4 + GL4OperandIndex( Stage.AlphaOperand[i] )) << (i*8);
		}
		Ops[s*2+0][2] = Max<INT>( Stage.ColorScale, 1 );
		Ops[s*2+1][2] = Max<INT>( Stage.AlphaScale, 1 );
		Coords[s][0] = Stage.CoordSource == GL4CS_Stream ? Stage.CoordStream
					 : Stage.CoordSource == GL4CS_Position ? 9 : Stage.CoordSource == GL4CS_Normal ? 10 : Stage.CoordSource == GL4CS_Reflection ? 11 : 8;
		Coords[s][1] = (Stage.HasMatrix ? 1 : 0) | (Stage.HasMatrix && Stage.CoordSource == GL4CS_Stream && Stage.CoordSize <= 2 ? 2 : 0);
		Coords[s][2] = Stage.Projected;
		Coords[s][3] = (Stage.Target == GL4T_Cube ? 1 : 0) | (Stage.Bicubic ? 2 : 0) | (Stage.NewLayer ? 4 : 0);
	}
	const GLint Flags[4] = { Key.NumStages, Key.PixelShader, (Key.Lighting ? 1 : 0) | (Key.Fog ? 2 : 0) | (Key.Points & GL4PT_Scaled ? 4 : 0) | (Key.Points & GL4PT_Sprites ? 8 : 0), Key.AlphaTest };
	GL4.Uniform4iv( StageOpsLoc, GL4_MAX_STAGES*2, Ops[0] );
	GL4.Uniform4iv( StageCoordsLoc, GL4_MAX_STAGES, Coords[0] );
	GL4.Uniform4iv( PassFlagsLoc, 1, Flags );
}

void FGL4Program::SetPass( const FGL4PassUniforms& Values )
{
	const INT NumStages = Key.NumStages;

	#define GL4_CHANGED(Member,Size) ( !PassValid || appMemcmp( &Pass.Member, &Values.Member, Size ) != 0 )
	if( TexMatrixLoc >= 0 && GL4_CHANGED( TexMatrix, NumStages * sizeof(FMatrix) ) )
		GL4.UniformMatrix4fv( TexMatrixLoc, NumStages, GL_FALSE, &Values.TexMatrix[0].M[0][0] );
	if( LodBiasLoc >= 0 && GL4_CHANGED( LodBias, NumStages * sizeof(FLOAT) ) )
		GL4.Uniform1fv( LodBiasLoc, NumStages, Values.LodBias );
	if( TFactorLoc >= 0 && GL4_CHANGED( TFactor, sizeof(FPlane) ) )
		GL4.Uniform4fv( TFactorLoc, 1, &Values.TFactor.X );
	if( FogColorLoc >= 0 && GL4_CHANGED( FogColor, sizeof(FPlane) ) )
		GL4.Uniform4fv( FogColorLoc, 1, &Values.FogColor.X );
	if( FogRangeLoc >= 0 && GL4_CHANGED( FogRange, sizeof(FPlane) ) )
		GL4.Uniform4fv( FogRangeLoc, 1, &Values.FogRange.X );
	if( AlphaRefLoc >= 0 && GL4_CHANGED( AlphaRef, sizeof(FLOAT) ) )
		GL4.Uniform1f( AlphaRefLoc, Values.AlphaRef );
	if( PointScaleLoc >= 0 && GL4_CHANGED( PointScale, sizeof(FPlane) ) )
		GL4.Uniform4fv( PointScaleLoc, 1, &Values.PointScale.X );
	#undef GL4_CHANGED

	appMemcpy( &Pass, &Values, sizeof(Pass) );
	PassValid = 1;
}

/*-----------------------------------------------------------------------------
	FGL4ProgramCache.
-----------------------------------------------------------------------------*/

FGL4ProgramCache::FGL4ProgramCache()
:	General( NULL )
,	Building( NULL )
,	NumPrograms( 0 )
,	FinishFrame( -1 )
,	NumPending( 0 )
,	FinishTime( 0.0 )
,	LastBuild( 0.0 )
{
	appMemzero( Hash, sizeof(Hash) );
}

FGL4ProgramCache::~FGL4ProgramCache()
{
	Empty( 0 );
}

void FGL4ProgramCache::Empty( UBOOL ContextLives )
{
	for( INT i=-1; i<HASH_SIZE; i++ )
	{
		FGL4Program*& List = i < 0 ? General : Hash[i];
		while( List )
		{
			FGL4Program* P = List;
			List = P->HashNext;
			if( ContextLives )
			{
				if( P->Fence )
					GL4.DeleteSync( P->Fence );
				// A browser reports an error for a program deleted while it builds.
				GLint Status = 0;
				if( P->Program && !P->Ready )
					GL4.GetProgramiv( P->Program, GL_LINK_STATUS, &Status );
				for( INT j=0; j<2; j++ )
					if( P->Shaders[j] )
						GL4.DeleteShader( P->Shaders[j] );
				if( P->Program )
					GL4.DeleteProgram( P->Program );
			}
			delete P;
		}
	}
	NumPrograms = NumPending = 0;
	Building = NULL;
}

// A shader's source, numbered line by line, after its compile error.
static void GL4LogSource( const FGL4Source& Source )
{
	const ANSICHAR* Line = Source.Str();
	for( INT Number=1; *Line; Number++ )
	{
		const ANSICHAR* End = strchr( Line, '\n' );
		INT Length = End ? (INT)(End - Line) : (INT)strlen( Line );
		ANSICHAR Buffer[512];
		snprintf( Buffer, sizeof(Buffer), "%.*s", Min( Length, (INT)sizeof(Buffer) - 1 ), Line );
		debugf( NAME_Warning, TEXT("%3i: %s"), Number, appFromAnsi(Buffer) );
		Line += End ? Length + 1 : Length;
	}
}

//
// FGL4ProgramCache::Start - hands the sources to the driver, which may build them in the background.
//
void FGL4ProgramCache::Start( UOpenGL4RenderDevice* RenDev, FGL4Program* P, const FGL4Source& Vertex, const FGL4Source& Fragment )
{
	guard(FGL4ProgramCache::Start);

	P->StartTime	= appSeconds();
	P->Program		= GL4.CreateProgram();
	for( INT i=0; i<2; i++ )
	{
		const GLchar* Text = i ? Fragment.Str() : Vertex.Str();
		P->Shaders[i] = GL4.CreateShader( i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER );
		GL4.ShaderSource( P->Shaders[i], 1, &Text, NULL );
		GL4.CompileShader( P->Shaders[i] );
		GL4.AttachShader( P->Program, P->Shaders[i] );
	}
	GL4.LinkProgram( P->Program );
	// It signals once the commands ahead of it have run, the link's with them.
	if( !RenDev->SupportsParallelBuilds )
		P->Fence = GL4.FenceSync( GL_SYNC_GPU_COMMANDS_COMPLETE, 0 );
	NumPending++;

	unguard;
}

//
// FGL4ProgramCache::Finish - waits for the build when it is not done, and reads its result.
//
void FGL4ProgramCache::Finish( UOpenGL4RenderDevice* RenDev, FGL4Program* P )
{
	guard(FGL4ProgramCache::Finish);

	const DOUBLE WaitTime = appSeconds();
	GLint Status = 0;
	GL4.GetProgramiv( P->Program, GL_LINK_STATUS, &Status );
	NumPending--;
	P->Ready = 1;
	if( P->Fence )
		GL4.DeleteSync( P->Fence );
	P->Fence = NULL;
	if( !Status )
	{
		ANSICHAR InfoLog[1000] = "";
		for( INT i=0; i<2; i++ )
		{
			GLint Compiled = 0;
			GL4.GetShaderiv( P->Shaders[i], GL_COMPILE_STATUS, &Compiled );
			if( !Compiled )
			{
				GL4.GetShaderInfoLog( P->Shaders[i], sizeof(InfoLog), NULL, InfoLog );
				debugf( NAME_Warning, TEXT("OpenGL4: %s shader does not compile: %s"), i ? TEXT("fragment") : TEXT("vertex"), appFromAnsi(InfoLog) );
				FGL4Source Sources[2];
				if( P == General )
					GL4BuildGeneralSources( RenDev->IsES, Sources[0], Sources[1] );
				else
					GL4BuildSources( P->Key, RenDev->IsES, Sources[0], Sources[1] );
				GL4LogSource( Sources[i] );
			}
		}
		GL4.GetProgramInfoLog( P->Program, sizeof(InfoLog), NULL, InfoLog );
		debugf( NAME_Warning, TEXT("OpenGL4: program does not link: %s"), appFromAnsi(InfoLog) );
		GL4.DeleteProgram( P->Program );
		P->Program = 0;
	}
	for( INT i=0; i<2; i++ )
		GL4.DeleteShader( P->Shaders[i] );
	P->Shaders[0] = P->Shaders[1] = 0;
	if( !P->Program )
		return;

	static const struct { const ANSICHAR* Name; GLint FGL4Program::* Loc; } Uniforms[] =
	{
		{ "LocalToScreen",		&FGL4Program::LocalToScreenLoc },
		{ "LocalToCamera",		&FGL4Program::LocalToCameraLoc },
		{ "NormalMatrix",		&FGL4Program::NormalMatrixLoc },
		{ "TexMatrix",			&FGL4Program::TexMatrixLoc },
		{ "LodBias",			&FGL4Program::LodBiasLoc },
		{ "TFactor",			&FGL4Program::TFactorLoc },
		{ "FogColor",			&FGL4Program::FogColorLoc },
		{ "FogRange",			&FGL4Program::FogRangeLoc },
		{ "AlphaRef",			&FGL4Program::AlphaRefLoc },
		{ "PointScale",			&FGL4Program::PointScaleLoc },
		{ "NumLights",			&FGL4Program::NumLightsLoc },
		{ "AmbientColor",		&FGL4Program::AmbientLoc },
		{ "LightPosition",		&FGL4Program::LightPositionLoc },
		{ "LightDiffuse",		&FGL4Program::LightDiffuseLoc },
		{ "LightAttenuation",	&FGL4Program::LightAttenuationLoc },
		{ "LightSpot",			&FGL4Program::LightSpotLoc },
		{ "StageOps",			&FGL4Program::StageOpsLoc },
		{ "StageCoords",		&FGL4Program::StageCoordsLoc },
		{ "PassFlags",			&FGL4Program::PassFlagsLoc },
	};
	for( INT i=0; i<ARRAY_COUNT(Uniforms); i++ )
		P->*Uniforms[i].Loc = GL4.GetUniformLocation( P->Program, Uniforms[i].Name );

	// A stage's 2D texture is on its own unit, its cube map on the unit after the last stage's.
	RenDev->UseProgram( P->Program );
	for( INT s=0; s<GL4_MAX_STAGES; s++ )
	{
		ANSICHAR Name[16];
		snprintf( Name, sizeof(Name), "Tex%i", s );
		GLint Loc = GL4.GetUniformLocation( P->Program, Name );
		if( Loc >= 0 )
			GL4.Uniform1i( Loc, s );
		snprintf( Name, sizeof(Name), "Cube%i", s );
		Loc = GL4.GetUniformLocation( P->Program, Name );
		if( Loc >= 0 )
			GL4.Uniform1i( Loc, GL4_MAX_STAGES + s );
	}

	if( GUfrontLog )
		debugf( TEXT("OpenGL4: program %i (%08x) %s: ready after %.1f ms, waited %.2f ms: %i stages, lit %i, fog %i, alpha test %i"), NumPrograms, P->Hash,
			P == General ? TEXT("general") : RenDev->LockedViewport && RenDev->LockedViewport->Precaching ? TEXT("at load") : TEXT("in play"),
			(appSeconds() - P->StartTime) * 1000.0, (appSeconds() - WaitTime) * 1000.0, P->Key.NumStages, P->Key.Lighting, P->Key.Fog, P->Key.AlphaTest );

	unguard;
}

static FGL4Program* GL4NewProgram()
{
	FGL4Program* P = new FGL4Program;
	appMemzero( P, sizeof(*P) );
	return P;
}

void FGL4ProgramCache::Init( UOpenGL4RenderDevice* RenDev )
{
	guard(FGL4ProgramCache::Init);

	FGL4Source Vertex, Fragment;
	GL4BuildGeneralSources( RenDev->IsES, Vertex, Fragment );
	General = GL4NewProgram();
	appMemset( &General->Key, 0xff, sizeof(General->Key) );		// no pass yet
	Start( RenDev, General, Vertex, Fragment );
	if( !RenDev->SupportsParallelBuilds || RenDev->UseGeneralShader )
		Finish( RenDev, General );

	unguard;
}

// Takes a program whose background build is done; returns whether it can be used. Asking is a round trip to the
// driver, so a frame in play asks once.
UBOOL FGL4ProgramCache::Poll( UOpenGL4RenderDevice* RenDev, FGL4Program* P, UBOOL Loading )
{
	if( !P->Ready )
	{
		if( !Loading && P->PollFrame == RenDev->FrameCounter )
			return 0;
		P->PollFrame = RenDev->FrameCounter;
		GLint Done = 1;
		if( RenDev->SupportsParallelBuilds )
			GL4.GetProgramiv( P->Program, GL_COMPLETION_STATUS_KHR, &Done );
		else if( P->Fence )
		{
			GL4.GetSynciv( P->Fence, GL_SYNC_STATUS, 1, NULL, &Done );
			Done = Done == GL_SIGNALED;
		}
		if( !Done )
			return 0;
		const DOUBLE Now = appSeconds();
		Finish( RenDev, P );
		FinishTime += appSeconds() - Now;
	}
	return P->Program != 0;
}

FGL4Program* FGL4ProgramCache::Find( UOpenGL4RenderDevice* RenDev, const FGL4ProgramKey& Key )
{
	guard(FGL4ProgramCache::Find);

	// The least time between two builds in play where the driver may make them on the frame's own thread.
	const DOUBLE BuildInterval = 0.1;

	const DWORD		KeyHash	= appMemCrc( &Key, sizeof(Key) );
	const INT		Index	= KeyHash % HASH_SIZE;
	FGL4Program*	P		= Hash[Index];
	while( P && !(P->Hash == KeyHash && appMemcmp( &P->Key, &Key, sizeof(Key) ) == 0) )
		P = P->HashNext;

	if( !P )
	{
		P			= GL4NewProgram();
		P->Key		= Key;
		P->Hash		= KeyHash;
		P->HashNext	= Hash[Index];
		Hash[Index]	= P;
		NumPrograms++;
	}
	if( P->Ready )
		return P->Program ? P : NULL;

	const UBOOL Loading = RenDev->LockedViewport && RenDev->LockedViewport->Precaching;
	if( FinishFrame != RenDev->FrameCounter )
	{
		FinishFrame	= RenDev->FrameCounter;
		FinishTime	= 0.0;
	}
	// Whether the general program can draw the pass meanwhile. While it builds, the pass waits for its own.
	const UBOOL Covered = Poll( RenDev, General, Loading );
	if( !P->Program )
	{
		if( Covered && RenDev->UseGeneralShader )
			return General;
		if( Covered && !GGL4TestWait && !Loading )
		{
			// Without KHR_parallel_shader_compile a new program waits for its turn, unless the level is loading.
			if( !RenDev->SupportsParallelBuilds && appSeconds() - LastBuild < BuildInterval )
				return General;
#ifdef __EMSCRIPTEN__
			// The browser builds programs in the queue that also draws: one at a time keeps it short.
			if( Building && !Building->Ready )
			{
				Poll( RenDev, Building, 0 );
				if( !Building->Ready )
					return General;
			}
			Building = P;
#endif
			LastBuild = appSeconds();
		}
		FGL4Source Vertex, Fragment;
		if( !GL4BuildSources( Key, RenDev->IsES, Vertex, Fragment ) )
		{
			debugf( NAME_Warning, TEXT("OpenGL4: a pass has a texture stage without a GLSL equivalent; it is not drawn") );
			P->Ready = 1;
			return NULL;
		}
		Start( RenDev, P, Vertex, Fragment );
	}
	// Taking a program is a round trip: it is short while the level loads and nothing is drawn.
	if( !Covered || GGL4TestWait || (Loading && !RenDev->SupportsParallelBuilds) )
	{
		Finish( RenDev, P );
		return P->Program ? P : NULL;
	}
	// Taking a finished program costs a few round trips to the driver: a frame in play spends a limited time on it.
	const DOUBLE FinishBudget = 0.001;
	if( !Loading && FinishTime >= FinishBudget )
		return General;
	Poll( RenDev, P, Loading );
	return !P->Ready ? General : P->Program ? P : NULL;

	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
