/*=============================================================================
	GLTest.cpp: draws synthetic scenes through a GL render device's FRenderInterface and writes each as a PPM.

	  gltest old|gl4|es3|gl4general|es3general|es3astc|es3etc2 <output folder>

	Runs in a folder with a Default.ini and a DefUser.ini; no game assets. "old" is OpenGLDrv, the others
	OpenGL4Drv on an OpenGL 4.1 core or an OpenGL ES 3.0 context, with every pass's own program or with the
	general one only; es3astc and es3etc2 transcode the DXT textures.
=============================================================================*/

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5_webgl.h>
#include <unistd.h>
#endif
#include "SDL.h"
#include "Engine.h"
#undef clock
#include "UnRender.h"
#include "UnNullRenderDevice.h"
#include "UnNet.h"
#include "UnFractal.h"
#include "UnIpDrv.h"
#include "UnTcpNetDriver.h"
#ifndef __EMSCRIPTEN__
#include "OpenGLDrv.h"
#endif
#include "OpenGL4DrvRegister.h"

INT GFilesOpen, GFilesOpened;
extern "C" {TCHAR GPackage[64]=TEXT("GLTest");}
#include "FOutputDeviceFile.h"
FOutputDeviceFile Log;
#include "FOutputDeviceAnsiError.h"
FOutputDeviceAnsiError Error;
#include "FFeedbackContextAnsi.h"
FFeedbackContextAnsi Warn;
#include "FFileManagerUnix.h"
FFileManagerUnix FileManager;
#include "FMallocAnsi.h"
FMallocAnsi Malloc;
#include "FConfigCacheIni.h"

enum { SIZE_X = 320, SIZE_Y = 240 };

/*-----------------------------------------------------------------------------
	The viewport: only the fields a render device reads. Its constructor would load script packages.
-----------------------------------------------------------------------------*/

static SDL_Window* GWindow = NULL;

// Every virtual function of the stand-in: GetWindow's result, and true for ResizeViewport. WebAssembly calls check
// the signature; there the device calls ResizeViewport only.
#ifdef __EMSCRIPTEN__
static UBOOL StandInVirtual( UViewport*, DWORD, INT, INT, UBOOL ) { return 1; }
#else
static void* StandInVirtual() { return GWindow; }
#endif

static UViewport* MakeViewport()
{
	static void* VTable[1024];
	for( INT i=0; i<ARRAY_COUNT(VTable); i++ )
		VTable[i] = (void*)&StandInVirtual;
	UViewport*			Viewport	= (UViewport*)calloc( 1, sizeof(UViewport) );
	APlayerController*	Actor		= (APlayerController*)calloc( 1, sizeof(APlayerController) );
	ALevelInfo*			Level		= (ALevelInfo*)calloc( 1, sizeof(ALevelInfo) );
	*(void***)Viewport	= VTable;
	Viewport->SizeX		= SIZE_X;
	Viewport->SizeY		= SIZE_Y;
	Viewport->Actor		= Actor;
	Actor->Level		= Level;
	return Viewport;
}

/*-----------------------------------------------------------------------------
	Resources.
-----------------------------------------------------------------------------*/

struct FTestVertex
{
	FVector	Position, Normal;
	FColor	Color;
	FLOAT	U, V, U2, V2;
};

struct FTestVertices : public FVertexStream
{
	QWORD CacheId;
	TArray<FTestVertex> V;
	UBOOL ThreeCoords;		// U2 is the first coordinates' third, as a static projector's vertices have it
	FTestVertices() : ThreeCoords(0) { CacheId = MakeCacheID(CID_RenderVertices); }
	virtual QWORD GetCacheId() { return CacheId; }
	virtual INT GetRevision() { return 1; }
	virtual INT GetStride() { return sizeof(FTestVertex); }
	virtual INT GetSize() { return V.Num() * sizeof(FTestVertex); }
	virtual INT GetComponents( FVertexComponent* C )
	{
		C[0] = FVertexComponent( CT_Float3, FVF_Position );
		C[1] = FVertexComponent( CT_Float3, FVF_Normal );
		C[2] = FVertexComponent( CT_Color, FVF_Diffuse );
		C[3] = FVertexComponent( ThreeCoords ? CT_Float3 : CT_Float2, FVF_TexCoord0 );
		C[4] = FVertexComponent( CT_Float2, FVF_TexCoord1 );
		return ThreeCoords ? 4 : 5;
	}
	virtual void GetStreamData( void* Dest ) { appMemcpy( Dest, &V(0), GetSize() ); }
	virtual void GetRawStreamData( void** Dest, INT ) { *Dest = NULL; }
};

// A static mesh's color stream: the second vertex color.
struct FTestColors : public FVertexStream
{
	QWORD CacheId;
	TArray<FColor> V;
	FTestColors() { CacheId = MakeCacheID(CID_RenderVertices); }
	virtual QWORD GetCacheId() { return CacheId; }
	virtual INT GetRevision() { return 1; }
	virtual INT GetStride() { return sizeof(FColor); }
	virtual INT GetSize() { return V.Num() * sizeof(FColor); }
	virtual INT GetComponents( FVertexComponent* C ) { C[0] = FVertexComponent( CT_Color, FVF_Specular ); return 1; }
	virtual void GetStreamData( void* Dest ) { appMemcpy( Dest, &V(0), GetSize() ); }
	virtual void GetRawStreamData( void** Dest, INT ) { *Dest = NULL; }
};

struct FTestIndices : public FIndexBuffer
{
	QWORD CacheId;
	TArray<_WORD> I;
	FTestIndices() { CacheId = MakeCacheID(CID_RenderIndices); }
	virtual QWORD GetCacheId() { return CacheId; }
	virtual INT GetRevision() { return 1; }
	virtual INT GetSize() { return I.Num() * sizeof(_WORD); }
	virtual INT GetIndexSize() { return sizeof(_WORD); }
	virtual void GetContents( void* Dest ) { appMemcpy( Dest, &I(0), GetSize() ); }
};

// A checker of two colors with an alpha gradient, in BGRA8 with mipmaps, or in DXT1 or DXT5. DXT1 with A below B has transparent texels for A.
struct FTestTexture : public FTexture
{
	QWORD			CacheId;
	INT				Size, NumMips;
	ETextureFormat	Format;
	TArray<BYTE>	Mips[12];

	FTestTexture( INT InSize, FColor A, FColor B, UBOOL HasMips=1, INT DXT=0 )
	:	Size( InSize ), NumMips( HasMips ? appCeilLogTwo(InSize)+1 : 1 ), Format( DXT == 5 ? TEXF_DXT5 : DXT ? TEXF_DXT1 : TEXF_RGBA8 )
	{
		CacheId = MakeCacheID(CID_RenderTexture);
		for( INT m=0; m<NumMips; m++ )
		{
			const INT S = Size >> m;
			if( DXT )
			{
				const INT Blocks = Max(1,S/4), BlockSize = DXT == 5 ? 16 : 8;
				Mips[m].Add( Blocks*Blocks*BlockSize );
				for( INT b=0; b<Blocks*Blocks; b++ )
				{
					BYTE* P = &Mips[m](b*BlockSize);
					if( DXT == 5 )
					{
						// Each of the eight alphas between the two in turn.
						QWORD Alphas = 0;
						for( INT i=0; i<16; i++ )
							Alphas |= (QWORD)((i/4 + b) & 7) << (3*i);
						P[0] = 250;
						P[1] = 20;
						for( INT i=0; i<6; i++ )
							P[2+i] = (BYTE)(Alphas >> (8*i));
						P += 8;
					}
					*(_WORD*)(P+0) = A.HiColor565();
					*(_WORD*)(P+2) = B.HiColor565();
					*(DWORD*)(P+4) = ((b ^ (b/Blocks)) & 1) ? 0x55555555 : Format == TEXF_DXT1 && A.HiColor565() < B.HiColor565() ? 0xffffffff : 0x00000000;
				}
				continue;
			}
			Mips[m].Add( S*S*4 );
			for( INT y=0; y<S; y++ )
				for( INT x=0; x<S; x++ )
				{
					FColor C = (((x*8/S) ^ (y*8/S)) & 1) ? A : B;
					C.A = (BYTE)(255*x/Max(1,S-1));
					((FColor*)&Mips[m](0))[y*S+x] = C;
				}
		}
	}
	virtual QWORD GetCacheId() { return CacheId; }
	virtual INT GetRevision() { return 1; }
	virtual INT GetWidth() { return Size; }
	virtual INT GetHeight() { return Size; }
	virtual INT GetFirstMip() { return 0; }
	virtual INT GetNumMips() { return NumMips; }
	virtual ETextureFormat GetFormat() { return Format; }
	virtual ETexClampMode GetUClamp() { return TC_Wrap; }
	virtual ETexClampMode GetVClamp() { return TC_Wrap; }
	virtual void* GetRawTextureData( INT m ) { return &Mips[m](0); }
	virtual void GetTextureData( INT m, void* Dest, INT DestStride, ETextureFormat, UBOOL )
	{
		const INT S = Size >> m;
		for( INT y=0; y<S; y++ )
			appMemcpy( (BYTE*)Dest + y*DestStride, &Mips[m](y*S*4), S*4 );
	}
	virtual void UnloadRawTextureData( INT ) {}
	virtual UTexture* GetUTexture() { return NULL; }
};

struct FTestCubemap : public FCubemap
{
	QWORD CacheId;
	FTestTexture* Faces[6];
	FTestCubemap( INT DXT=0 )
	{
		CacheId = MakeCacheID(CID_RenderTexture);
		static const FColor Colors[6] = { FColor(255,0,0), FColor(0,255,0), FColor(0,0,255), FColor(255,255,0), FColor(0,255,255), FColor(255,0,255) };
		for( INT i=0; i<6; i++ )
			Faces[i] = new FTestTexture( 32, Colors[i], FColor(255,255,255), 1, DXT );
	}
	virtual QWORD GetCacheId() { return CacheId; }
	virtual INT GetRevision() { return 1; }
	virtual INT GetWidth() { return 32; }
	virtual INT GetHeight() { return 32; }
	virtual INT GetFirstMip() { return 0; }
	virtual INT GetNumMips() { return 6; }
	virtual ETextureFormat GetFormat() { return Faces[0]->Format; }
	virtual ETexClampMode GetUClamp() { return TC_Clamp; }
	virtual ETexClampMode GetVClamp() { return TC_Clamp; }
	virtual FTexture* GetFace( INT Face ) { return Faces[Face]; }
};

struct FTestLightmap : public FCompositeTexture
{
	QWORD CacheId;
	FTestTexture Child;
	FTestLightmap() : Child( 16, FColor(240,200,120), FColor(40,60,110), 0 ) { CacheId = MakeCacheID(CID_RenderTexture); }
	virtual QWORD GetCacheId() { return CacheId; }
	virtual INT GetRevision() { return 1; }
	virtual INT GetWidth() { return 32; }
	virtual INT GetHeight() { return 32; }
	virtual INT GetFirstMip() { return 0; }
	virtual INT GetNumMips() { return 1; }
	virtual ETextureFormat GetFormat() { return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp() { return TC_Clamp; }
	virtual ETexClampMode GetVClamp() { return TC_Clamp; }
	virtual INT GetNumChildren() { return 4; }
	virtual FTexture* GetChild( INT i, INT* X, INT* Y ) { *X = (i&1)*16; *Y = (i>>1)*16; return &Child; }
};

/*-----------------------------------------------------------------------------
	Scenes.
-----------------------------------------------------------------------------*/

template<class T> static T* Make() { return ConstructObject<T>( T::StaticClass() ); }

static UProxyBitmapMaterial* Bitmap( FBaseTexture* Texture )
{
	UProxyBitmapMaterial* M = Make<UProxyBitmapMaterial>();
	M->SetTextureInterface( Texture );
	return M;
}

static UTexMatrix* TexMatrix( UMaterial* Material, INT Source, INT Count, const FMatrix& Matrix )
{
	UTexMatrix* M = Make<UTexMatrix>();
	M->Material			= Material;
	M->TexCoordSource	= Source;
	M->TexCoordCount	= Count;
	M->Matrix			= Matrix;
	return M;
}

static FTestVertices*	GVertices;
static FTestVertices*	GProjectorVertices;
static FTestIndices*	GIndices;
static FTestColors*		GColors;

static void MakeSphere()
{
	GVertices	= new FTestVertices;
	GIndices	= new FTestIndices;
	GColors		= new FTestColors;
	enum { N = 96 };
	for( INT y=0; y<=N; y++ )
		for( INT x=0; x<=N; x++ )
		{
			const FLOAT A = 2.f*PI*x/N, B = PI*y/N;
			FTestVertex V;
			V.Normal	= FVector( appSin(B)*appCos(A), appSin(B)*appSin(A), appCos(B) );
			V.Position	= V.Normal * 100.f;
			V.Color		= FColor( 128+127*x/N, 255-127*y/N, 200, 255*y/N );
			V.U = 4.f*x/N;	V.V = 2.f*y/N;
			V.U2 = (FLOAT)x/N;	V.V2 = (FLOAT)y/N;
			GVertices->V.AddItem( V );
			GColors->V.AddItem( FColor( 255*y/N, 80, 255-255*y/N, 255*x/N ) );
		}
	for( INT y=0; y<N; y++ )
		for( INT x=0; x<N; x++ )
		{
			const INT i = y*(N+1)+x;
			const _WORD Quad[6] = { (_WORD)i, (_WORD)(i+N+1), (_WORD)(i+1), (_WORD)(i+1), (_WORD)(i+N+1), (_WORD)(i+N+2) };
			for( INT k=0; k<6; k++ )
				GIndices->I.AddItem( Quad[k] );
		}

	GProjectorVertices				= new FTestVertices;
	GProjectorVertices->V			= GVertices->V;
	GProjectorVertices->ThreeCoords	= 1;
	for( INT i=0; i<GProjectorVertices->V.Num(); i++ )
		GProjectorVertices->V(i).U2 = 1.f;
}

struct FSceneOptions
{
	UBOOL		Dynamic, Static, Modulate2X, Fog, Spot, LightingOnly, Color2, StaticProjector;
	FBaseTexture* Lightmap;
	FMatrix		LocalToWorld;
	ECullMode	Cull;
	FSceneOptions() : Dynamic(0), Static(1), Modulate2X(0), Fog(0), Spot(0), LightingOnly(0), Color2(0), StaticProjector(0), Lightmap(NULL), LocalToWorld(FMatrix::Identity), Cull(CM_None) {}
};

static FMatrix Translate( FLOAT X, FLOAT Y, FLOAT Z ) { return FTranslationMatrix( FVector(X,Y,Z) ); }
static FMatrix Scale( FLOAT S ) { return FScaleMatrix( FVector(S,S,S) ); }

static void DrawSphere( FRenderInterface* RI, UMaterial* Material, const FSceneOptions& O )
{
	RI->PushState();
	RI->SetTransform( TT_LocalToWorld, O.LocalToWorld );
	RI->SetCullMode( O.Cull );
	RI->EnableLighting( O.Dynamic, O.Static, O.Modulate2X, O.Lightmap, O.LightingOnly, FSphere(FVector(0,0,0),100.f) );
	RI->SetAmbientLight( FColor(30,20,40) );
	for( INT i=0; i<8; i++ )
		RI->SetLight( i, NULL );
	FDynamicLight Light( NULL );
	Light.Actor		= NULL;
	Light.Alpha		= 1.f;
	Light.Color		= FPlane( 0.9f, 0.7f, 0.5f, 1.f );
	Light.Position	= FVector( 150.f, 120.f, -160.f );
	Light.Direction	= -Light.Position.SafeNormal();
	Light.Radius	= 600.f;
	AActor* SpotActor = NULL;
	if( O.Spot )
	{
		SpotActor = (AActor*)calloc( 1, sizeof(AActor) );
		SpotActor->LightEffect	= LE_Spotlight;
		SpotActor->LightCone	= 60;
		Light.Actor				= SpotActor;
	}
	RI->SetLight( 2, &Light );
	Light.Actor		= NULL;
	Light.Position	= FVector( -200.f, -50.f, -100.f );
	Light.Color		= FPlane( 0.1f, 0.3f, 0.8f, 1.f );
	RI->SetLight( 5, O.Spot ? NULL : &Light );
	RI->SetDistanceFog( O.Fog, 200.f, 340.f, FColor(180,90,40) );
	RI->SetMaterial( Material );
	FVertexStream* Streams[2] = { O.StaticProjector ? GProjectorVertices : GVertices, GColors };
	RI->SetVertexStreams( VS_FixedFunction, Streams, O.Color2 ? 2 : 1 );
	RI->SetIndexBuffer( GIndices, 0 );
	RI->DrawPrimitive( PT_TriangleList, 0, GIndices->I.Num()/3, 0, GVertices->V.Num()-1 );
	RI->PopState();
	if( SpotActor )
		free( SpotActor );
}

static URenderDevice*	GDevice;
static UViewport*		GViewport;
static FString			GOutput;

static void Camera( FRenderInterface* RI )
{
	// Looks along +Z from Z = -280, turned a little so that no axis is special; Direct3D's 0..1 depth.
	const FLOAT N = 4.f, F = 1000.f;
	RI->SetTransform( TT_WorldToCamera, FRotationMatrix( FRotator(2500,3500,5000) ) * Translate(0,0,280) );
	RI->SetTransform( TT_CameraToScreen, FMatrix( FPlane(1.5f,0,0,0), FPlane(0,2.f,0,0), FPlane(0,0,F/(F-N),1), FPlane(0,0,-F*N/(F-N),0) ) );
}

static FRenderInterface* Begin()
{
	FRenderInterface* RI = GDevice->Lock( GViewport, NULL, NULL );
	RI->Clear( 1, FColor(20,30,60), 1, 1.f, 0, 0 );
	Camera( RI );
	RI->SetZBias( 0 );
	return RI;
}

static void Write( const TArray<FColor>& Pixels, const TCHAR* Name )
{
	FILE* File = fopen( appToAnsi( *FString::Printf( TEXT("%s/%s.ppm"), *GOutput, Name ) ), "wb" );
	if( !File )
		appErrorf( TEXT("cannot write %s"), Name );
	fprintf( File, "P6\n%i %i\n255\n", SIZE_X, SIZE_Y );
	for( INT i=0; i<Pixels.Num(); i++ )
	{
		const BYTE RGB[3] = { Pixels(i).R, Pixels(i).G, Pixels(i).B };
		fwrite( RGB, 1, 3, File );
	}
	fclose( File );
	printf( "%s\n", appToAnsi(Name) );
}

static void End( FRenderInterface* RI, const TCHAR* Name )
{
	TArray<FColor> Pixels;
	Pixels.Add( SIZE_X*SIZE_Y );
	GDevice->ReadPixels( GViewport, &Pixels(0) );
	GDevice->Unlock( RI );
	GDevice->Present( GViewport );
	Write( Pixels, Name );
}

static void Scene( const TCHAR* Name, UMaterial* Material, const FSceneOptions& O=FSceneOptions() )
{
	FRenderInterface* RI = Begin();
	DrawSphere( RI, Material, O );
	End( RI, Name );
}

// The layers of a terrain sector: OpenGL4Drv blends them in one pass, and that has to give what a pass for each gives,
// which is what OpenGLDrv draws. Over: they go over a sphere that is there, as the layers after a shader's do.
static void TerrainScene( const TCHAR* Name, UBitmapMaterial** Layers, UBitmapMaterial** Alphas, INT NumLayers, UMaterial* Over, const FSceneOptions& O )
{
	const UBOOL CanMerge = GDevice->GetRenderCaps()->MaxMergedTerrainLayers >= NumLayers;
	TArray<FColor> Pixels[2];
	for( INT Merge=0; Merge<=(CanMerge ? 1 : 0); Merge++ )
	{
		FRenderInterface* RI = Begin();
		if( Over )
			DrawSphere( RI, Over, O );
		const INT Count = Merge ? NumLayers : 1;
		for( INT First=0; First<NumLayers; First+=Count )
		{
			UTerrainMaterial* Material = Make<UTerrainMaterial>();
			Material->RenderMethod	= RM_AlphaMap;
			Material->FirstPass		= !Over && First == 0;
			Material->Layers.AddZeroed( Count );
			for( INT i=0; i<Count; i++ )
			{
				Material->Layers(i).Texture			= Layers[First+i];
				Material->Layers(i).AlphaWeight		= Alphas[First+i];
				Material->Layers(i).TextureMatrix	= Scale( 0.01f + 0.004f*(First+i) ) * Translate( 0.1f*(First+i), 0.3f, 0.f );
			}
			DrawSphere( RI, Material, O );
		}
		Pixels[Merge].Add( SIZE_X*SIZE_Y );
		GDevice->ReadPixels( GViewport, &Pixels[Merge](0) );
		GDevice->Unlock( RI );
		GDevice->Present( GViewport );
	}
	if( CanMerge )
	{
		INT Worst = 0;
		for( INT i=0; i<SIZE_X*SIZE_Y; i++ )
			for( INT c=0; c<3; c++ )
				Worst = Max( Worst, Abs( ((BYTE*)&Pixels[0](i))[c] - ((BYTE*)&Pixels[1](i))[c] ) );
		printf( "%s: one pass is %i levels from a pass for each layer\n", appToAnsi(Name), Worst );
		// Each of the separate passes rounds to a byte.
		if( Worst > NumLayers )
			appErrorf( TEXT("%s: one pass is %i levels off"), Name, Worst );
	}
	Write( Pixels[CanMerge ? 1 : 0], Name );
}

// A texture whose alpha counts, as a fence's.
static UTexture* AlphaTexture()
{
	UTexture* Texture = Make<UTexture>();
	Texture->Format			= TEXF_RGBA8;
	Texture->Init( 64, 64 );
	Texture->bAlphaTexture	= 1;
	for( INT i=0; i<64*64; i++ )
		((FColor*)&Texture->Mips(0).DataArray(0))[i] = FColor( 40, 220, 120, ((i ^ (i/64)) & 16) ? 255 : 60 );
	return Texture;
}

static void TerrainScenes( UBitmapMaterial* A, UBitmapMaterial* B, const FSceneOptions& Plain )
{
	UBitmapMaterial*	Red		= Bitmap( new FTestTexture( 64, FColor(200,60,40), FColor(120,30,20) ) );
	UBitmapMaterial*	Alpha1	= Bitmap( new FTestTexture( 32, FColor(255,255,255), FColor(0,0,0) ) );
	UBitmapMaterial*	Alpha2	= Bitmap( new FTestTexture( 16, FColor(90,90,90), FColor(10,10,10) ) );
	UBitmapMaterial*	Layers[4] = { A, B, Red, A };
	UBitmapMaterial*	Alphas[4] = { Alpha1, Alpha1, Alpha2, Alpha1 };
	FSceneOptions O = Plain;
	TerrainScene( TEXT("terrain_2"), Layers, Alphas, 2, NULL, O );
	TerrainScene( TEXT("terrain_4"), Layers, Alphas, 4, NULL, O );
	TerrainScene( TEXT("terrain_4_over"), Layers, Alphas, 4, Red, O );
	O.Fog = 1;
	TerrainScene( TEXT("terrain_3_fog"), Layers, Alphas, 3, NULL, O );
	TerrainScene( TEXT("terrain_3_over_fog"), Layers, Alphas, 3, Red, O );
	O.Dynamic = 1;
	TerrainScene( TEXT("terrain_4_lit_fog"), Layers, Alphas, 4, NULL, O );
	O = Plain; O.Static = 0;
	TerrainScene( TEXT("terrain_3_unlit"), Layers, Alphas, 3, NULL, O );
	Layers[1] = AlphaTexture();
	TerrainScene( TEXT("terrain_3_alpha_texture"), Layers, Alphas, 3, NULL, Plain );
	TerrainScene( TEXT("terrain_4_over_alpha_texture"), Layers, Alphas, 4, Red, Plain );
}

struct FQuadVertex { FVector P; FColor C; FLOAT U, V; };

// Quads across the viewport, as particles and the canvas draw them.
static void DrawQuads( FRenderInterface* RI, INT Count, BYTE Blue )
{
	FQuadVertex* V;
	RI->LockDynBuffer( (BYTE**)&V, Count*4, sizeof(FQuadVertex), VF_Position|VF_Diffuse|VF_Tex1 );
	for( INT i=0; i<Count*4; i++ )
	{
		const FLOAT X = ((i&3)==1 || (i&3)==2) ? 1.f : 0.f, Y = (i&3) >= 2 ? 1.f : 0.f;
		V[i].P = FVector( -0.9f + (i/4) * 2.f/Count + X*1.6f/Count, -0.8f + Y*1.6f, 0.5f );
		V[i].C = FColor( 255, 128*(i/4&1), Blue, 255 ).RenderColor();
		V[i].U = X; V[i].V = Y;
	}
	RI->DrawDynQuads( Count );
}

static void ScreenSpace( FRenderInterface* RI )
{
	RI->SetTransform( TT_LocalToWorld, FMatrix::Identity );
	RI->SetTransform( TT_WorldToCamera, FMatrix::Identity );
	RI->SetTransform( TT_CameraToScreen, FMatrix::Identity );
	RI->EnableLighting( 0, 1 );
}

// A texture that draws itself while a material is set, as scripted textures and shadows do.
static FRenderInterface*	GNestedRI		= NULL;
static UMaterial*			GNestedMaterial	= NULL;
static FAuxRenderTarget*	GNestedTarget	= NULL;
struct FNestedTexture : public FTestTexture
{
	FNestedTexture() : FTestTexture( 64, FColor(230,120,40), FColor(60,140,220) ) {}
	virtual INT GetRevision()
	{
		if( FRenderInterface* RI = GNestedRI )
		{
			GNestedRI = NULL;
			RI->PushState();
			RI->SetRenderTarget( GNestedTarget );
			ScreenSpace( RI );
			RI->SetMaterial( GNestedMaterial );
			DrawQuads( RI, 1, 0 );
			RI->PopState();
		}
		return 1;
	}
};

static void DrawScenes()
{
	MakeSphere();
	UMaterial* Checker	= Bitmap( new FTestTexture( 64, FColor(230,120,40), FColor(60,140,220) ) );
	UMaterial* Checker2	= Bitmap( new FTestTexture( 64, FColor(200,220,60), FColor(90,30,130) ) );
	UMaterial* Dxt		= Bitmap( new FTestTexture( 64, FColor(230,20,40), FColor(10,140,20), 1, 1 ) );
	UMaterial* Cube		= Bitmap( new FTestCubemap );
	FTestLightmap Lightmap;

	FSceneOptions Plain, O;
	Scene( TEXT("texture"), Checker );
	Scene( TEXT("dxt1"), Dxt );
	{
		UFinalBlend* Blend = Make<UFinalBlend>();
		Blend->Material				= Bitmap( new FTestTexture( 64, FColor(10,140,20), FColor(230,20,40), 1, 1 ) );
		Blend->FrameBufferBlending	= FB_AlphaBlend;
		Scene( TEXT("dxt1_alpha"), Blend );
		Blend = Make<UFinalBlend>();
		Blend->Material				= Bitmap( new FTestTexture( 64, FColor(230,20,40), FColor(10,140,20), 1, 5 ) );
		Blend->FrameBufferBlending	= FB_AlphaBlend;
		Scene( TEXT("dxt5_alpha"), Blend );
	}
	O = Plain; O.Static = 0;
	Scene( TEXT("no_static_light"), Checker, O );
	O = Plain; O.Cull = CM_CW;
	Scene( TEXT("cull_cw"), Checker, O );
	O.Cull = CM_CCW;
	Scene( TEXT("cull_ccw"), Checker, O );
	O = Plain; O.Fog = 1;
	Scene( TEXT("fog"), Checker, O );
	O = Plain; O.Dynamic = 1; O.Cull = CM_CW;
	Scene( TEXT("lit"), Checker, O );
	O.Static = 0; O.Modulate2X = 1; O.Fog = 1;
	Scene( TEXT("lit_2x_fog"), Checker, O );
	O.LocalToWorld = FScaleMatrix( FVector(0.6f,1.3f,0.9f) ) * FRotationMatrix( FRotator(4000,9000,2000) ) * Translate(20,-10,15);
	Scene( TEXT("lit_scaled"), Checker, O );
	{
		O = Plain; O.Dynamic = 1; O.Cull = CM_CW; O.Color2 = 1;
		Scene( TEXT("diff_lit_color2"), Checker, O );
		UShader* Shader = Make<UShader>();
		Shader->Diffuse	= Checker;
		Shader->Opacity	= Make<UVertexColor>();
		Scene( TEXT("diff_lit_color2_alpha"), Shader, O );
	}
	O = Plain; O.Dynamic = 1; O.LightingOnly = 1; O.Cull = CM_CW;
	Scene( TEXT("lighting_only"), Checker, O );
	O = Plain; O.Dynamic = 1; O.Static = 0; O.Spot = 1; O.Cull = CM_CW;
	Scene( TEXT("diff_spot"), Checker, O );
	O = Plain; O.Lightmap = &Lightmap; O.Modulate2X = 1;
	Scene( TEXT("lightmap"), Checker, O );
	O.Fog = 1;
	Scene( TEXT("lightmap_fog"), Checker, O );

	for( INT i=FB_Overwrite; i<=FB_Invisible; i++ )
	{
		UFinalBlend* Blend = Make<UFinalBlend>();
		Blend->Material				= Checker;
		Blend->FrameBufferBlending	= i;
		Blend->ZTest = Blend->ZWrite = 1;
		O = Plain; O.Fog = i & 1; O.Cull = CM_CW;
		Scene( *FString::Printf( TEXT("blend_%i"), i ), Blend, O );
	}
	{
		UFinalBlend* Blend = Make<UFinalBlend>();
		Blend->Material		= Checker;
		Blend->ZTest		= Blend->ZWrite = Blend->AlphaTest = Blend->TwoSided = 1;
		Blend->AlphaRef		= 127;
		O = Plain; O.Cull = CM_CW;
		Scene( TEXT("alphatest"), Blend, O );
	}
	{
		UColorModifier* Color = Make<UColorModifier>();
		Color->Material		= Checker;
		Color->Color		= FColor( 255, 120, 60, 160 );
		Color->AlphaBlend	= 1;
		Scene( TEXT("color_modifier"), Color );
	}
	for( INT i=0; i<CO_MAX; i++ )
		for( INT a=0; a<AO_MAX; a++ )
		{
			UCombiner* Combiner = Make<UCombiner>();
			Combiner->CombineOperation	= i;
			Combiner->AlphaOperation	= a;
			Combiner->Material1			= Checker;
			Combiner->Material2			= Checker2;
			Combiner->Mask				= Checker;
			Combiner->Modulate2X		= i == CO_Multiply;
			UFinalBlend* Blend = Make<UFinalBlend>();
			Blend->Material				= Combiner;
			Blend->FrameBufferBlending	= FB_AlphaBlend;
			Blend->ZTest				= 1;
			Scene( *FString::Printf( TEXT("combiner_%i_%i"), i, a ), Blend );
		}

	// Coordinates.
	const FMatrix Pan = FMatrix( FPlane(2,0,0,0), FPlane(0,1.5f,0,0), FPlane(0.3f,0.2f,1,0), FPlane(0,0,0,1) );
	Scene( TEXT("texmatrix"), TexMatrix( Checker, TCS_Stream0, TCN_2DCoords, Pan ) );
	Scene( TEXT("stream1"), TexMatrix( Checker, TCS_Stream1, TCN_2DCoords, FMatrix::Identity ) );
	Scene( TEXT("world_identity"), TexMatrix( Checker, TCS_WorldCoords, TCN_3DCoords, Scale(0.01f) * Translate(0.3f,0.2f,0) ) );
	O = Plain; O.LocalToWorld = FRotationMatrix( FRotator(4000,9000,2000) ) * Translate(40,-10,15);
	Scene( TEXT("diff_world_moved"), TexMatrix( Checker, TCS_WorldCoords, TCN_3DCoords, Scale(0.01f) * Translate(0.3f,0.2f,0) ), O );
	Scene( TEXT("env_camera"), TexMatrix( Cube, TCS_CameraEnvMapCoords, TCN_3DCoords, FMatrix::Identity ), O );
	Scene( TEXT("env_world"), TexMatrix( Cube, TCS_WorldEnvMapCoords, TCN_3DCoords, FMatrix::Identity ), O );
	Scene( TEXT("env_world_dxt"), TexMatrix( Bitmap( new FTestCubemap(1) ), TCS_WorldEnvMapCoords, TCN_3DCoords, FMatrix::Identity ), O );

	// Shaders.
	{
		UShader* Shader = Make<UShader>();
		Shader->Diffuse				= Checker;
		Shader->Specular			= TexMatrix( Cube, TCS_WorldEnvMapCoords, TCN_3DCoords, FMatrix::Identity );
		Shader->SpecularityMask		= Checker2;
		O = Plain; O.Dynamic = 1; O.Cull = CM_CW;
		Scene( TEXT("shader_specular"), Shader, O );
		O.Dynamic = 0; O.Lightmap = &Lightmap; O.Modulate2X = 1;
		Scene( TEXT("shader_specular_lightmap"), Shader, O );
	}
	{
		UShader* Shader = Make<UShader>();
		Shader->Diffuse				= Checker;
		Shader->SelfIllumination	= Checker2;
		Shader->SelfIlluminationMask= Checker;
		O = Plain; O.Dynamic = 1; O.Static = 0; O.Cull = CM_CW;
		Scene( TEXT("shader_selfillum"), Shader, O );
		Shader->Opacity				= Checker2;
		Scene( TEXT("shader_opacity"), Shader, O );
	}

	// Projectors, on an object that is moved and turned.
	for( INT i=0; i<8; i++ )
	{
		UProjectorMaterial* Projector = Make<UProjectorMaterial>();
		Projector->Projected			= Checker2;
		Projector->BaseMaterial			= Checker;
		Projector->BaseMaterialBlending	= PB_None;
		Projector->FrameBufferBlending	= (i & 1) ? PB_Add : PB_Modulate;
		Projector->bProjected			= (i & 2) ? 1 : 0;
		Projector->Matrix				= Projector->bProjected
			? Translate(0,0,250) * FMatrix( FPlane(1,0,0,0), FPlane(0,1,0,0), FPlane(0.5f,0.5f,1,0), FPlane(0,0,0,1) )
			: Scale(0.008f) * Translate(0.5f,0.5f,0.5f);
		Projector->GradientMatrix		= Scale(0.005f) * Translate(0.5f,0.5f,0.5f);
		Projector->Gradient				= CastChecked<UBitmapMaterial>( Checker );
		Projector->bGradient			= (i & 4) ? 1 : 0;
		Projector->bProjectOnBackfaces	= 1;
		O = Plain; O.Static = 0; O.LocalToWorld = FRotationMatrix( FRotator(4000,9000,2000) ) * Translate(40,-10,15);
		FRenderInterface* RI = Begin();
		O.Static = 1;
		DrawSphere( RI, Checker, O );
		O.Static = 0;
		DrawSphere( RI, Projector, O );
		End( RI, *FString::Printf( TEXT("projector_%i"), i ) );
	}

	// Static projectors that are blended onto the frame by their texture's alpha, without a base material: where the
	// texture is clear, the red stays.
	for( INT i=0; i<2; i++ )
	{
		UTexture* Clear = AlphaTexture();
		for( INT t=0; t<64*64; t++ )
			if( ((FColor*)&Clear->Mips(0).DataArray(0))[t].A != 255 )
				((FColor*)&Clear->Mips(0).DataArray(0))[t].A = 0;
		UProjectorMaterial* Projector = Make<UProjectorMaterial>();
		Projector->Projected			= Clear;
		Projector->BaseMaterialBlending	= PB_AlphaBlend;
		Projector->FrameBufferBlending	= PB_AlphaBlend;
		Projector->bStaticProjector		= 1;
		Projector->bGradient			= i;
		Projector->bProjectOnBackfaces	= i;
		FRenderInterface* RI = Begin();
		DrawSphere( RI, Bitmap( new FTestTexture( 64, FColor(200,60,40), FColor(120,30,20) ) ), Plain );
		FSceneOptions O = Plain;
		O.StaticProjector = 1;
		DrawSphere( RI, Projector, O );
		End( RI, *FString::Printf( TEXT("diff_projector_alpha_blend_%i"), i ) );
	}

	TerrainScenes( CastChecked<UBitmapMaterial>( Checker ), CastChecked<UBitmapMaterial>( Checker2 ), Plain );

	// A render target, drawn into and then drawn with.
	{
		FAuxRenderTarget* Target = new FAuxRenderTarget( 128, 128, TEXF_RGBA8 );
		FRenderInterface* RI = Begin();
		RI->PushState();
		RI->SetRenderTarget( Target );
		RI->Clear( 1, FColor(90,20,20), 1, 1.f, 0, 0 );
		DrawSphere( RI, Checker, Plain );
		RI->PopState();
		DrawSphere( RI, Bitmap( Target ), Plain );
		End( RI, TEXT("render_target") );
	}

	// Dynamic quads, as particles and the canvas draw, over a part of the viewport.
	{
		FRenderInterface* RI = Begin();
		// OpenGLDrv knows its quad index buffer's size only after a DrawQuads; what this draws is cleared.
		RI->SetMaterial( Checker );
		FVertexStream* Streams[1] = { GVertices };
		RI->SetVertexStreams( VS_FixedFunction, Streams, 1 );
		RI->DrawQuads( 0, 1 );
		RI->Clear( 1, FColor(20,30,60), 1, 1.f, 0, 0 );
		RI->SetViewport( 40, 20, 200, 120 );
		ScreenSpace( RI );
		RI->SetMaterial( Checker );
		DrawQuads( RI, 2, 60 );
		RI->SetViewport( 0, 0, SIZE_X, SIZE_Y );
		End( RI, TEXT("dynamic_quads") );
	}

	// The same picture twice: plain, and with a texture that draws between the vertices and the draw. Its shader has
	// a second pass and the drawing texture in it, so that the passes are built around the nested draw too.
	for( INT Nested=0; Nested<2; Nested++ )
	{
		GNestedTarget	= new FAuxRenderTarget( 64, 64, TEXF_RGBA8 );
		GNestedMaterial	= Checker2;
		UShader* Shader	= Make<UShader>();
		Shader->Diffuse				= Checker2;
		Shader->Opacity				= Checker;
		Shader->SelfIllumination	= Bitmap( new FNestedTexture );
		Shader->SelfIlluminationMask= Checker2;
		Shader->Specular			= Shader->SelfIllumination;
		Shader->SpecularityMask		= Checker;
		FRenderInterface* RI = Begin();
		ScreenSpace( RI );
		FQuadVertex* V;
		RI->LockDynBuffer( (BYTE**)&V, 12, sizeof(FQuadVertex), VF_Position|VF_Diffuse|VF_Tex1 );
		for( INT i=0; i<12; i++ )
		{
			const FLOAT X = ((i&3)==1 || (i&3)==2) ? 1.f : 0.f, Y = (i&3) >= 2 ? 1.f : 0.f;
			V[i].P = FVector( -0.9f + (i/4)*0.6f + X*0.5f, -0.8f + Y*1.6f, 0.5f );
			V[i].C = FColor( 255, 200, 160, 255 ).RenderColor();
			V[i].U = X; V[i].V = Y;
		}
		const INT First = RI->UnlockDynBuffer();
		GNestedRI = Nested ? RI : NULL;
		RI->SetMaterial( Shader );
		GNestedRI = NULL;
		RI->DrawQuads( First, 3 );
		End( RI, Nested ? TEXT("diff_nested_draw") : TEXT("nested_draw_reference") );
	}
}

/*-----------------------------------------------------------------------------
	Main.
-----------------------------------------------------------------------------*/

// (OpenGL4RenderDevice.h)
extern UBOOL GGL4TestWait, GGL4TestNoS3TC, GGL4TestNoASTC;

int main( int argc, char* argv[] )
{
	if( argc != 3 )
	{
		fprintf( stderr, "usage: gltest old|gl4|es3|gl4general|es3general|es3astc|es3etc2 <output folder>\n" );
		return 2;
	}
	const UBOOL Old	= strcmp( argv[1], "old" ) == 0,
				ES	= strncmp( argv[1], "es3", 3 ) == 0,
				General = strstr( argv[1], "general" ) != NULL;
	GGL4TestWait	= !General;
	GGL4TestNoS3TC	= strstr( argv[1], "astc" ) || strstr( argv[1], "etc2" );
	GGL4TestNoASTC	= strstr( argv[1], "etc2" ) != NULL;

#ifdef __EMSCRIPTEN__
	mkdir( argv[2], 0777 );
	chdir( "/System" );
#endif
	appArgv0( argv[0] );
	GIsStarted = GIsGuarded = 1;
	strcpy( GModule, "gltest" );
	int Result = 0;
	try
	{
		appInit( TEXT("UT2004"), TEXT("-UFRONTLOG CPUSPEED=1000"), &Malloc, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 1 );
		GConfig->SetString( TEXT("OpenGL4Drv.OpenGL4RenderDevice"), TEXT("UseGeneralShader"), General ? TEXT("True") : TEXT("False"), TEXT("System") );
		GIsClient	= 1;
		GIsServer	= GIsEditor = 0;
		GOutput		= appFromAnsi( argv[2] );
		INT Lookup = 0;
		GNativeLookupFuncs[Lookup++] = &FindCoreUObjectNative;
		AUTO_INITIALIZE_REGISTRANTS_ENGINE;
#ifndef __EMSCRIPTEN__
		AUTO_INITIALIZE_REGISTRANTS_OPENGLDRV;
#endif
		AUTO_INITIALIZE_REGISTRANTS_OPENGL4DRV;

		if( SDL_Init( SDL_INIT_VIDEO ) )
			appErrorf( TEXT("SDL_Init: %s"), appFromAnsi(SDL_GetError()) );
#ifdef __EMSCRIPTEN__
		EmscriptenWebGLContextAttributes Attrs;
		emscripten_webgl_init_context_attributes( &Attrs );
		Attrs.majorVersion			= 2;
		Attrs.alpha					= Attrs.antialias = Attrs.stencil = 0;
		Attrs.preserveDrawingBuffer	= 1;
		GWindow = (SDL_Window*)1;	// nothing asks the window for anything
		EMSCRIPTEN_WEBGL_CONTEXT_HANDLE Context = emscripten_webgl_create_context( "#canvas", &Attrs );
		if( Context <= 0 || emscripten_webgl_make_context_current( Context ) != EMSCRIPTEN_RESULT_SUCCESS )
			appErrorf( TEXT("no WebGL 2 context") );
#else
		SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 24 );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, Old ? SDL_GL_CONTEXT_PROFILE_COMPATIBILITY : ES ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE );
		if( !Old )
		{
			SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, ES ? 3 : 4 );
			SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, ES ? 0 : 1 );
			SDL_GL_SetAttribute( SDL_GL_CONTEXT_FLAGS, ES ? 0 : SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG );
		}
		GWindow = SDL_CreateWindow( "gltest", 0, 0, SIZE_X, SIZE_Y, SDL_WINDOW_OPENGL );
		SDL_GLContext Context = GWindow ? SDL_GL_CreateContext( GWindow ) : NULL;
		if( !Context )
			appErrorf( TEXT("no context: %s"), appFromAnsi(SDL_GetError()) );
#endif

		UClass* Class = FindObjectChecked<UClass>( ANY_PACKAGE, Old ? TEXT("OpenGLRenderDevice") : TEXT("OpenGL4RenderDevice") );
		GDevice		= ConstructObject<URenderDevice>( Class );
		GViewport	= MakeViewport();
		if( !GDevice->Init() || !GDevice->SetRes( GViewport, SIZE_X, SIZE_Y, 0 ) )
			appErrorf( TEXT("the device did not start") );
#ifndef __EMSCRIPTEN__
		// The window manager places the window meanwhile; the pixels of one that moves are not its own.
		for( INT i=0; i<40; i++ )
		{
			SDL_PumpEvents();
			GDevice->Present( GViewport );
			SDL_Delay( 10 );
		}
#endif
		DrawScenes();
		GDevice->Exit( GViewport );
	}
	catch( ... )
	{
		Result = 1;
		Error.HandleError();
	}
	fflush( NULL );
#ifdef __EMSCRIPTEN__
	EM_ASM( { globalThis.gltestResult = $0; }, Result );
	return Result;
#else
	_exit( Result );	// the engine's own shutdown expects a full start
#endif
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
