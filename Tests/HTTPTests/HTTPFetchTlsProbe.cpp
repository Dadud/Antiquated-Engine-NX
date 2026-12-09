#include "StandardDef.h"
#include "HTTP.h"
#include "HTTPFetch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef DWORD (WINAPI *HTTP_TEST_THREAD_START)( LPVOID );
extern "C" __declspec(dllimport) HANDLE WINAPI CreateThread( HANDLE, size_t, HTTP_TEST_THREAD_START, LPVOID, DWORD, LPDWORD );
extern "C" __declspec(dllimport) DWORD WINAPI WaitForMultipleObjects( DWORD, const HANDLE*, BOOL, DWORD );
extern "C" __declspec(dllimport) DWORD WINAPI WaitForSingleObject( HANDLE, DWORD );
extern "C" __declspec(dllimport) BOOL WINAPI GetExitCodeThread( HANDLE, LPDWORD );
extern "C" __declspec(dllimport) BOOL WINAPI CloseHandle( HANDLE );

#define HTTP_TEST_INFINITE 0xFFFFFFFF
#define HTTP_TEST_WAIT_FAILED 0xFFFFFFFF
#define HTTP_TEST_WAIT_OBJECT_0 0

extern size_t HTTPDataReceive( const void* pMem, size_t size, size_t num, void* pData );
extern HTTPDownloadDetails maHTTPDownloadDetails[16];
extern int mnHTTPNumDownloadsInProgress;

static int g_nMallocCalls = 0;
static int g_nFailAllocation = 0;

void* SystemMalloc( int nMemsize )
{
	if ( g_nFailAllocation > 0 && ++g_nMallocCalls == g_nFailAllocation ) return( NULL );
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

SYS_THREAD_HANDLE SysCreateThreadEx( fnThreadFunction pfnThreadFunction, void* pThreadPointerParam, uint32 ulThreadParam, int nPriority )
{
	(void)pfnThreadFunction;
	(void)pThreadPointerParam;
	(void)ulThreadParam;
	(void)nPriority;
	return( 1 );
}

BOOL SysJoinThread( SYS_THREAD_HANDLE hThread )
{
	return( hThread != 0 ? TRUE : FALSE );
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
	if ( HTTPFetchFile( "https://localhost/", "", NULL, NULL ) != 0 ) return( FALSE );

	memset( acLongFilename, 'x', sizeof( acLongFilename ) - 1 );
	acLongFilename[sizeof( acLongFilename ) - 1] = 0;
	if ( HTTPFetchFile( "https://localhost/", acLongFilename, NULL, NULL ) != 0 ) return( FALSE );
	return( TRUE );
}

static BOOL TestRequestAdmission( void )
{
BYTE abBody[2] = { 1, 2 };
int nLoop;

	if ( HTTPGet( "https://localhost/", NULL, NULL ) != 0 ) return( FALSE );
	HTTPInitialise();

	// A failed response-buffer allocation must leave the request slot available.
	g_nMallocCalls = 0;
	g_nFailAllocation = 2;
	if ( HTTPGet( "https://localhost/", NULL, NULL ) != 0 ) return( FALSE );
	g_nFailAllocation = 0;

	if ( HTTPFetchFile( "https://localhost/file", "file.bin", NULL, NULL ) != 1 ) return( FALSE );
	if ( HTTPPostEx( "https://localhost/post", abBody, sizeof( abBody ), NULL, NULL, 7 ) != 1 ) return( FALSE );
	for ( nLoop = 0; nLoop < 14; nLoop++ )
	{
		if ( HTTPGet( "https://localhost/", NULL, NULL ) != 1 ) return( FALSE );
	}
	if ( HTTPGet( "https://localhost/overflow", NULL, NULL ) != 0 ) return( FALSE );

	HTTPShutdown();
	return( TRUE );
}

#define HTTP_TEST_CONCURRENT_THREADS 32

static DWORD WINAPI HTTPConcurrentRequestThread( LPVOID vpParam )
{
	(void)vpParam;
	return( (DWORD)HTTPGet( "https://localhost/concurrent", NULL, NULL ) );
}

static DWORD WINAPI HTTPConcurrentUpdateThread( LPVOID vpParam )
{
	(void)vpParam;
	HTTPUpdate( 0.0f );
	return( 1 );
}

static BOOL RunConcurrentThreadBatch( HTTP_TEST_THREAD_START pfnThread, int* pnSuccessCount )
{
HANDLE ahThreads[HTTP_TEST_CONCURRENT_THREADS];
DWORD dwResult;
int nCreated = 0;
int nLoop;
BOOL bSucceeded = TRUE;

	*pnSuccessCount = 0;
	for ( nLoop = 0; nLoop < HTTP_TEST_CONCURRENT_THREADS; nLoop++ )
	{
		ahThreads[nLoop] = CreateThread( NULL, 0, pfnThread, NULL, 0, NULL );
		if ( ahThreads[nLoop] == NULL )
		{
			bSucceeded = FALSE;
			break;
		}
		nCreated++;
	}

	if ( nCreated > 0 )
	{
		if ( WaitForMultipleObjects( nCreated, ahThreads, TRUE, HTTP_TEST_INFINITE ) == HTTP_TEST_WAIT_FAILED )
		{
			bSucceeded = FALSE;
		}
		for ( nLoop = 0; nLoop < nCreated; nLoop++ )
		{
			if ( WaitForSingleObject( ahThreads[nLoop], HTTP_TEST_INFINITE ) != HTTP_TEST_WAIT_OBJECT_0 ||
				 GetExitCodeThread( ahThreads[nLoop], &dwResult ) == FALSE )
			{
				bSucceeded = FALSE;
			}
			else if ( dwResult != 0 )
			{
				(*pnSuccessCount)++;
			}
			CloseHandle( ahThreads[nLoop] );
		}
	}
	return( bSucceeded && nCreated == HTTP_TEST_CONCURRENT_THREADS );
}

static BOOL TestConcurrentQueueAccess( void )
{
int nAcceptedRequests;
int nCompletedUpdates;

	HTTPInitialise();
	if ( RunConcurrentThreadBatch( HTTPConcurrentRequestThread, &nAcceptedRequests ) == FALSE ||
		 nAcceptedRequests != 16 )
	{
		HTTPShutdown();
		return( FALSE );
	}
	if ( RunConcurrentThreadBatch( HTTPConcurrentUpdateThread, &nCompletedUpdates ) == FALSE ||
		 nCompletedUpdates != HTTP_TEST_CONCURRENT_THREADS )
	{
		HTTPShutdown();
		return( FALSE );
	}

	HTTPShutdown();
	return( TRUE );
}

#define HTTP_TEST_DOWNLOAD_COMPLETED_STATE 3

static BOOL gbHTTPShutdownCallbackCalled = FALSE;

static void HTTPShutdownFromResponseCallback( int nResponseCode, unsigned char* pbResponse, int nResponseLength, void* vpParam )
{
	(void)nResponseCode;
	(void)pbResponse;
	(void)nResponseLength;
	(void)vpParam;
	gbHTTPShutdownCallbackCalled = TRUE;
	HTTPShutdown();
}

static BOOL TestShutdownFromCallback( void )
{
	HTTPInitialise();
	gbHTTPShutdownCallbackCalled = FALSE;
	maHTTPDownloadDetails[0].fnResponseCallback = HTTPShutdownFromResponseCallback;
	maHTTPDownloadDetails[0].nState = HTTP_TEST_DOWNLOAD_COMPLETED_STATE;
	mnHTTPNumDownloadsInProgress = 1;

	HTTPUpdate( 0.0f );
	if ( gbHTTPShutdownCallbackCalled == FALSE || HTTPGet( "https://localhost/after-shutdown", NULL, NULL ) != 0 )
	{
		HTTPShutdown();
		return( FALSE );
	}

	HTTPInitialise();
	HTTPShutdown();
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
	if ( TestRequestAdmission() == FALSE )
	{
		fprintf( stderr, "HTTP request admission test failed.\n" );
		return( 5 );
	}
	printf( "HTTP request admission test passed.\n" );
	if ( TestConcurrentQueueAccess() == FALSE )
	{
		fprintf( stderr, "HTTP concurrent queue access test failed.\n" );
		return( 6 );
	}
	printf( "HTTP concurrent queue access test passed.\n" );
	if ( TestShutdownFromCallback() == FALSE )
	{
		fprintf( stderr, "HTTP shutdown-from-callback test failed.\n" );
		return( 7 );
	}
	printf( "HTTP shutdown-from-callback test passed.\n" );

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
