/*=============================================================================
	GL4Transcode.h: DXT textures transcoded to ASTC 4x4 or ETC2, for a GPU
	without S3TC. Without either, they are decompressed.
=============================================================================*/

#ifndef HEADER_GL4TRANSCODE
#define HEADER_GL4TRANSCODE

// The formats. Both take 16 bytes for a block of 4x4 texels, and both keep the alpha of every DXT format.
enum { GL4_ASTC_4x4 = 0x93B0 /* GL_COMPRESSED_RGBA_ASTC_4x4_KHR */, GL4_ETC2_RGBA = 0x9278 /* GL_COMPRESSED_RGBA8_ETC2_EAC */ };

// The format to transcode to, of those the GPU has: the better one this build can encode, or 0.
unsigned int GL4TranscodeFormat( bool HasASTC, bool HasETC2 );

// The size of an image in either format.
inline int GL4TranscodeSize( int Width, int Height ) { return ((Width+3)/4) * ((Height+3)/4) * 16; }

// Transcodes an image of whole blocks, DXT1, DXT3 or DXT5 by DXT's number, to GL4TranscodeSize bytes at Out; false
// when the encoder fails.
bool GL4TranscodeDXT( const void* Blocks, int DXT, int Width, int Height, unsigned int Format, void* Out );

#endif
