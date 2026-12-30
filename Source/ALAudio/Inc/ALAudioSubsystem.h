/*=============================================================================
	ALAudioSubsystem.h: Unreal OpenAL Audio interface object.
	Copyright 1999-2001 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Daniel Vogel.
	* Ported to Linux by Ryan C. Gordon.
=============================================================================*/

#ifndef _INC_ALAUDIOSUBSYSTEM
#define _INC_ALAUDIOSUBSYSTEM

/*------------------------------------------------------------------------------------
	Dependencies.
------------------------------------------------------------------------------------*/

#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,8)
#endif

#ifdef __EMSCRIPTEN__
// The web links openal-soft statically; include its headers for the function declarations FindProcs binds
// to directly.
#include <AL/al.h>
#include <AL/alc.h>
#else
#include "altypes.h"
#include "alctypes.h"
typedef struct ALCdevice_struct ALCdevice;
typedef struct ALCcontext_struct ALCcontext;
#endif

// EAX on every platform: the OpenAL shipped everywhere (openal-soft) implements EAX 2.0-5.0 itself. Whether
// it is there is decided at run time by the library: the EAX2.0/EAX3.0 extension strings and EAXSet/EAXGet
// in alGetProcAddress (UALAudioSubsystem::Init). A build of it without EAX reports neither.
#define SUPPORTS_EAX 1

#define DYNAMIC_BIND 1

#if SUPPORTS_EAX
// Windows gets GUID from <windows.h>; everywhere else it is the eax3.h layout, declared here first because the
// EAXSet/EAXGet typedefs below need it (eax3.h's own copy is behind the same GUID_DEFINED guard).
#if !defined(_WIN32) && !defined(GUID_DEFINED)
#define GUID_DEFINED
typedef struct _GUID
{
	unsigned int	Data1;
	unsigned short	Data2;
	unsigned short	Data3;
	unsigned char	Data4[8];
} GUID;
#endif
typedef ALenum (*EAXSet)(const GUID*, ALuint, ALuint, ALvoid*, ALuint);
typedef ALenum (*EAXGet)(const GUID*, ALuint, ALuint, ALvoid*, ALuint);
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif

/*------------------------------------------------------------------------------------
	Helpers
------------------------------------------------------------------------------------*/

// Constants.
#define MAX_AUDIOCHANNELS 64
#define NUM_VOICE_BUFFERS 10

#ifdef _WIN64
// OpenAL32.dll on both widths: the name cmake/OpenALMingw.cmake stages OpenAL Soft under, beside the exe.
#define AL_DLL TEXT("OpenAL32.dll")
#ifdef DEBUG
//#define AL_DEFAULT_DLL TEXT("DefOpenAL64D.dll")
//#define AL_DEFAULT_DLL TEXT("MiniAL64.dll")
#define AL_DEFAULT_DLL TEXT("DefOpenAL64.dll")
#else
#define AL_DEFAULT_DLL TEXT("DefOpenAL64.dll")
#endif
#elif __WIN32__
#define AL_DLL TEXT("OpenAL32.dll")
#ifdef DEBUG
//#define AL_DEFAULT_DLL TEXT("DefOpenAL32D.dll")
//#define AL_DEFAULT_DLL TEXT("MiniAL32.dll")
#define AL_DEFAULT_DLL TEXT("DefOpenAL32.dll")
#else
#define AL_DEFAULT_DLL TEXT("DefOpenAL32.dll")
#endif
#elif MACOSX
#define AL_DLL TEXT("./openal.dylib")
#define AL_DEFAULT_DLL TEXT("./openal.dylib")
#else
// AL_DLL is the OpenAL Soft built with the engine (beside the binary); the fallback is the system's.
#define AL_DLL TEXT("libopenal.so")
#define AL_DEFAULT_DLL TEXT("libopenal.so.1")
#endif

class UALAudioSubsystem;
class FALAudioStreamManager;

//
//	FALSoundBuffer.
//
class FALSoundBuffer
{
public:
	FALSoundBuffer( UALAudioSubsystem* AudioSubsystem );
	~FALSoundBuffer();

	void Reset();

	static FALSoundBuffer* Init( USound* Sound, UALAudioSubsystem* AudioSubsystem );

	UALAudioSubsystem*	AudioSubsystem;
	FALAudioStream*		AudioStream;
	BYTE*				AudioStreamData;
	USound*				Sound;
	TArray<ALuint>		BufferIds;
	INT					BufferQueueIndex,
						BufferUnqueueIndex;
	UBOOL				Dry;				// Plays without the listener's EAX effect.
};


//
//	OpenAL implementation of FSoundSource.
//
class ALAUDIO_API FALSoundSource : public FSoundSource
{
public:
	FALSoundSource( UALAudioSubsystem* AudioSubsystem );
	~FALSoundSource();

	UBOOL Update( FLOAT DeltaTime );

	void Play();
	void Stop();
	void Pause();

	UBOOL IsPaused() { return Paused; }
	UBOOL IsStopped();
	UBOOL IsFinished( FLOAT DeltaTime );

	UBOOL						Paused;
	ALuint						SourceId;
	FALSoundBuffer*				Buffer;
};


//
// OpenAL implementation of UAudioSubsystem.
//
class ALAUDIO_API UALAudioSubsystem : public UAudioSubsystem
{
	DECLARE_CLASS(UALAudioSubsystem,UAudioSubsystem,CLASS_Config,ALAudio)

	// Constructor.
	UALAudioSubsystem();
	void StaticConstructor();

	// UObject interface.
	void Destroy();
	void PostEditChange();
	void Shutdown();
	void ShutdownAfterError();
	void Serialize(FArchive& Ar);

	// UAudioSubsystem interface.

	// Initialization.
	virtual UBOOL Init();
	virtual void SetViewport( UViewport* Viewport );
	virtual void Flush( UBOOL Force );

	// Exec.
	virtual UBOOL Exec( const TCHAR* Cmd, FOutputDevice& Ar=*GLog );
	
	// Update.
	virtual UBOOL Update( FSceneNode* SceneNode );

	// Sound playback.
	virtual void PlaySound( FSoundSource* SoundSource );
	INT SeekStream( INT Handle, FLOAT Time );

	// VoIP handling.
	virtual UBOOL PlayVoicePacket( FVoiceInfo* VoiceInfo );

#ifdef WITH_LIPSINC	
	DOUBLE OffsetInSound( AActor* Actor, USound* Sound );
	UBOOL PauseSound( AActor* Actor, USound* Sound );
	UBOOL ResumeSound( AActor* Actor, USound* Sound );
	UBOOL StopSound( AActor* Actor, USound* Sound );
#endif

	// Notifications.
	virtual void NoteDestroy( AActor* Actor );
	virtual void NoteDestroy( USound* Sound );

	// Helper functions.
	virtual void SetTransientSource( FSoundSource* Source );
	virtual void SetEAXEffect();
#if WITH_SPEEX
	void UpdateVoiceChat();
#endif

#ifdef WITH_LIPSINC
	void PauseSound( INT Index );
	void ResumeSound( INT Index );
	void StopSound( INT Index );
#endif

	// Query functions.
	virtual FSoundSource* GetSource( INT SourceIndex ) { return Sources(SourceIndex); }
	virtual FSoundSource* GetTransientSource() { return TransientSource; }
	virtual INT GetNumSources() { return Sources.Num(); }
	
	// Dynamic binding.
	void FindProc( void*& ProcAddress, char* Name, char* SupportName, UBOOL& Supports, UBOOL AllowExt, UBOOL IsALC );
	void FindProcs( UBOOL AllowExt );
	UBOOL FindExt( const TCHAR* Name, UBOOL IsALC );

	// OpenAL
#if DYNAMIC_BIND
	#define AL_EXT(name) static UBOOL SUPPORTS##name;
	#define ALC_EXT(name) static UBOOL SUPPORTS##name;
	#define AL_PROC(ext,ret,func,parms) static ret (CDECL *func)parms;
	#define ALC_PROC(ext,ret,func,parms) static ret (CDECL *func)parms;
	#include "ALFuncs.h"
	#undef AL_EXT
	#undef ALC_EXT
	#undef AL_PROC
	#undef ALC_PROC
#endif

#if SUPPORTS_EAX
	static EAXGet alEAXGet;
	static EAXSet alEAXSet;
#endif

	// Error handling.
	static UBOOL alError( TCHAR* Text, UBOOL Log = 1 );

protected:
	// Variables.
	TArray<FALSoundSource*>		Sources;
	TArray<FALSoundBuffer*>		Buffers;
	FALSoundSource*				TransientSource;
	DOUBLE						LastHWUpdate,
								LastVoiceTime;
	UBOOL						DampenVolume;

	// AL specific.
	ALCdevice*					SoundDevice;
	ALCcontext*					SoundContext;
	void*						DLLHandle;
	INT							EAXVersion;

#if SAVE_SOUNDS
	TArray<BYTE>				RawSoundBeforeDenoiser,
								RawSoundAfterDenoiser;
#endif

#if WITH_SPEEX
	// Voice encoding/ decoding; only in a network game with voice chat on.
	FALVoiceModule*				VoiceModule;
#endif

	// Streaming sound.
	FALAudioStreamManager*		StreamManager;

	// Configuration.
	FLOAT						DopplerFactor,
								TimeBetweenHWUpdates,
								RollOff,
								SpatializedVoiceRadius,
								LocalZOffset;
	INT							MaxChannels,
								MaxEAXVersion;
	UBOOL						ReverseStereo,
								UsePrecache,
								UseEAX,
								Use3DSound,
								UseMMSYSTEM,
								UseDefaultDriver,
								DisablePitch,
								UseLowQualitySound,
								UseVAD,
								EnhancedDenoiser,
								UseSpatializedVoice,
								UseHRTF;			// headphone virtualisation; the player's choice, off by default

	friend class FALSoundSource;
	friend class FALSoundBuffer;
	friend class FALVoiceModule;
};

#define AUTO_INITIALIZE_REGISTRANTS_ALAUDIO	\
	UALAudioSubsystem::StaticClass();

#endif

