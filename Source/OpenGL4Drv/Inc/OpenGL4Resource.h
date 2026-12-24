/*=============================================================================
	OpenGL4Resource.h: OpenGL4Drv's cached textures, vertex streams and index
	buffers, and the texture stage state (from OpenGLDrv's OpenGLResource.h).
	Copyright 2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Daniel Vogel
=============================================================================*/

#ifndef HEADER_OPENGL4RESOURCE
#define HEADER_OPENGL4RESOURCE

class UOpenGL4RenderDevice;

//
//	FGL4Resource
//
class FGL4Resource
{
public:

	UOpenGL4RenderDevice*	RenDev;
	QWORD					CacheId;
	INT						CachedRevision,
							HashIndex;

	FGL4Resource*			NextResource;
	FGL4Resource*			HashNext;

	INT						LastFrameUsed;

	FGL4Resource(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId);
	virtual ~FGL4Resource();

	virtual class FGL4Texture* GetTexture() { return NULL; }
	virtual class FGL4VertexStream* GetVertexStream() { return NULL; }
	virtual class FGL4IndexBuffer* GetIndexBuffer() { return NULL; }
	virtual INT CalculateFootprint() { return 0; }
};

//
//	FGL4Texture
//
class FGL4Texture : public FGL4Resource
{
public:

	GLuint					RenderTargetSurface,	// the framebuffer of a render target
							DepthStencilSurface,
							TextureID;
	UBOOL					IsCubemap,
							HasMips;

	INT						CachedWidth,
							CachedHeight,
							CachedFirstMip,
							CachedNumMips;
	ETextureFormat			CachedFormat;

	TArray<INT>				CachedChildRevision;

	FGL4Texture(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId);
	virtual ~FGL4Texture();

	virtual FGL4Texture* GetTexture() { return this; }
	virtual INT CalculateFootprint();

	// Cache - Ensure that the cached texture is up to date.
	void Cache(FBaseTexture* SourceTexture);

private:
	void Release();
	void CacheComposite(FCompositeTexture* Source,INT USize,INT VSize,ETextureFormat Format,UBOOL Create);
	void CacheRenderTarget(INT USize,INT VSize,UBOOL Create);
	UBOOL UploadMip(FTexture* Source,GLenum Target,INT MipLevel,INT Level,INT MipWidth,INT MipHeight,ETextureFormat SourceFormat,ETextureFormat Format);
};

// The bytes of a vertex component.
inline INT GL4ComponentSize( EComponentType Type )
{
	switch( Type )
	{
	case CT_Float4:	return 16;
	case CT_Float3:	return 12;
	case CT_Float2:	return 8;
	default:		return 4;
	}
}

//
//	FGL4StreamDeclaration
//
struct FGL4StreamDeclaration
{
	FVertexComponent	Components[MAX_VERTEX_COMPONENTS];
	INT					NumComponents;

	FGL4StreamDeclaration()
	{
		NumComponents = 0;
	}

	FGL4StreamDeclaration(FVertexStream* VertexStream)
	{
		NumComponents = VertexStream->GetComponents(Components);
	}

	UBOOL operator==(FGL4StreamDeclaration& Other)
	{
		if(NumComponents != Other.NumComponents)
			return 0;

		for(INT ComponentIndex = 0;ComponentIndex < NumComponents;ComponentIndex++)
		{
			if(Components[ComponentIndex].Type != Other.Components[ComponentIndex].Type ||
				Components[ComponentIndex].Function != Other.Components[ComponentIndex].Function)
				return 0;
		}

		return 1;
	}
};

//
//	FGL4VertexStream: a stream's vertex buffer. The dynamic one (CacheId 0) holds the vertices of the last
//	SetDynamicStream.
//
class FGL4VertexStream : public FGL4Resource
{
public:
	GLuint	Buffer;

	FGL4VertexStream(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId);
	virtual ~FGL4VertexStream();

	virtual FGL4VertexStream* GetVertexStream() { return this; }
	virtual INT CalculateFootprint() { return CachedSize; }

	// Cache - Upload the source stream.
	void Cache(FVertexStream* SourceStream,UBOOL Dynamic=0);

protected:
	INT		CachedSize;
};

//
//	FGL4IndexBuffer
//
class FGL4IndexBuffer : public FGL4Resource
{
public:
	GLuint	Buffer;

	FGL4IndexBuffer(UOpenGL4RenderDevice* InRenDev,QWORD InCacheId);
	virtual ~FGL4IndexBuffer();

	virtual FGL4IndexBuffer* GetIndexBuffer() { return this; }
	virtual INT CalculateFootprint() { return CachedSize; }

	// Cache - Upload the source index buffer.
	void Cache(FIndexBuffer* SourceIndexBuffer,UBOOL Dynamic=0);

protected:
	INT		CachedSize;
};

//
// DE's additions to the renderer
//

//
//	FGL4QuadIndexBuffer
//
class FGL4QuadIndexBuffer : public FIndexBuffer
{
public:
	QWORD			CacheId;
	enum { MAX_QUADS = 5461 };
    int             MaxVertIndex;

    // Constructor.
	FGL4QuadIndexBuffer()
	:	MaxVertIndex( MAX_QUADS * 4 )
	{
        CacheId = MakeCacheID(CID_RenderIndices);
	}

	// FRenderResource interface.
	virtual INT GetRevision() { return 1; }
	virtual QWORD GetCacheId() { return CacheId; }

	// FIndexBuffer interface.
	virtual INT GetSize() { return 6 * MAX_QUADS * sizeof(_WORD); }
	virtual INT GetIndexSize() { return sizeof(_WORD); }
	virtual void GetContents(void* Data)
	{
        int numIdx = MAX_QUADS;

		_WORD* pIndex = (_WORD*)Data;
		int c = 0;
		for ( int i=0; i<numIdx; i++, c+=4 )
		{
			*pIndex++ = c+0;
			*pIndex++ = c+1;
			*pIndex++ = c+2;
			*pIndex++ = c+0;
			*pIndex++ = c+2;
			*pIndex++ = c+3;
		}
        MaxVertIndex = c;
	}
};


//
//	FGL4DynVertStream
//
class FGL4DynVertStream : public FVertexStream
{
public:
	QWORD		    CacheId;
    int             Revision;
    int             ByteSize;
    int             ByteStride;
    DWORD           ComponentFlags;
    TArray<BYTE>    ScratchBytes;

    void Init(BYTE** pOutBuffer, int numVerts, int stride, DWORD components)
    {
        ByteSize = numVerts * stride;
        ByteStride = stride;
        ComponentFlags = components;
        if( ByteSize > ScratchBytes.Num() )
        {
            ScratchBytes.Add( ByteSize - ScratchBytes.Num() );
        }
        (*pOutBuffer) = &ScratchBytes(0);
        Revision++;
    }

	FGL4DynVertStream()
	{
		CacheId = MakeCacheID(CID_RenderVertices);
        Revision = 1;
	}

	virtual QWORD GetCacheId()
	{
		return CacheId;
	}

	virtual INT GetRevision()
	{
		return Revision;
	}

	virtual INT GetSize()
	{
        return ByteSize;
	}

	virtual INT GetStride()
	{
		return ByteStride;
	}

	virtual INT GetComponents(FVertexComponent* OutComponents)
	{
        int numComps = 0;
        if( ComponentFlags & VF_Position )
        {
            OutComponents[numComps] = FVertexComponent(CT_Float3,FVF_Position);
            numComps++;
        }
        if( ComponentFlags & VF_Normal )
        {
            OutComponents[numComps] = FVertexComponent(CT_Float3,FVF_Normal);
            numComps++;
        }
        if( ComponentFlags & VF_Diffuse )
        {
            OutComponents[numComps] = FVertexComponent(CT_Color,FVF_Diffuse);
            numComps++;
        }
        if( ComponentFlags & VF_Specular )
        {
            OutComponents[numComps] = FVertexComponent(CT_Color,FVF_Specular);
            numComps++;
        }
        if( ComponentFlags & VF_Tex1 )
        {
            OutComponents[numComps] = FVertexComponent(CT_Float2,FVF_TexCoord0);
            numComps++;
        }
        if( ComponentFlags & VF_Tex2 )
        {
            OutComponents[numComps] = FVertexComponent(CT_Float2,FVF_TexCoord1);
            numComps++;
        }
        return numComps;
	}

	virtual void GetStreamData(void* Dest)
	{
        appMemcpy( Dest, &ScratchBytes(0), ByteSize );
	}

	virtual void GetRawStreamData(void ** Dest, INT FirstVertex )
	{
		*Dest = NULL;
	}
};


//
//	FGL4MaterialStateStage
//
struct FGL4MaterialStateStage
{
	FGL4Texture*		Texture;
	DWORD				TextureAddressU,
						TextureAddressV,
						TextureAddressW;
    FLOAT               TextureMipLODBias; // sjs
	DWORD		 		ColorOp,
						AlphaOp;
	DWORD				ColorArg0,
						ColorArg1,
						ColorArg2,
						AlphaArg0,
						AlphaArg1,
						AlphaArg2,
						ResultArg;
	DWORD				ColorMod0,
						ColorMod1,
						ColorMod2,
						AlphaMod0,
						AlphaMod1,
						AlphaMod2;

	FLOAT				ColorScale,
						AlphaScale;

	DWORD				TexCoordIndex;
	DWORD				TexCoordCount;
	UBOOL				TextureTransformsEnabled;
	FMatrix				TextureTransformMatrix;

	DWORD				TexGenMode;
	UBOOL				TexGenProjected;
	UBOOL				UseTexGenMatrix;

	// The stage reads the lightmap (HandleLightmap_SP, HandleLighting_MP).
	UBOOL				IsLightmap;

	// The stage is the first of a layer (SetTerrainLayers).
	UBOOL				NewLayer;

	FGL4MaterialStateStage();
};

#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
