/*=============================================================================
	UnShaderProjector.cpp: Projected shadow rendering code.
	Copyright 2002 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

#include "EnginePrivate.h"

IMPLEMENT_CLASS(UShadowBitmapMaterial);

// The light of a shadow that follows the lights ([ufront.Shadows] FollowLights, below).
struct FShadowLight
{
	AProjector*	Projector;	// whose shadow it is (compared only: the textures come from a pool)
	INT			Reach;		// its own MaxTraceDistance

	FRotator	Rotation;	// away from the light
	FVector		Rest;		// the part of the light that the shadow leaves, by colour

	// The sun that aims it (compared only) and where it is; whether it does, since when that is about to change.
	AActor*		Sun;
	FVector		SunAim;
	UBOOL		InSun;
	FLOAT		Since;
	FLOAT		SunPart;	// how far it has turned from above to the sun

	FLOAT		Time;
	UBOOL		Known;

	// What the texture shows (KeepShadow).
	FVector		DrawnLocation;
	FRotator	DrawnCaster, DrawnRotation;
	FLOAT		DrawnDistance, DrawnTime;
	UBOOL		Far;		// beyond the range it has in the original
};

static TMap<UShadowBitmapMaterial*,FShadowLight> GShadowLights;

//
//	UShadowBitmapMaterial::Destroy
//

void UShadowBitmapMaterial::Destroy()
{
	guard(UShadowBitmapMaterial::Destroy);

	GShadowLights.Remove( this );

	FAuxRenderTarget*&	ShadowTexture = *(FAuxRenderTarget**)&TextureInterfaces[0];
	FAuxRenderTarget*&	TempRenderTarget = *(FAuxRenderTarget**)&TextureInterfaces[1];

	if(ShadowTexture)
	{
		delete ShadowTexture;
		ShadowTexture = NULL;
	}

	if(TempRenderTarget)
	{
		delete TempRenderTarget;
		TempRenderTarget = NULL;
	}

	Super::Destroy();

	unguard;
}

//
//	UShadowBitmapMaterial::GetRenderInterface
//

FBaseTexture* UShadowBitmapMaterial::GetRenderInterface()
{
	static FSolidColorTexture	InvalidShadowTexture(FColor(127,127,127));

	if(Invalid)
		return &InvalidShadowTexture;
	else
		return *(FBaseTexture**)&TextureInterfaces[0];
}

//
//	FShadowBitmapRenderInterface
//

class FShadowBitmapRenderInterface : public FRenderInterface
{
public:

	FColor				CasterColor;
	FRenderInterface*	RI;

	// Constructor/destructor.

	FShadowBitmapRenderInterface(FRenderInterface* InRI,FColor InCasterColor)
	{
		RI = InRI;
		CasterColor = InCasterColor;

		RI->PushState();
		RI->EnableLighting(0,0);
		// (the caster keeps its colour however far the light is)
		RI->SetDistanceFog(0,0.0f,1.0f,FColor(0,0,0));
	}

	~FShadowBitmapRenderInterface()
	{
		RI->PopState();
	}

	// FRenderInterface interface.

	virtual void PushState()
	{
		RI->PushState();
	}

	virtual void PopState()
	{
		RI->PopState();
	}

	virtual UBOOL SetRenderTarget(FRenderTarget* RenderTarget)
	{
		return RI->SetRenderTarget(RenderTarget);
	}

	virtual void SetViewport(INT X,INT Y,INT Width,INT Height)
	{
		RI->SetViewport(X,Y,Width,Height);
	}

	virtual void Clear(UBOOL UseColor,FColor Color,UBOOL UseDepth,FLOAT Depth,UBOOL UseStencil,DWORD Stencil)
	{
		RI->Clear(UseColor,Color,UseDepth,Depth,UseStencil,Stencil);
	}

	virtual void PushHit(const BYTE* Data,INT Count)
	{
		RI->PushHit(Data,Count);
	}

	virtual void PopHit(INT Count,UBOOL Force)
	{
		RI->PopHit(Count,Force);
	}

	virtual void SetCullMode(ECullMode CullMode)
	{
	}

	virtual void SetAmbientLight(FColor Color)
	{
	}

	virtual void EnableLighting(UBOOL UseDynamic,UBOOL UseStatic,UBOOL Modulate2X,FBaseTexture* LightMap,UBOOL LightingOnly,FSphere LitSphere)
	{
	}

	virtual void SetLight(INT LightIndex,FDynamicLight* Light,FLOAT scale) // sjs
	{
	}

	virtual void SetNPatchTesselation( FLOAT Tesselation )
	{
	}

	virtual void SetDistanceFog(UBOOL Enable,FLOAT FogStart,FLOAT FogEnd,FColor Color)
	{
	}

	virtual void SetGlobalColor(FColor Color)
	{
	}

	virtual void SetTransform(ETransformType Type,const FMatrix& Matrix)
	{
		RI->SetTransform(Type,Matrix);
	}

	virtual void SetZBias(INT ZBias)
	{
		RI->SetZBias(ZBias);
	}

	virtual void SetStencilOp(ECompareFunction Test,DWORD Ref,DWORD Mask,EStencilOp FailOp,EStencilOp ZFailOp,EStencilOp PassOp,DWORD WriteMask)
	{
		RI->SetStencilOp(Test,Ref,Mask,FailOp,ZFailOp,PassOp,WriteMask);
	}

	virtual void SetPrecacheMode( EPrecacheMode PrecacheMode )
	{
		RI->SetPrecacheMode( PrecacheMode );
	}

	virtual void SetMaterial(UMaterial* Material,FString* ErrorString,UMaterial** ErrorMaterial,INT* NumPasses)
	{
		UShader*	Shader = Cast<UShader>(Material);

		DECLARE_STATIC_UOBJECT(
			UConstantColor,
			ShadowColor,
			{
			}
			);

		ShadowColor->Color = CasterColor;

		if(Shader)
		{
			DECLARE_STATIC_UOBJECT(
				UShader,
				ShadowShader,
				{
				}
				);

			ShadowShader->Diffuse = ShadowColor;
			ShadowShader->Opacity = Shader->Opacity;

			RI->SetMaterial(ShadowShader);
		}
		else
			RI->SetMaterial(ShadowColor);
	}

	virtual INT SetVertexStreams(EVertexShader Shader,FVertexStream** Streams,INT NumStreams)
	{
		return RI->SetVertexStreams(Shader,Streams,NumStreams);
	}

	virtual INT SetDynamicStream(EVertexShader Shader,FVertexStream* Stream)
	{
		return RI->SetDynamicStream(Shader,Stream);
	}

	virtual INT SetIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex)
	{
		return RI->SetIndexBuffer(IndexBuffer,BaseIndex);
	}

	virtual INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer,INT BaseIndex)
	{
		return RI->SetDynamicIndexBuffer(IndexBuffer,BaseIndex);
	}

	virtual void DrawPrimitive(EPrimitiveType PrimitiveType,INT FirstIndex,INT NumPrimitives,INT MinIndex = INDEX_NONE,INT MaxIndex = INDEX_NONE)
	{
		RI->DrawPrimitive(PrimitiveType,FirstIndex,NumPrimitives,MinIndex,MaxIndex);
	}
};

//
//  FShadowSceneNode - sjs
//
class ENGINE_API FShadowSceneNode : public FActorSceneNode
{
public:

	// Constructor.
    FShadowSceneNode(UViewport* InViewport,FRenderTarget* InRenderTarget,AActor* InActor,AActor* CameraActor,FVector CameraLocation,FRotator CameraRotation,FLOAT CameraFOV) : FActorSceneNode(InViewport,InRenderTarget,InActor,CameraActor,CameraLocation,CameraRotation,CameraFOV)
    {
    }

    virtual UBOOL FilterAttachment(AActor* AttachedActor)
    {
        if( AttachedActor && !AttachedActor->bActorShadows )
            return 0;
        return FActorSceneNode::FilterAttachment(AttachedActor);
    }

	virtual FSceneNode* GetLodSceneNode()
	{
		if(Viewport->LodSceneNode)
			return Viewport->LodSceneNode;
		else
			return this;
	}

	// The player's distance, not the light's: a shadow keeps the weapon for as long as its caster does.
	virtual FVector GetAttachmentOrigin()
	{
		return Viewport->LodSceneNode ? Viewport->LodSceneNode->ViewOrigin : ViewOrigin;
	}
};

//
//	UShadowBitmapMaterial::Get
//

// [ufront.Shadows]: the pawn-shadow range and fade. Retail draws a shadow with
//     ShadowAtten = 1 - clamp( (dist / CullDistance)^2, 0, 1 )
// where CullDistance comes from ShadowProjector.uc's `CullDistance=1200.0` in Engine.u. Both are exposed,
// because raising only the distance keeps the shape of the curve: the falloff is squared, so a shadow is
// already 25% faded at half the cull distance and ~51% at 0.7 of it. FadeExponent 1.0 is linear; higher
// than 2.0 holds full strength longer and then drops fast.
//
// A free config section, not a class, as [ufront.AutoFOV] (UnRender.cpp): the value belongs to a retail
// Engine.u class that cannot gain properties. It is computed in Engine, not in the GL driver, and is not
// a per-player profile field, so it lives in the system ini.
//
// Without the keys the range and the fade are retail's, and ForceProjected and FollowLights are on. The web ini sets
// `CullDistance=4800.0` (4x the retail range); the falloff stays retail 2.0.
#define SHADOW_CULL_DISTANCE 1200.0f	// ShadowProjector.uc default
static UBOOL  GShadowCfgParsed  = 0;
static FLOAT  GShadowCullDist   = SHADOW_CULL_DISTANCE;
static FLOAT  GShadowFadeExp    = 2.0f;		// retail's squared falloff
static UBOOL  GShadowForce      = 1;		// ForceProjected
static UBOOL  GShadowFollow     = 1;		// FollowLights
static INT    GShadowResolution = 128;		// Resolution (ShadowBitmapMaterial.uc default)

static void ufrontParseShadowCfg()
{
	guard(ufrontParseShadowCfg);
	GShadowCfgParsed = 1;

	FLOAT Dist = GShadowCullDist;
	FLOAT Exp  = GShadowFadeExp;
	GConfig->GetFloat( TEXT("ufront.Shadows"), TEXT("CullDistance"), Dist );
	GConfig->GetFloat( TEXT("ufront.Shadows"), TEXT("FadeExponent"), Exp  );
	GConfig->GetBool ( TEXT("ufront.Shadows"), TEXT("ForceProjected"), GShadowForce );
	GConfig->GetBool ( TEXT("ufront.Shadows"), TEXT("FollowLights"), GShadowFollow );
	GConfig->GetInt  ( TEXT("ufront.Shadows"), TEXT("Resolution"), GShadowResolution );
	GShadowResolution = 1 << appCeilLogTwo( Clamp(GShadowResolution,32,1024) );

	// No command-line switches: per launch, use the generic config switch
	// -ini:System:[ufront.Shadows]:CullDistance=6000 (appApplyIniOverrides, UnMisc.cpp), which writes the
	// value into the ini.

	// 0 or less would divide by zero / invert the curve; the ceilings are sanity, not policy.
	GShadowCullDist = Clamp( Dist, 1.0f, 65536.0f );
	GShadowFadeExp  = Clamp( Exp,  0.1f, 16.0f );

	debugf( NAME_Log, TEXT("[ufront.Shadows] cullDistance=%f fadeExponent=%f (retail: 1200.0 / 2.0) forceProjected=%i followLights=%i resolution=%i"),
		GShadowCullDist, GShadowFadeExp, GShadowForce, GShadowFollow, GShadowResolution );
	unguard;
}

//
// Apply the configured shadow distance to the ShadowProjector CLASS DEFAULT. Called once from
// UGameEngine::Init, after Engine.u is loaded.
//
// `CullDistance` is used twice for a shadow, by different mechanisms:
//   1. the fade below, via the material's copy (InitShadow does `ShadowTexture.CullDistance = CullDistance`);
//   2. the actor-level visibility cull, `CheckCullDistance` in UnRenderVisibility.cpp, which reads the
//      projector actor's own `CullDistance` and stops drawing it entirely (measured to the pawn's bounding
//      box, so the effective ceiling is the distance plus the box radius).
// Raising only (1) gives a shadow that is still near full strength when (2) removes it: a hard pop
// instead of a longer fade.
//
// Patching the class default fixes both at once — the actor cull and the material's own copy — so the
// two can never disagree, and a mod that overrides CullDistance on its own projector subclass still wins.
void ufrontApplyShadowCfg()
{
	guard(ufrontApplyShadowCfg);
	if( !GShadowCfgParsed )
		ufrontParseShadowCfg();

	// The size of a new shadow's texture; ShadowProjector.InitShadow scales the projection by it.
	UShadowBitmapMaterial* Material = (UShadowBitmapMaterial*)UShadowBitmapMaterial::StaticClass()->GetDefaultObject();
	Material->USize = Material->VSize = Material->UClamp = Material->VClamp = GShadowResolution;
	Material->UBits = Material->VBits = appCeilLogTwo( GShadowResolution );

	// Retail value: leave the class exactly as shipped rather than rewriting it with itself.
	if( Abs(GShadowCullDist - SHADOW_CULL_DISTANCE) < 0.01f )
		return;

	UClass* C = FindObject<UClass>( ANY_PACKAGE, TEXT("ShadowProjector") );
	if( !C || !C->GetDefaultActor() )
	{
		debugf( NAME_Log, TEXT("[ufront.Shadows] ShadowProjector class not found; distance NOT applied") );
		return;
	}
	AActor* Def = C->GetDefaultActor();
	debugf( NAME_Log, TEXT("[ufront.Shadows] ShadowProjector.CullDistance %f -> %f (actor cull + fade)"),
		Def->CullDistance, GShadowCullDist );
	Def->CullDistance = GShadowCullDist;
	unguard;
}

static void SetScriptBool( AActor* Actor, const TCHAR* Name, UBOOL Value )
{
	UBoolProperty* Prop = FindField<UBoolProperty>( Actor->GetClass(), Name );
	if( !Prop )
		return;
	BITFIELD& Bits = *(BITFIELD*)((BYTE*)Actor + Prop->Offset);
	Bits = Value ? (Bits | Prop->BitMask) : (Bits & ~Prop->BitMask);
}

//
// [ufront.Shadows] ForceProjected: called before an actor's PostBeginPlay, where a pawn or a vehicle makes its
// shadow. The settings menu offers projected shadows ("Full") only for the renderers its script names, so with any
// other one None or Blob could not be undone. The saved choice stays as it is and counts with ForceProjected=False
// or a renderer that cannot draw into a texture.
//
void ufrontForceProjectedShadow( AActor* Actor )
{
	guard(ufrontForceProjectedShadow);
	if( !Cast<APawn>(Actor) )
		return;
	if( !GShadowCfgParsed )
		ufrontParseShadowCfg();
	URenderDevice* RenDev = Actor->XLevel && Actor->XLevel->Engine ? Actor->XLevel->Engine->GRenDev : NULL;
	if( !GShadowForce || !RenDev || !RenDev->SupportsRenderToTextureRGBA8888 || GIsPixomatic )
		return;

	SetScriptBool( Actor, TEXT("bPlayerShadows"), 1 );
	SetScriptBool( Actor, TEXT("bBlobShadow"), 0 );
	if( AVehicle* Vehicle = Cast<AVehicle>(Actor) )
		Vehicle->bVehicleShadows = 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	[ufront.Shadows] FollowLights: the shadow of a pawn or a vehicle falls from above, or away from the sun where a sun
	reaches it, from infinity as with Unreal Engine 3. Its darkness and its tint follow the light there is.
-----------------------------------------------------------------------------*/

// The farthest a shadow's light is put, which stands for infinity.
#define SHADOW_LIGHT_FAR 32768.0f

#define SHADOW_SPREAD		0.75f	// how near the light is from above: 1 is as near as in the original, 0 infinity
#define SHADOW_SUN_SHARE	0.2f	// the part of a caster's light that a sun must give to aim the shadow
#define SHADOW_BASE_LIGHT	0.1f	// light from all sides that every place has, besides its zone's
#define SHADOW_PALEST		0.9f	// how much of its light a shadow takes away: where that light hardly counts,
#define SHADOW_DARKEST		1.0f	// and where there is no other
#define SHADOW_TURN_WAIT	0.25f	// seconds a sun must be there, or be gone, before the shadow turns,
#define SHADOW_TURN_TIME	0.5f	// and those that it turns for
#define SHADOW_PARKED_TIME	0.1f	// seconds between two drawings of the shadow of a parked vehicle,
#define SHADOW_FAR_TIME		0.04f	// and of a caster beyond the range of the original

// How far a shadow has turned from above to its sun, eased at both ends.
static FLOAT GetSunTurn( const FShadowLight& Light )
{
	return Light.SunPart * Light.SunPart * (3.0f - 2.0f * Light.SunPart);
}

//
// The light of a caster's shadow. The shadow falls from above, whatever lamps there are, unless a sun reaches the caster
// and gives a good part of its light: then it falls away from the sun, the strongest one. It turns between the two in a
// moment, once the change has lasted.
//
// It is as dark as its light stands out on the floor: darker with a stronger light, darker with darker surroundings, and
// it takes the colour of its light away. From above that light is what all of them give, the more the higher they are.
//
static void FindShadowLight( AActor* Actor, FVector Top, FShadowLight& Out )
{
	guard(FindShadowLight);
	extern INT GetCachedActorLights( AActor* Actor, DOUBLE CurrentTime, FDynamicLight** Lights, FLOAT* Shares, INT MaxLights );
	enum { MAX_LIGHTS = 16 };

	FDynamicLight*	Lights[MAX_LIGHTS];
	FLOAT			Shares[MAX_LIGHTS];
	FVector			Directions[MAX_LIGHTS], Colors[MAX_LIGHTS];
	AActor*			Suns[MAX_LIGHTS];
	UClient*		Client	= Actor->XLevel->Engine->Client;
	const DOUBLE	Time	= Client && Client->Viewports.Num() ? Client->Viewports(0)->CurrentTime : 0.0;
	const FVector	Center	= Actor->Location;
	const FVector	Luminance( 0.3f, 0.59f, 0.11f );
	INT				Num		= 0;

	FVector			Around	= Actor->Region.Zone ? Actor->Region.Zone->AmbientVector : FVector(0,0,0);

	const INT NumLights = GetCachedActorLights( Actor, Time, Lights, Shares, MAX_LIGHTS );
	for( INT i=0; i<NumLights; i++ )
	{
		// The lights of the level, at a steady brightness: a shot or a flicker does not throw the shadow about.
		FDynamicLight*	Light		= Lights[i];
		AActor*			LightActor	= Light->Actor;
		if( Light->Dynamic || LightActor->LightType == LT_None )
			continue;
		const UBOOL		Sun			= LightActor->LightEffect == LE_Sunlight;
		const FVector	ToLight		= Sun ? -Light->Direction : Light->Position - Center;
		const FLOAT		Distance	= ToLight.Size();
		if( (!Sun && Distance < 1.0f) || ToLight.Z <= 0.0f )
			continue;
		const FLOAT		Intensity	= Light->SampleIntensity( Center, ToLight / Distance ) * Shares[i] * LightActor->Level->Brightness * LightActor->LightBrightness / 255.0f;
		if( Intensity <= 0.0f )
			continue;
		Directions[Num] = ToLight / Distance;
		Colors[Num] = FVector(FGetHSV( LightActor->LightHue, LightActor->LightSaturation, 255 )) * (Intensity * Directions[Num].Z);
		Suns[Num++] = Sun ? LightActor : NULL;
	}

	// What the floor gets, what of it comes from above, and the strongest sun. (the one that aims the shadow is preferred)
	FVector	Total = Around + FVector(SHADOW_BASE_LIGHT,SHADOW_BASE_LIGHT,SHADOW_BASE_LIGHT), Above(0,0,0);
	INT		Sun = INDEX_NONE;
	FLOAT	SunPower = 0.0f;
	for( INT i=0; i<Num; i++ )
	{
		Total += Colors[i];
		Above += Colors[i] * Directions[i].Z;
		const FLOAT Power = Suns[i] ? (Colors[i] | Luminance) * (Suns[i] == Out.Sun ? 1.5f : 1.0f) : 0.0f;
		if( Power > SunPower )
		{
			SunPower = Power;
			Sun = i;
		}
	}

	// A new caster, or one that was out of sight, has its light at once.
	const FLOAT Now		= Actor->Level->TimeSeconds;
	const FLOAT Passed	= Now - Out.Time;
	const UBOOL Fresh	= !Out.Known || Passed < 0.0f || Passed > 0.5f;
	if( Fresh )
	{
		Out.InSun	= 0;
		Out.SunPart	= 0.0f;
	}

	// Whether the sun is there: it gives a part of the light, two thirds of that keep it. Another sun takes over from above.
	const UBOOL Wanted = Sun != INDEX_NONE && (Out.SunPart <= 0.0f || Suns[Sun] == Out.Sun)
		&& (Colors[Sun] | Luminance) > (Total | Luminance) * SHADOW_SUN_SHARE * (Out.InSun ? 0.667f : 1.0f);
	if( !Wanted == !Out.InSun )
		Out.Since = Now;
	else if( Fresh || Now >= Out.Since + SHADOW_TURN_WAIT )
	{
		Out.InSun = Wanted;
		Out.Since = Now;
		if( Wanted )
			Out.Sun = Suns[Sun];
	}
	Out.SunPart = Fresh ? (Out.InSun ? 1.0f : 0.0f) : Clamp( Out.SunPart + (Out.InSun ? Passed : -Passed) / SHADOW_TURN_TIME, 0.0f, 1.0f );
	Out.Time	= Now;
	Out.Known	= 1;

	FVector Blocked = Above, Aim = Top;
	if( Out.SunPart > 0.0f )
	{
		const UBOOL	Seen = Sun != INDEX_NONE && Suns[Sun] == Out.Sun;
		const FLOAT	Part = GetSunTurn( Out );
		if( Seen )
			Out.SunAim = Directions[Sun];
		Blocked += ((Seen ? Colors[Sun] : FVector(0,0,0)) - Above) * Part;
		const FLOAT	Turn = appAcos( Clamp(Aim | Out.SunAim,-1.0f,1.0f) );
		Aim = Turn > 0.01f ? (Aim * appSin((1.0f - Part) * Turn) + Out.SunAim * appSin(Part * Turn)).SafeNormal() : Out.SunAim;
	}

	const FLOAT		Ease = Fresh ? 1.0f : 1.0f - appExp( -2.0f * Passed / SHADOW_TURN_TIME );
	const FVector	Rest(
		1.0f - SHADOW_PALEST - (SHADOW_DARKEST - SHADOW_PALEST) * Clamp(Blocked.X / Max(Total.X,0.0001f),0.0f,1.0f),
		1.0f - SHADOW_PALEST - (SHADOW_DARKEST - SHADOW_PALEST) * Clamp(Blocked.Y / Max(Total.Y,0.0001f),0.0f,1.0f),
		1.0f - SHADOW_PALEST - (SHADOW_DARKEST - SHADOW_PALEST) * Clamp(Blocked.Z / Max(Total.Z,0.0001f),0.0f,1.0f) );
	Out.Rest += (Rest - Out.Rest) * Ease;

	// (to the steps of the sine table, so that the shadow is drawn and projected along the same line)
	Out.Rotation = (-Aim).Rotation();
	Out.Rotation.Pitch &= ~3;
	Out.Rotation.Yaw &= ~3;
	Out.Rotation.Roll = 0;
	unguard;
}

// Whether the projector is the own shadow of a pawn or a vehicle, not one a script aims itself (the menus' figures).
static UBOOL IsOwnShadow( AProjector* Projector, APawn* Pawn )
{
	if( AVehicle* Vehicle = Cast<AVehicle>(Pawn) )
		if( (AActor*)Vehicle->VehicleShadow == Projector )
			return 1;
	UObjectProperty* Prop = FindField<UObjectProperty>( Pawn->GetClass(), TEXT("PlayerShadow") );
	return Prop && *(UObject**)((BYTE*)Pawn + Prop->Offset) == Projector;
}

// How much more a surface takes of the shadow than its angle to the light gives (FProjectorRenderInfo::Facing): level ground
// takes all of a shadow that follows the lights, however low the sun is.
FLOAT ufrontShadowFacing( AProjector* Projector )
{
	UShadowBitmapMaterial* Texture = Cast<UShadowBitmapMaterial>(Projector->ProjTexture);
	FShadowLight* Light = Texture ? GShadowLights.Find(Texture) : NULL;
	return Light && Light->Projector == Projector ? 1.0f / Max(-Light->Rotation.Vector().Z,0.2f) : 1.0f;
}

//
// Called by AProjector::CalcMatrix, each time a projector attaches: aims a shadow that follows the lights. Its size
// where the caster is stays; the light's distance decides the angle.
//
void ufrontAimShadow( AProjector* Projector, FLOAT& Angle )
{
	guard(ufrontAimShadow);
	UShadowBitmapMaterial* Texture = Cast<UShadowBitmapMaterial>(Projector->ProjTexture);
	if( !Texture )
		return;
	if( !GShadowCfgParsed )
		ufrontParseShadowCfg();
	APawn* Pawn = Cast<APawn>(Texture->ShadowActor);

	// A vehicle gives its shadow a distance of its own (Vehicle.ShadowCullDistance). It grows as that of the others does,
	// unless it is longer than theirs as it is.
	AVehicle* Vehicle = Cast<AVehicle>(Pawn);
	if( Vehicle && (AActor*)Vehicle->VehicleShadow == Projector && Projector->CullDistance == Vehicle->ShadowCullDistance && Vehicle->ShadowCullDistance < GShadowCullDist )
		Projector->CullDistance = Texture->CullDistance = Vehicle->ShadowCullDistance * GShadowCullDist / SHADOW_CULL_DISTANCE;

	UFloatProperty* DistanceProp = FindField<UFloatProperty>( Projector->GetClass(), TEXT("LightDistance") );
	if( !GShadowFollow || !Pawn || !DistanceProp || Texture->bBlobShadow || Texture->Invalid || !IsOwnShadow(Projector,Pawn) )
	{
		GShadowLights.Remove( Texture );
		return;
	}

	FShadowLight Light;
	const FShadowLight* Before = GShadowLights.Find(Texture);
	if( Before && Before->Projector == Projector )
		Light = *Before;
	else
	{
		appMemzero( &Light, sizeof(Light) );
		Light.Projector	= Projector;
		Light.Reach		= Projector->MaxTraceDistance;
	}
	FindShadowLight( Pawn, FVector(0,0,1), Light );
	GShadowLights.Set( Texture, Light );

	// It reaches as far down as from above, and so fades alike, however low the sun is.
	Projector->MaxTraceDistance = appRound( Light.Reach / Max(-Light.Rotation.Vector().Z,0.33f) );

	// From above the light is near, so that the shadow is a little larger than its caster and shows around it. A sun is
	// infinitely far.
	const FLOAT Near		= SHADOW_SPREAD / Max( *(FLOAT*)((BYTE*)Projector + DistanceProp->Offset), 1.0f );
	const FLOAT Distance	= 1.0f / Max( Near * (1.0f - GetSunTurn(Light)), 1.0f / SHADOW_LIGHT_FAR );

	Angle = 2.0f * appAtan( 0.5f * Projector->DrawScale * Texture->USize / Distance ) * 180.0f / PI;
	Projector->Rotation		= Light.Rotation;
	Texture->LightDirection	= -Light.Rotation.Vector();
	Texture->LightDistance	= Distance;
	Texture->LightFOV		= Angle;
	unguard;
}

// Whether a shadow's texture still serves, which spares drawing its caster once more. It is drawn for each frame but for
// a parked vehicle (ten times a second) and a caster beyond the range of the original (25 times). The shadow itself always
// moves with its caster.
static UBOOL KeepShadow( UShadowBitmapMaterial* Texture )
{
	FShadowLight* Light = GShadowLights.Find( Texture );
	if( !Light )
		return 0;
	AActor*			Caster	= Texture->ShadowActor;
	AVehicle*		Vehicle	= Cast<AVehicle>( Caster );
	const FLOAT		Now		= Caster->Level->TimeSeconds;
	const UBOOL		Parked	= Vehicle && !Vehicle->bDriving && !Vehicle->Controller && Light->DrawnLocation == Caster->Location && Light->DrawnCaster == Caster->Rotation;
	const FLOAT		Lasts	= Parked ? SHADOW_PARKED_TIME : Light->Far ? SHADOW_FAR_TIME : 0.0f;
	if( Now >= Light->DrawnTime && Now < Light->DrawnTime + Lasts && Light->DrawnDistance == Texture->LightDistance && Light->DrawnRotation == Light->Rotation )
		return 1;
	Light->DrawnTime		= Now;
	Light->DrawnDistance	= Texture->LightDistance;
	Light->DrawnRotation	= Light->Rotation;
	Light->DrawnLocation	= Caster->Location;
	Light->DrawnCaster		= Caster->Rotation;
	return 0;
}

UBitmapMaterial* UShadowBitmapMaterial::Get(FTime Time,UViewport* Viewport)
{
	guard(UShadowBitmapMaterial::Get);

	if( bBlobShadow || Invalid || !Viewport->RenDev->SupportsRenderToTextureRGBA8888 || GIsPixomatic )
		return BlobShadow;

	if(Dirty && ShadowActor && KeepShadow(this))
		Dirty = 0;

	if(Dirty && ShadowActor) // gam
	{
	    FLOAT LastRenderTimeBackup = ShadowActor->LastRenderTime; // gam
	    
		FRenderInterface*	RI = Viewport->RI;
		FAuxRenderTarget*&	ShadowTexture = *(FAuxRenderTarget**)&TextureInterfaces[0];
		FAuxRenderTarget*&	TempRenderTarget = *(FAuxRenderTarget**)&TextureInterfaces[1];

		FVector		SavedLocation = Viewport->Actor->Location;
		FRotator	SavedRotation = Viewport->Actor->Rotation;
		INT			SavedSizeX = Viewport->SizeX,
					SavedSizeY = Viewport->SizeY;
		FLOAT		SavedScaleX = Viewport->ScaleX,
					SavedScaleY = Viewport->ScaleY;
		DWORD		SavedShowFlags = Viewport->Actor->ShowFlags;
		UBOOL		SavedCinematics = Viewport->bRenderCinematics;

        // sjs ---
        AActor*		CameraActor = Viewport->Actor;
	    FVector		CameraLocation;
	    FRotator	CameraRotation;
        FLOAT FovBias  = 1.0f;
        if( CameraActor )
        {
            CameraLocation = CameraActor->Location;
            CameraRotation = CameraActor->Rotation;
            FovBias = appTan( Viewport->Actor->FovAngle*(PI/360.f) );
            Viewport->Actor->eventPlayerCalcView(CameraActor,CameraLocation,CameraRotation);
        }
        // --- sjs

		USkeletalMeshInstance*	MeshInstance = (ShadowActor->DrawType == DT_Mesh && ShadowActor->Mesh) ? Cast<USkeletalMeshInstance>(ShadowActor->Mesh->MeshGetInstance(ShadowActor)) : NULL;

		FVector ShadowLocation = MeshInstance ? MeshInstance->GetBoneCoords(0).Origin : ShadowActor->Location + FVector(0,0,5),
				FrustumOrigin = ShadowLocation + LightDirection * LightDistance;

		Viewport->Actor->Location = FrustumOrigin;
		FShadowLight* Followed = GShadowLights.Find( this );
		Viewport->Actor->Rotation = Followed ? Followed->Rotation : (-LightDirection).Rotation();
		//Viewport->SizeX = USize;
		//Viewport->SizeY = VSize;
		Viewport->ScaleX = Viewport->ScaleY = 1.0f;
		Viewport->bRenderCinematics = 0;
		Viewport->Actor->ShowFlags &= ~SHOW_Projectors;

		// Render the shadow into a temporary texture.

		RI->PushState();

		if(!TempRenderTarget)
			TempRenderTarget = new FAuxRenderTarget(USize,VSize,(ETextureFormat)Format);

		GHackNoDepthTestRenderTarget = 1;
		if(RI->SetRenderTarget(TempRenderTarget))
		{
			// sjs --- distance fade shadows
            float ShadowAtten = 1.0f;
            // The distance arrives through this material's own CullDistance, which InitShadow copies
            // from the projector actor, whose class default ufrontApplyShadowCfg has set from
            // [ufront.Shadows]; only the curve is overridden here. Keeping the distance on the instance
            // means a mod that overrides CullDistance on its own projector still wins, and the fade
            // never disagrees with the actor-level cull.
            if( !GShadowCfgParsed )
                ufrontParseShadowCfg();
            if( CameraActor && CullDistance > 0.0f )
            {
                float effectiveDist = (ShadowLocation - CameraLocation).Size() * FovBias;
                float distRatio = effectiveDist / CullDistance;
                ShadowAtten = 1.0f-Clamp<FLOAT>(appPow(distRatio,GShadowFadeExp), 0.f, 1.f);
                if( Followed )
                    Followed->Far = effectiveDist > SHADOW_CULL_DISTANCE;
            }
            // --- sjs

			// Render the actor into the shadow texture (without worrying about lights and projectors).

			UBOOL	StoredAcceptProjectors	= ShadowActor->bAcceptsProjectors;
			INT		StoredRendMap			= Viewport->Actor->RendMap;
			Viewport->Actor->RendMap		= REN_PlainTex;
			ShadowActor->bAcceptsProjectors	= 0;

			// 128 leaves a surface as it is. The colour of a shadow that follows the lights is what it leaves of them.
			FColor CasterColor( 128, 128, 128, 255 - (BYTE)(ShadowDarkness * ShadowAtten) );
			if( Followed )
			{
				const FLOAT Strength = ShadowAtten * ShadowDarkness / 255.0f;
				CasterColor = FColor(
					appRound( 128.0f * (1.0f - Strength * (1.0f - Followed->Rest.X)) ),
					appRound( 128.0f * (1.0f - Strength * (1.0f - Followed->Rest.Y)) ),
					appRound( 128.0f * (1.0f - Strength * (1.0f - Followed->Rest.Z)) ),
					255 );
			}
			FShadowBitmapRenderInterface	ShadowRI(RI,CasterColor);
			FShadowSceneNode				SceneNode(Viewport,TempRenderTarget,ShadowActor,Viewport->Actor,Viewport->Actor->Location,Viewport->Actor->Rotation,LightFOV);

			RI->Clear(1,FColor(128,128,128,255),1,1.0f,1,~DEPTH_COMPLEXITY_MASK(Viewport));
			SceneNode.Render(&ShadowRI); // sjs

			Viewport->Actor->RendMap		= StoredRendMap;
			ShadowActor->bAcceptsProjectors	= StoredAcceptProjectors;

			RI->PopState();

			// Blur the shadow into the shadow texture.

			RI->PushState();

			if(!ShadowTexture)
				ShadowTexture = new FAuxRenderTarget(USize,VSize,(ETextureFormat)Format);

			if(RI->SetRenderTarget(ShadowTexture))
			{
				RI->Clear( 1, FColor(0,0,0) );

				FLOAT	Filter[3][3] = // amb - blurred is good
				{
					{ 1, 1, 1 },
					{ 1, 1, 1 },
					{ 1, 1, 1 }
				};
				FLOAT	FilterSum = 0.0f;

				for(INT Y = 0;Y < 3;Y++)
					for(INT X = 0;X < 3;X++)
						FilterSum += Filter[X][Y];

				DECLARE_STATIC_UOBJECT(
					UProxyBitmapMaterial,
					ShadowBitmapMaterial,
					{
					}
					);

				ShadowBitmapMaterial->SetTextureInterface(TempRenderTarget);

				DECLARE_STATIC_UOBJECT(
					UFinalBlend,
					BlurBlend,
					{
						BlurBlend->FrameBufferBlending = FB_Brighten;
						BlurBlend->Material = ShadowBitmapMaterial;
						BlurBlend->ZWrite = 0;
						BlurBlend->ZTest = 0;
					}
					);

				RI->EnableLighting(0,1);

				FCanvasUtil ShadowCanvas(ShadowTexture,RI);
				for(INT Y = 0;Y < 3;Y++)
				{
					for(INT X = 0;X < 3;X++)
					{
						ShadowCanvas.DrawTile(
							0,
							0,
							USize,
							VSize,
							-X * 1.5f + 1 * 1.5f,
							-Y * 1.5f + 1 * 1.5f,
							-X * 1.5f + USize + 1 * 1.5f,
							-Y * 1.5f + VSize + 1 * 1.5f,
							1.0f,
							BlurBlend,
							FColor(FPlane(1,1,1,Filter[X][Y] / FilterSum))
							);
					}
				}
				ShadowCanvas.Flush();

				RI->SetMaterial(NULL);

				Invalid = 0;
			}
			else
				Invalid = 1;
		}
		else
			Invalid = 1;

		RI->PopState();

		Viewport->Actor->Location = SavedLocation;
		Viewport->Actor->Rotation = SavedRotation;
		Viewport->SizeX = SavedSizeX;
		Viewport->SizeY = SavedSizeY;
		Viewport->ScaleX = SavedScaleX;
		Viewport->ScaleY = SavedScaleY;
		Viewport->bRenderCinematics = SavedCinematics;
		Viewport->Actor->ShowFlags = SavedShowFlags;

		Dirty = 0;

    	ShadowActor->LastRenderTime = LastRenderTimeBackup; // gam
	}

	if( Invalid )
		return BlobShadow;
	else
		return this;

	unguard;
}

