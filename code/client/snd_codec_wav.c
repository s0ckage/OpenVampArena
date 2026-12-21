/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 2005 Stuart Dalton (badcdev@gmail.com)

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "client.h"
#include "snd_codec.h"

/*
=================
FGetLittleLong
=================
*/
static int FGetLittleLong( fileHandle_t f ) {
	int		v;

	if (FS_Read( &v, sizeof(v), f ) != sizeof(v))
		return -1;

	return LittleLong( v);
}

/*
=================
FGetLittleShort
=================
*/
static short FGetLittleShort( fileHandle_t f ) {
	short	v;

	if (FS_Read( &v, sizeof(v), f ) != sizeof(v))
		return -1;

	return LittleShort( v);
}

/*
=================
S_ReadChunkInfo
=================
*/
static int S_ReadChunkInfo(fileHandle_t f, char *name)
{
	int len, r;

	name[4] = 0;

	r = FS_Read(name, 4, f);
	if(r != 4)
		return -1;

	len = FGetLittleLong(f);
	if( len < 0 ) {
		Com_Printf( S_COLOR_YELLOW "WARNING: Negative chunk length\n" );
		return -1;
	}

	return len;
}

/*
=================
S_FindRIFFChunk

Returns the length of the data in the chunk, or -1 if not found
=================
*/
static int S_FindRIFFChunk( fileHandle_t f, int end, const char *chunk ) {
	char	name[5];
	int		len, offset;

	while ( ( offset = FS_FTell(f) ) >= 0 && offset <= end - 8 ) {
		len = S_ReadChunkInfo(f, name);
		offset += 8;
		if ( len < 0 || len > end - offset ) return -1;
		// If this is the right chunk, return
		if( !Q_strncmp( name, chunk, 4 ) )
			return len;

		// Not the right chunk - skip it
		if ( (len & 1) && len == end - offset ) return -1;
		if ( FS_Seek( f, len + (len & 1), FS_SEEK_CUR ) < 0 ) return -1;
	}

	return -1;
}


/*
=================
S_ByteSwapRawSamples

If raw data has been loaded in little endian binary form, this must be done.
If raw data was calculated, as with ADPCM, this should not be called.
=================
*/
static void S_ByteSwapRawSamples( int samples, int width, int s_channels, const byte *data ) {
	int		i;

	if ( width != 2 ) {
		return;
	}
	if ( LittleShort( 256 ) == 256 ) {
		return;
	}

	if ( s_channels == 2 ) {
		samples <<= 1;
	}
	for ( i = 0 ; i < samples ; i++ ) {
		((short *)data)[i] = LittleShort( ((short *)data)[i] );
	}
}


/*
=================
S_ReadRIFFHeader
=================
*/
static qboolean S_ReadRIFFHeader(fileHandle_t file, int fileLength, snd_info_t *info)
{
	char signature[4];
	int riffLength, end, format, bits, fmtlen, align, padding;

	if (fileLength < 12 || FS_Read(signature, sizeof(signature), file) != sizeof(signature) ||
	    memcmp(signature, "RIFF", sizeof(signature))) return qfalse;
	riffLength = FGetLittleLong(file);
	if (riffLength < 4 || riffLength > fileLength - 8 ||
	    FS_Read(signature, sizeof(signature), file) != sizeof(signature) ||
	    memcmp(signature, "WAVE", sizeof(signature))) return qfalse;
	end = riffLength + 8;

	// Scan for the format chunk
	if((fmtlen = S_FindRIFFChunk(file, end, "fmt ")) < 16)
	{
		Com_Printf( S_COLOR_RED "ERROR: Missing or incomplete \"fmt\" chunk\n");
		return qfalse;
	}

	// Save the parameters
	format = FGetLittleShort(file);
	info->channels = FGetLittleShort(file);
	info->rate = FGetLittleLong(file);
	FGetLittleLong(file);
	align = FGetLittleShort(file);
	bits = FGetLittleShort(file);

	// The mixers consume unsigned 8-bit or signed 16-bit PCM frames.
	if (format != 1 || (info->channels != 1 && info->channels != 2) ||
	    info->rate <= 0 || (bits != 8 && bits != 16)) return qfalse;

	info->width = bits / 8;
	info->dataofs = 0;
	if (align != info->width * info->channels) return qfalse;

	// Include the container's alignment byte before scanning the next chunk.
	padding = fmtlen - 16 + (fmtlen & 1);
	if (padding && FS_Seek( file, padding, FS_SEEK_CUR ) < 0) return qfalse;

	// Scan for the data chunk
	if( (info->size = S_FindRIFFChunk(file, end, "data")) <= 0 || info->size % align )
	{
		Com_Printf( S_COLOR_RED "ERROR: Missing or incomplete PCM data\n");
		return qfalse;
	}
	info->samples = info->size / align;

	return qtrue;
}

// WAV codec
snd_codec_t wav_codec =
{
	"wav",
	S_WAV_CodecLoad,
	S_WAV_CodecOpenStream,
	S_WAV_CodecReadStream,
	S_WAV_CodecCloseStream,
	NULL
};

/*
=================
S_WAV_CodecLoad
=================
*/
void *S_WAV_CodecLoad(const char *filename, snd_info_t *info)
{
	fileHandle_t file;
	void *buffer;
	int length;

	// Try to open the file
	length = FS_FOpenFileRead(filename, &file, qtrue);
	if ( file == FS_INVALID_HANDLE )
	{
		return NULL;
	}

	// Read the RIFF header
	if(!S_ReadRIFFHeader(file, length, info))
	{
		FS_FCloseFile(file);
		Com_Printf( S_COLOR_RED "ERROR: Incorrect/unsupported format in \"%s\"\n",
				filename);
		return NULL;
	}

	// Allocate some memory
	buffer = Hunk_AllocateTempMemory(info->size);
	if(!buffer)
	{
		FS_FCloseFile(file);
		Com_Printf( S_COLOR_RED "ERROR: Out of memory reading \"%s\"\n",
				filename);
		return NULL;
	}

	// Read, byteswap
	if (FS_Read(buffer, info->size, file) != info->size)
	{
		Hunk_FreeTempMemory(buffer);
		FS_FCloseFile(file);
		Com_Printf( S_COLOR_RED "ERROR: Couldn't read \"%s\"\n", filename);
		return NULL;
	}

	S_ByteSwapRawSamples(info->samples, info->width, info->channels, (byte *)buffer);

	// Close and return
	FS_FCloseFile(file);
	return buffer;
}

/*
=================
S_WAV_CodecOpenStream
=================
*/
snd_stream_t *S_WAV_CodecOpenStream(const char *filename)
{
	snd_stream_t *rv;

	// Open
	rv = S_CodecUtilOpen(filename, &wav_codec);
	if(!rv)
		return NULL;

	// Read the RIFF header
	if(!S_ReadRIFFHeader(rv->file, rv->length, &rv->info))
	{
		S_CodecUtilClose(&rv);
		return NULL;
	}

	return rv;
}

/*
=================
S_WAV_CodecCloseStream
=================
*/
void S_WAV_CodecCloseStream(snd_stream_t *stream)
{
	S_CodecUtilClose(&stream);
}

/*
=================
S_WAV_CodecReadStream
=================
*/
int S_WAV_CodecReadStream(snd_stream_t *stream, int bytes, void *buffer)
{
	int remaining = stream->info.size - stream->pos;
	int samples;

	if(remaining <= 0)
		return 0;
	if(bytes > remaining)
		bytes = remaining;
	bytes = FS_Read(buffer, bytes, stream->file);
	if (bytes <= 0)
		return 0;
	stream->pos += bytes;
	samples = (bytes / stream->info.width) / stream->info.channels;
	S_ByteSwapRawSamples(samples, stream->info.width, stream->info.channels, buffer);
	return bytes;
}
