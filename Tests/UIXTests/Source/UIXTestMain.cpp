//------------------------------------------------------------------------------------------------
// UIXTestMain.cpp
//
// Entry point for the UIX test harness. GameCommon\Platform\PlatformWin32.cpp owns WinMain, as it does in
// an app, and calls MainInitialise. The harness does all its work there: makes a hidden window and a D3D9
// device at a fixed 640x480, initialises UI and UIX the way an app does, runs every test and exits with the
// number of failed tests (0 = all passed).
//
//   UIXTestsD.exe [--update-refs] [--only <text>] [--list] [--verbose]
//                 [--pixel-tolerance N] [--max-diff-pixels N]
//
// RunUIXTests.ps1 builds and runs it.
//------------------------------------------------------------------------------------------------

#include <stdio.h>
#include "UIXTestCore.h"
#include "DirectX/d3dx9.h"
#include "StandardDef.h"
#include "Engine.h"
#include "Rendering.h"
#include "../../../Pub/LibCode/CodeUtil/Archive.h"

#define		UIXTEST_SCREEN_W		640
#define		UIXTEST_SCREEN_H		480

extern void		UIXTestSetOptions( BOOL bUpdateRefs, BOOL bVerbose, BOOL bList, const char* szOnly, const char* szRefs, const char* szResults, int nPixelTolerance, int nMaxDiffPixels );
extern void		UIXTestSetIconSheet( int hTexture );
extern int		UIXTestRunAll( void );
extern int		UIXTestMapParser( void );

// Load the checked-in ATM compatibility corpus through the production DX9 model
// loader. The Python corpus check covers file hashes and serialized structure;
// this exercises decompression, chunk interpretation and engine model creation.
static int	UIXTestLoadATMCorpus( void )
{
struct ATMFixture
{
	const char*	szPath;
	int			nExpectedSubmodels;
};
static const ATMFixture	axFixtures[] =
{
	{ "Data/ball1.atm", 0 },
	{ "Data/Samples/caveman1.atm", 0 },
	{ "Data/Samples/caveman1_skinned.atm", 0 },
	{ "Data/Samples/Universal/atTractor.atm", 2 },
	{ "Data/Samples/Universal/LoveFloodlight_T01.atm", 1 },
	{ "Data/Samples/Universal/peakSchoolTall_T01.atm", 0 },
};
int		nFailed = 0;
int		nLoop;

	EngineInitFromInterface();
	for ( nLoop = 0; nLoop < (int)( sizeof( axFixtures ) / sizeof( axFixtures[0] ) ); nLoop++ )
	{
	int			nHandle = ModelLoad( axFixtures[nLoop].szPath, 0, 1.0f );
	MODEL_STATS*	pxStats;

		if ( nHandle == NOTFOUND )
		{
			printf( "ATM loader: FAILED to load %s\n", axFixtures[nLoop].szPath );
			nFailed++;
			continue;
		}

		pxStats = ModelGetStats( nHandle );
		if ( ( pxStats == NULL ) ||
			 ( pxStats->nFileSize <= 0 ) ||
			 ( pxStats->nNumSubmodels != axFixtures[nLoop].nExpectedSubmodels ) )
		{
			printf( "ATM loader: FAILED stats for %s (submodels %d, expected %d)\n",
					axFixtures[nLoop].szPath, pxStats ? pxStats->nNumSubmodels : -1, axFixtures[nLoop].nExpectedSubmodels );
			nFailed++;
		}
		else
		{
			printf( "ATM loader: PASS %s (%d submodels)\n", axFixtures[nLoop].szPath, pxStats->nNumSubmodels );
		}
		ModelFree( nHandle );
	}
	EngineFree( TRUE );
	return( nFailed );
}

static int	UIXTestRejectMalformedATM( void )
{
static const char* aszPaths[] =
{
	"Data/uix_parser_short.atm",
	"Data/uix_parser_bad_header.atm",
	"Data/uix_parser_bad_compression.atm",
	"Data/uix_parser_oversized_chunk.atm",
};
static const unsigned char abShort[] = { 0x3B, 0x92, 2, 0 };
static const unsigned char abBadHeader[] = { 0x3B, 0x92, 2, 0, 8, 12, 0, 0, 0, 0, 0, 0 };
static const unsigned char abBadCompression[] = { 0x3B, 0x92, 2, 0, 12, 12, 1, 0, 16, 0, 0, 0, 'b', 'a', 'd', '!' };
static const unsigned char abOversizedChunk[] = { 0x3B, 0x92, 2, 0, 12, 12, 0, 0, 0, 0, 0, 0, 0x55, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF, 0x7F };
const unsigned char* apData[] = { abShort, abBadHeader, abBadCompression, abOversizedChunk };
const size_t anSizes[] = { sizeof( abShort ), sizeof( abBadHeader ), sizeof( abBadCompression ), sizeof( abOversizedChunk ) };
int nFailed = 0;
int nLoop;

	for ( nLoop = 0; nLoop < (int)( sizeof( aszPaths ) / sizeof( aszPaths[0] ) ); nLoop++ )
	{
	FILE* pFile = fopen( aszPaths[nLoop], "wb" );
	if ( pFile == NULL )
	{
		printf( "ATM malformed-input: FAILED to create %s\n", aszPaths[nLoop] );
		nFailed++;
		continue;
	}
	fwrite( apData[nLoop], 1, anSizes[nLoop], pFile );
	fclose( pFile );

	if ( ModelLoad( aszPaths[nLoop], 0, 1.0f ) != NOTFOUND )
	{
		printf( "ATM malformed-input: FAILED accepted %s\n", aszPaths[nLoop] );
		nFailed++;
	}
	else
	{
		printf( "ATM malformed-input: PASS rejected %s\n", aszPaths[nLoop] );
	}
	remove( aszPaths[nLoop] );
	}
	return( nFailed );
}

static int	UIXTestRejectMalformedArchive( void )
{
static const char* aszPaths[] = { "Data/uix_parser_short.tua", "Data/uix_parser_truncated_toc.tua" };
static const char* aszArchivePaths[] = { ".\\Data\\uix_parser_short.tua", ".\\Data\\uix_parser_truncated_toc.tua" };
static const unsigned char abShort[] = { 'T', 'U', 'A', 0 };
static const unsigned char abTruncatedTOC[] = { 'T', 'U', 'A', 0, 1, 16, 16, 0, 1, 0, 0, 0, 0, 0, 0, 0 };
const unsigned char* apData[] = { abShort, abTruncatedTOC };
const size_t anSizes[] = { sizeof( abShort ), sizeof( abTruncatedTOC ) };
int nFailed = 0;
int nLoop;
	char acLongArchivePath[300];

	for ( nLoop = 0; nLoop < (int)( sizeof( aszPaths ) / sizeof( aszPaths[0] ) ); nLoop++ )
	{
	FILE* pFile = fopen( aszPaths[nLoop], "wb" );
	if ( pFile == NULL )
	{
		printf( "Archive malformed-input: FAILED to create %s\n", aszPaths[nLoop] );
		nFailed++;
		continue;
	}
	fwrite( apData[nLoop], 1, anSizes[nLoop], pFile );
	fclose( pFile );

	{
	Archive xArchive;
		if ( xArchive.MountArchive( aszArchivePaths[nLoop] ) != -1 )
		{
			printf( "Archive malformed-input: FAILED accepted %s\n", aszPaths[nLoop] );
			nFailed++;
		}
		else
		{
			printf( "Archive malformed-input: PASS rejected %s\n", aszPaths[nLoop] );
		}
	}
	remove( aszPaths[nLoop] );
	}
	memset( acLongArchivePath, 'a', sizeof( acLongArchivePath ) - 1 );
	acLongArchivePath[sizeof( acLongArchivePath ) - 1] = 0;
	{
	Archive xArchive;
		if ( xArchive.MountArchive( acLongArchivePath ) != -1 )
		{
			printf( "Archive malformed-input: FAILED accepted oversized path\n" );
			nFailed++;
		}
		else
		{
			printf( "Archive malformed-input: PASS rejected oversized path\n" );
		}
	}
	return( nFailed );
}

static int	UIXTestLoadValidArchive( void )
{
static const char* szPath = "Data/uix_parser_valid.tua";
static const unsigned char abArchive[] =
{
	'T', 'U', 'A', 0, 1, 16, 16, 0, 1, 0, 0, 0, 0, 0, 0, 0,
	38, 0, 0, 0, 4, 0, 0, 0, 4, 0, 0, 0, 0, 6, 0, 0,
	'x', '.', 'b', 'i', 'n', 0, 0x44, 0x99, 0xE9, 0x1C
};
static const unsigned char abExpected[] = { 't', 'e', 's', 't' };
int nFailed = 0;
FILE* pFile = fopen( szPath, "wb" );

	if ( ( pFile == NULL ) || ( fwrite( abArchive, 1, sizeof( abArchive ), pFile ) != sizeof( abArchive ) ) )
	{
		if ( pFile ) fclose( pFile );
		remove( szPath );
		printf( "Archive compatibility: FAILED to create valid fixture\n" );
		return( 1 );
	}
	fclose( pFile );
	{
	Archive xArchive;
	int nFileSize = 0;
	int nFileOffset = 0;
	int nHandle = xArchive.MountArchive( ".\\Data\\uix_parser_valid.tua" );
	int nArchiveFile = NOTFOUND;
	unsigned char abRead[sizeof( abExpected )];
	const char* szFilename = xArchive.GetFileName( 0, &nFileSize, &nFileOffset );

		if ( ( nHandle != 1 ) || ( xArchive.GetNumFiles() != 1 ) || ( szFilename == NULL ) ||
			 ( strcmp( szFilename, "x.bin" ) != 0 ) || ( nFileSize != sizeof( abExpected ) ) ||
			 ( nFileOffset != 38 ) )
		{
			printf( "Archive compatibility: FAILED to mount valid fixture\n" );
			nFailed++;
		}
		else
		{
			nArchiveFile = xArchive.OpenFile( "x.bin" );
			if ( ( nArchiveFile <= 0 ) ||
				 ( xArchive.ReadFile( nArchiveFile, abRead, sizeof( abRead ) ) != sizeof( abRead ) ) ||
				 ( memcmp( abRead, abExpected, sizeof( abExpected ) ) != 0 ) )
			{
				printf( "Archive compatibility: FAILED to read valid payload\n" );
				nFailed++;
			}
			else
			{
				printf( "Archive compatibility: PASS mounted and read valid fixture\n" );
			}
		}
		if ( nArchiveFile > 0 ) xArchive.CloseFile( nArchiveFile );
	}
	remove( szPath );
	return( nFailed );
}

//------------------------------------------------------------------------------------------------
// A 128x128 icon sheet in UIX's layout (6x6 cells of 19 pixels), drawn here so the harness needs no art
// of its own: each icon is an outlined square with a pattern that differs by icon number.
//------------------------------------------------------------------------------------------------
static BOOL		UIXTestMakeIconSheet( const char* szFilename )
{
LPDIRECT3DDEVICE9		pDevice = (LPDIRECT3DDEVICE9)InterfaceGetD3DDevice();
LPDIRECT3DSURFACE9		pSurface = NULL;
D3DLOCKED_RECT			xLocked;
BOOL					bOK = FALSE;
int						nX, nY;

	if ( FAILED( pDevice->CreateOffscreenPlainSurface( 128, 128, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &pSurface, NULL ) ) )
	{
		return( FALSE );
	}
	if ( SUCCEEDED( pSurface->LockRect( &xLocked, NULL, 0 ) ) )
	{
		for ( nY = 0; nY < 128; nY++ )
		{
		uint32*		pulRow = (uint32*)( (BYTE*)xLocked.pBits + ( nY * xLocked.Pitch ) );

			for ( nX = 0; nX < 128; nX++ )
			{
			int		nCellX = nX / 19;
			int		nCellY = nY / 19;
			int		nInX = nX % 19;
			int		nInY = nY % 19;
			int		nIcon = ( nCellY * 6 ) + nCellX;
			uint32	ulCol = 0x00000000;

				if ( ( nCellX < 6 ) && ( nCellY < 6 ) )
				{
					if ( ( nInX == 1 ) || ( nInX == 17 ) || ( nInY == 1 ) || ( nInY == 17 ) )
					{
						ulCol = 0xFFFFFFFF;
					}
					else if ( ( nInX > 2 ) && ( nInX < 16 ) && ( nInY > 2 ) && ( nInY < 16 ) )
					{
					int		nQuadrant = ( ( nInX < 9 ) ? 0 : 1 ) + ( ( nInY < 9 ) ? 0 : 2 );

						// Icon N fills the quadrants given by the low 4 bits of N+1: coarse enough to survive
						// the texture being loaded reduced, so icons stay distinguishable
						if ( ( ( nIcon + 1 ) >> nQuadrant ) & 1 )
						{
							ulCol = 0xFFFFFFFF;
						}
					}
				}
				pulRow[nX] = ulCol;
			}
		}
		pSurface->UnlockRect();
		bOK = SUCCEEDED( D3DXSaveSurfaceToFile( szFilename, D3DXIFF_PNG, pSurface, NULL, NULL ) );
	}
	pSurface->Release();
	return( bOK );
}

static HWND		UIXTestCreateHiddenWindow( void )
{
WNDCLASSEX	xClass;
RECT		xRect = { 0, 0, UIXTEST_SCREEN_W, UIXTEST_SCREEN_H };
DWORD		dwStyle = WS_OVERLAPPEDWINDOW;

	memset( &xClass, 0, sizeof( xClass ) );
	xClass.cbSize = sizeof( xClass );
	xClass.style = CS_CLASSDC;
	xClass.lpfnWndProc = DefWindowProc;
	xClass.hInstance = GetModuleHandle( NULL );
	xClass.lpszClassName = "UIXTestsWindow";
	RegisterClassEx( &xClass );

	AdjustWindowRect( &xRect, dwStyle, FALSE );
	// Never shown: D3D9 renders into its back buffer, which the tests read back
	return( CreateWindow( "UIXTestsWindow", "UIX tests", dwStyle, 0, 0, xRect.right - xRect.left, xRect.bottom - xRect.top, NULL, NULL, xClass.hInstance, NULL ) );
}

static BOOL		UIXTestFindArg( const char* szCmdLine, const char* szArg, char* pcValueOut, int nValueMax )
{
const char*		pcFound = strstr( szCmdLine, szArg );
int				nLen = 0;

	if ( pcFound == NULL )
	{
		return( FALSE );
	}
	if ( pcValueOut )
	{
		pcFound += strlen( szArg );
		while ( *pcFound == ' ' ) pcFound++;
		if ( *pcFound == '"' )
		{
			pcFound++;
			while ( ( *pcFound ) && ( *pcFound != '"' ) && ( nLen < nValueMax - 1 ) ) pcValueOut[nLen++] = *pcFound++;
		}
		else
		{
			while ( ( *pcFound ) && ( *pcFound != ' ' ) && ( nLen < nValueMax - 1 ) ) pcValueOut[nLen++] = *pcFound++;
		}
		pcValueOut[nLen] = 0;
	}
	return( TRUE );
}

void	MainInitialise( void )
{
const char*		szCmdLine = PlatformGetStartupCommandLine();
char			acExePath[MAX_PATH];
char			acRoot[MAX_PATH];
char			acHarness[MAX_PATH];
char			acRefs[MAX_PATH];
char			acResults[MAX_PATH];
char			acExeData[MAX_PATH];
char			acIconSheet[MAX_PATH];
char			acOnly[128] = "";
char			acValue[32];
char*			pcSlash;
int				nPixelTolerance = 24;
int				nMaxDiffPixels = 8;
int				nFailed;
HWND			hWnd;

	if ( szCmdLine == NULL ) szCmdLine = "";

	// The exe is in Antiquated\Tests\UIXTests\Out
	GetModuleFileName( NULL, acExePath, MAX_PATH );
	pcSlash = strrchr( acExePath, '\\' );
	if ( pcSlash ) *pcSlash = 0;
	sprintf( acHarness, "%s\\..", acExePath );
	GetFullPathName( acHarness, MAX_PATH, acHarness, NULL );
	sprintf( acRoot, "%s\\..\\..", acHarness );
	GetFullPathName( acRoot, MAX_PATH, acRoot, NULL );
	sprintf( acRefs, "%s\\Refs", acHarness );
	sprintf( acResults, "%s\\Out\\Results", acHarness );
	sprintf( acExeData, "%s\\Exe", acRoot );
	sprintf( acIconSheet, "%s\\Out\\UIXTestIcons.png", acHarness );
	CreateDirectory( acResults, NULL );

	UIXTestFindArg( szCmdLine, "--only", acOnly, sizeof( acOnly ) );
	if ( UIXTestFindArg( szCmdLine, "--pixel-tolerance", acValue, sizeof( acValue ) ) ) nPixelTolerance = atoi( acValue );
	if ( UIXTestFindArg( szCmdLine, "--max-diff-pixels", acValue, sizeof( acValue ) ) ) nMaxDiffPixels = atoi( acValue );
	UIXTestSetOptions( UIXTestFindArg( szCmdLine, "--update-refs", NULL, 0 ),
					   UIXTestFindArg( szCmdLine, "--verbose", NULL, 0 ),
					   UIXTestFindArg( szCmdLine, "--list", NULL, 0 ),
					   acOnly, acRefs, acResults, nPixelTolerance, nMaxDiffPixels );

	// Fonts and shaders load relative to Antiquated\Exe, as for the samples
	if ( !SetCurrentDirectory( acExeData ) )
	{
		printf( "UIXTests: FAILED (can't find %s)\n", acExeData );
		ExitProcess( 2 );
	}

	PlatformInit( NULL, FALSE, FALSE );
	hWnd = UIXTestCreateHiddenWindow();
	InterfaceSetWindow( hWnd );
	InterfaceInitDisplayDevice( FALSE, UIXTEST_SCREEN_W, UIXTEST_SCREEN_H );
	InterfaceInit( TRUE );
	if ( InterfaceGetD3DDevice() == NULL )
	{
		printf( "UIXTests: FAILED (no D3D9 device)\n" );
		ExitProcess( 2 );
	}
	if ( ( InterfaceGetWidth() != UIXTEST_SCREEN_W ) ||
		 ( InterfaceGetHeight() != UIXTEST_SCREEN_H ) )
	{
		printf( "UIXTests: FAILED (screen is %dx%d, expected %dx%d)\n", InterfaceGetWidth(), InterfaceGetHeight(), UIXTEST_SCREEN_W, UIXTEST_SCREEN_H );
		ExitProcess( 2 );
	}

	UIInitialise( NULL );
	UIX::Initialise( 0 );
	if ( UIXTestMakeIconSheet( acIconSheet ) )
	{
		UIX::LoadIconSheet( UIXTestInterface(), 0, acIconSheet );
		UIXTestSetIconSheet( UIXTestIconSheetHandle( 0 ) );
	}

	nFailed = UIXTestLoadATMCorpus();
	nFailed += UIXTestRejectMalformedATM();
	nFailed += UIXTestRejectMalformedArchive();
	nFailed += UIXTestLoadValidArchive();
	nFailed += UIXTestMapParser();
	nFailed += UIXTestRunAll();

	UIX::Shutdown();
	UIShutdown();
	InterfaceFree();
	fflush( stdout );
	ExitProcess( ( nFailed > 0 ) ? 1 : 0 );
}

void	MainUpdate( void ) {}
void	MainHighFreqUpdate( void ) {}
void	MainShutdown( void ) {}
void	MainOnPress( int X, int Y ) {}
void	MainOnRelease( int X, int Y ) {}
void	MainOnReleaseRightButton( int X, int Y ) {}
