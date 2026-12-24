/*=============================================================================
	OpenGL4RenderInterface.cpp: OpenGL4Drv's rendering interface (from OpenGLDrv's OpenGLRenderInterface.cpp).
	Copyright 2002 Epic Games, Inc. All Rights Reserved.

	Revision history:
	* Created by Daniel Vogel
=============================================================================*/

#include "OpenGL4Drv.h"

//
//	FGL4RenderInterface::FGL4RenderInterface
//
FGL4RenderInterface::FGL4RenderInterface(UOpenGL4RenderDevice* InRenDev)
{
	guard(FGL4RenderInterface::FGL4RenderInterface);
	
	RenDev			= InRenDev;
	Viewport		= NULL;
	PrecacheMode	= PRECACHE_All;

	LightsDirty		= 0;
	MatricesDirty	= 0;
	ArraysDirty		= 0;

	Transforms.Revision	= 0;
	Lights.Revision		= 0;
	CurrentProgram		= NULL;
	NumTexCoords		= 0;
	CommittedArrays.NumStreams = INDEX_NONE;

	SavedStateIndex	= 0;
	CurrentState	= &SavedStates[SavedStateIndex];

	unguard;
}


//
//	FGL4RenderInterface::PushState
//
void FGL4RenderInterface::PushState()
{
	guard(FGL4RenderInterface::PushState);
	
	// Push matrices and assorted state.
	check(SavedStateIndex+1 < GL4_MAX_STATESTACKDEPTH);

	CurrentState = &SavedStates[SavedStateIndex+1];
	appMemcpy( CurrentState, &SavedStates[SavedStateIndex], sizeof(FGL4SavedState) );
	SavedStateIndex++;

	// Every pass there is, not NumMaterialPasses: a texture may draw (a scripted one) while SetMaterial builds them.
	for(INT PassIndex = 0;PassIndex < ARRAY_COUNT(CurrentState->MaterialPasses) && CurrentState->MaterialPasses[PassIndex];PassIndex++)
		CurrentState->MaterialPasses[PassIndex]->NumRefs++;

	unguard;
}


//
//	FGL4RenderInterface::PopState
//
void FGL4RenderInterface::PopState()
{
	guard(FGL4RenderInterface::PopState);

	if( SavedStateIndex == 0 )
		appErrorf(TEXT("PopState stack underflow"));

	FGL4SavedState& OldState	= SavedStates[SavedStateIndex--];
	CurrentState				= &SavedStates[SavedStateIndex];

	const UBOOL NewTarget = OldState.RenderTargetSurface != CurrentState->RenderTargetSurface;
	if( NewTarget )
	{
		RenDev->BindFramebuffer( CurrentState->RenderTargetSurface );
		if( GHackNoDepthTestRenderTarget )
			GL4.Enable( GL_DEPTH_TEST );
		GHackNoDepthTestRenderTarget = 0;
	}
	if( NewTarget
	||	OldState.ViewportX		!= CurrentState->ViewportX
	||	OldState.ViewportY		!= CurrentState->ViewportY
	||	OldState.ViewportWidth	!= CurrentState->ViewportWidth
	||	OldState.ViewportHeight	!= CurrentState->ViewportHeight )
		SetViewport( CurrentState->ViewportX, CurrentState->ViewportY, CurrentState->ViewportWidth, CurrentState->ViewportHeight );
	if( OldState.ZBias != CurrentState->ZBias )
		SetZBias( CurrentState->ZBias );
	ApplyCullMode( CurrentState->CullMode );
	RenDev->SetDepthMask( CurrentState->ZWrite );

	// Release the popped state's passes.
	for( INT PassIndex=0; PassIndex<ARRAY_COUNT(OldState.MaterialPasses) && OldState.MaterialPasses[PassIndex]; PassIndex++ )
	{
		if( --OldState.MaterialPasses[PassIndex]->NumRefs == 0 )
			MaterialStatePool.FreeState( OldState.MaterialPasses[PassIndex] );
		OldState.MaterialPasses[PassIndex] = NULL;
	}

	CurrentState->CurrentMaterialState = NULL;
	LightsDirty = MatricesDirty = ArraysDirty = 1;

	unguard;
}

//
//	FGL4RenderInterface::SetRenderTarget
//
UBOOL FGL4RenderInterface::SetRenderTarget(FRenderTarget* RenderTarget)
{
	guard(FGL4RenderInterface::SetRenderTarget);

	// Without render targets this "succeeds" and nothing is drawn.
	if( !RenDev->UseRenderTargets )
	{
		CurrentState->OtherRenderTarget = 1;
		return 1;
	}

	FGL4Texture* Texture = CacheTexture( RenderTarget );
	if( !Texture->RenderTargetSurface )
		return 0;

	if( CurrentState->RenderTargetSurface != Texture->RenderTargetSurface )
	{
		CurrentState->OtherRenderTarget		= 1;
		CurrentState->RenderTargetSurface	= Texture->RenderTargetSurface;
		CurrentState->RenderTargetHeight	= Texture->CachedHeight;
		RenDev->BindFramebuffer( Texture->RenderTargetSurface );
		if( GHackNoDepthTestRenderTarget )
			GL4.Disable( GL_DEPTH_TEST );
		SetViewport( 0, 0, Texture->CachedWidth, Texture->CachedHeight );
	}

	return 1;

	unguard;
}

//
//	FGL4RenderInterface::SetViewport
//
void FGL4RenderInterface::SetViewport(INT X,INT Y,INT Width,INT Height)
{
	guard(FGL4RenderInterface::SetViewport);

	if( !CanDraw() )
		return;

	// The GL counts from the bottom of the surface that is drawn to.
	INT SurfaceHeight = CurrentState->RenderTargetSurface ? CurrentState->RenderTargetHeight
					  : RenDev->LockedViewport ? RenDev->LockedHeight : Y + Height;
	GL4.Viewport( X, SurfaceHeight - Y - Height, Width, Height );
	GL4.Scissor( X, SurfaceHeight - Y - Height, Width, Height );

	CurrentState->ViewportX			= X;
	CurrentState->ViewportY			= Y;
	CurrentState->ViewportWidth		= Width;
	CurrentState->ViewportHeight	= Height;

	unguard;
}

//
//	FGL4RenderInterface::Clear
//
void FGL4RenderInterface::Clear(UBOOL UseColor,FColor Color,UBOOL UseDepth,FLOAT Depth,UBOOL UseStencil,DWORD Stencil)
{
	guard(FGL4RenderInterface::Clear);

	if( !CanDraw() )
		return;

	GLbitfield ClearFlags = 0;
	if( UseColor )
	{
		GL4.ClearColor( Color.R / 255.f, Color.G / 255.f, Color.B / 255.f, Color.A / 255.f );
		ClearFlags |= GL_COLOR_BUFFER_BIT;
	}
	if( UseDepth )
	{
		// A clear writes depth only with the depth mask on.
		RenDev->SetDepthMask( 1 );
		GL4.ClearDepthf( Depth );
		ClearFlags |= GL_DEPTH_BUFFER_BIT;
	}
	GL4.Clear( ClearFlags );
	if( UseDepth )
		RenDev->SetDepthMask( CurrentState->ZWrite );

	unguard;
}

void FGL4RenderInterface::PushHit(const BYTE* Data,INT Count)
{
}

void FGL4RenderInterface::PopHit(INT Count,UBOOL Force)
{
}

//
//	FGL4RenderInterface::SetCullMode
//
void FGL4RenderInterface::SetCullMode(ECullMode CullMode)
{
	CurrentState->CullMode = CullMode;
	ApplyCullMode( CullMode );
}

void FGL4RenderInterface::ApplyCullMode(ECullMode CullMode)
{
	guard(FGL4RenderInterface::ApplyCullMode);

	RenDev->SetCullFace( CullMode == CM_None ? 0 : CullMode == CM_CW ? GL_BACK : GL_FRONT );

	unguard;
}

//
//	FGL4RenderInterface::SetAmbientLight
//
void FGL4RenderInterface::SetAmbientLight(FColor Color)
{
	CurrentState->AmbientLightColor = Color;
	LightsDirty						= 1;
}

//
//	FGL4RenderInterface::EnableLighting
//
void FGL4RenderInterface::EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* LightmapTexture, UBOOL LightingOnly, FSphere LitSphere )
{
	guard(FGL4RenderInterface::EnableLighting);

	CurrentState->Lightmap				= CacheTexture( LightmapTexture );
	CurrentState->LightingOnly			= LightingOnly;
	CurrentState->UseDynamicLighting	= UseDynamic;
	CurrentState->UseStaticLighting		= UseStatic;
	CurrentState->LightingModulate2X	= Modulate2X;
	CurrentState->LitSphere				= LitSphere;

	LightsDirty							= 1;
	ArraysDirty							= 1;	// the vertex color is on or off with the lighting

	unguard;
}

//
//	UnrealAttenuation
//
static FLOAT UnrealAttenuation(FLOAT Distance,FLOAT Radius)
{
	if(Distance <= Radius)
	{
		FLOAT	A = Distance / Radius,					// Unreal's lighting model.
				B = (2 * A * A * A - 3 * A * A + 1);

		return B / A * A * 2.0f;
	}
	else
		return 0.0f;
}

//
//	FGL4RenderInterface::SetLight
//
void FGL4RenderInterface::SetLight(INT LightIndex,FDynamicLight* Light,FLOAT Scale)
{
	guard(FGL4RenderInterface::SetLight);

	if( LightIndex < 8 )
	{
		if(Light)
		{
			CurrentState->Lights[LightIndex].Enabled		= 1;
			CurrentState->Lights[LightIndex].UseDirection	= 0;

			FPlane Diffuse = FPlane
			(
				Light->Color.X * Light->Alpha * Scale,
				Light->Color.Y * Light->Alpha * Scale,
				Light->Color.Z * Light->Alpha * Scale,
				1.0f
			);

			if(Light->Actor && Light->Actor->LightEffect == LE_Sunlight) // gam
			{
				//!!FUDGE FACTOR
				Diffuse.X *= 2.25f; Diffuse.Y *= 2.25f; Diffuse.Z *= 2.25f;

				CurrentState->Lights[LightIndex].Position = -Light->Direction;


				CurrentState->Lights[LightIndex].ConstantAttenuation	= 1.0f;
				CurrentState->Lights[LightIndex].LinearAttenuation		= 0.0f;
				CurrentState->Lights[LightIndex].QuadraticAttenuation	= 0.0f;

				CurrentState->Lights[LightIndex].Diffuse				= Diffuse;
			}
			else if(Light->Actor && Light->Actor->LightEffect == LE_QuadraticNonIncidence || CurrentState->LitSphere.W == -1.0f ) // sjs
			{
				CurrentState->Lights[LightIndex].Position				= Light->Position;
				CurrentState->Lights[LightIndex].Position.W				= 1.0f;


				CurrentState->Lights[LightIndex].ConstantAttenuation	= 0.0f;
				CurrentState->Lights[LightIndex].LinearAttenuation		= 0.0f;
				CurrentState->Lights[LightIndex].QuadraticAttenuation	= 8.0f / Square(Light->Radius);

				CurrentState->Lights[LightIndex].Diffuse				= Diffuse;
			}
			else
			{
				//!!FUDGE FACTOR
				Diffuse.X *= 1.25f; Diffuse.Y *= 1.25f; Diffuse.Z *= 1.25f;

				CurrentState->Lights[LightIndex].Position				= Light->Position;
				CurrentState->Lights[LightIndex].Position.W				= 1.0f;
		
				if(Light->Actor && ( Light->Actor->LightEffect == LE_StaticSpot || Light->Actor->LightEffect == LE_Spotlight) ) // gam
				{
					CurrentState->Lights[LightIndex].UseDirection		= 1;
					CurrentState->Lights[LightIndex].Direction			= Light->Direction;
			
					// D3D9Drv's outer cone.
					CurrentState->Lights[LightIndex].SpotOuter			= 1.15f * appAcos( Square( 1.f - Light->Actor->LightCone / 256.f ) );
				}

				// Attempt to approximate Unreal's light attenuation using the provided attenuation factors.
				// This is REALLY limited by OpenGL & D3D forcing positive attenuation factors. :(
				FLOAT		CenterDistance = Max(0.1f,(CurrentState->LitSphere - Light->Position).Size()),
							MaxDistance = Clamp(CenterDistance + CurrentState->LitSphere.W,Light->Radius * 0.05f,Light->Radius * 0.9f),
							MinDistance = Clamp(CenterDistance - CurrentState->LitSphere.W,Light->Radius * 0.1f,Light->Radius * 0.95f),
							MinAttenuation = 1.0f / UnrealAttenuation(MinDistance,Light->Radius),
							MaxAttenuation = 1.0f / UnrealAttenuation(MaxDistance,Light->Radius);

				if( Abs(MinAttenuation - MaxAttenuation) < SMALL_NUMBER )
				{
					CurrentState->Lights[LightIndex].ConstantAttenuation	= MinAttenuation;
					CurrentState->Lights[LightIndex].LinearAttenuation		= 0.0f;
				}
				else
				{
					FLOAT ConstantAttenuation = Max(0.01f,MinAttenuation - (MaxAttenuation - MinAttenuation) / (MaxDistance - MinDistance) * MinDistance);
					CurrentState->Lights[LightIndex].ConstantAttenuation	= ConstantAttenuation;
					CurrentState->Lights[LightIndex].LinearAttenuation		= Max(0.0f,(MinAttenuation - ConstantAttenuation) / MinDistance);
				}

				CurrentState->Lights[LightIndex].QuadraticAttenuation = 0.f;

                if( Light->Actor && ( Light->Actor->LightEffect == LE_Negative ) ) // sjs, gam
                {
                    Diffuse.X *= -1.0f;
                    Diffuse.Y *= -1.0f;
                    Diffuse.Z *= -1.0f;
                }

				CurrentState->Lights[LightIndex].Diffuse = Diffuse;
			}
		}
		else
			CurrentState->Lights[LightIndex].Enabled = 0;
	}

	LightsDirty = 1;

	unguard;
}
 

void FGL4RenderInterface::SetNPatchTesselation( FLOAT Tesselation )
{
}

//
//	FGL4RenderInterface::SetDistanceFog
//
void FGL4RenderInterface::SetDistanceFog(UBOOL Enable,FLOAT FogStart,FLOAT FogEnd,FColor Color)
{
	if( Abs(FogStart - FogEnd) < 1.f )
		FogStart = Max( 0.f, FogEnd - 1.f );

	CurrentState->DistanceFogEnabled	= Enable;
	CurrentState->DistanceFogColor		= Color;
	CurrentState->DistanceFogStart		= FogStart;
	CurrentState->DistanceFogEnd		= FogEnd;
}

//
//	FGL4RenderInterface::SetGlobalColor
//
void FGL4RenderInterface::SetGlobalColor(FColor Color)
{
	CurrentState->MaterialPasses[CurrentState->NumMaterialPasses-1]->TFactorColor = Color;
}

//
//	FGL4RenderInterface::SetTransform
//
void FGL4RenderInterface::SetTransform(ETransformType Type,const FMatrix& Matrix)
{
	guard(FGL4RenderInterface::SetTransform);

	switch( Type )
	{
	case TT_LocalToWorld:
		CurrentState->LocalToWorld	 = Matrix;
		break;
	case TT_WorldToCamera:
		CurrentState->WorldToCamera	 = Matrix;
		LightsDirty					 = 1;
		break;
	case TT_CameraToScreen:
		CurrentState->CameraToScreen = Matrix;
		break;
	}
	MatricesDirty = 1;

	unguard;
}

//
//	FGL4RenderInterface::SetMaterialBlending - the GL state of a pass; its texture stages are the program's.
//
void FGL4RenderInterface::SetMaterialBlending( FGL4MaterialState* State )
{
	guard(FGL4RenderInterface::SetMaterialBlending);

	if( CurrentState->CurrentMaterialState == State )
		return;

	RenDev->SetDepthFunc( State->ZTest ? GL_LEQUAL : GL_ALWAYS );
	RenDev->SetDepthMask( State->ZWrite );
	ApplyCullMode( State->TwoSided ? CM_None : CurrentState->CullMode );
	RenDev->SetBlendFunc( State->SrcBlend, State->DestBlend );

	CurrentState->ZTest		= State->ZTest;
	CurrentState->ZWrite	= State->ZWrite;

	for( INT s=0; s<State->StagesUsed; s++ )
	{
		const FGL4MaterialStateStage& Stage = State->Stages[s];
		if( Stage.Texture )
		{
			if( Stage.Texture->IsCubemap )
			{
				RenDev->UseTexture( GL4_MAX_STAGES + s, GL_TEXTURE_CUBE_MAP, Stage.Texture->TextureID );
				RenDev->BindSampler( GL4_MAX_STAGES + s, Stage.Texture->HasMips, 0, 1, 1 );
				continue;
			}
			RenDev->UseTexture( s, GL_TEXTURE_2D, Stage.Texture->TextureID );
			RenDev->BindSampler( s, Stage.Texture->HasMips, Stage.Texture->HasMips || Stage.Texture->RenderTargetSurface, Stage.TextureAddressU == GL_CLAMP_TO_EDGE, Stage.TextureAddressV == GL_CLAMP_TO_EDGE );
		}
		else
		{
			RenDev->UseTexture( s, GL_TEXTURE_2D, RenDev->NullTextureID );
			RenDev->BindSampler( s, 0, 0, 1, 1 );
		}
	}

	CurrentState->CurrentMaterialState = State;

	unguard;
}

//
//	FGL4RenderInterface::SetProgram - makes the program of a pass current, with its uniforms; 0 without one.
//
UBOOL FGL4RenderInterface::SetProgram( FGL4MaterialState* State )
{
	guard(FGL4RenderInterface::SetProgram);

	FGL4ProgramKey		Key;
	FGL4PassUniforms	Values;
	appMemzero( &Key, sizeof(Key) );

	Key.NumStages	= State->StagesUsed;
	Key.PixelShader	= State->PixelShader;
	Key.Lighting	= CurrentState->UseDynamicLighting ? 1 : 0;
	Key.Fog			= CurrentState->DistanceFogEnabled ? 1 : 0;
	Key.AlphaTest	= State->AlphaTest ? 1 : 0;

	Values.TFactor	= State->TFactorColor.Plane();
	Values.FogColor	= (State->OverrideFogColor ? State->OverriddenFogColor : CurrentState->DistanceFogColor).Plane();
	Values.FogRange	= FPlane( CurrentState->DistanceFogEnd, Key.Fog ? 1.f / (CurrentState->DistanceFogEnd - CurrentState->DistanceFogStart) : 0.f, 0.f, 0.f );
	Values.AlphaRef	= State->AlphaRef / 255.f;

	for( INT s=0; s<State->StagesUsed; s++ )
	{
		const FGL4MaterialStateStage&	Stage	= State->Stages[s];
		FGL4StageKey&					StageKey= Key.Stages[s];
		FMatrix&						Matrix	= Values.TexMatrix[s];

		if( State->PixelShader == GL4PS_None || State->PixelShader == GL4PS_Layers )
		{
			StageKey.ColorOp	= Stage.ColorOp;
			StageKey.AlphaOp	= Stage.AlphaOp;
			StageKey.ColorScale	= (BYTE)appRound( Stage.ColorScale );
			StageKey.AlphaScale	= (BYTE)appRound( Stage.AlphaScale );
			const DWORD ColorSource[3]	= { Stage.ColorArg1, Stage.ColorArg2, Stage.ColorArg0 },
						ColorOperand[3]	= { Stage.ColorMod1, Stage.ColorMod2, Stage.ColorMod0 },
						AlphaSource[3]	= { Stage.AlphaArg1, Stage.AlphaArg2, Stage.AlphaArg0 },
						AlphaOperand[3]	= { Stage.AlphaMod1, Stage.AlphaMod2, Stage.AlphaMod0 };
			// Only what the operation reads, so that equal passes have equal keys.
			for( INT i=0; i<GL4NumArguments(Stage.ColorOp); i++ )
			{
				StageKey.ColorSource[i]		= ColorSource[i];
				StageKey.ColorOperand[i]	= ColorOperand[i];
			}
			for( INT i=0; i<GL4NumArguments(Stage.AlphaOp); i++ )
			{
				StageKey.AlphaSource[i]		= AlphaSource[i];
				StageKey.AlphaOperand[i]	= AlphaOperand[i];
			}
		}
		StageKey.Target		= Stage.Texture && Stage.Texture->IsCubemap ? GL4T_Cube : GL4T_2D;
		StageKey.Bicubic	= Stage.IsLightmap && RenDev->UseBicubicLightmaps && Stage.Texture && StageKey.Target == GL4T_2D;
		StageKey.Projected	= Stage.TexGenProjected ? (Stage.TexCoordCount == TCN_4DCoords ? 4 : 3) : 0;
		StageKey.NewLayer	= State->PixelShader == GL4PS_Layers && Stage.NewLayer;
		Values.LodBias[s]	= Stage.TextureMipLODBias;

		switch( Stage.TexGenMode )
		{
		case TCS_WorldCoords:
			StageKey.CoordSource	= GL4CS_Position;
			StageKey.HasMatrix		= 1;
			Matrix = Stage.UseTexGenMatrix ? CurrentState->LocalToWorld * Stage.TextureTransformMatrix : CurrentState->LocalToWorld;
			break;
		case TCS_CameraCoords:
			StageKey.CoordSource	= GL4CS_Position;
			StageKey.HasMatrix		= 1;
			Matrix = Stage.UseTexGenMatrix ? Transforms.LocalToCamera * Stage.TextureTransformMatrix : Transforms.LocalToCamera;
			break;
		case TCS_WorldEnvMapCoords:
			// The transpose turns the camera's rotation back.
			StageKey.CoordSource	= GL4CS_Reflection;
			StageKey.HasMatrix		= 1;
			Matrix = Stage.UseTexGenMatrix ? CurrentState->WorldToCamera * Stage.TextureTransformMatrix : CurrentState->WorldToCamera;
			Matrix = Matrix.Transpose();
			break;
		case TCS_CameraEnvMapCoords:
		case TCS_ProjectorCoords:
			StageKey.CoordSource	= Stage.TexGenMode == TCS_ProjectorCoords ? GL4CS_Normal : GL4CS_Reflection;
			StageKey.HasMatrix		= Stage.UseTexGenMatrix ? 1 : 0;
			Matrix = Stage.UseTexGenMatrix ? Stage.TextureTransformMatrix : FMatrix::Identity;
			break;
		default:
			{
				const INT Stream = Stage.TexCoordIndex <= TCS_Stream7 ? (INT)Stage.TexCoordIndex : 0;
				if( Stream < NumTexCoords )
				{
					StageKey.CoordSource	= GL4CS_Stream;
					StageKey.CoordStream	= Stream;
					StageKey.CoordSize		= TexCoordSize[Stream];
				}
				StageKey.HasMatrix	= Stage.TextureTransformsEnabled ? 1 : 0;
				Matrix				= Stage.TextureTransformsEnabled ? Stage.TextureTransformMatrix : FMatrix::Identity;
				// Dividing a two-component coordinate needs the matrix's third column.
				if( !StageKey.HasMatrix )
					StageKey.Projected = 0;
			}
		}
	}

	FGL4Program* Program = CurrentProgram;
	if( !Program || appMemcmp( &Program->Key, &Key, sizeof(Key) ) != 0 )
	{
		Program = RenDev->Programs.Find( RenDev, Key );
		if( !Program )
			return 0;
		CurrentProgram = Program == RenDev->Programs.General ? NULL : Program;
	}

	RenDev->UseProgram( Program->Program );
	if( Program == RenDev->Programs.General )
	{
		// It has a 2D and a cube sampler for every stage: the ones the pass does not use read nothing, and
		// hold no texture that is drawn to (WebGL refuses such a draw).
		Program->SetKey( Key );
		for( INT s=0; s<GL4_MAX_STAGES; s++ )
		{
			const UBOOL IsUsed = s < Key.NumStages, IsCube = Key.Stages[s].Target == GL4T_Cube;
			if( !IsUsed || IsCube )
				RenDev->UseTexture( s, GL_TEXTURE_2D, RenDev->NullTextureID );
			if( !IsUsed || !IsCube )
				RenDev->UseTexture( GL4_MAX_STAGES + s, GL_TEXTURE_CUBE_MAP, RenDev->NullCubeID );
		}
		// The bindings above are not the next pass's, unless it sets them.
		CurrentState->CurrentMaterialState = NULL;
	}
	Program->SetTransforms( Transforms );
	Program->SetLights( Lights );
	Program->SetPass( Values );
	return 1;

	unguard;
}

//
//	FGL4RenderInterface::SetMaterial
//
void FGL4RenderInterface::SetMaterial(UMaterial* InMaterial, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses)
{
	guard(FGL4RenderInterface::SetMaterial);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	// Release old material state.
	for(INT PassIndex = 0;CurrentState->MaterialPasses[PassIndex];PassIndex++)
	{
		if(--CurrentState->MaterialPasses[PassIndex]->NumRefs == 0)
			MaterialStatePool.FreeState(CurrentState->MaterialPasses[PassIndex]);

		CurrentState->MaterialPasses[PassIndex] = NULL;
	}

	// Set default texture if Material is NULL
	if( !InMaterial || (PrecacheMode == PRECACHE_VertexBuffers) )
		InMaterial = Cast<UMaterial>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;

	// Initialized default state.
	CurrentState->MaterialPasses[0] = MaterialStatePool.AllocateState(&DefaultPass);
	CurrentState->NumMaterialPasses = 1;

	// Check for circular material references
	if( GIsEditor )
	{
		static TArray<UMaterial*> History;
		History.Empty();
		if( !InMaterial->CheckCircularReferences(History) )
		{
			INT ErrorIndex = History.Num()-1;
			if( ErrorIndex >= 0 )
			{
				if( ErrorMaterial ) *ErrorMaterial = History(ErrorIndex);
				if( ErrorMaterial ) *ErrorString   = FString::Printf(TEXT("Circular material reference in %s"), History(ErrorIndex)->GetName() );
			}

			// Set null state
			return;
		}
	}

	if( CurrentState->LightingOnly )
	{
		SetLightingOnlyMaterial();
	}
	else
	{
		UBOOL UseFallbacks = !(Viewport->Actor->ShowFlags & SHOW_NoFallbackMaterials);

		// Keep going until we have an renderable material, using fallbacks where necessary.
		for(;;)
		{
		    // Check material type, stripping off and processing final modifiers.
		    FGL4ModifierInfo	ModifierInfo;
		    UShader*			Shader;
		    UBitmapMaterial*	BitmapMaterial;
		    UConstantMaterial*	ConstantMaterial;
		    UCombiner*			Combiner;
		    UParticleMaterial*	ParticleMaterial;
		    UTerrainMaterial*	TerrainMaterial;
			UProjectorMaterial*	ProjectorMaterial;
		    UMaterial*			NonModifier;
    
			// Notify material it's being set.
			InMaterial->CheckFallback()->PreSetMaterial( Viewport->Actor->Level->TimeSeconds );

		    UBOOL Result = 0;
		    if( (NonModifier=Shader=GL4CheckMaterial<UShader,MT_Shader>(this, InMaterial, &ModifierInfo, UseFallbacks)) != NULL )
		    {
			    Result = SetShaderMaterial( Shader, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=Combiner=GL4CheckMaterial<UCombiner,MT_Combiner>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL )
		    {
			    Result = SetSimpleMaterial( Combiner, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=ConstantMaterial=GL4CheckMaterial<UConstantMaterial,MT_ConstantMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL )
		    {
			    Result = SetSimpleMaterial( ConstantMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=BitmapMaterial=GL4CheckMaterial<UBitmapMaterial,MT_BitmapMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL )
		    {
			    Result = SetSimpleMaterial( BitmapMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
		    if( (NonModifier=TerrainMaterial=GL4CheckMaterial<UTerrainMaterial,MT_TerrainMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL)
		    {
			    Result = SetTerrainMaterial( TerrainMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
		    else
			if( (NonModifier=ParticleMaterial=GL4CheckMaterial<UParticleMaterial,MT_ParticleMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL)
		    {
			    Result = SetParticleMaterial( ParticleMaterial, ModifierInfo, ErrorString, ErrorMaterial );
		    }
			else
			if( (NonModifier=ProjectorMaterial=GL4CheckMaterial<UProjectorMaterial,MT_ProjectorMaterial>(this, InMaterial, &ModifierInfo, UseFallbacks))!=NULL)
			{
				Result = SetProjectorMaterial( ProjectorMaterial, ModifierInfo, ErrorString, ErrorMaterial );
			}
		    else
			    break;
    
		    // Fall out if we're not interested in fallback materials for this viewport.
		    // eg Texture Browser.
		    if( !UseFallbacks  )
		    {
			    if( !Result )
			    {
				    // Clear any state we got part way through setting.
					for(INT PassIndex = 0;CurrentState->MaterialPasses[PassIndex];PassIndex++)
					{
						MaterialStatePool.FreeState(CurrentState->MaterialPasses[PassIndex]);
						CurrentState->MaterialPasses[PassIndex] = NULL;
					}
					CurrentState->MaterialPasses[0] = MaterialStatePool.AllocateState(&DefaultPass);
				    CurrentState->NumMaterialPasses = 1;
				}
			    break;
		    }
    
		    // Material looks renderable to the SetXxxMaterial code.
		    if( Result )
				break;

		    // Material is not renderable.  Find a fallback.
		    if( ModifierInfo.BestFallbackPoint )
		    {
			    // Try using a fallback somewhere in the modifier chain.
			    ModifierInfo.BestFallbackPoint->UseFallback = 1;
		    }
		    else
			if( NonModifier->HasFallback() )
			{
				// Try using the fallback 
				NonModifier->UseFallback = 1;

				if( ErrorMaterial ) 
					*ErrorMaterial = NULL;
				if( ErrorString ) 
					*ErrorString = TEXT("");
		    }
		    else
		    {
				// No fallbacks are available, use the default texture.
				InMaterial = Cast<UMaterial>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;
			}

			// Clear any state we got part way through setting.
			for(INT PassIndex = 0;CurrentState->MaterialPasses[PassIndex];PassIndex++)
			{
				MaterialStatePool.FreeState(CurrentState->MaterialPasses[PassIndex]);
				CurrentState->MaterialPasses[PassIndex] = NULL;
			}
			CurrentState->MaterialPasses[0] = MaterialStatePool.AllocateState(&DefaultPass);
			CurrentState->NumMaterialPasses = 1;
		}
	}

	if( CurrentState->MaterialPasses[0]->StagesUsed > RenDev->NumTextureUnits )
	{
		debugf(TEXT("Internal error decoding %s"), InMaterial->GetPathName() );
		appErrorf(TEXT("Internal error decoding %s"), InMaterial->GetPathName() );
	}

#if 0	// Blending debugging info.
	debugf(TEXT("%s:"),InMaterial->GetFullName());
	for(INT PassIndex = 0;PassIndex < CurrentState->NumMaterialPasses;PassIndex++)
	{
		debugf(TEXT("	Pass %u:"),PassIndex);
		debugf(TEXT("		Color = %s"),*DescribeStage(CurrentState->MaterialPasses[PassIndex],CurrentState->MaterialPasses[PassIndex]->StagesUsed - 1,0));
		debugf(TEXT("		Alpha = %s"),*DescribeStage(CurrentState->MaterialPasses[PassIndex],CurrentState->MaterialPasses[PassIndex]->StagesUsed - 1,1));
	}
#endif

	if( NumPasses )
		*NumPasses = CurrentState->NumMaterialPasses;

	CurrentState->CurrentMaterialState	= NULL;
	ArraysDirty							= 1;

	unguard;
}


//
//	FGL4RenderInterface::SetZBias
//
void FGL4RenderInterface::SetZBias(INT ZBias)
{
	GL4.PolygonOffset( -1.f * ZBias, -1.f * ZBias );
	CurrentState->ZBias = ZBias;
}

void FGL4RenderInterface::SetStencilOp(ECompareFunction Test,DWORD Ref,DWORD Mask,EStencilOp FailOp,EStencilOp ZFailOp,EStencilOp PassOp,DWORD WriteMask)
{
}

void FGL4RenderInterface::SetPrecacheMode( EPrecacheMode InPrecacheMode )
{
	PrecacheMode = InPrecacheMode;
}

//
//	FGL4RenderInterface::SetVertexStreams
//
INT FGL4RenderInterface::SetVertexStreams(EVertexShader Shader,FVertexStream** Streams,INT NumStreams)
{
	guard(FGL4RenderInterface::SetVertexStreams);

	INT Size = 0;
	for( INT i=0; i<NumStreams; i++ )
	{
		FGL4VertexStream* Stream = (FGL4VertexStream*)RenDev->GetCachedResource( Streams[i]->GetCacheId() );
		if( !Stream )
			Stream = new(TEXT("FGL4VertexStream")) FGL4VertexStream( RenDev, Streams[i]->GetCacheId() );
		if( Stream->CachedRevision != Streams[i]->GetRevision() )
		{
			Size += Streams[i]->GetSize();
			Stream->Cache( Streams[i] );
		}
		Stream->LastFrameUsed = RenDev->FrameCounter;

		CurrentState->Streams[i]		= Stream;
		CurrentState->StreamStrides[i]	= Streams[i]->GetStride();
		CurrentState->Declarations[i]	= FGL4StreamDeclaration( Streams[i] );
	}
	CurrentState->NumStreams	= NumStreams;
	ArraysDirty					= 1;
	return Size;

	unguard;
}

//
//	FGL4RenderInterface::SetDynamicStream
//
INT FGL4RenderInterface::SetDynamicStream(EVertexShader Shader,FVertexStream* Stream)
{
	guard(FGL4RenderInterface::SetDynamicStream);

	FGL4VertexStream*& Dynamic = RenDev->DynamicVertexStreams[SavedStateIndex];
	if( !Dynamic )
		Dynamic = new(TEXT("FGL4VertexStream")) FGL4VertexStream( RenDev, 0 );
	Dynamic->Cache( Stream, 1 );

	CurrentState->Streams[0]		= Dynamic;
	CurrentState->StreamStrides[0]	= Stream->GetStride();
	CurrentState->Declarations[0]	= FGL4StreamDeclaration( Stream );
	CurrentState->NumStreams		= 1;
	ArraysDirty						= 1;
	return 0;

	unguard;
}

//
//	FGL4RenderInterface::SetIndexBuffer
//
INT FGL4RenderInterface::SetIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseVertexIndex)
{
	guard(FGL4RenderInterface::SetIndexBuffer);

	INT Size = 0;
	if( IndexBuffer )
	{
		FGL4IndexBuffer* Buffer = (FGL4IndexBuffer*)RenDev->GetCachedResource( IndexBuffer->GetCacheId() );
		if( !Buffer )
			Buffer = new(TEXT("FGL4IndexBuffer")) FGL4IndexBuffer( RenDev, IndexBuffer->GetCacheId() );
		if( Buffer->CachedRevision != IndexBuffer->GetRevision() )
		{
			Size = IndexBuffer->GetSize();
			Buffer->Cache( IndexBuffer );
		}
		Buffer->LastFrameUsed = RenDev->FrameCounter;

		CurrentState->IndexBuffer		= Buffer;
		CurrentState->IndexBufferBase	= BaseVertexIndex;
	}
	else
	{
		CurrentState->IndexBuffer		= NULL;
		CurrentState->IndexBufferBase	= 0;
	}
	ArraysDirty = 1;
	return Size;

	unguard;
}

//
//	FGL4RenderInterface::SetDynamicIndexBuffer
//
INT FGL4RenderInterface::SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseVertexIndex)
{
	guard(FGL4RenderInterface::SetDynamicIndexBuffer);

	FGL4IndexBuffer*& Dynamic = RenDev->DynamicIndexBuffers[SavedStateIndex];
	if( !Dynamic )
		Dynamic = new(TEXT("FGL4IndexBuffer")) FGL4IndexBuffer( RenDev, 0 );
	Dynamic->Cache( IndexBuffer, 1 );

	CurrentState->IndexBuffer		= Dynamic;
	CurrentState->IndexBufferBase	= BaseVertexIndex;
	ArraysDirty						= 1;
	return 0;

	unguard;
}

//
//	FGL4RenderInterface::CommitMatrices
//
void FGL4RenderInterface::CommitMatrices()
{
	guard(FGL4RenderInterface::CommitMatrices);

	const FGL4TransformUniforms Old = Transforms;
	Transforms.LocalToCamera = CurrentState->LocalToWorld * CurrentState->WorldToCamera;
	Transforms.LocalToScreen = Transforms.LocalToCamera * CurrentState->CameraToScreen;

	// The inverse transpose is the matrix of cofactors over the determinant; the shader normalizes the length.
	const FMatrix&	M	= Transforms.LocalToCamera;
	const FVector	X( M.M[0][0], M.M[0][1], M.M[0][2] ),
					Y( M.M[1][0], M.M[1][1], M.M[1][2] ),
					Z( M.M[2][0], M.M[2][1], M.M[2][2] );
	const FLOAT		Sign	= (X | (Y ^ Z)) < 0.f ? -1.f : 1.f;
	const FVector	Rows[3]	= { (Y ^ Z) * Sign, (Z ^ X) * Sign, (X ^ Y) * Sign };
	for( INT i=0; i<3; i++ )
	{
		Transforms.NormalMatrix[i*3+0] = Rows[i].X;
		Transforms.NormalMatrix[i*3+1] = Rows[i].Y;
		Transforms.NormalMatrix[i*3+2] = Rows[i].Z;
	}

	// 0 is a new program's.
	if( (!Old.Revision || appMemcmp( &Old, &Transforms, sizeof(Old) ) != 0) && ++Transforms.Revision == 0 )
		Transforms.Revision = 1;
	MatricesDirty = 0;

	unguard;
}

//
//	FGL4RenderInterface::CommitLights
//
void FGL4RenderInterface::CommitLights()
{
	guard(FGL4RenderInterface::CommitLights);

	const FGL4LightUniforms Old = Lights;
	Lights.NumLights	= 0;
	Lights.Ambient		= CurrentState->AmbientLightColor.Plane();
	for( INT i=0; i<GL4_MAX_LIGHTS; i++ )
	{
		const FGL4SavedState::FGL4LightState& Light = CurrentState->Lights[i];
		if( !Light.Enabled )
			continue;
		const INT n = Lights.NumLights++;
		Lights.Position[n]		= CurrentState->WorldToCamera.TransformFPlane( Light.Position );
		Lights.Position[n].W	= Light.Position.W;
		Lights.Diffuse[n]		= Light.Diffuse;
		Lights.Attenuation[n]	= FPlane( Light.ConstantAttenuation, Light.LinearAttenuation, Light.QuadraticAttenuation, 0.f );
		Lights.Spot[n]			= FPlane( 0.f, 0.f, 0.f, -2.f );
		if( Light.UseDirection )
		{
			FVector Direction	= CurrentState->WorldToCamera.TransformNormal( Light.Direction );
			// Direct3D's spot: full inside the inner cone, falling linearly in the cosine to nothing at the outer one.
			const FLOAT Outer	= appCos( Light.SpotOuter * 0.5f ),
						Inner	= appCos( Light.SpotOuter * 0.05f * 0.5f );
			Lights.Spot[n]			= FPlane( Direction.SafeNormal(), Outer );
			Lights.Attenuation[n].W	= 1.f / Max( Inner - Outer, 0.00001f );
		}
	}

	const INT Size = Lights.NumLights * sizeof(FPlane);
	const UBOOL Same = Old.Revision && Old.NumLights == Lights.NumLights && appMemcmp( &Old.Ambient, &Lights.Ambient, sizeof(FPlane) ) == 0
		&& appMemcmp( Old.Position, Lights.Position, Size ) == 0 && appMemcmp( Old.Diffuse, Lights.Diffuse, Size ) == 0
		&& appMemcmp( Old.Attenuation, Lights.Attenuation, Size ) == 0 && appMemcmp( Old.Spot, Lights.Spot, Size ) == 0;
	if( !Same && ++Lights.Revision == 0 )
		Lights.Revision = 1;
	LightsDirty = 0;

	unguard;
}

//
//	FGL4RenderInterface::CommitStreams - points the vertex attributes at the streams.
//
void FGL4RenderInterface::CommitStreams( INT FirstVertex )
{
	guard(FGL4RenderInterface::CommitStreams);

	ArraysDirty = 0;

	// The attributes may point there already.
	UBOOL Same = CommittedArrays.NumStreams == CurrentState->NumStreams && CommittedArrays.FirstVertex == FirstVertex
			&& !CommittedArrays.UseStaticLighting == !CurrentState->UseStaticLighting && !CommittedArrays.UseDynamicLighting == !CurrentState->UseDynamicLighting;
	for( INT i=0; i<CurrentState->NumStreams && Same; i++ )
		Same = CommittedArrays.Buffers[i] == CurrentState->Streams[i]->Buffer && CommittedArrays.Strides[i] == CurrentState->StreamStrides[i]
			&& CommittedArrays.Declarations[i] == CurrentState->Declarations[i];
	if( Same )
		return;
	CommittedArrays.NumStreams			= CurrentState->NumStreams;
	CommittedArrays.FirstVertex			= FirstVertex;
	CommittedArrays.UseStaticLighting	= CurrentState->UseStaticLighting;
	CommittedArrays.UseDynamicLighting	= CurrentState->UseDynamicLighting;
	for( INT i=0; i<CurrentState->NumStreams; i++ )
	{
		CommittedArrays.Buffers[i]		= CurrentState->Streams[i]->Buffer;
		CommittedArrays.Strides[i]		= CurrentState->StreamStrides[i];
		CommittedArrays.Declarations[i]	= CurrentState->Declarations[i];
	}

	DWORD	Attributes	= 0;
	UBOOL	HasDiffuse	= 0;
	NumTexCoords		= 0;

	for( INT StreamIndex=0; StreamIndex<CurrentState->NumStreams; StreamIndex++ )
	{
		const FGL4StreamDeclaration&	Declaration	= CurrentState->Declarations[StreamIndex];
		const INT						Stride		= CurrentState->StreamStrides[StreamIndex];
		size_t							Offset		= (size_t)Stride * FirstVertex;

		RenDev->BindBuffer( GL_ARRAY_BUFFER, CurrentState->Streams[StreamIndex]->Buffer );
		for( INT i=0; i<Declaration.NumComponents; i++ )
		{
			const FVertexComponent&	Component	= Declaration.Components[i];
			const INT				Size		= GL4ComponentSize( Component.Type );
			INT						Attribute	= -1;
			switch( Component.Function )
			{
			case FVF_Position:	Attribute = GL4ATTR_Position;	break;
			case FVF_Normal:	Attribute = GL4ATTR_Normal;		break;
			case FVF_Diffuse:
				HasDiffuse = 1;
				if( CurrentState->UseStaticLighting )
					Attribute = GL4ATTR_Color;
				break;
			case FVF_Specular:
				// A static mesh's own colors or alphas: Direct3D's second color, the diffuse and ambient material.
				if( CurrentState->UseStaticLighting )
					Attribute = GL4ATTR_Color2;
				break;
			default:
				if( NumTexCoords < GL4_MAX_TEXCOORDS )
				{
					TexCoordSize[NumTexCoords]	= Size / 4;
					Attribute					= GL4ATTR_TexCoord0 + NumTexCoords++;
				}
			}
			if( Attribute >= 0 )
			{
				if( Component.Type == CT_Color )
					GL4.VertexAttribPointer( Attribute, 4, GL_UNSIGNED_BYTE, GL_TRUE, Stride, (const void*)Offset );
				else
					GL4.VertexAttribPointer( Attribute, Size / 4, GL_FLOAT, GL_FALSE, Stride, (const void*)Offset );
				Attributes |= 1 << Attribute;
			}
			Offset += Size;
		}
	}
	RenDev->EnableAttributes( Attributes );

	// Without the color array: white for unlit vertices that have no color, else black (with hardware lighting
	// the color is the light the vertex already has).
	if( !(Attributes & (1 << GL4ATTR_Color)) )
	{
		const FLOAT Value = HasDiffuse || CurrentState->UseDynamicLighting ? 0.f : 1.f;
		GL4.VertexAttrib4f( GL4ATTR_Color, Value, Value, Value, Value );
	}

	unguard;
}

//
//	FGL4RenderInterface::DrawPrimitive
//
void FGL4RenderInterface::DrawPrimitive(EPrimitiveType PrimitiveType,INT FirstIndex,INT NumPrimitives,INT MinIndex,INT MaxIndex)
{
	guard(FGL4RenderInterface::DrawPrimitive);

	if( !CanDraw() )
		return;

	GLenum	Type;
	INT		Count;
	switch( PrimitiveType )
	{
	case PT_TriangleList:	Type = GL_TRIANGLES;		Count = NumPrimitives * 3;	break;
	case PT_TriangleStrip:	Type = GL_TRIANGLE_STRIP;	Count = NumPrimitives + 2;	break;
	case PT_TriangleFan:	Type = GL_TRIANGLE_FAN;		Count = NumPrimitives + 2;	break;
	case PT_PointList:		Type = GL_POINTS;			Count = NumPrimitives;		break;
	case PT_LineList:		Type = GL_LINES;			Count = NumPrimitives * 2;	break;
	default:				return;
	}
	if( NumPrimitives <= 0 )
		return;

	if( MatricesDirty )
		CommitMatrices();
	if( LightsDirty )
		CommitLights();

	FGL4IndexBuffer* IndexBuffer = CurrentState->IndexBuffer;
	if( !IndexBuffer || ArraysDirty )
		CommitStreams( CurrentState->IndexBufferBase + (IndexBuffer ? 0 : FirstIndex) );
	// Without an index buffer the attributes start at this draw's first vertex.
	ArraysDirty = !IndexBuffer;
	if( IndexBuffer )
		RenDev->BindBuffer( GL_ELEMENT_ARRAY_BUFFER, IndexBuffer->Buffer );

	for( INT Pass=0; Pass<CurrentState->NumMaterialPasses; Pass++ )
	{
		SetMaterialBlending( CurrentState->MaterialPasses[Pass] );
		if( !SetProgram( CurrentState->MaterialPasses[Pass] ) )
			continue;
		if( IndexBuffer )
			GL4.DrawElements( Type, Count, GL_UNSIGNED_SHORT, (const void*)(size_t)(FirstIndex * sizeof(_WORD)) );
		else
			GL4.DrawArrays( Type, 0, Count );
	}

	unguard;
}

//
//	FGL4RenderInterface::Locked
//
void FGL4RenderInterface::Locked( UViewport* InViewport, BYTE* InHitData,INT* InHitSize)
{
	guard(FGL4RenderInterface::Locked);

	Viewport		= InViewport;
	SavedStateIndex	= 0;
	CurrentState	= &SavedStates[0];
	CurrentProgram	= NULL;
	PushState();

	CurrentState->ViewportX				= 0;
	CurrentState->ViewportY				= 0;
	CurrentState->ViewportWidth			= Viewport->SizeX;
	CurrentState->ViewportHeight		= Viewport->SizeY;
	CurrentState->CurrentMaterialState	= NULL;
	LightsDirty = MatricesDirty = ArraysDirty = 1;

	unguard;
}

//
//	FGL4RenderInterface::Unlocked
//
void FGL4RenderInterface::Unlocked()
{
	guard(FGL4RenderInterface::Unlocked);

	PopState();
	Viewport = NULL;
	check(SavedStateIndex == 0);

	unguard;
}

//
//	DE's additions
//

//
//	FGL4RenderInterface::LockDynBuffer
//
INT FGL4RenderInterface::LockDynBuffer(BYTE** pOutBuffer, int numVerts, int stride, DWORD componentFlags)
{
    guard( FGL4RenderInterface::LockDynBuffer );
    if ( numVerts == 0 )
	{
		(*pOutBuffer) = NULL;
		return 0;
	}

    if( numVerts >= RenDev->DE_QuadIndexBuffer.MaxVertIndex ) // prevent quad index overflow
        numVerts = RenDev->DE_QuadIndexBuffer.MaxVertIndex-1;

    RenDev->DE_DynamicVertexStream.Init( pOutBuffer, numVerts, stride, componentFlags );
	return numVerts;
	unguard;
}

//
//	FGL4RenderInterface::UnlockDynBuffer
//
INT FGL4RenderInterface::UnlockDynBuffer( void )
{
	INT first = SetDynamicStream(VS_FixedFunction,&RenDev->DE_DynamicVertexStream);
	return first;
}

//
//	FGL4RenderInterface::DrawDynQuads
//
void FGL4RenderInterface::DrawDynQuads(INT NumPrimitives)
{
	guard(FGL4RenderInterface::DrawDynQuads);
	
	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	if (!NumPrimitives)
		return;

    INT first = UnlockDynBuffer();
    SetIndexBuffer( &RenDev->DE_QuadIndexBuffer, first );
	DrawPrimitive( PT_TriangleList, 0, NumPrimitives * 2, 0, NumPrimitives * 4 - 1 );
	
	unguard;
}

//
//	FGL4RenderInterface::DrawQuads
//
void FGL4RenderInterface::DrawQuads(INT FirstVertex, INT NumPrimitives)
{
	guard(FGL4RenderInterface::DrawQuads);

	// if zero, we failed to create a render target...
	if ((CurrentState->OtherRenderTarget) && (CurrentState->RenderTargetSurface == 0))
		return;

	if (!NumPrimitives)
		return;

	SetIndexBuffer( &RenDev->DE_QuadIndexBuffer, FirstVertex );
    DrawPrimitive( PT_TriangleList, 0, NumPrimitives * 2, 0, NumPrimitives * 4 - 1 );
	
	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

