/*=============================================================================
	ALAudioCapture.cpp: Shared thread safe audio capture device.
	Copyright 2003 Epic Games, Inc. All Rights Reserved.

	Revision history:
	* Created by Daniel Vogel.
=============================================================================*/

#include "ALAudioPrivate.h"

// Speex filter.
extern "C" { void filter_mem2(float *x, float *num, float* den, float *y, int N, int ord, float *mem); }

//
//	FALAudioCaptureDevice::FALAudioCaptureDevice.
//
FALAudioCaptureDevice::FALAudioCaptureDevice()
{
	ALCaptureDevice		= NULL;
	CaptureBuffer		= NULL;
	CaptureBufferSize	= 0;
	RecordCount			= 0;
	appMemzero(FilterMemory,sizeof(FLOAT)*(FILTER_8K_SIZE-1));
}

//
//	FALAudioCaptureDevice::~FALAudioCaptureDevice.
//
FALAudioCaptureDevice::~FALAudioCaptureDevice()
{
	if( ALCaptureDevice )
	{
		UALAudioSubsystem::alcCaptureStop(ALCaptureDevice);
		UALAudioSubsystem::alcCaptureCloseDevice(ALCaptureDevice);
	}
	delete [] CaptureBuffer;
}

//
//	FALAudioCaptureDevice::Init - will only be called from within ALAudio.
//
UBOOL FALAudioCaptureDevice::Init()
{
	const ALsizei Frequency	= 16000;
	const ALsizei Samples	= Frequency * 5;	// Seconds of audio to buffer.

	if( UALAudioSubsystem::SUPPORTS_ALC_EXT_capture )
		ALCaptureDevice = UALAudioSubsystem::alcCaptureOpenDevice( NULL, Frequency, AL_FORMAT_MONO16, Samples );
	if( !ALCaptureDevice )
	{
		debugf(TEXT("ALAudio: Couldn't find a means to record audio."));
		return 0;
	}
	alc_capture_samples = UALAudioSubsystem::alcGetEnumValue( ALCaptureDevice, (ALubyte *) "ALC_CAPTURE_SAMPLES" );
	CaptureBuffer		= new SHORT[Samples];
	CaptureBufferSize	= Samples;
	debugf( TEXT("ALAudio: Using ALC_EXT_capture to record audio.") );
	return 1;
}

//
//	FALAudioCaptureDevice::Record.
//
void FALAudioCaptureDevice::Record()
{
	FScopeCriticalSection Lock( &CriticalSection );

	if( RecordCount++ == 0 )
	{
		if( ALCaptureDevice )
			UALAudioSubsystem::alcCaptureStart(ALCaptureDevice);
	}
}

//
//	FALAudioCaptureDevice::Stop.
//
void FALAudioCaptureDevice::Stop()
{
	FScopeCriticalSection Lock( &CriticalSection );

	if( --RecordCount <= 0 )
	{
		if( ALCaptureDevice )
			UALAudioSubsystem::alcCaptureStop(ALCaptureDevice);
	}
}

//
//	The number of recorded 16kHz samples that can be read now, at most the size of the buffer.
//
INT FALAudioCaptureDevice::GetPending()
{
	ALint Samples = 0;
	if( ALCaptureDevice )
		UALAudioSubsystem::alcGetIntegerv( ALCaptureDevice, alc_capture_samples, 1, &Samples );
	return Clamp<INT>( Samples, 0, CaptureBufferSize );
}

//
//	Read recorded samples into the buffer.
//
UBOOL FALAudioCaptureDevice::ReadPending( INT Samples )
{
	if( !ALCaptureDevice )
		return 0;
	UALAudioSubsystem::alcGetError( ALCaptureDevice );
	UALAudioSubsystem::alcCaptureSamples( ALCaptureDevice, CaptureBuffer, Samples );
	return !UALAudioSubsystem::alcGetError( ALCaptureDevice );
}

//
//	FALAudioCaptureDevice::GetCurrentOffset.
//
//	OpenAL has no offset into its buffer, reading always goes on where it stopped: what was recorded before now is
//	thrown away instead.
//
DWORD FALAudioCaptureDevice::GetCurrentOffset()
{
	FScopeCriticalSection Lock( &CriticalSection );

	for( INT Samples=GetPending(); Samples>0; Samples=GetPending() )
		if( !ReadPending( Samples ) )
			break;
	return 0;
}

//
//	FALAudioCaptureDevice::IsLost.
//
UBOOL FALAudioCaptureDevice::IsLost()
{
	// 0x313 is ALC_CONNECTED, which every device answers with ALC_EXT_disconnect.
	ALint Connected = 1;
	if( ALCaptureDevice && UALAudioSubsystem::alcIsExtensionPresent( ALCaptureDevice, (ALubyte*)"ALC_EXT_disconnect" ) )
		UALAudioSubsystem::alcGetIntegerv( ALCaptureDevice, 0x313, 1, &Connected );
	return !Connected;
}

//
//	FALAudioCaptureDevice::GetSamplesPerSecond.
//
DWORD FALAudioCaptureDevice::GetSamplesPerSecond()
{
	return 16000;
}

//
//	FALAudioCaptureDevice::GetAvailableSamples.
//
DWORD FALAudioCaptureDevice::GetAvailableSamples( DWORD Offset, EAudioCaptureType Type )
{
	FScopeCriticalSection Lock( &CriticalSection );

	return Type == CAPTURE_8KHZ_FLOAT ? GetPending() / 2 : GetPending(); // frequency conversion.
}

//
//	FALAudioCaptureDevice::GetSampleData.
//
FLOAT FALAudioCaptureDevice::GetSampleData( DWORD& Offset, void* Pointer, DWORD& Samples, EAudioCaptureType Type )
{
	FScopeCriticalSection Lock( &CriticalSection );

	const INT RawSamples = Min<INT>( Type == CAPTURE_8KHZ_FLOAT ? Samples * 2 : Samples, CaptureBufferSize );
	Offset	= 0;
	Samples = 0;
	if( !ReadPending( RawSamples ) )
		return 0.f;

	// Maximum gain in range 0..1.
	FLOAT MaximumGain = 0.f;
	for( INT i=0; i<RawSamples; i++ )
		MaximumGain = Max( MaximumGain, CaptureBuffer[i] / 32768.f );

	if( Type == CAPTURE_8KHZ_FLOAT )
	{
		// Filter 16kHz input, then leave out every other sample.
		FLOAT* FloatSrc = new FLOAT[RawSamples];
		for( INT i=0; i<RawSamples; i++ )
			FloatSrc[i] = CaptureBuffer[i];
		filter_mem2( FloatSrc, FilterNumerator, FilterDenominator, FloatSrc, RawSamples, FILTER_8K_SIZE-1, FilterMemory );
		Samples = RawSamples / 2;
		for( DWORD i=0; i<Samples; i++ )
			((FLOAT*)Pointer)[i] = FloatSrc[i*2];
		delete [] FloatSrc;
	}
	else
	{
		Samples = RawSamples;
		for( DWORD i=0; i<Samples; i++ )
		{
			if( Type == CAPTURE_16KHZ_FLOAT )
				((FLOAT*)Pointer)[i] = CaptureBuffer[i];
			else
				((SHORT*)Pointer)[i] = CaptureBuffer[i];
		}
	}
	return MaximumGain;
}

FLOAT FALAudioCaptureDevice::FilterNumerator[FILTER_8K_SIZE] = 
{
	0.0413379526609213f,0.0436872819013653f,0.0676740625504942f,-0.0172296616128663f,-0.0711813239119114f,-0.128576623176006f,
	-0.0711813239119116f,-0.0172296616128662f,0.0676740625504941f,0.0436872819013654f,0.0413379526609213f
};

FLOAT FALAudioCaptureDevice::FilterDenominator[FILTER_8K_SIZE] = 
{
	1.f,-2.9271450525137f,5.66048987056755f,-8.47759931415551f,9.43116686411878f,-8.59478639304787f,6.23976253450014f,
	-3.48380046532984f,1.53076294451108f,-0.435963555011292f,0.070863358848392f
};

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

