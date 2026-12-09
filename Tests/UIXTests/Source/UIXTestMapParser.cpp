//------------------------------------------------------------------------------------------------
// UIXTestMapParser.cpp
//
// Exercises the production GameCommon map-file reader with small synthetic v5 files. The stubs
// satisfy unrelated MapData.cpp dependencies; no landscape or rendering state is needed here.
//------------------------------------------------------------------------------------------------

#include <stdio.h>
#include <string.h>
#include "StandardDef.h"
#include "../../../GameCommon/Landscape/LandscapeCoords.h"
#include "../../../GameCommon/Landscape/MapData/MapData.h"

extern void MapFileLoad( char* pcFilename );

static int msnMapPacketCount = 0;
static unsigned char mabMapPacketPayload[4];

// MapData.cpp shares this translation unit with loader functions that this focused test does not call.
int LandscapeHeightmapGetSizeX( void ) { return( 512 ); }
extern "C" float LandscapeMapToWorldScale( void ) { return( 1.0f ); }
const char* LandscapeGetLevelRootPath( void ) { return( "." ); }
void MapTextureCodesInit( void ) {}
void MapTileDataInit( void ) {}
void MapTileDataFree( void ) {}
void PathDataLoad( void ) {}
void PathDataFree( void ) {}

static void UIXTestMapPacketHandler( int nPacketType, void* pxMapPacket )
{
	if ( nPacketType == MAP_FOREST )
	{
		msnMapPacketCount++;
		memcpy( mabMapPacketPayload, pxMapPacket, sizeof( mabMapPacketPayload ) );
	}
}

static void UIXTestMapPacketCountHandler( int nPacketType, void* pxMapPacket )
{
	if ( ( nPacketType == MAP_FOREST ) && ( pxMapPacket != NULL ) ) msnMapPacketCount++;
}

static BOOL UIXTestWriteMapFixture( const char* szFilename, const unsigned char* pbHeader, int nHeaderSize, const unsigned char* pbPacket, size_t uPacketSize )
{
FILE* pFile = fopen( szFilename, "wb" );

	if ( pFile == NULL ) return( FALSE );
	if ( ( fwrite( pbHeader, 1, nHeaderSize, pFile ) != (size_t)nHeaderSize ) ||
		 ( fwrite( pbPacket, 1, uPacketSize, pFile ) != uPacketSize ) )
	{
		fclose( pFile );
		remove( szFilename );
		return( FALSE );
	}
	fclose( pFile );
	return( TRUE );
}

int UIXTestMapParser( void )
{
static const unsigned char abValidHeader[16] = { 5, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0x80, 0x3F, 0, 0, 0, 2 };
static unsigned char abLegacyHeader[16] = { 4, 0, 0, 0, 8, 0, 0, 0 };
static const unsigned char abValidPacket[] = { 0x50, MAP_FOREST, 8, 0, 0x11, 0x22, 0x33, 0x44, 0x50, 0xFF, 4, 0 };
static const unsigned char abTruncatedPacket[] = { 0x50, MAP_FOREST, 8, 0, 0x11, 0x22 };
static const unsigned char abExpectedPayload[] = { 0x11, 0x22, 0x33, 0x44 };
static const char* aszInvalidHeaderPaths[] =
{
	"Data/uix_parser_map_nan_scale.map",
	"Data/uix_parser_map_infinite_scale.map",
	"Data/uix_parser_map_zero_size.map",
	"Data/uix_parser_map_negative_size.map",
	"Data/uix_parser_map_bad_coords.map",
};
unsigned char abHeader[16];
unsigned char abPacket[513];
int nFailed = 0;
int nLoop;

	MapDataRegisterPacketHandler( MAP_FOREST, UIXTestMapPacketHandler );
	msnMapPacketCount = 0;
	memcpy( abHeader, abValidHeader, sizeof( abHeader ) );
	if ( !UIXTestWriteMapFixture( "Data/uix_parser_valid.map", abHeader, 16, abValidPacket, sizeof( abValidPacket ) ) )
	{
		printf( "Map loader: FAILED to create valid fixture\n" );
		return( 1 );
	}
	MapFileLoad( "Data/uix_parser_valid.map" );
	if ( ( msnMapPacketCount != 1 ) || ( memcmp( mabMapPacketPayload, abExpectedPayload, sizeof( abExpectedPayload ) ) != 0 ) ||
		 ( MapDataGetMapSize() != 512 ) || ( MapDataGetCoordinateSystem() != 0 ) || ( MapDataGetScale() != 1.0f ) )
	{
		printf( "Map loader: FAILED to load valid v5 fixture\n" );
		nFailed++;
	}
	else
	{
		printf( "Map loader: PASS loaded valid v5 fixture and dispatched packet\n" );
	}
	remove( "Data/uix_parser_valid.map" );
	if ( UIXTestWriteMapFixture( "Data/uix_parser_legacy_v4.map", abLegacyHeader, 8, abValidPacket, sizeof( abValidPacket ) ) )
	{
		int nPacketCountBefore = msnMapPacketCount;
		MapFileLoad( "Data/uix_parser_legacy_v4.map" );
		if ( msnMapPacketCount != nPacketCountBefore + 1 )
		{
			printf( "Map loader: FAILED to load valid legacy v4 fixture\n" );
			nFailed++;
		}
		else
		{
			printf( "Map loader: PASS loaded valid legacy v4 fixture\n" );
		}
		remove( "Data/uix_parser_legacy_v4.map" );
	}
	else
	{
		printf( "Map loader: FAILED to create legacy v4 fixture\n" );
		nFailed++;
	}

	MapDataRegisterPacketHandler( MAP_FOREST, UIXTestMapPacketCountHandler );
	for ( nLoop = 0; nLoop <= 513; nLoop++ )
	{
		int nBytesToWrite = ( nLoop < 4 ) ? 4 : nLoop;
		int nPacketCountBefore = msnMapPacketCount;
		memset( abPacket, 0, sizeof( abPacket ) );
		abPacket[0] = 0x50;
		abPacket[1] = MAP_FOREST;
		abPacket[2] = (unsigned char)( nLoop & 0xFF );
		abPacket[3] = (unsigned char)( ( nLoop >> 8 ) & 0xFF );
		if ( !UIXTestWriteMapFixture( "Data/uix_parser_map_length.map", abValidHeader, 16, abPacket, nBytesToWrite ) )
		{
			printf( "Map loader: FAILED to create packet length fixture %d\n", nLoop );
			nFailed++;
			break;
		}
		MapFileLoad( "Data/uix_parser_map_length.map" );
		if ( ( nLoop >= 4 && nLoop <= 512 && msnMapPacketCount != nPacketCountBefore + 1 ) ||
			 ( ( nLoop < 4 || nLoop > 512 ) && msnMapPacketCount != nPacketCountBefore ) )
		{
			printf( "Map loader: FAILED packet length boundary %d\n", nLoop );
			nFailed++;
		}
		remove( "Data/uix_parser_map_length.map" );
	}
	if ( nFailed == 0 ) printf( "Map loader: PASS packet lengths 0 through 513\n" );

	for ( nLoop = 0; nLoop < (int)( sizeof( aszInvalidHeaderPaths ) / sizeof( aszInvalidHeaderPaths[0] ) ); nLoop++ )
	{
		memcpy( abHeader, abValidHeader, sizeof( abHeader ) );
		switch ( nLoop )
		{
			case 0: abHeader[10] = 0xC0; abHeader[11] = 0x7F; break; // NaN scale
			case 1: abHeader[8] = 0; abHeader[9] = 0; abHeader[10] = 0x80; abHeader[11] = 0x7F; break; // +infinity
			case 2: abHeader[14] = 0; abHeader[15] = 0; break;
			case 3: abHeader[14] = 0xFF; abHeader[15] = 0xFF; break;
			case 4: abHeader[12] = 2; break;
		}
		if ( !UIXTestWriteMapFixture( aszInvalidHeaderPaths[nLoop], abHeader, 16, abValidPacket, sizeof( abValidPacket ) ) )
		{
			printf( "Map loader: FAILED to create malformed header fixture %s\n", aszInvalidHeaderPaths[nLoop] );
			nFailed++;
			continue;
		}
		{
			int nPacketCountBefore = msnMapPacketCount;
			MapFileLoad( (char*)aszInvalidHeaderPaths[nLoop] );
			if ( ( msnMapPacketCount != nPacketCountBefore ) || ( MapDataGetMapSize() != 512 ) ||
				 ( MapDataGetCoordinateSystem() != 0 ) || ( MapDataGetScale() != 1.0f ) )
			{
				printf( "Map loader: FAILED accepted malformed header %s\n", aszInvalidHeaderPaths[nLoop] );
				nFailed++;
			}
		}
		remove( aszInvalidHeaderPaths[nLoop] );
	}

	if ( UIXTestWriteMapFixture( "Data/uix_parser_map_truncated.map", abValidHeader, 16, abTruncatedPacket, sizeof( abTruncatedPacket ) ) )
	{
		int nPacketCountBefore = msnMapPacketCount;
		MapFileLoad( "Data/uix_parser_map_truncated.map" );
		if ( msnMapPacketCount != nPacketCountBefore )
		{
			printf( "Map loader: FAILED dispatched truncated packet\n" );
			nFailed++;
		}
		remove( "Data/uix_parser_map_truncated.map" );
	}
	else
	{
		printf( "Map loader: FAILED to create truncated packet fixture\n" );
		nFailed++;
	}
	MapDataRegisterPacketHandler( MAP_FOREST, NULL );
	if ( nFailed == 0 ) printf( "Map loader: PASS rejected malformed headers and truncated packet\n" );
	return( nFailed );
}
