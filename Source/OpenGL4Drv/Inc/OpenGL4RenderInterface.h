/*=============================================================================
	OpenGL4RenderInterface.h: OpenGL4Drv's rendering interface (from OpenGLDrv's OpenGLRenderInterface.h).
	Copyright 2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Daniel Vogel
=============================================================================*/

#ifndef HEADER_OPENGL4RENDERINTERFACE
#define HEADER_OPENGL4RENDERINTERFACE

class UOpenGL4RenderDevice;


// !!! FIXME: a big round of applause for quailty GNU software!  --ryan.
#ifndef GL4_BUGGYINLINE
#ifdef __GNUC__
#define GL4_BUGGYINLINE
#else
#define GL4_BUGGYINLINE inline
#endif
#endif


//
//	FGL4ModifierInfo
//
struct FGL4ModifierInfo
{
	UBOOL				ModifyTextureTransforms;
	UBOOL				ModifyFramebufferBlending;
	UBOOL				ModifyColor;
	UBOOL				ModifyOpacity;

	// texture modifier
	FMatrix				Matrix;
	BYTE				TexCoordSource;
	BYTE				TexCoordCount;
	UBOOL				TexCoordProjected;

	// framebuffer blend modifier
    BYTE				FrameBufferBlending;
    UBOOL				ZWrite;
    UBOOL				ZTest;
    UBOOL				AlphaTest;
    UBOOL				TwoSided;
    BYTE				AlphaRef;

	// color modifier
	FColor				TFactorColor;
	UBOOL				AlphaBlend;

	// fallback info
	UMaterial*			BestFallbackPoint;

	// opacity modifier
	UMaterial*			Opacity;
	UBOOL				OpacityOverrideTexModifier;

	// Constructor
	FGL4ModifierInfo();

	// FGL4ModifierInfo interface
	void SetDetailTextureScale( FLOAT Scale );
};


//
//	FGL4MaterialState
//
class FGL4MaterialState
{
public:
	EGL4PixelShader		PixelShader;
	UBOOL				AlphaBlending;			// Alpha blending is enabled
	UBOOL				AlphaTest;				// Alpha test is enabled?
	BYTE				AlphaRef;				// If alpha testing, the value to compare against
	UBOOL				ZTest;					// Test zbuffer
	UBOOL				ZWrite;					// Write to zbuffer
	UBOOL				TwoSided;
	EFillMode			FillMode;				// Wireframe, flatshaded or solid
	FColor				TFactorColor;
	DWORD				SrcBlend,
						DestBlend;
	UBOOL				OverrideFogColor;
	FColor				OverriddenFogColor;
	UBOOL				PatchLighting;

	INT					StagesUsed;
	FGL4MaterialStateStage	Stages[8];

	INT	NumRefs;

	FGL4MaterialState();
};

//
//	FGL4MaterialStatePool
//

class FGL4MaterialStatePool
{
public:

	TArray<FGL4MaterialState*>	FreeStates;

	// Destructor.

	~FGL4MaterialStatePool()
	{
		for(INT StateIndex = 0;StateIndex < FreeStates.Num();StateIndex++)
			delete FreeStates(StateIndex);
	}

	// AllocateState

	FGL4MaterialState* AllocateState(FGL4MaterialState* DefaultState)
	{
		FGL4MaterialState*	Result;

		if(FreeStates.Num())
			Result = FreeStates.Pop();
		else
			Result = new(TEXT("GL4MaterialState")) FGL4MaterialState();

		if(DefaultState)
			appMemcpy(Result,DefaultState,sizeof(FGL4MaterialState));

		Result->NumRefs = 1;

		return Result;
	}

	// FreeState

	void FreeState(FGL4MaterialState* State)
	{
		FreeStates.AddItem(State);
	}
};

#define GL4_MAX_STATESTACKDEPTH 128

//
//	FGL4RenderInterface
//
class FGL4RenderInterface : public FRenderInterface
{
public:

	//
	// FGL4SavedState
	//
	class FGL4SavedState
	{
	public:

		INT						ViewportX,
								ViewportY,
								ViewportWidth,
								ViewportHeight;

		INT						ZBias;

		FMatrix					LocalToWorld;
		FMatrix					WorldToCamera;
		FMatrix					CameraToScreen;

		FGL4StreamDeclaration	Declarations[16];
		FGL4VertexStream*	Streams[16];
		INT						StreamStrides[16],
								NumStreams;

		FGL4IndexBuffer*		IndexBuffer;
		INT						IndexBufferBase;

		ECullMode				CullMode;

		UBOOL					UseDetailTexturing;
		UBOOL					UseDynamicLighting;
		UBOOL					UseStaticLighting;
		UBOOL					LightingModulate2X;
		UBOOL					LightingOnly;
		FGL4Texture*			Lightmap;
		FSphere					LitSphere;
		FColor					AmbientLightColor;

		struct FGL4LightState
		{
			UBOOL				Enabled,
								UseDirection;
			FPlane				Position,
								Direction,
								Diffuse;

			FLOAT				SpotOuter,		// the whole angle of a spot's outer cone
								ConstantAttenuation,
								LinearAttenuation,
								QuadraticAttenuation;
		} Lights[8];
	
		UBOOL					DistanceFogEnabled;
		FColor					DistanceFogColor;
		FLOAT					DistanceFogStart,
								DistanceFogEnd;

		UBOOL					ZWrite,
								ZTest;

		FGL4MaterialState*	MaterialPasses[8];
		INT						NumMaterialPasses;
		FGL4MaterialState*	CurrentMaterialState;

		UBOOL					OtherRenderTarget;
		GLuint					RenderTargetSurface;
		INT						RenderTargetHeight;

		FGL4SavedState();
	};

	// Deferred commit.
	DWORD						LightsDirty,
								MatricesDirty,
								ArraysDirty;
	
	// State stack stuff.
	FGL4SavedState			SavedStates[GL4_MAX_STATESTACKDEPTH];
	FGL4SavedState*			CurrentState;
	FGL4MaterialState		DefaultPass;
	INT							SavedStateIndex;

	FGL4MaterialStatePool	MaterialStatePool;


	// Variables.
	UOpenGL4RenderDevice*		RenDev;
	UViewport*					Viewport;

	EPrecacheMode				PrecacheMode;

	// The values of the programs' shared uniforms.
	FGL4TransformUniforms		Transforms;
	FGL4LightUniforms			Lights;
	FGL4Program*				CurrentProgram;		// a pass's own, not the general one

	// The texture coordinates of the current streams, as CommitStreams numbered them.
	INT							NumTexCoords,
								TexCoordSize[GL4_MAX_TEXCOORDS];

	// What the vertex attributes point at (CommitStreams).
	struct
	{
		INT						NumStreams,				// INDEX_NONE: not known
								FirstVertex;
		UBOOL					UseStaticLighting,
								UseDynamicLighting;
		GLuint					Buffers[16];
		INT						Strides[16];
		FGL4StreamDeclaration	Declarations[16];
	}							CommittedArrays;


	// Constructor.
	FGL4RenderInterface(UOpenGL4RenderDevice* InRenDev);

	// FRenderInterface interface.
	virtual void PushState();
	virtual void PopState();

	virtual UBOOL SetRenderTarget(FRenderTarget* RenderTarget);
	virtual void SetViewport(INT X,INT Y,INT Width,INT Height);
	virtual void Clear(UBOOL UseColor,FColor Color,UBOOL UseDepth,FLOAT Depth,UBOOL UseStencil,DWORD Stencil);

	virtual void PushHit(const BYTE* Data,INT Count);
	virtual void PopHit(INT Count,UBOOL Force);

	virtual void SetCullMode(ECullMode CullMode);

	virtual void SetAmbientLight(FColor Color);
	virtual void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* LightmapTexture, UBOOL LightingOnly, FSphere LitSphere );
	virtual void SetLight(INT LightIndex,FDynamicLight* Light,FLOAT Scale); // sjs
 
	virtual void SetNPatchTesselation( FLOAT Tesselation );
	virtual void SetDistanceFog(UBOOL Enable,FLOAT FogStart,FLOAT FogEnd,FColor Color);
	virtual void SetGlobalColor(FColor Color);
	
	virtual void SetTransform(ETransformType Type,const FMatrix& Matrix);

	virtual void SetMaterial(UMaterial* Material, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses);
	virtual void SetZBias(INT ZBias);
	virtual void SetStencilOp(ECompareFunction Test,DWORD Ref,DWORD Mask,EStencilOp FailOp,EStencilOp ZFailOp,EStencilOp PassOp,DWORD WriteMask);
	
	virtual void SetPrecacheMode( EPrecacheMode PrecacheMode );
	
	virtual INT  SetVertexStreams(EVertexShader Shader,FVertexStream** Streams,INT NumStreams);
	virtual INT  SetDynamicStream(EVertexShader Shader,FVertexStream* Stream);

	virtual INT  SetIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseVertexIndex);
	virtual INT  SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseVertexIndex);

	virtual void DrawPrimitive(EPrimitiveType PrimitiveType,INT FirstIndex,INT NumPrimitives,INT MinIndex,INT MaxIndex);

    // sjs ---
	virtual int LockDynBuffer(BYTE** pOutBuffer, int numVerts, int stride, DWORD componentFlags);
	virtual int UnlockDynBuffer( void );
	virtual void DrawDynQuads(INT NumPrimitives);
	virtual void DrawQuads(INT FirstVertex, INT NumPrimitives);
    // --- sjs

	// FGL4RenderInterface interface.
	void Locked( UViewport* InViewport, BYTE* InHitData,INT* InHitSize);
	void Unlocked();

private:
	void SetMaterialBlending( FGL4MaterialState* NewMaterialState );
	UBOOL SetProgram( FGL4MaterialState* State );
	void ApplyCullMode( ECullMode CullMode );

	// 0 while the render target could not be made: nothing is drawn.
	UBOOL CanDraw() { return !CurrentState->OtherRenderTarget || CurrentState->RenderTargetSurface; }

	FGL4Texture* CacheTexture(FBaseTexture* Texture);
		
	// Deferred stuff.
	void CommitLights();
	void CommitStreams( INT FirstVertex );
	void CommitMatrices();

	// Various material handlers
	UBOOL SetShaderMaterial( UShader* InShader, FGL4ModifierInfo InModifierInfo, FString* ErrorString, UMaterial** ErrorMaterial );
	UBOOL SetSimpleMaterial( UMaterial* InMaterial, FGL4ModifierInfo InModifierInfo, FString* ErrorString, UMaterial** ErrorMaterial );
	UBOOL SetParticleMaterial( UParticleMaterial* InParticleMaterial, FGL4ModifierInfo InModifierInfo, FString* ErrorString, UMaterial** ErrorMaterial );
	void SetTerrainLayers( TArray<FTerrainMaterialLayer>& Layers, UBOOL FirstPass );
	UBOOL SetTerrainMaterial( UTerrainMaterial* InTerrainMaterial, FGL4ModifierInfo InModifierInfo, FString* ErrorString, UMaterial** ErrorMaterial );
	UBOOL SetProjectorMaterial( UProjectorMaterial* ProjectorMaterial, FGL4ModifierInfo InModifierInfo, FString* ErrorString, UMaterial** ErrorMaterial );
	void  SetLightingOnlyMaterial();

	// Helpers
	GL4_BUGGYINLINE UBOOL HandleCombinedMaterial( UMaterial* InMaterial, INT& PassesUsed, INT& StagesUsed, FGL4ModifierInfo ModifierInfo, UBOOL InvertOutputAlpha=0, FString* ErrorString=NULL, UMaterial** ErrorMaterial=NULL );
	GL4_BUGGYINLINE void  SetShaderBitmap( FGL4MaterialStateStage& Stage, UBitmapMaterial* BitmapMaterial );
	inline void  HandleOpacityBitmap( FGL4MaterialStateStage& Stage, UBitmapMaterial* Bitmap, UBOOL ModulateAlpha=0 );
	inline void  HandleVertexOpacity( FGL4MaterialStateStage& Stage, UVertexColor* VertexColor );
	inline void  HandleSpecular_SP( FGL4MaterialStateStage& Stage, UBitmapMaterial* Bitmap, UBOOL UseSpecularity, UBOOL UseConstantSpecularity, UBOOL ModulateSpecular2X ); // sjs
	inline void  HandleSelfIllumination_SP( FGL4MaterialStateStage& Stage, UBitmapMaterial* Bitmap );
	inline void  HandleLighting_MP( FGL4MaterialStateStage& Stage, FGL4Texture* Lightmap, UBOOL UseDiffuse );
	inline void  HandleLightmap_SP( FGL4MaterialStateStage& Stage, FGL4Texture* Lightmap );
	inline void  HandleDiffuse_Patch( FGL4MaterialStateStage& Stage, UBOOL Modulate2X = 0 );
	inline void  HandleDiffuse_SP( FGL4MaterialStateStage& Stage );
	inline void  HandleDiffuse_Stage( FGL4MaterialStateStage& Stage, UBOOL Modulate2X = 0 );
	inline void  HandleDetail( UBitmapMaterial* DetailBitmap, INT& PassesUsed, INT& StagesUsed, FGL4ModifierInfo InModifierInfo, UBOOL SinglePassOnly=0 );
	inline void	 HandleTFactor_SP( FGL4MaterialStateStage& Stage );
	inline void  HandleTFactor_Patch( FGL4MaterialStateStage& Stage );
	GL4_BUGGYINLINE void  ApplyTexModifier( FGL4MaterialStateStage& Stage, FGL4ModifierInfo* ModifierInfo );
	inline void  ApplyFinalBlend( FGL4ModifierInfo* InModifierInfo );};

/*----------------------------------------------------------------------------
	CheckMaterial.
----------------------------------------------------------------------------*/

// Faster material type checking. It uses bit mask comparisons rather than 
// directly using Cast<>(). If the material does not have a valid render hint 
// set, it will use Cast<>() to resolve it. If you can guarantee that each 
// material type will have a bitmask set, you can remove the fallback for 
// improved performance.
template<class TYPE,DWORD MaterialType> FORCEINLINE TYPE* GL4MaterialCast(UMaterial* Material)
{
	if (Material == NULL) return NULL;
	// First check the material type hint for a match. If that fails,
	// check to see if this is an unregistered type. If it is, use the
	// fallback Cast<>() method to determine type. If not just fail.
	return Material->MaterialType & MaterialType ? (TYPE*)Material :
	Material->MaterialType == 0 ? Cast<TYPE>(Material) : NULL;
}

//
// GL4_CHECKFALLBACK - return the Fallback material if it's decided we should use it.
//
#define GL4_CHECKFALLBACK( InMaterial )		\
			(UseFallbacks && InMaterial ? InMaterial->CheckFallback() : InMaterial)

//
// Attempt to cast a material/modifier chain to the appropriate class.
// If the chain ends with a material of the specfied class, remember any 
// modifier info along the way.
//
template<class C,DWORD MaterialType> C* GL4CheckMaterial(FGL4RenderInterface* RI, UMaterial* InMaterial, FGL4ModifierInfo* ModifierInfo=NULL, UBOOL UseFallbacks=0)
{
	C* Material = GL4MaterialCast<C,MaterialType>(GL4_CHECKFALLBACK(InMaterial));
	if( Material )
		return Material;

	// See if we have a chain of Modifiers eventually pointing to material of class C
	UModifier* Modifier = GL4MaterialCast<UModifier,MT_Modifier>(GL4_CHECKFALLBACK(InMaterial));
	while( Modifier )
	{
		Material = GL4MaterialCast<C,MaterialType>(GL4_CHECKFALLBACK(Modifier->Material));
		Modifier = GL4MaterialCast<UModifier,MT_Modifier>(GL4_CHECKFALLBACK(Modifier->Material));
	}

	// If we have a C, go through the Modifier list and combine the matrices for any TexModifiers.
	if( Material && ModifierInfo )
	{
		UBOOL NeedSource = 1;
		Modifier = GL4MaterialCast<UModifier,MT_Modifier>(GL4_CHECKFALLBACK(InMaterial));
		while( Modifier )
		{
			// Remember the most specific fallback we see.
			if( Modifier->HasFallback() && UseFallbacks )
				ModifierInfo->BestFallbackPoint = Modifier;

			// Check for TexModifier.
			UTexModifier* TexModifier = GL4MaterialCast<UTexModifier,MT_TexModifier>(Modifier);
			if( TexModifier )
			{
				FMatrix* TexMatrix = TexModifier->GetMatrix(RI->Viewport->Actor->Level->TimeSeconds);
				if( TexMatrix )
				{
					ModifierInfo->ModifyTextureTransforms = 1;
					ModifierInfo->Matrix *= *TexMatrix;
				}
				// Locate the first non-passthrough texture coordinate source.
				if( NeedSource && TexModifier->TexCoordSource!=TCS_NoChange )
				{
					ModifierInfo->ModifyTextureTransforms = 1;
					ModifierInfo->TexCoordSource	= TexModifier->TexCoordSource;
					ModifierInfo->TexCoordCount		= TexModifier->TexCoordCount;
					ModifierInfo->TexCoordProjected	= TexModifier->TexCoordProjected;
					NeedSource = 0;
				}
			}

			// Check for FinalBlend modifier.
			UFinalBlend* FinalBlend = GL4MaterialCast<UFinalBlend,MT_FinalBlend>(Modifier);
			if( FinalBlend ) 	
			{
				ModifierInfo->ModifyFramebufferBlending = 1;

				ModifierInfo->FrameBufferBlending	= FinalBlend->FrameBufferBlending;
				ModifierInfo->ZWrite				= FinalBlend->ZWrite;
				ModifierInfo->ZTest					= FinalBlend->ZTest;
				ModifierInfo->AlphaTest				= FinalBlend->AlphaTest;
				ModifierInfo->TwoSided				= FinalBlend->TwoSided;
				ModifierInfo->AlphaRef				= FinalBlend->AlphaRef;
			}

			// Check for ColorModifier modifier.
			UColorModifier* ColorModifier = GL4MaterialCast<UColorModifier,MT_ColorModifier>(Modifier);
			if( ColorModifier )
			{
				ModifierInfo->ModifyColor	= 1;

				ModifierInfo->AlphaBlend	|= ColorModifier->AlphaBlend;
				ModifierInfo->TwoSided		|= ColorModifier->RenderTwoSided;
				ModifierInfo->TFactorColor	= ColorModifier->Color;
			}

			// Check for an OpacityModifier modifier.
			UOpacityModifier* OpacityModifier = GL4MaterialCast<UOpacityModifier,MT_OpacityModifier>(Modifier);
			if( OpacityModifier )
			{
				ModifierInfo->ModifyOpacity = 1;
				ModifierInfo->Opacity = OpacityModifier->Opacity;
				ModifierInfo->OpacityOverrideTexModifier = OpacityModifier->bOverrideTexModifier;			
			}

			// Move to the next modifier in the chain
			Modifier = GL4MaterialCast<UModifier,MT_Modifier>(GL4_CHECKFALLBACK(Modifier->Material));
		}
	}

	return Material;
}

#endif
