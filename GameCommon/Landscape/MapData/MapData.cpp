
#include <stdio.h>
#include <float.h>
#include "StandardDef.h"
#include "Engine.h"

#include "../LandscapeHeightmap.h"
#include "../LandscapeCoords.h"
#include "../Landscape.h"

#include "MapTextureCodes.h"
#include "MapTileData.h"
#include "MapData.h"
#include "PathFinding.h"

#define		MAP_FILE_VERSION		5

#define		MAP_MSGCODE_ID			0x50

typedef struct
{
	int		nVersion;
	int		nSizeOfHeader;

	float	fMapScale;
	BYTE	bMapCoordSystem;
	BYTE	bPad1;
	short	wMapTileSize;

} MAP_FILE_HEADER;

typedef struct
{
	BYTE		bMsgCode;
	BYTE		bPacketType;
//	char		cLen;
//	BYTE		bPad1;
	short		wLen;

} MAP_MSG_HEADER;


int		mnNumPacketsInMap = 0;
BYTE*	mpbMapPacketMem = NULL;
int		mnMapPacketMemSize = 0;

//float	fUniMapToWorldScale = (115.0f/256.0f);		// This is the world size of 1 standard universal tile

float	mfMapDataScale = 1.0f;
int		mnMapDataMapSize = 256;
int		mnMapDataCoordSystem = 1;

MapPacketHandler		maMapPacketHandlers[MAX_NUM_VALID_MAP_PACKET_TYPES] = { NULL };


void		MapDataConvertMapCoordinate( int* pnMapX, int* pnMapY )
{
int		nMapX = *pnMapX;
int		nMapY = *pnMapY;

	if ( mnMapDataCoordSystem == 1 )
	{
		*pnMapX = (mnMapDataMapSize-1) - nMapX;
		*pnMapY = (mnMapDataMapSize-1) - nMapY;
	}
	else
	{
		*pnMapX = nMapX;
		*pnMapY = nMapY;
	}

}


VECT	MapDataConvertCoordinate( float fX, float fY )
{
VECT	xPos;
int		nLandscapeHeightmapSize = LandscapeHeightmapGetSizeX();
float	fHeightmapSizeMod;
float	fThisLandscapeScale = LandscapeMapToWorldScale();

	fHeightmapSizeMod = (float) nLandscapeHeightmapSize / mnMapDataMapSize;	
	// Convert the island/universal world coord into island/universal map coord 
	xPos.x = (fX * mfMapDataScale);
	xPos.y = (fY * mfMapDataScale);

	// uni coords - 0.0, 0.0 is bottom right of map, so flip for herd
	if ( mnMapDataCoordSystem == 1 )
	{
		xPos.x = mnMapDataMapSize - xPos.x;
		xPos.y = mnMapDataMapSize - xPos.y;
	}

	// Convert island/universal map coord into herd map coord
	xPos.x *= fHeightmapSizeMod;
	xPos.y *= fHeightmapSizeMod;

	// Convert herd map coord into herd world coord
	xPos.x *= fThisLandscapeScale;
	xPos.y *= fThisLandscapeScale;

	return( xPos );

}

float	MapDataGetScale( void )
{
	return( mfMapDataScale );
}

int		MapDataGetMapSize( void )
{
	return( mnMapDataMapSize );
}

int		MapDataGetCoordinateSystem( void )
{
	return( mnMapDataCoordSystem );
}


void		MapDataAddNewPacket( MAP_MSG_HEADER* pxMapPacket, BOOL bPostLoad )
{
	// todo - copy to mpbMapPacketMem

	if ( ( pxMapPacket != NULL ) && ( pxMapPacket->bPacketType < MAX_NUM_VALID_MAP_PACKET_TYPES ) &&
		 ( maMapPacketHandlers[pxMapPacket->bPacketType] != NULL ) )
	{
		maMapPacketHandlers[pxMapPacket->bPacketType]( pxMapPacket->bPacketType, (void*)( pxMapPacket + 1 ) );
	}
}


void		MapDataRegisterPacketHandler( int nMapPacketID, MapPacketHandler fnButtonHandler )
{
	if ( ( nMapPacketID >= 0 ) && ( nMapPacketID < MAX_NUM_VALID_MAP_PACKET_TYPES ) )
	{
		maMapPacketHandlers[nMapPacketID] = fnButtonHandler;
	}
}


void MapFileLoad( char* pcFilename )
{
byte				abMapPacket[512];
MAP_MSG_HEADER*		pxMsg = (MAP_MSG_HEADER*)(abMapPacket);
void*				pFile;
MAP_FILE_HEADER		xFileHeader;
int				nFileSize;
int				nBytesRead = 0;
int				nPacketSize;
	int				nHeaderRemainder;

	if ( pcFilename == NULL ) return;
	pFile = SysFileOpen( pcFilename, "rb" );

//	mpbEmptyPosInMapMem = ClientMapGetPacketMem();
	mnNumPacketsInMap = 0;

	if ( pFile != NULL )
	{
		nFileSize = SysGetFileSize( (FILE*)pFile );
		ZeroMemory( &xFileHeader, sizeof( xFileHeader ) );
		if ( ( nFileSize < ( 2 * (int)sizeof(int) ) ) ||
			 ( SysFileRead( (BYTE*)( &xFileHeader.nVersion ), sizeof(int), 1, (FILE*)pFile ) != 1 ) )
		{
			SysFileClose( (FILE*)pFile );
			return;
		}
		if( xFileHeader.nVersion != MAP_FILE_VERSION )
		{
//			ServerPrint( SP_SYSTEM, "Map file version differs. The server will now attempt to update the map file\n");
		}

		if ( SysFileRead( (BYTE*)( &xFileHeader.nSizeOfHeader ), sizeof(int), 1, (FILE*)pFile ) != 1 )
		{
			SysFileClose( (FILE*)pFile );
			return;
		}
		nBytesRead = 2 * (int)sizeof(int);
		if ( ( xFileHeader.nSizeOfHeader < nBytesRead ) ||
			 ( xFileHeader.nSizeOfHeader > (int)sizeof( MAP_FILE_HEADER ) ) ||
			 ( xFileHeader.nSizeOfHeader > nFileSize ) ||
			 ( ( xFileHeader.nVersion >= 5 ) && ( xFileHeader.nSizeOfHeader < (int)sizeof( MAP_FILE_HEADER ) ) ) )
		{
			SysFileClose( (FILE*)pFile );
			return;
		}
		nHeaderRemainder = xFileHeader.nSizeOfHeader - nBytesRead;
		if ( ( nHeaderRemainder > 0 ) &&
			 ( SysFileRead( ((BYTE*)&xFileHeader) + nBytesRead, 1, nHeaderRemainder, (FILE*)pFile ) != nHeaderRemainder ) )
		{
			SysFileClose( (FILE*)pFile );
			return;
		}
		nBytesRead += nHeaderRemainder;
		if ( ( xFileHeader.nVersion >= 5 ) &&
			 ( ( !( xFileHeader.fMapScale > 0.0f ) ) || ( xFileHeader.fMapScale > FLT_MAX ) ||
			   ( xFileHeader.wMapTileSize <= 0 ) || ( xFileHeader.bMapCoordSystem > 1 ) ) )
		{
			SysFileClose( (FILE*)pFile );
			return;
		}

		if ( xFileHeader.nVersion >= 5 )
		{
			mfMapDataScale = xFileHeader.fMapScale;
			mnMapDataMapSize = xFileHeader.wMapTileSize;
			mnMapDataCoordSystem = xFileHeader.bMapCoordSystem;
		}

		if ( ( nFileSize - nBytesRead < (int)sizeof( MAP_MSG_HEADER ) ) ||
			 ( SysFileRead( (BYTE*)( abMapPacket ), sizeof( MAP_MSG_HEADER ), 1, (FILE*)pFile ) != 1 ) )
		{
			SysFileClose( (FILE*)pFile );
			return;
		}
		nBytesRead += sizeof( MAP_MSG_HEADER );

//		PANIC_IF( pxMsg->bMsgCode != MAP_MSGCODE_ID, "Invalid data in map file\n" );
		while( pxMsg->bPacketType != 0xFF )
		{
			if ( pxMsg->bMsgCode != MAP_MSGCODE_ID ) break;
			nPacketSize = pxMsg->wLen;
			if ( nPacketSize < 0 ) break;
			if ( ( pxMsg->wLen & 0xFF00 ) > 0x200 )
			{
				nPacketSize &= 0xFF;
			}
			if ( ( nPacketSize < (int)sizeof( MAP_MSG_HEADER ) ) ||
				 ( nPacketSize > (int)sizeof( abMapPacket ) ) ||
				 ( nPacketSize - (int)sizeof( MAP_MSG_HEADER ) > nFileSize - nBytesRead ) ) break;
			pxMsg->wLen = (short)nPacketSize;
			// Read the packet 
			if ( ( nPacketSize > (int)sizeof( MAP_MSG_HEADER ) ) &&
				 ( SysFileRead( abMapPacket + sizeof( MAP_MSG_HEADER ), pxMsg->wLen - sizeof( MAP_MSG_HEADER ), 1, (FILE*)pFile ) != 1 ) ) break;
			nBytesRead += nPacketSize - (int)sizeof( MAP_MSG_HEADER );

			MapDataAddNewPacket( pxMsg, FALSE );

			// Read the next header 
			if ( nFileSize - nBytesRead < (int)sizeof( MAP_MSG_HEADER ) )
			{
				pxMsg->bPacketType = 0xFF;
				break;
			}
			if ( SysFileRead( (BYTE*)( abMapPacket ), sizeof( MAP_MSG_HEADER ), 1, (FILE*)pFile ) != 1 ) break;
			nBytesRead += sizeof( MAP_MSG_HEADER );
		
			if ( pxMsg->bMsgCode != MAP_MSGCODE_ID )
			{
//				PrintConsoleCR( "** Warning - invalid data in map file", COL_WARNING );
				// Abort
				pxMsg->bPacketType = 0xFF;
			}
		}
		SysFileClose( (FILE*)pFile );
	}

}



void		MapDataInit( void )
{
	MapTextureCodesInit();

	mnMapPacketMemSize = 32768;
	mpbMapPacketMem = (BYTE*)( malloc( mnMapPacketMemSize ) );

	MapTileDataInit();
}


void		MapDataLoad( void )
{
char	acMapFileName[256];

	sprintf( acMapFileName, "%s\\level.map", LandscapeGetLevelRootPath() );
	MapFileLoad( acMapFileName );

	PathDataLoad();
}


void		MapDataFree( void )
{
	PathDataFree();

	MapTileDataFree();

	if ( mpbMapPacketMem )
	{
		free( mpbMapPacketMem );
		mpbMapPacketMem = NULL;
		mnMapPacketMemSize = 0;
	}
}
