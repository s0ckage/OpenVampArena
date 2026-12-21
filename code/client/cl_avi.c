/*
===========================================================================
Copyright (C) 2005-2006 Tim Angus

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

// Expose STARTUPINFOEXW while retaining runtime loading of the optional APIs.
#if defined(_WIN32) && (!defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600)
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include "client.h"
#include "snd_local.h"

#define INDEX_FILE_EXTENSION ".index.dat"

#define MAX_RIFF_CHUNKS 16

#ifdef _WIN32
#include <windows.h>
#define USE_WIN32_NAMED_PIPES
#define WIN32_HANDLE_VALID(h) ((h) && (h) != INVALID_HANDLE_VALUE)
#endif

#include "cl_mp4.inc"

typedef struct audioFormat_s
{
  int rate;
  int format;
  int channels;
  int bits;

  int sampleSize;
  unsigned int totalBytes;
} audioFormat_t;

typedef struct aviFileData_s
{
  qboolean      fileOpen;
  qboolean      pipe;
  qboolean      mp4;
#ifdef USE_WIN32_NAMED_PIPES
  struct {
    HANDLE      input, process, event;
    qboolean    failed;
  } ffmpeg;
#endif
  fileHandle_t  f;
  char          fileName[ MAX_QPATH ];
  unsigned int  fileSize;
  unsigned int  moviOffset;
  unsigned int  moviSize;

  fileHandle_t  idxF;
  int           numIndices;

  int           frameRate;
  int           framePeriod;
  int           width, height;
  int           numVideoFrames;
  int           maxRecordSize;
  qboolean      motionJpeg;

  qboolean      audio;
  audioFormat_t a;
  int           numAudioFrames;
  int           audioTimelineFrames;
  int           audioFrameSize;

  int           chunkStack[ MAX_RIFF_CHUNKS ];
  int           chunkStackTop;

  byte          *cBuffer, *eBuffer;
} aviFileData_t;

static aviFileData_t afd;

#define MAX_AVI_BUFFER 2048

static byte buffer[ MAX_AVI_BUFFER ];
static int  bufIndex;
static int bytesInBuffer;

#ifdef USE_WIN32_NAMED_PIPES
static qboolean AVI_StartWindowsEncoder( const char *path, const char *format )
{
	char command[MAX_OSPATH * 3], logName[MAX_OSPATH + 8];
	wchar_t options[ARRAY_LEN(command)], logPath[ARRAY_LEN(logName)], pipeName[128];
	SECURITY_ATTRIBUTES inherit = { sizeof(inherit), NULL, TRUE };
	PROCESS_INFORMATION child = { 0 };
	unsigned int nonce;
	HANDLE reader, log;
	qboolean started = qfalse;

	Com_sprintf( command, sizeof(command), "ffmpeg -threads 0 -f avi -i pipe:0 -y %s \"%s\"", format, path );
	Com_sprintf( logName, sizeof(logName), "%s-log.txt", path );
	if ( !MultiByteToWideChar( CP_ACP, 0, command, -1, options, ARRAY_LEN(options) ) ||
		!MultiByteToWideChar( CP_ACP, 0, logName, -1, logPath, ARRAY_LEN(logPath) ) ||
		!Sys_RandomBytes( (byte *)&nonce, sizeof(nonce) ) )
		return qfalse;
	swprintf( pipeName, ARRAY_LEN(pipeName), L"\\\\.\\pipe\\OVA-AVI-%lu-%x",
		(unsigned long)GetCurrentProcessId(), nonce );
	if ( !Capture_CreateWindowsPipe( pipeName, &afd.ffmpeg.input, &afd.ffmpeg.event, &reader ) )
		return qfalse;

	FS_CreatePath( logName );
	log = CreateFileW( logPath, GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if ( !WIN32_HANDLE_VALID( log ) )
		log = CreateFileW( L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if ( WIN32_HANDLE_VALID( log ) ) {
		started = Capture_LaunchWindowsEncoder( NULL, options, reader, log, &child );
		CloseHandle( log );
	}
	CloseHandle( reader );
	if ( started ) {
		afd.ffmpeg.process = child.hProcess;
		CloseHandle( child.hThread );
	} else {
		CloseHandle( afd.ffmpeg.input );
		CloseHandle( afd.ffmpeg.event );
		afd.ffmpeg.input = afd.ffmpeg.event = NULL;
	}
	return started;
}
#endif


/*
===============
SafeFS_Write
===============
*/
static ID_INLINE void SafeFS_Write( const void *buf, unsigned int len, fileHandle_t f )
{
	if ( afd.mp4 ) {
		if ( !mp4.failed && !MP4_Write( buf, len ) ) mp4.failed = qtrue;
		return;
	}
#ifdef USE_WIN32_NAMED_PIPES
	if ( afd.pipe && afd.ffmpeg.input ) {
		if ( !afd.ffmpeg.failed && !Capture_WriteWindowsPipe( afd.ffmpeg.input, afd.ffmpeg.event, buf, len ) )
			afd.ffmpeg.failed = qtrue;
		return;
	}
#endif

	if ( FS_Write( buf, len, f ) < len )
		Com_Error( ERR_DROP, "Failed to write avi file" );
}


/*
===============
WRITE_STRING
===============
*/
static ID_INLINE void WRITE_STRING( const char *s )
{
  Com_Memcpy( &buffer[ bufIndex ], s, strlen( s ) );
  bufIndex += strlen( s );
}


/*
===============
WRITE_4BYTES
===============
*/
static ID_INLINE void WRITE_4BYTES( int x )
{
  buffer[ bufIndex + 0 ] = (byte)( ( x >>  0 ) & 0xFF );
  buffer[ bufIndex + 1 ] = (byte)( ( x >>  8 ) & 0xFF );
  buffer[ bufIndex + 2 ] = (byte)( ( x >> 16 ) & 0xFF );
  buffer[ bufIndex + 3 ] = (byte)( ( x >> 24 ) & 0xFF );
  bufIndex += 4;
}


/*
===============
WRITE_2BYTES
===============
*/
static ID_INLINE void WRITE_2BYTES( int x )
{
  buffer[ bufIndex + 0 ] = (byte)( ( x >>  0 ) & 0xFF );
  buffer[ bufIndex + 1 ] = (byte)( ( x >>  8 ) & 0xFF );
  bufIndex += 2;
}


/*
===============
START_CHUNK
===============
*/
static ID_INLINE void START_CHUNK( const char *s )
{
	if( afd.chunkStackTop >= MAX_RIFF_CHUNKS )
	{
		Com_Error( ERR_DROP, "ERROR: Top of chunkstack breached" );
	} 
	else 
	{
		afd.chunkStack[ afd.chunkStackTop ] = bufIndex;
		afd.chunkStackTop++;
		WRITE_STRING( s );
		WRITE_4BYTES( 0 );
	}
}


/*
===============
END_CHUNK
===============
*/
static ID_INLINE void END_CHUNK( void )
{
	int endIndex = bufIndex;

	if( afd.chunkStackTop <= 0 )
	{
		Com_Error( ERR_DROP, "ERROR: Bottom of chunkstack breached" );
	} 
	else
	{
		afd.chunkStackTop--;
		bufIndex = afd.chunkStack[ afd.chunkStackTop ];
		bufIndex += 4;
		WRITE_4BYTES( endIndex - bufIndex - 4 );
		bufIndex = endIndex;
		bufIndex = PAD( bufIndex, 2 );
	}
}


/*
===============
CL_WriteAVIHeader
===============
*/
static void CL_WriteAVIHeader( void )
{
  bufIndex = 0;
  afd.chunkStackTop = 0;

  START_CHUNK( "RIFF" );
  {
    WRITE_STRING( "AVI " );
    {
      START_CHUNK( "LIST" );
      {
        WRITE_STRING( "hdrl" );
        WRITE_STRING( "avih" );
        WRITE_4BYTES( 56 );                     //"avih" "chunk" size
        WRITE_4BYTES( afd.framePeriod );        //dwMicroSecPerFrame
        WRITE_4BYTES( afd.maxRecordSize * afd.frameRate ); //dwMaxBytesPerSec
        WRITE_4BYTES( 0 );                      //dwReserved1
        if ( afd.pipe )
          WRITE_4BYTES( 0x100 );                //dwFlags bits IS_INTERLEAVED=0x100
        else
          WRITE_4BYTES( 0x110 );                //dwFlags bits HAS_INDEX=0x10 and IS_INTERLEAVED=0x100
        WRITE_4BYTES( afd.numVideoFrames );     //dwTotalFrames
        WRITE_4BYTES( 0 );                      //dwInitialFrame

        if( afd.audio )                         //dwStreams
          WRITE_4BYTES( 2 );
        else
          WRITE_4BYTES( 1 );

        WRITE_4BYTES( afd.maxRecordSize );      //dwSuggestedBufferSize
        WRITE_4BYTES( afd.width );              //dwWidth
        WRITE_4BYTES( afd.height );             //dwHeight
        WRITE_4BYTES( 0 );                      //dwReserved[ 0 ]
        WRITE_4BYTES( 0 );                      //dwReserved[ 1 ]
        WRITE_4BYTES( 0 );                      //dwReserved[ 2 ]
        WRITE_4BYTES( 0 );                      //dwReserved[ 3 ]

        START_CHUNK( "LIST" );
        {
          WRITE_STRING( "strl" );
          WRITE_STRING( "strh" );
          WRITE_4BYTES( 56 );                   //"strh" "chunk" size
          WRITE_STRING( "vids" );

          if ( afd.motionJpeg && !afd.pipe )
            WRITE_STRING( "MJPG" );
          else
            WRITE_4BYTES( 0 );                  // BI_RGB

          WRITE_4BYTES( 0 );                    //dwFlags
          WRITE_4BYTES( 0 );                    //dwPriority
          WRITE_4BYTES( 0 );                    //dwInitialFrame

          WRITE_4BYTES( 1 );                    //dwTimescale
          WRITE_4BYTES( afd.frameRate );        //dwDataRate
          WRITE_4BYTES( 0 );                    //dwStartTime
          WRITE_4BYTES( afd.numVideoFrames );   //dwDataLength

          WRITE_4BYTES( afd.maxRecordSize );    //dwSuggestedBufferSize
          WRITE_4BYTES( -1 );                   //dwQuality
          WRITE_4BYTES( 0 );                    //dwSampleSize
          WRITE_2BYTES( 0 );                    //rcFrame
          WRITE_2BYTES( 0 );                    //rcFrame
          WRITE_2BYTES( afd.width );            //rcFrame
          WRITE_2BYTES( afd.height );           //rcFrame

          WRITE_STRING( "strf" );
          WRITE_4BYTES( 40 );                   //"strf" "chunk" size
          WRITE_4BYTES( 40 );                   //biSize
          WRITE_4BYTES( afd.width );            //biWidth
          WRITE_4BYTES( afd.height );           //biHeight
          WRITE_2BYTES( 1 );                    //biPlanes
          WRITE_2BYTES( 24 );                   //biBitCount

          if( afd.motionJpeg && !afd.pipe )     //biCompression
          {
            WRITE_STRING( "MJPG" );
            WRITE_4BYTES( afd.width *
              afd.height );                     //biSizeImage
          }
          else
          {
            WRITE_4BYTES( 0 );                  // BI_RGB
            WRITE_4BYTES( afd.width *
                afd.height * 3 );               //biSizeImage
          }

          WRITE_4BYTES( 0 );                    //biXPelsPetMeter
          WRITE_4BYTES( 0 );                    //biYPelsPetMeter
          WRITE_4BYTES( 0 );                    //biClrUsed
          WRITE_4BYTES( 0 );                    //biClrImportant
        }
        END_CHUNK( );

        if( afd.audio )
        {
          START_CHUNK( "LIST" );
          {
            WRITE_STRING( "strl" );
            WRITE_STRING( "strh" );
            WRITE_4BYTES( 56 );                 //"strh" "chunk" size
            WRITE_STRING( "auds" );
            WRITE_4BYTES( 0 );                  //FCC
            WRITE_4BYTES( 0 );                  //dwFlags
            WRITE_4BYTES( 0 );                  //dwPriority
            WRITE_4BYTES( 0 );                  //dwInitialFrame

            WRITE_4BYTES( afd.a.sampleSize );   //dwTimescale
            WRITE_4BYTES( afd.a.sampleSize *
                afd.a.rate );                   //dwDataRate
            WRITE_4BYTES( 0 );                  //dwStartTime
            WRITE_4BYTES( afd.a.totalBytes /
                afd.a.sampleSize );             //dwDataLength

            WRITE_4BYTES( 0 );                  //dwSuggestedBufferSize
            WRITE_4BYTES( -1 );                 //dwQuality
            WRITE_4BYTES( afd.a.sampleSize );   //dwSampleSize
            WRITE_2BYTES( 0 );                  //rcFrame
            WRITE_2BYTES( 0 );                  //rcFrame
            WRITE_2BYTES( 0 );                  //rcFrame
            WRITE_2BYTES( 0 );                  //rcFrame

            WRITE_STRING( "strf" );
            WRITE_4BYTES( 18 );                 //"strf" "chunk" size
            WRITE_2BYTES( afd.a.format );       //wFormatTag
            WRITE_2BYTES( afd.a.channels );     //nChannels
            WRITE_4BYTES( afd.a.rate );         //nSamplesPerSec
            WRITE_4BYTES( afd.a.sampleSize *
                afd.a.rate );                   //nAvgBytesPerSec
            WRITE_2BYTES( afd.a.sampleSize );   //nBlockAlign
            WRITE_2BYTES( afd.a.bits );         //wBitsPerSample
            WRITE_2BYTES( 0 );                  //cbSize
          }
          END_CHUNK( );
        }
      }
      END_CHUNK( );

      afd.moviOffset = bufIndex;

      START_CHUNK( "LIST" );
      {
        WRITE_STRING( "movi" );
      }
    }
  }
}


qboolean CL_ValidatePipeFormat( const char *s )
{
	int p = 0;
	while ( *s != '\0' )
	{
		// deny directory traversal patterns
		if ( *s == '.' && *(s+1) == '.' && ( *(s+2) == PATH_SEP || *(s+2) == PATH_SEP_FOREIGN ) )
			return qfalse;
		// deny "::"
		if ( *s == ':' && *(s+1) == ':' )
			return qfalse;
		// deny redirections/special characters
		if ( *s == '>' || *s == '&' )
			return qfalse;
		// single '|' can be used to specify extension
		if ( *s == '|' )
			p++;
		s++;
	}
	if ( p > 1 ) {
		return qfalse;
	}
	return qtrue;
}


/*
===============
CL_OpenAVIForWriting

Creates an AVI file and gets it into a state where writing the actual data can begin.

If pipeFormat is non-null/non-empty then open ffmpeg encoder stream redirection
===============
*/
qboolean CL_OpenAVIForWriting( const char *fileName, const char *pipeFormat, qboolean reopen, qboolean mp4Output )
{
	size_t captureBytes, encodeBytes;
	if ( afd.fileOpen )
		return qfalse;

	if ( cls.captureWidth <= 0 || cls.captureHeight <= 0 ||
	     (size_t)cls.captureWidth > ((INT_MAX - 15) / 4u) / (size_t)cls.captureHeight ) {
		Com_Printf( "Video capture resolution is invalid or too large. Select a smaller resolution.\n" );
		return qfalse;
	}
	captureBytes = (size_t)cls.captureWidth * cls.captureHeight * 4 + 15;
	encodeBytes = (size_t)PAD( cls.captureWidth * 3, AVI_LINE_PADDING ) * cls.captureHeight;
	if ( !reopen && captureBytes + encodeBytes + 128 > (size_t)Z_AvailableMemory() ) {
		Com_Printf( "Not enough video capture memory. Select a smaller resolution.\n" );
		return qfalse;
	}

	if ( reopen )
	{
		// keep currently allocated buffers
		byte *cBuffer = afd.cBuffer;
		byte *eBuffer = afd.eBuffer;
		Com_Memset( &afd, 0, sizeof( aviFileData_t ) );
		afd.cBuffer = cBuffer;
		afd.eBuffer = eBuffer;
	}
	else
	{
		Com_Memset( &afd, 0, sizeof( aviFileData_t ) );
	}

	if ( mp4Output ) {
		if ( !Cvar_VariableIntegerValue( "s_ovaAudioActive" ) ) {
			CL_ReplayCaptureFeedback( "Enable sound before starting an MP4 recording." );
			Com_Printf( "MP4 capture needs an active sound output. Enable sound and restart audio.\n" );
			return qfalse;
		}
		if ( !Q_stricmp( Cvar_VariableString( "s_backend" ), "OpenAL" ) ||
			dma.speed <= 0 || dma.channels <= 0 || dma.samplebits <= 0 ) {
			CL_ReplayCaptureFeedback( "MP4 requires the software audio mixer." );
			Com_Printf( "MP4 capture needs the software audio mixer. Reopen the offline replay.\n" );
			return qfalse;
		}
		if ( !MP4_Start( fileName ) ) return qfalse;
		afd.mp4 = afd.pipe = qtrue;
	} else if ( pipeFormat != NULL ) // ffmpeg-redirected encoding
	{
		const char* ospath = FS_BuildOSPath( Cvar_VariableString( "fs_homepath" ), "", fileName );
#ifdef USE_WIN32_NAMED_PIPES
		if ( !AVI_StartWindowsEncoder( ospath, pipeFormat ) ) {
			Com_Printf( S_COLOR_ERROR "Could not start the AVI encoder. Check that FFmpeg is installed and the output is writable.\n" );
			return qfalse;
		}
#else // ! USE_WIN32_NAMED_PIPES
		char cmd[MAX_OSPATH*3];
		const char *cmd_fmt = "ffmpeg -threads 0 -f avi -i - -y %s \"%s\" 2> \"%s-log.txt\"";
		Com_sprintf( cmd, sizeof( cmd ), cmd_fmt, pipeFormat, ospath, ospath );

		if ( (afd.f = FS_PipeOpenWrite( cmd, fileName )) == FS_INVALID_HANDLE )
			return qfalse;
#endif
	}
	else // direct uncompressed/mjpeg AVI write
	{
		if ( (afd.f = FS_FOpenFileWrite( fileName )) == FS_INVALID_HANDLE )
			return qfalse;

		if ( (afd.idxF = FS_FOpenFileWrite( va( "%s" INDEX_FILE_EXTENSION, fileName ) )) == FS_INVALID_HANDLE )
		{
			FS_FCloseFile( afd.f );
			return qfalse;
		}
	}

	Q_strncpyz( afd.fileName, fileName, sizeof( afd.fileName ) );

	afd.frameRate = cl_aviFrameRate->integer;
	afd.framePeriod = (int)(1000000.0 / afd.frameRate);

	afd.width = cls.captureWidth;
	afd.height = cls.captureHeight;

	if ( cl_aviMotionJpeg->integer && !afd.pipe && pipeFormat == NULL )
		afd.motionJpeg = qtrue;
	else
		afd.motionJpeg = qfalse;

	if ( !reopen )
	{
		// Buffers only need to store RGB pixels.
		// Allocate a bit more space for the capture buffer to account for possible
		// padding at the end of pixel lines, and padding for alignment
		afd.cBuffer = Z_Malloc( captureBytes );
		// Raw AVI pixel lines start on 4-byte boundaries.
		afd.eBuffer = Z_Malloc( encodeBytes );
	}

	afd.a.rate = dma.speed;
	afd.a.format = dma.isfloat ? WAVE_FORMAT_IEEE_FLOAT : WAV_FORMAT_PCM;
	afd.a.channels = dma.channels;
	afd.a.bits = dma.samplebits;
	afd.a.sampleSize = (afd.a.bits * afd.a.channels) / 8;

	afd.audioFrameSize = ceil( (float)(afd.a.rate * afd.a.sampleSize) / (float)afd.frameRate );

	if ( Cvar_VariableIntegerValue( "s_initsound" ) == 0 || afd.audioFrameSize <= 0 )
	{
		afd.audio = qfalse;
	}
	else
	{
		afd.audio = qtrue;
	}

	// This doesn't write a real header, but allocates the
	// correct amount of space at the beginning of the file
	CL_WriteAVIHeader();

	if ( pipeFormat != NULL || afd.mp4 )
	{
		afd.pipe = qtrue;
		SafeFS_Write( buffer, bufIndex, afd.f );
		bufIndex = 0;
	}
	else
	{
		SafeFS_Write( buffer, bufIndex, afd.f );
		afd.fileSize = bufIndex;

		bufIndex = 0;
		START_CHUNK( "idx1" );
		SafeFS_Write( buffer, bufIndex, afd.idxF );

		afd.moviSize = 4; // For the "movi"
	}

	afd.fileOpen = qtrue;
	bytesInBuffer = 0;
	if ( afd.mp4 && mp4.failed ) {
		CL_CloseAVI( qfalse );
		return qfalse;
	}
#ifdef USE_WIN32_NAMED_PIPES
	if ( afd.ffmpeg.failed ) {
		CL_CloseAVI( qfalse );
		return qfalse;
	}
#endif
	if ( afd.mp4 ) Cvar_Set( "cl_ovaMP4Recording", "1" );

	return qtrue;
}


#define AVI_SEGMENT_SIZE UINT_MAX

/*
===============
CL_CheckFileSize
===============
*/
static qboolean CL_CheckFileSize( int bytesToAdd )
{
	unsigned int newFileSize;

	if ( afd.pipe )
	{
		return qfalse;
	}

	newFileSize =
		afd.fileSize +                // Current file size
		bytesToAdd +                  // What we want to add
		( afd.numIndices * 16 ) +     // The index
		4;                            // The index size

	// I assume all the operating systems
	// we target can handle a 2Gb file
	//if( newFileSize > INT_MAX )
	if ( newFileSize >= AVI_SEGMENT_SIZE || newFileSize < afd.fileSize )
	{
		if ( !CL_CloseAVI( qtrue ) ||
		     !CL_OpenAVIForWriting( va( "%s-%02d.avi", clc.videoName, ++clc.videoIndex ), NULL, qtrue, qfalse ) ) {
			Z_Free( afd.cBuffer );
			Z_Free( afd.eBuffer );
			afd.cBuffer = afd.eBuffer = NULL;
			Com_Printf( "Video recording stopped. The next AVI segment could not be opened. Check free space and the videos directory.\n" );
		}

		return qtrue;
	}

	return qfalse;
}


/*
===============
CL_WriteAVIVideoFrame
===============
*/
void CL_WriteAVIVideoFrame( const byte *imageBuffer, int size )
{
	unsigned int chunkOffset;
	int		chunkSize = 8 + size;
	int		paddingSize = PADLEN( size, 2 );
	byte	padding[ 4 ] = { 0 };

	if ( !afd.fileOpen )
		return;

	// Chunk header + contents + padding
	CL_CheckFileSize( chunkSize + paddingSize );
	if ( !afd.fileOpen ) return;
	chunkOffset = afd.fileSize - afd.moviOffset - 8;

	bufIndex = 0;
	WRITE_STRING( "00dc" );
	WRITE_4BYTES( size );

	SafeFS_Write( buffer, 8, afd.f );
	SafeFS_Write( imageBuffer, size, afd.f );
	SafeFS_Write( padding, paddingSize, afd.f );

	afd.numVideoFrames++;

	if ( size > afd.maxRecordSize )
		afd.maxRecordSize = size;

	if ( afd.pipe )
		return;

	afd.fileSize += ( chunkSize + paddingSize );
	afd.moviSize += ( chunkSize + paddingSize );

	// Index
	bufIndex = 0;
	WRITE_STRING( "00dc" );           //dwIdentifier
	WRITE_4BYTES( 0x00000010 );       //dwFlags (all frames are KeyFrames)
	WRITE_4BYTES( chunkOffset );      //dwOffset
	WRITE_4BYTES( size );             //dwLength
	SafeFS_Write( buffer, 16, afd.idxF );

	afd.numIndices++;
}


#define PCM_BUFFER_SIZE 44100

static byte pcmCaptureBuffer[ PCM_BUFFER_SIZE ];

/*
===============
CL_FlushAudioBuffer
===============
*/
static void CL_FlushCaptureBuffer( void ) 
{
	unsigned int chunkOffset = afd.fileSize - afd.moviOffset - 8;
	int   chunkSize = 8 + bytesInBuffer;
	int   paddingSize = PADLEN( bytesInBuffer, 2 );
	byte  padding[ 4 ] = { 0 };

	if ( !bytesInBuffer )
		return;

	bufIndex = 0;
	WRITE_STRING( "01wb" );
	WRITE_4BYTES( bytesInBuffer );

	SafeFS_Write( buffer, 8, afd.f );
	SafeFS_Write( pcmCaptureBuffer, bytesInBuffer, afd.f );
	SafeFS_Write( padding, paddingSize, afd.f );

	afd.numAudioFrames++;

	if ( !afd.pipe )
	{
		afd.fileSize += ( chunkSize + paddingSize );
		afd.moviSize += ( chunkSize + paddingSize );
		afd.a.totalBytes += bytesInBuffer;
		// Index
		bufIndex = 0;
		WRITE_STRING( "01wb" );           //dwIdentifier
		WRITE_4BYTES( 0 );                //dwFlags
		WRITE_4BYTES( chunkOffset );      //dwOffset
		WRITE_4BYTES( bytesInBuffer );    //dwLength
		SafeFS_Write( buffer, 16, afd.idxF );
		afd.numIndices++;
	}

	bytesInBuffer = 0;
}


/*
===============
CL_WriteAVIAudioFrame
===============
*/
void CL_WriteAVIAudioFrame( const byte *pcmBuffer, int size )
{
	if ( CL_ReplayCapturePaused() ) return;
	if ( !afd.audio )
		return;

	if ( !afd.fileOpen )
		return;

	// Chunk header + contents + padding
	CL_CheckFileSize( 8 + bytesInBuffer + size + 2 );
	if ( !afd.fileOpen ) return;
	if ( bytesInBuffer + size > PCM_BUFFER_SIZE )
	{
		Com_Printf( S_COLOR_WARNING "WARNING: Audio capture buffer overflow -- truncating\n" );
		size = PCM_BUFFER_SIZE - bytesInBuffer;
	}

	// Only write if we have a frame's worth of audio
	if ( bytesInBuffer >= afd.audioFrameSize )
	{
		CL_FlushCaptureBuffer();
	}

	if ( pcmBuffer ) 
	{
		Com_Memcpy( &pcmCaptureBuffer[ bytesInBuffer ], pcmBuffer, size );
		bytesInBuffer += size;
	}
}


/*
===============
CL_TakeVideoFrame
===============
*/
void CL_TakeVideoFrame( void )
{
	// AVI file isn't open
	if( !afd.fileOpen )
		return;

	re.TakeVideoFrame( afd.width, afd.height,
		afd.cBuffer, afd.eBuffer, afd.motionJpeg );
}


/*
===============
CL_CloseAVI

Closes the AVI file and writes an index chunk
===============
*/
qboolean CL_CloseAVI( qboolean reopen )
{
	int indexRemainder;
	int indexSize;
	const char *idxFileName;

	// AVI file isn't open
	if ( !afd.fileOpen )
	{
		return qfalse;
	}

	/* A normal demo can end between submission of the last video frame and
	 * the client's regular audio update. Mix that submitted interval before EOF. */
	if ( afd.mp4 && !mp4.failed && afd.audioTimelineFrames + 1 == afd.numVideoFrames )
		S_Update( 0 );
	CL_FlushCaptureBuffer();

	if ( !reopen )
	{
		Z_Free( afd.cBuffer );
		Z_Free( afd.eBuffer );
	}

	if ( afd.pipe )
	{
		if ( afd.mp4 ) {
			const qboolean synced = afd.audioTimelineFrames == afd.numVideoFrames;
			if ( !synced && !mp4.failed )
				Com_Printf( "MP4 captured %i audio intervals for %i video frames.\n",
					afd.audioTimelineFrames, afd.numVideoFrames );
			afd.fileOpen = afd.pipe = afd.mp4 = qfalse;
			Cvar_Set( "cl_ovaMP4Recording", "0" );
			return MP4_Finish( !mp4.failed && synced && afd.numVideoFrames && afd.numAudioFrames );
		}
		Com_DPrintf( "Wrote %d:%d frames to pipe %s\n", afd.numVideoFrames, afd.numAudioFrames, afd.fileName );
		if ( afd.f != FS_INVALID_HANDLE )
		{
			FS_FCloseFile( afd.f );
			afd.f = FS_INVALID_HANDLE;
		}
#ifdef USE_WIN32_NAMED_PIPES
		if ( afd.ffmpeg.input ) {
			const qboolean complete = Capture_JoinWindowsEncoder( afd.ffmpeg.input, afd.ffmpeg.process,
				afd.ffmpeg.event, !afd.ffmpeg.failed );
			afd.ffmpeg.input = afd.ffmpeg.process = afd.ffmpeg.event = NULL;
			afd.fileOpen = afd.pipe = qfalse;
			if ( !complete )
				Com_Printf( "The AVI encoder could not finish. Check the FFmpeg log.\n" );
			return complete;
		}
#endif
		afd.fileOpen = qfalse;
		afd.pipe = qfalse;
		return qtrue;
	}

	idxFileName = va( "%s" INDEX_FILE_EXTENSION, afd.fileName );
	indexSize = afd.numIndices * 16;

	afd.fileOpen = qfalse;

	FS_Seek( afd.idxF, 4, FS_SEEK_SET );
	bufIndex = 0;
	WRITE_4BYTES( indexSize );
	SafeFS_Write( buffer, bufIndex, afd.idxF );
	FS_FCloseFile( afd.idxF );
	afd.idxF = FS_INVALID_HANDLE;

	// Write index

	// Open the temp index file
	if ( ( indexSize = FS_Home_FOpenFileRead( idxFileName, &afd.idxF ) ) <= 0 )
	{
		if ( afd.idxF != FS_INVALID_HANDLE ) 
		{
			FS_FCloseFile( afd.idxF );
		}
		FS_FCloseFile( afd.f );
		return qfalse;
	}

	indexRemainder = indexSize;

	// Append index to end of avi file
	while ( indexRemainder > MAX_AVI_BUFFER )
	{
		FS_Read( buffer, MAX_AVI_BUFFER, afd.idxF );
		SafeFS_Write( buffer, MAX_AVI_BUFFER, afd.f );
		afd.fileSize += MAX_AVI_BUFFER;
		indexRemainder -= MAX_AVI_BUFFER;
	}

	FS_Read( buffer, indexRemainder, afd.idxF );
	SafeFS_Write( buffer, indexRemainder, afd.f );
	afd.fileSize += indexRemainder;
	FS_FCloseFile( afd.idxF );

	// Remove temp index file
	FS_HomeRemove( idxFileName );

	// Write the real header
	FS_Seek( afd.f, 0, FS_SEEK_SET );
	CL_WriteAVIHeader();

	bufIndex = 4;
	WRITE_4BYTES( afd.fileSize - 8 ); // "RIFF" size

	bufIndex = afd.moviOffset + 4;    // Skip "LIST"
	WRITE_4BYTES( afd.moviSize );

	SafeFS_Write( buffer, bufIndex, afd.f );

	FS_FCloseFile( afd.f );

	Com_DPrintf( "Wrote %d:%d frames to %s\n", afd.numVideoFrames, afd.numAudioFrames, afd.fileName );

	return qtrue;
}


/*
===============
CL_VideoRecording
===============
*/
qboolean CL_VideoRecording( void )
{
	return afd.fileOpen;
}

qboolean CL_MP4Recording( void ) {
	return afd.fileOpen && afd.mp4;
}

int CL_VideoFrameRate( void ) {
	return afd.frameRate;
}

int CL_OfflineReplayRecordingFps( void ) {
	if ( afd.fileOpen && afd.mp4 && CL_ReplayActive() && !CL_ReplayCapturePaused() )
		return afd.frameRate;
	return 0;
}

qboolean CL_CaptureSoundFrame( void ) {
	if ( CL_ReplayCapturePaused() ) return qfalse;
	if ( afd.mp4 ) {
		/* Sound can update while CGAME is coming back after an audio restart.
		 * Only advance the sample clock for a frame the renderer submitted. */
		if ( afd.audioTimelineFrames == afd.numVideoFrames ) return qfalse;
		++afd.audioTimelineFrames;
	}
	return qtrue;
}

void CL_CheckVideoCapture( void ) {
	if ( !afd.fileOpen ) return;
#ifdef USE_WIN32_NAMED_PIPES
	/* Renderer/audio callbacks only mark an I/O failure. Stop on the client
	 * frame so the replay and renderer stay registered. */
	if ( afd.ffmpeg.failed ) {
		CL_CloseAVI( qfalse );
		return;
	}
#endif
	if ( !afd.mp4 ) return;
	if ( mp4.failed || MP4_MustStopForResources() )
		CL_CloseAVI( qfalse );
	else
		MP4_ReportProgress( afd.numVideoFrames, afd.frameRate );
}

void CL_InvalidateMP4Capture( void ) {
	if ( afd.fileOpen && afd.mp4 ) mp4.failed = qtrue;
}
