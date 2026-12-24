/*=============================================================================
	OpenGL4Resource.cpp: OpenGL4Drv's cached textures, vertex streams and index
	buffers (from OpenGLDrv's OpenGLResource.cpp).
	Copyright 2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
	* Created by Daniel Vogel
=============================================================================*/

#include "OpenGL4Drv.h"

//
// FGL4Resource::FGL4Resource
//
FGL4Resource::FGL4Resource(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId)
{
	guard(FGL4Resource::FGL4Resource);

	RenDev							= InRenDev;
	CacheId							= InCacheId;
	CachedRevision					= 0;

	// Add this resource to the device resource list.
	NextResource					= RenDev->ResourceList;
	RenDev->ResourceList			= this;

	// Calculate a hash index.
	HashIndex = GetResourceHashIndex(CacheId);

	// Add this resource to the device resource hash.
	HashNext						= RenDev->ResourceHash[HashIndex];
	RenDev->ResourceHash[HashIndex]	= this;

	LastFrameUsed					= 0;

	unguard;
}

//
// FGL4Resource::~FGL4Resource
//
FGL4Resource::~FGL4Resource()
{
	guard(FGL4Resource::~FGL4Resource);

	FGL4Resource*	ResourcePtr;

	// Remove this resource from the device resource list.
	if(RenDev->ResourceList != this)
	{
		ResourcePtr = RenDev->ResourceList;

		while(ResourcePtr && ResourcePtr->NextResource != this)
			ResourcePtr = ResourcePtr->NextResource;

		if(ResourcePtr)
			ResourcePtr->NextResource = NextResource;

		NextResource = NULL;
	}
	else
	{
		RenDev->ResourceList = NextResource;
		NextResource = NULL;
	}

	// Remove this resource from the device resource hash.
	if(RenDev->ResourceHash[HashIndex] != this)
	{
		ResourcePtr = RenDev->ResourceHash[HashIndex];

		while(ResourcePtr && ResourcePtr->HashNext != this)
			ResourcePtr = ResourcePtr->HashNext;

		if(ResourcePtr)
			ResourcePtr->HashNext = HashNext;

		HashNext = NULL;
	}
	else
	{
		RenDev->ResourceHash[HashIndex] = HashNext;
		HashNext = NULL;
	}

	unguard;
}

/*-----------------------------------------------------------------------------
	FGL4Texture.
-----------------------------------------------------------------------------*/

FGL4Texture::FGL4Texture(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId)
:	FGL4Resource(InRenDev,InCacheId)
,	RenderTargetSurface(0)
,	DepthStencilSurface(0)
,	TextureID(0)
,	IsCubemap(0)
,	HasMips(0)
,	CachedWidth(0)
,	CachedHeight(0)
,	CachedFirstMip(0)
,	CachedNumMips(0)
,	CachedFormat(TEXF_RGBA8)
{
}

FGL4Texture::~FGL4Texture()
{
	Release();
}

//
// FGL4Texture::Release - deletes the GL objects.
//
void FGL4Texture::Release()
{
	if( RenderTargetSurface )
		RenDev->DeleteFramebuffer( RenderTargetSurface );
	if( DepthStencilSurface )
		GL4.DeleteRenderbuffers( 1, &DepthStencilSurface );
	if( TextureID )
		RenDev->DeleteTexture( TextureID );
	RenderTargetSurface = DepthStencilSurface = TextureID = 0;
}

INT FGL4Texture::CalculateFootprint()
{
	INT	Bytes = 0;
	// (The transcoded formats have the size of DXT5.)
	const ETextureFormat Format = IsDXTC(CachedFormat) && RenDev->TranscodeFormat ? TEXF_DXT5 : CachedFormat;
	for( INT MipIndex=0; MipIndex<Max(1,CachedNumMips - CachedFirstMip); MipIndex++ )
		Bytes += GetBytesPerPixel( Format, (CachedWidth >> MipIndex) * (CachedHeight >> MipIndex) );
	return IsCubemap ? Bytes * 6 : Bytes;
}

//
// FGL4Texture::UploadMip - uploads one mip level of a texture or a cube map's face; 0 when it is too small to be one.
//
UBOOL FGL4Texture::UploadMip(FTexture* Source,GLenum Target,INT MipLevel,INT Level,INT MipWidth,INT MipHeight,ETextureFormat SourceFormat,ETextureFormat Format)
{
	guard(FGL4Texture::UploadMip);

	if( IsDXTC(Format) )
	{
		if( (MipWidth | MipHeight) & 3 )
			return 0;
		const INT	Blocks	= (MipWidth / 4) * (MipHeight / 4),
					Size	= Blocks * (Format == TEXF_DXT1 ? 8 : 16);
		void*		Data	= Source->GetRawTextureData( MipLevel );
		if( !Data )
		{
			// Black for a corrupted texture.
			Data = RenDev->Scratch( Size );
			appMemzero( Data, Size );
		}
		if( RenDev->TranscodeFormat )
		{
			const INT	EncodedSize	= GL4TranscodeSize( MipWidth, MipHeight );
			BYTE*		Encoded		= new BYTE[EncodedSize];
			if( !GL4TranscodeDXT( Data, Format == TEXF_DXT1 ? 1 : Format == TEXF_DXT3 ? 3 : 5, MipWidth, MipHeight, RenDev->TranscodeFormat, Encoded ) )
			{
				debugf( NAME_Warning, TEXT("OpenGL4: a %ix%i texture could not be transcoded"), MipWidth, MipHeight );
				appMemzero( Encoded, EncodedSize );
			}
			GL4.CompressedTexImage2D( Target, Level, RenDev->TranscodeFormat, MipWidth, MipHeight, 0, EncodedSize, Encoded );
			delete [] Encoded;
		}
		else
			GL4.CompressedTexImage2D(
				Target, Level,
				Format == TEXF_DXT1 ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT : Format == TEXF_DXT3 ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
				MipWidth, MipHeight, 0, Size, Data );
	}
	else
	{
		if( Level && (MipWidth < 2 || MipHeight < 2) )
			return 0;

		BYTE*	Data		= NULL;
		BYTE*	Converted	= NULL;
		if( IsDXTC(SourceFormat) )
		{
			// The GPU has no format for it.
			if( Source->GetUTexture() )
				Source->GetUTexture()->ConvertDXT( MipLevel, 1, 0, &Converted );
			Data = Converted;
		}
		else if( SourceFormat == TEXF_RGBA8 )
			Data = (BYTE*)Source->GetRawTextureData( MipLevel );
		if( !Data )
		{
			Data = (BYTE*)RenDev->Scratch( MipWidth * MipHeight * 4 );
			// Black for a corrupted texture.
			appMemzero( Data, MipWidth * MipHeight * 4 );
			if( !IsDXTC(SourceFormat) )
				Source->GetTextureData( MipLevel, Data, MipWidth * 4, TEXF_RGBA8, 0 );
		}
		RenDev->UploadBGRA( Target, Level, 0, 0, MipWidth, MipHeight, Data, 1 );
		if( Converted )
			delete [] Converted;
	}
	Source->UnloadRawTextureData( MipLevel );
	return 1;

	unguard;
}

//
// FGL4Texture::CacheComposite - a lightmap atlas: opaque RGBA8 without mipmaps.
//
void FGL4Texture::CacheComposite(FCompositeTexture* Source,INT USize,INT VSize,ETextureFormat Format,UBOOL Create)
{
	guard(FGL4Texture::CacheComposite);

	const INT NumChildren = Source->GetNumChildren();
	if( Create || CachedChildRevision.Num() != NumChildren )
	{
		// The whole atlas. The texels no child covers are zero: the bicubic filter's outer taps reach one texel
		// past a lightmap's border.
		CachedChildRevision.Empty( NumChildren );
		CachedChildRevision.AddZeroed( NumChildren );
		const INT	Pitch	= USize * 4;
		BYTE*		Data	= new BYTE[VSize * Pitch];
		appMemzero( Data, VSize * Pitch );
		for( INT ChildIndex=0; ChildIndex<NumChildren; ChildIndex++ )
		{
			INT			ChildX = 0, ChildY = 0;
			FTexture*	Child = Source->GetChild( ChildIndex, &ChildX, &ChildY );
			CachedChildRevision(ChildIndex) = Child->GetRevision();
			Child->GetTextureData( 0, CalculateTexelPointer( Data, TEXF_RGBA8, Pitch, ChildX, ChildY ), Pitch, TEXF_RGBA8, 0 );
		}
		RenDev->UploadBGRA( GL_TEXTURE_2D, 0, 0, 0, USize, VSize, Data, 1 );
		delete [] Data;
		return;
	}

	for( INT ChildIndex=0; ChildIndex<NumChildren; ChildIndex++ )
	{
		INT			ChildX = 0, ChildY = 0;
		FTexture*	Child = Source->GetChild( ChildIndex, &ChildX, &ChildY );
		const INT	ChildRevision = Child->GetRevision();
		if( CachedChildRevision(ChildIndex) == ChildRevision )
			continue;
		const INT	ChildWidth	= Child->GetWidth(),
					ChildHeight	= Child->GetHeight();
		BYTE*		Data		= new BYTE[ChildWidth * ChildHeight * 4];
		Child->GetTextureData( 0, Data, ChildWidth * 4, TEXF_RGBA8, 0 );
		RenDev->UploadBGRA( GL_TEXTURE_2D, 0, ChildX, ChildY, ChildWidth, ChildHeight, Data, 0 );
		delete [] Data;
		CachedChildRevision(ChildIndex) = ChildRevision;
	}

	unguard;
}

//
// FGL4Texture::CacheRenderTarget - a color texture with a framebuffer and a depth buffer of its own.
//
void FGL4Texture::CacheRenderTarget(INT USize,INT VSize,UBOOL Create)
{
	guard(FGL4Texture::CacheRenderTarget);

	if( !Create )
		return;

	const GLuint Bound = RenDev->BoundFramebuffer;
	GL4.TexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, USize, VSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL );
	GL4.GenFramebuffers( 1, &RenderTargetSurface );
	GL4.GenRenderbuffers( 1, &DepthStencilSurface );
	RenDev->BindFramebuffer( RenderTargetSurface );
	GL4.FramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, TextureID, 0 );
	GL4.BindRenderbuffer( GL_RENDERBUFFER, DepthStencilSurface );
	GL4.RenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, USize, VSize );
	GL4.FramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, DepthStencilSurface );
	const GLenum Status = GL4.CheckFramebufferStatus( GL_FRAMEBUFFER );
	RenDev->BindFramebuffer( Bound );
	if( Status != GL_FRAMEBUFFER_COMPLETE )
	{
		debugf( NAME_Warning, TEXT("OpenGL4: a %ix%i render target is not complete (0x%04x)"), USize, VSize, (INT)Status );
		RenDev->DeleteFramebuffer( RenderTargetSurface );
		GL4.DeleteRenderbuffers( 1, &DepthStencilSurface );
		RenderTargetSurface = DepthStencilSurface = 0;
	}

	unguard;
}

//
// FGL4Texture::Cache
//
void FGL4Texture::Cache(FBaseTexture* SourceTexture)
{
	guard(FGL4Texture::Cache);

	INT						FirstMip		= SourceTexture->GetFirstMip();
	const INT				Width			= SourceTexture->GetWidth(),
							Height			= SourceTexture->GetHeight(),
							NumMips			= Max( 1, SourceTexture->GetNumMips() );
	const ETextureFormat	SourceFormat	= SourceTexture->GetFormat();

	FCompositeTexture*		CompositeTexture= SourceTexture->GetCompositeTextureInterface();
	FCubemap*				Cubemap			= SourceTexture->GetCubemapInterface();
	FTexture*				Texture			= SourceTexture->GetTextureInterface();
	FRenderTarget*			RenderTarget	= SourceTexture->GetRenderTargetInterface();

	// Skip the mips that are larger than the GPU takes.
	if( Texture || Cubemap )
		while( FirstMip+1 < NumMips && Max( Width >> FirstMip, Height >> FirstMip ) > RenDev->MaxTextureSize )
			FirstMip++;

	const INT	USize	= Max( 1, Width  >> FirstMip ),
				VSize	= Max( 1, Height >> FirstMip );
	// WebGL takes a DXT texture of whole 4x4 blocks only.
	const ETextureFormat Format = IsDXTC(SourceFormat) && RenDev->SupportsDXT && !((USize | VSize) & 3) ? SourceFormat : TEXF_RGBA8;
	const UBOOL	Create	= !TextureID || CachedWidth != USize || CachedHeight != VSize || CachedFirstMip != FirstMip
						|| CachedNumMips != NumMips || CachedFormat != Format || IsCubemap != (Cubemap != NULL);
	const GLenum Target	= Cubemap ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;

	if( Create )
	{
		Release();
		GL4.GenTextures( 1, &TextureID );
	}
	RenDev->BindTexture( 0, Target, TextureID );
	IsCubemap = Cubemap != NULL;
	// DXT data has no more than eight bits a channel; the GPU samples ASTC faster at that than at its own sixteen.
	if( Create && IsDXTC(Format) && RenDev->SupportsASTCPrecision )
		GL4.TexParameteri( Target, GL_TEXTURE_ASTC_DECODE_PRECISION_EXT, GL_RGBA8 );

	INT NumLevels = 1;
	if( CompositeTexture )
		CacheComposite( CompositeTexture, USize, VSize, Format, Create );
	else if( RenderTarget )
		CacheRenderTarget( USize, VSize, Create );
	else if( Texture || Cubemap )
	{
		NumLevels = 0;
		for( INT MipLevel=FirstMip; MipLevel<NumMips; MipLevel++ )
		{
			const INT	MipWidth	= Max( 1, Width  >> MipLevel ),
						MipHeight	= Max( 1, Height >> MipLevel ),
						Level		= MipLevel - FirstMip;
			UBOOL		Uploaded	= 0;
			for( INT Face=0; Face<(Cubemap ? 6 : 1); Face++ )
			{
				// A cube map without one of its faces repeats the first, so that it is complete.
				FTexture* Source = Cubemap ? Cubemap->GetFace( Face ) : Texture;
				if( !Source )
					Source = Cubemap->GetFace( 0 );
				if( Source )
					Uploaded = UploadMip( Source, Cubemap ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + Face : GL_TEXTURE_2D, MipLevel, Level, MipWidth, MipHeight, SourceFormat, Format );
			}
			if( !Uploaded )
				break;
			NumLevels++;
		}
	}
	HasMips = NumLevels > 1;
	GL4.TexParameteri( Target, GL_TEXTURE_MAX_LEVEL, Max( 0, NumLevels-1 ) );

	CachedRevision	= SourceTexture->GetRevision();
	CachedFormat	= Format;
	CachedWidth		= USize;
	CachedHeight	= VSize;
	CachedFirstMip	= FirstMip;
	CachedNumMips	= NumMips;

	unguard;
}

/*-----------------------------------------------------------------------------
	FGL4VertexStream.
-----------------------------------------------------------------------------*/

FGL4VertexStream::FGL4VertexStream(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId)
:	FGL4Resource(InRenDev,InCacheId)
,	Buffer(0)
,	CachedSize(0)
{
	GL4.GenBuffers( 1, &Buffer );
}

FGL4VertexStream::~FGL4VertexStream()
{
	RenDev->DeleteBuffer( Buffer );
}

void FGL4VertexStream::Cache(FVertexStream* SourceStream,UBOOL Dynamic)
{
	guard(FGL4VertexStream::Cache);

	const INT	Size	= Abs( SourceStream->GetSize() ),
				Stride	= SourceStream->GetStride();
	BYTE*		Data	= (BYTE*)RenDev->Scratch( Size );

	SourceStream->GetStreamData( Data );

	// The engine writes the colors of static streams in Direct3D's order; dynamic ones come in the GL's.
	if( !Dynamic && !SourceStream->HintDynamic() )
	{
		FVertexComponent	Components[MAX_VERTEX_COMPONENTS];
		const INT			NumComponents	= SourceStream->GetComponents( Components );
		INT					Offset			= 0;
		for( INT i=0; i<NumComponents; i++ )
		{
			if( Components[i].Type == CT_Color )
				for( INT Position=Offset; Position+4<=Size; Position+=Stride )
				{
					FColor& Color = *(FColor*)(Data + Position);
					Color = Color.RenderColor();
				}
			Offset += GL4ComponentSize( Components[i].Type );
		}
	}

	RenDev->BindBuffer( GL_ARRAY_BUFFER, Buffer );
	GL4.BufferData( GL_ARRAY_BUFFER, Size, Data, Dynamic ? GL_STREAM_DRAW : SourceStream->HintDynamic() ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW );

	CachedRevision	= SourceStream->GetRevision();
	CachedSize		= Size;

	unguard;
}

/*-----------------------------------------------------------------------------
	FGL4IndexBuffer.
-----------------------------------------------------------------------------*/

FGL4IndexBuffer::FGL4IndexBuffer(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId)
:	FGL4Resource(InRenDev,InCacheId)
,	Buffer(0)
,	CachedSize(0)
{
	GL4.GenBuffers( 1, &Buffer );
}

FGL4IndexBuffer::~FGL4IndexBuffer()
{
	RenDev->DeleteBuffer( Buffer );
}

void FGL4IndexBuffer::Cache(FIndexBuffer* SourceIndexBuffer,UBOOL Dynamic)
{
	guard(FGL4IndexBuffer::Cache);

	check( SourceIndexBuffer->GetIndexSize() == sizeof(_WORD) );

	const INT	Size = Max( 2, SourceIndexBuffer->GetSize() );
	void*		Data = RenDev->Scratch( Size );
	SourceIndexBuffer->GetContents( Data );
	RenDev->BindBuffer( GL_ELEMENT_ARRAY_BUFFER, Buffer );
	GL4.BufferData( GL_ELEMENT_ARRAY_BUFFER, Size, Data, Dynamic ? GL_STREAM_DRAW : GL_STATIC_DRAW );

	CachedRevision	= SourceIndexBuffer->GetRevision();
	CachedSize		= Size;

	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
