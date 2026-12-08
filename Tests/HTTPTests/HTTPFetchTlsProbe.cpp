#include "StandardDef.h"
#include "HTTP.h"
#include "HTTPFetch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern size_t HTTPDataReceive( const void* pMem, size_t size, size_t num, void* pData );

void* SystemMalloc( int nMemsize )
{
	return( malloc( nMemsize ) );
}

void SystemFree( void* pMem )
{
	free( pMem );
}

void SysUserPrint( int mode, const char* szFormat, ... )
{
	(void)mode;
	(void)szFormat;
}

unsigned int SysCreateThread( fnThreadFunction pfnThreadFunction, void* pThreadPointerParam, uint32 ulThreadParam, int nPriority )
{
	(void)pfnThreadFunction;
	(void)pThreadPointerParam;
	(void)ulThreadParam;
	(void)nPriority;
	return( NOTFOUND );
}

void SysExitThread( int nRetVal )
{
	(void)nRetVal;
}

void SysSleep( int nMilliseconds )
{
	(void)nMilliseconds;
}

static BOOL TestReceiveBounds( void )
{
HTTPDownloadDetails xDetails;
BYTE		abBuffer[5] = { 0, 0, 0, 0, 0xA5 };
size_t		nResult;

	xDetails.pLocalFile = NULL;
	xDetails.pbResponseBuffer = abBuffer;
	xDetails.nResponseBufferSize = 3;
	nResult = HTTPDataReceive( "abc", 1, 3, &xDetails );
	if ( nResult != 3 || xDetails.nBytesReceived != 3 || abBuffer[3] != 0 ) return( FALSE );
	if ( HTTPDataReceive( "d", 1, 1, &xDetails ) != 0 || xDetails.nBytesReceived != 3 || abBuffer[4] != 0xA5 ) return( FALSE );
	if ( HTTPDataReceive( "x", (size_t)-1, 2, &xDetails ) != 0 || xDetails.nBytesReceived != 3 || abBuffer[4] != 0xA5 ) return( FALSE );
	return( TRUE );
}

static BOOL TestRequestInputValidation( void )
{
BYTE abBody[1] = { 0 };
char acLongFilename[257];

	if ( HTTPGet( NULL, NULL, NULL ) != 0 ) return( FALSE );
	if ( HTTPPost( NULL, abBody, 1, NULL, NULL ) != 0 ) return( FALSE );
	if ( HTTPPostEx( "https://localhost/", abBody, -1, NULL, NULL, 0 ) != 0 ) return( FALSE );
	if ( HTTPPostEx( "https://localhost/", NULL, 1, NULL, NULL, 0 ) != 0 ) return( FALSE );
	if ( HTTPFetchFile( NULL, "file.bin", NULL, NULL ) != 0 ) return( FALSE );
	if ( HTTPFetchFile( "https://localhost/", NULL, NULL, NULL ) != 0 ) return( FALSE );

	memset( acLongFilename, 'x', sizeof( acLongFilename ) - 1 );
	acLongFilename[sizeof( acLongFilename ) - 1] = 0;
	if ( HTTPFetchFile( "https://localhost/", acLongFilename, NULL, NULL ) != 0 ) return( FALSE );
	return( TRUE );
}

int main( int nArgc, char** ppszArgv )
{
	if ( nArgc != 3 )
	{
		fprintf( stderr, "Usage: HTTPFetchTlsProbe <https-url> <expected-result>\n" );
		return( 2 );
	}
	if ( TestReceiveBounds() == FALSE )
	{
		fprintf( stderr, "HTTP response bounds test failed.\n" );
		return( 3 );
	}
	printf( "HTTP response bounds test passed.\n" );
	if ( TestRequestInputValidation() == FALSE )
	{
		fprintf( stderr, "HTTP request input validation test failed.\n" );
		return( 4 );
	}
	printf( "HTTP request input validation test passed.\n" );

	HTTPFetchGlobalInit();
	HTTPFetchSystemInit();

	HTTPDownloadDetails xDetails;
	BYTE abResponse[256];
	xDetails.pLocalFile = NULL;
	xDetails.acLocalFilename[0] = 0;
	xDetails.pbResponseBuffer = abResponse;
	xDetails.nResponseBufferSize = sizeof( abResponse ) - 1;

	int nActualResult = HTTPPerformFetch( ppszArgv[1], &xDetails );
	int nExpectedResult = atoi( ppszArgv[2] );

	HTTPFetchSystemShutdown();
	HTTPFetchGlobalShutdown();

	printf( "TLS probe result: %d (expected %d)\n", nActualResult, nExpectedResult );
	return( nActualResult == nExpectedResult ? 0 : 1 );
}
