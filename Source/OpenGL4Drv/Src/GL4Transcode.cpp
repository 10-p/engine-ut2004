/*=============================================================================
	GL4Transcode.cpp: DXT textures transcoded to ASTC 4x4 or ETC2
	(GL4Transcode.h).

	The encoders are ARM's astc-encoder (Apache-2.0) and etcpak (Bartosz Taudul;
	BSD-3-Clause), the texencoders library. A build without it (no
	GL4_TEXENCODERS) transcodes nothing.
=============================================================================*/

#include "GL4Transcode.h"

#ifdef GL4_TEXENCODERS

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <thread>
#include <vector>

#include "astcenc.h"
#include "ProcessRGB.hpp"

/*-----------------------------------------------------------------------------
	Decoding.
-----------------------------------------------------------------------------*/

// A 565 color with eight bits a channel.
static void Expand565( unsigned int C, int* RGB )
{
	const int R = (C >> 11) & 31, G = (C >> 5) & 63, B = C & 31;
	RGB[0] = (R << 3) | (R >> 2);
	RGB[1] = (G << 2) | (G >> 4);
	RGB[2] = (B << 3) | (B >> 2);
}

// Decodes a block to four rows of four texels, RGBA, or BGRA when Swap.
static void DecodeBlock( const uint8_t* Block, int DXT, bool Swap, uint8_t* Out, size_t Pitch )
{
	const uint8_t*		Color	= DXT == 1 ? Block : Block + 8;
	const unsigned int	C0		= Color[0] | (Color[1] << 8),
						C1		= Color[2] | (Color[3] << 8);
	int					P[4][4]	= { {0,0,0,255}, {0,0,0,255}, {0,0,0,255}, {0,0,0,255} };
	Expand565( C0, P[0] );
	Expand565( C1, P[1] );
	if( DXT != 1 || C0 > C1 )
		for( int k=0; k<3; k++ )
		{
			P[2][k] = (2*P[0][k] + P[1][k]) / 3;
			P[3][k] = (P[0][k] + 2*P[1][k]) / 3;
		}
	else
	{
		// Three colors and a transparent black.
		for( int k=0; k<3; k++ )
			P[2][k] = (P[0][k] + P[1][k]) / 2;
		P[3][3] = 0;
	}

	uint8_t Alpha[16];
	if( DXT == 3 )
		for( int i=0; i<16; i++ )
			Alpha[i] = ((Block[i/2] >> (4*(i&1))) & 15) * 17;
	else if( DXT == 5 )
	{
		int A[8] = { Block[0], Block[1], 0, 0, 0, 0, 0, 255 };
		if( A[0] > A[1] )
			for( int k=1; k<7; k++ )
				A[k+1] = ((7-k)*A[0] + k*A[1]) / 7;
		else
			for( int k=1; k<5; k++ )
				A[k+1] = ((5-k)*A[0] + k*A[1]) / 5;
		uint64_t Bits = 0;
		for( int k=0; k<6; k++ )
			Bits |= (uint64_t)Block[2+k] << (8*k);
		for( int i=0; i<16; i++ )
			Alpha[i] = (uint8_t)A[(Bits >> (3*i)) & 7];
	}

	const unsigned int Indices = Color[4] | (Color[5] << 8) | (Color[6] << 16) | ((unsigned int)Color[7] << 24);
	for( int i=0; i<16; i++ )
	{
		const int*	C		= P[(Indices >> (2*i)) & 3];
		uint8_t*	Texel	= Out + (i/4)*Pitch + (i&3)*4;
		Texel[0] = (uint8_t)C[Swap ? 2 : 0];
		Texel[1] = (uint8_t)C[1];
		Texel[2] = (uint8_t)C[Swap ? 0 : 2];
		Texel[3] = DXT == 1 ? (uint8_t)C[3] : Alpha[i];
	}
}

// Decodes NumRows rows of blocks.
static void DecodeRows( const uint8_t* Blocks, int DXT, bool Swap, int BlocksX, int NumRows, uint8_t* Out )
{
	const int		BlockSize	= DXT == 1 ? 8 : 16;
	const size_t	Pitch		= (size_t)BlocksX * 16;
	for( int y=0; y<NumRows; y++ )
		for( int x=0; x<BlocksX; x++, Blocks+=BlockSize )
			DecodeBlock( Blocks, DXT, Swap, Out + y*4*Pitch + x*16, Pitch );
}

/*-----------------------------------------------------------------------------
	Encoding.
-----------------------------------------------------------------------------*/

// The threads that share an image: one a core, up to eight.
static unsigned int NumThreads()
{
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
	return 1;
#else
	static const unsigned int Cores = std::thread::hardware_concurrency();
	return Cores < 1 ? 1 : Cores > 8 ? 8 : Cores;
#endif
}

// Calls Body(0) to Body(Count-1), each on a thread of its own but the first.
template<class T> static void OnThreads( unsigned int Count, const T& Body )
{
	std::vector<std::thread> Workers;
	for( unsigned int i=1; i<Count; i++ )
		Workers.emplace_back( [&Body,i]() { Body( i ); } );
	Body( 0 );
	for( std::thread& Worker : Workers )
		Worker.join();
}

// The ASTC encoder's tables cost more than an image: they are made once and kept. NULL when they cannot be made.
static astcenc_context* ASTCContext()
{
	static astcenc_context*	Context	= NULL;
	static bool				Tried	= false;
	if( !Tried )
	{
		Tried = true;
		astcenc_config Config;
		if( astcenc_config_init( ASTCENC_PRF_LDR, 4, 4, 1, ASTCENC_PRE_FASTEST, 0, &Config ) != ASTCENC_SUCCESS
		||	astcenc_context_alloc( &Config, NumThreads(), &Context, NULL ) != ASTCENC_SUCCESS )
			Context = NULL;
	}
	return Context;
}

unsigned int GL4TranscodeFormat( bool HasASTC, bool HasETC2 )
{
	return HasASTC && ASTCContext() ? GL4_ASTC_4x4 : HasETC2 ? GL4_ETC2_RGBA : 0;
}

bool GL4TranscodeDXT( const void* Blocks, int DXT, int Width, int Height, unsigned int Format, void* Out )
{
	const uint8_t*	Source	= (const uint8_t*)Blocks;
	const int		BlocksX	= (Width+3) / 4,
					BlocksY	= (Height+3) / 4;
	const size_t	RowSize	= (size_t)BlocksX * 64;		// decoded
	uint8_t*		Texels	= (uint8_t*)malloc( RowSize * BlocksY );
	if( !Texels )
		return false;

	// A small image is done before other threads have started.
	const unsigned int	Count	= BlocksX*BlocksY >= 64*64 ? NumThreads() : 1;
	bool				Done	= true;
	if( Format == GL4_ASTC_4x4 )
	{
		astcenc_context* Context = ASTCContext();
		DecodeRows( Source, DXT, false, BlocksX, BlocksY, Texels );
		void*					Slice	= Texels;
		astcenc_image			Image	= { (unsigned int)BlocksX*4, (unsigned int)BlocksY*4, 1, ASTCENC_TYPE_U8, &Slice };
		const astcenc_swizzle	Swizzle	= { ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A };
		std::vector<astcenc_error> Errors( Count, ASTCENC_SUCCESS );
		OnThreads( Count, [&]( unsigned int i )
		{
			Errors[i] = astcenc_compress_image( Context, &Image, &Swizzle, (uint8_t*)Out, (size_t)BlocksX*BlocksY*16, i );
		} );
		astcenc_compress_reset( Context );
		for( astcenc_error Error : Errors )
			Done = Done && Error == ASTCENC_SUCCESS;
	}
	else
		OnThreads( Count, [&]( unsigned int i )
		{
			// (etcpak reads blue in the low byte.)
			const int	First	= (int)((size_t)BlocksY * i / Count),
						NumRows	= (int)((size_t)BlocksY * (i+1) / Count) - First;
			uint8_t*	Rows	= Texels + First*RowSize;
			DecodeRows( Source + (size_t)First*BlocksX*(DXT == 1 ? 8 : 16), DXT, true, BlocksX, NumRows, Rows );
			CompressEtc2Rgba( (const uint32_t*)Rows, (uint64_t*)Out + (size_t)First*BlocksX*2, (uint32_t)(NumRows*BlocksX), (size_t)BlocksX*4, true );
		} );
	free( Texels );
	return Done;
}

#else

unsigned int GL4TranscodeFormat( bool HasASTC, bool HasETC2 ) { return 0; }
bool GL4TranscodeDXT( const void* Blocks, int DXT, int Width, int Height, unsigned int Format, void* Out ) { return false; }

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
