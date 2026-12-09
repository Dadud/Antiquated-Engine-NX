
#include <stdio.h>
#include <limits.h>
#include "StandardDef.h"

#if defined(_WIN32)
#include <intrin.h>
#endif

#include "HTTP.h"
#include "HTTPFetch.h"

#define		MAX_HTTP_DOWNLOADS		16

// The in-memory response buffer for HTTPGet and HTTPPost: HTTPDataReceive accepts up to this many bytes and then
// writes a 0 after them, so the buffer is allocated one byte bigger for that terminator (a body of exactly this size
// used to write it one byte past the end)
#define		HTTP_RESPONSE_BUFFER_SIZE		16384

// SystemMalloc takes a signed int, so keep the terminator in range too.
static BOOL HTTPStringFitsAllocation( const char* szValue )
{
	size_t nLength;

	if ( szValue == NULL )
	{
		return( FALSE );
	}
	nLength = strlen( szValue );
	return( nLength < (size_t)INT_MAX );
}

enum
{
	HTTP_DOWNLOAD_STATE_NONE = 0,
	HTTP_DOWNLOAD_STATE_QUEUED,
	HTTP_DOWNLOAD_STATE_IN_PROGRESS,
	HTTP_DOWNLOAD_COMPLETED,
	HTTP_DOWNLOAD_STATE_CALLBACK,
};

//#define HTTP_POST_LOGGING

HTTPDownloadDetails		maHTTPDownloadDetails[MAX_HTTP_DOWNLOADS];		// Ahh, the old days
SYS_THREAD_HANDLE		mhHTTPDownloadThread = 0;
volatile BOOL			mbHTTPDownloadJobPending = FALSE;
HTTPDownloadDetails*	mpxHTTPDownloadNextJob = NULL;
BOOL					mbHTTPDownloadKillThread = FALSE;
BOOL					mbHTTPInitialised = FALSE;
int						mnHTTPNumDownloadsInProgress = 0;

#if defined(_WIN32)
static volatile LONG glHTTPStateLock = 0;
static void HTTPLockState( void )
{
	while ( _InterlockedCompareExchange( &glHTTPStateLock, 1, 0 ) != 0 ) { }
}
static void HTTPUnlockState( void )
{
	_InterlockedExchange( &glHTTPStateLock, 0 );
}
#elif defined(__GNUC__) || defined(__clang__)
static volatile int glHTTPStateLock = 0;
static void HTTPLockState( void )
{
	while ( __sync_lock_test_and_set( &glHTTPStateLock, 1 ) != 0 ) { }
}
static void HTTPUnlockState( void )
{
	__sync_lock_release( &glHTTPStateLock );
}
#else
#error HTTP queue synchronization needs a supported platform atomic primitive
#endif

static int gnHTTPUpdatesInProgress = 0;
static BOOL gbHTTPUpdateActive = FALSE;
static BOOL gbHTTPShutdownInProgress = FALSE;
static BOOL gbHTTPShutdownDeferred = FALSE;

#if defined(_MSC_VER)
__declspec(thread) static int gnHTTPCallbackDepth = 0;
#elif defined(__GNUC__) || defined(__clang__)
static __thread int gnHTTPCallbackDepth = 0;
#else
#error HTTP callback reentrancy needs thread-local storage
#endif

BOOL		HTTPThreadShutdownRequested( void )
{
BOOL bShutdownRequested;

	HTTPLockState();
	bShutdownRequested = mbHTTPDownloadKillThread;
	HTTPUnlockState();
	return( bShutdownRequested );
}

static HTTPDownloadDetails*	HTTPDownloadGetNewDetails( void )
{
int		nLoop;

	for ( nLoop = 0; nLoop < MAX_HTTP_DOWNLOADS; nLoop++ )
	{
		if ( maHTTPDownloadDetails[nLoop].nState == HTTP_DOWNLOAD_STATE_NONE )
		{	
			return( maHTTPDownloadDetails + nLoop );
		}
	}
	return( NULL );
}

static HTTPDownloadDetails* HTTPCreateRequest( const char* szURL, const char* szLocalFilename, const BYTE* pbBody, int nBodyLen, BOOL bPost, HTTPResponseHandler fnResponseHandler, void* vpParam, int nTimeoutSecs )
{
HTTPDownloadDetails* pxDetails;
char* pcURL;
char* pcPostBody = NULL;
BYTE* pbResponse = NULL;
size_t nURLLength;

	if ( !HTTPStringFitsAllocation( szURL ) || nBodyLen < 0 || nBodyLen == INT_MAX || ( nBodyLen > 0 && pbBody == NULL ) )
	{
		return( NULL );
	}
	if ( szLocalFilename && ( szLocalFilename[0] == 0 || strlen( szLocalFilename ) >= sizeof( maHTTPDownloadDetails[0].acLocalFilename ) ) )
	{
		return( NULL );
	}

	HTTPLockState();
	if ( !mbHTTPInitialised || mbHTTPDownloadKillThread )
	{
		HTTPUnlockState();
		return( NULL );
	}
	pxDetails = HTTPDownloadGetNewDetails();
	if ( pxDetails == NULL )
	{
		HTTPUnlockState();
		return( NULL );
	}

	nURLLength = strlen( szURL );
	pcURL = (char*)SystemMalloc( (int)nURLLength + 1 );
	if ( pcURL == NULL )
	{
		HTTPUnlockState();
		return( NULL );
	}
	strcpy( pcURL, szURL );

	if ( bPost )
	{
		pcPostBody = (char*)SystemMalloc( nBodyLen + 1 );
		if ( pcPostBody == NULL )
		{
			SystemFree( pcURL );
			HTTPUnlockState();
			return( NULL );
		}
		if ( nBodyLen > 0 ) memcpy( pcPostBody, pbBody, nBodyLen );
		pcPostBody[nBodyLen] = 0;
	}
	if ( szLocalFilename == NULL )
	{
		pbResponse = (BYTE*)SystemMalloc( HTTP_RESPONSE_BUFFER_SIZE + 1 );
		if ( pbResponse == NULL )
		{
			if ( pcPostBody ) SystemFree( pcPostBody );
			SystemFree( pcURL );
			HTTPUnlockState();
			return( NULL );
		}
	}

	pxDetails->pcFullURL = pcURL;
	pxDetails->pcPostFields = pcPostBody;
	pxDetails->nPostBodyLen = bPost ? nBodyLen : 0;
	pxDetails->fnResponseCallback = fnResponseHandler;
	pxDetails->vpCBParam = vpParam;
	pxDetails->nPartialDownloadStart = 0;
	pxDetails->nPartialDownloadEnd = 0;
	pxDetails->pbResponseBuffer = pbResponse;
	pxDetails->nResponseBufferSize = pbResponse ? HTTP_RESPONSE_BUFFER_SIZE : 0;
	pxDetails->nCustomTimeout = nTimeoutSecs;
	pxDetails->nBytesReceived = 0;
	pxDetails->nTotalBytes = 0;
	pxDetails->nResponseCode = 0;
	pxDetails->bCancelRequested = FALSE;
	pxDetails->pLocalFile = NULL;
	if ( szLocalFilename ) strcpy( pxDetails->acLocalFilename, szLocalFilename );
	else pxDetails->acLocalFilename[0] = 0;

	// Publish only after every required allocation and field initialization succeeds.
	pxDetails->nState = HTTP_DOWNLOAD_STATE_QUEUED;
	mnHTTPNumDownloadsInProgress++;
	HTTPUnlockState();
	return( pxDetails );
}

#ifdef HTTP_POST_LOGGING
void	HTTPLog( const char* szURL, const char* szBody, int nBodyLen )
{
FILE*		pFile = fopen( "HTTPPost.log", "ab" );
char		acBuff[4096];

	if ( pFile )
	{
		sprintf( acBuff, "URL: %s\r\n", szURL );
		fwrite( acBuff, strlen( acBuff ), 1, pFile );
		if ( szBody )
		{
		int		nLoop;
		const char*	pcRunner;
		char*	pcOutRunner;

			sprintf( acBuff, "Body: " );
			pcOutRunner = acBuff + 6;
			pcRunner = szBody;
			for ( nLoop = 0; nLoop < nBodyLen; nLoop++ )
			{
				sprintf( pcOutRunner, "%02x,", (BYTE)*pcRunner );
				pcRunner++;
				pcOutRunner += 3;
			}

		}
		strcat( acBuff, "\r\n-----------------------------------------------------------\r\n" );
		fwrite( acBuff, strlen( acBuff ), 1, pFile );

		fclose( pFile );
	}

}
#endif


long WINAPI HTTPCommonDownloadNewThread(long lParam)
{ 
HTTPDownloadDetails*	pxDetails;
int			nRet;
BOOL bShutdownRequested;

	HTTPFetchSystemInit();

	for ( ;; )
	{
		HTTPLockState();
		bShutdownRequested = mbHTTPDownloadKillThread;
		pxDetails = NULL;
		if ( bShutdownRequested == FALSE && mbHTTPDownloadJobPending == TRUE )
		{
			pxDetails = mpxHTTPDownloadNextJob;
			if ( pxDetails && pxDetails->nState == HTTP_DOWNLOAD_STATE_QUEUED )
			{
				pxDetails->nState = HTTP_DOWNLOAD_STATE_IN_PROGRESS;
			}
			else
			{
				pxDetails = NULL;
			}
			mpxHTTPDownloadNextJob = NULL;
			mbHTTPDownloadJobPending = FALSE;
		}
		HTTPUnlockState();

		if ( bShutdownRequested ) break;
		if ( pxDetails )
		{

#ifdef HTTP_POST_LOGGING
			HTTPLog( pxDetails->pcFullURL, pxDetails->pcPostFields, pxDetails->nPostBodyLen );
#endif
			nRet = HTTPPerformFetch( pxDetails->pcFullURL, pxDetails );
			HTTPLockState();
			pxDetails->nResponseCode = nRet;
			pxDetails->nState = HTTP_DOWNLOAD_COMPLETED;
			HTTPUnlockState();
		}
		else
		{
			SysSleep(2);
		}
	}

	HTTPFetchSystemShutdown();
	SysExitThread( 0 );
	return( 0 );
}


int		HTTPPostEx( const char *acFullURL, BYTE* pbBody, int nBodyLen, HTTPResponseHandler fnResponseHandler, void* vpParam, int nTimeoutSecs )
{
	return( HTTPCreateRequest( acFullURL, NULL, pbBody, nBodyLen, TRUE, fnResponseHandler, vpParam, nTimeoutSecs ) ? 1 : 0 );
}

int		HTTPPost( const char *acFullURL, BYTE* pbBody, int nBodyLen, HTTPResponseHandler fnResponseHandler, void* vpParam )
{
	return( HTTPPostEx( acFullURL, pbBody, nBodyLen, fnResponseHandler, vpParam, 0 ) ); 
}

int		HTTPFetchFile( const char *acFullURL, const char* szLocalFilename, HTTPResponseHandler fnResponseHandler, void* vpParam )
{
	if ( szLocalFilename == NULL ) return( 0 );
	return( HTTPCreateRequest( acFullURL, szLocalFilename, NULL, 0, FALSE, fnResponseHandler, vpParam, 0 ) ? 1 : 0 );
}

int		HTTPGet( const char *acFullURL, HTTPResponseHandler fnResponseHandler, void* vpParam )
{
	return( HTTPCreateRequest( acFullURL, NULL, NULL, 0, FALSE, fnResponseHandler, vpParam, 0 ) ? 1 : 0 );
}

void	HTTPResetDownloadDetails( HTTPDownloadDetails*	pxDownloadDetails )
{
	SAFE_FREE( pxDownloadDetails->pbResponseBuffer );
	SAFE_FREE( pxDownloadDetails->pcFullURL );
	SAFE_FREE( pxDownloadDetails->pcPostFields );

	memset( pxDownloadDetails, 0, sizeof( HTTPDownloadDetails ) );
	pxDownloadDetails->nState = HTTP_DOWNLOAD_STATE_NONE;

}

// Called with the state lock held, after the worker has been joined and all
// HTTPUpdate calls have stopped using request slots.
static void HTTPFinalizeShutdownLocked( void )
{
int nLoop;

	HTTPFetchGlobalShutdown();
	for ( nLoop = 0; nLoop < MAX_HTTP_DOWNLOADS; nLoop++ )
	{
		HTTPResetDownloadDetails( &maHTTPDownloadDetails[nLoop] );
	}
	mnHTTPNumDownloadsInProgress = 0;
	mbHTTPDownloadJobPending = FALSE;
	mpxHTTPDownloadNextJob = NULL;
	mhHTTPDownloadThread = 0;
	mbHTTPInitialised = FALSE;
	gbHTTPUpdateActive = FALSE;
	gbHTTPShutdownInProgress = FALSE;
	gbHTTPShutdownDeferred = FALSE;
}

//------------------------------------------------------------------------------------
//-  HTTPUpdate ---------- Must be called regularly to receive callbacks
//   (When a download gets to HTTP_DOWNLOAD_COMPLETED state, this frees up allocated data within the details
//  and set back to HTTP_DOWNLOAD_STATE_NONE
//----------------------------------------------------------------
void		HTTPUpdate( float fDelta )
{
HTTPDownloadDetails* pxDownloadDetails;
HTTPResponseHandler fnCallback;
BYTE* pbResponse;
int nResponseCode;
int nResponseLength;
void* vpParam;
int nLoop;

	HTTPLockState();
	if ( mbHTTPInitialised == FALSE || mbHTTPDownloadKillThread || gbHTTPUpdateActive )
	{
		HTTPUnlockState();
		return;
	}
	gbHTTPUpdateActive = TRUE;
	gnHTTPUpdatesInProgress++;
	HTTPUnlockState();

	for ( nLoop = 0; nLoop < MAX_HTTP_DOWNLOADS; nLoop++ )
	{
		HTTPLockState();
		if ( mbHTTPDownloadKillThread )
		{
			HTTPUnlockState();
			break;
		}

		pxDownloadDetails = maHTTPDownloadDetails + nLoop;
		switch ( pxDownloadDetails->nState )
		{
		case HTTP_DOWNLOAD_STATE_QUEUED:
			if ( mbHTTPDownloadJobPending == FALSE )
			{
				mpxHTTPDownloadNextJob = pxDownloadDetails;
				mbHTTPDownloadJobPending = TRUE;
			}
			HTTPUnlockState();
			break;
		case HTTP_DOWNLOAD_COMPLETED:
			pxDownloadDetails->nState = HTTP_DOWNLOAD_STATE_CALLBACK;
			fnCallback = pxDownloadDetails->fnResponseCallback;
			pbResponse = pxDownloadDetails->pbResponseBuffer;
			nResponseCode = pxDownloadDetails->nResponseCode;
			nResponseLength = pxDownloadDetails->nTotalBytes;
			vpParam = pxDownloadDetails->vpCBParam;
			HTTPUnlockState();

			if ( fnCallback )
			{
				gnHTTPCallbackDepth++;
				fnCallback( nResponseCode, pbResponse, nResponseLength, vpParam );
				gnHTTPCallbackDepth--;
			}

			HTTPLockState();
			if ( pxDownloadDetails->nState == HTTP_DOWNLOAD_STATE_CALLBACK )
			{
				HTTPResetDownloadDetails( pxDownloadDetails );
				mnHTTPNumDownloadsInProgress--;
			}
			HTTPUnlockState();
			break;
		default:
			HTTPUnlockState();
			break;
		}
	}

	HTTPLockState();
	gnHTTPUpdatesInProgress--;
	gbHTTPUpdateActive = FALSE;
	if ( gnHTTPUpdatesInProgress == 0 && gbHTTPShutdownDeferred )
	{
		HTTPFinalizeShutdownLocked();
	}
	HTTPUnlockState();
}

//------------------------------------------------------------------------------------
void		HTTPInitialise( void )
{
	HTTPLockState();
	if ( mbHTTPInitialised == FALSE )
	{
	int		nLoop;

		for ( nLoop = 0; nLoop < MAX_HTTP_DOWNLOADS; nLoop++ )
		{
			memset( &maHTTPDownloadDetails[nLoop], 0, sizeof( HTTPDownloadDetails ) );
		}

		mbHTTPDownloadKillThread = FALSE;
		mbHTTPDownloadJobPending = FALSE;
		mpxHTTPDownloadNextJob = NULL;
		mnHTTPNumDownloadsInProgress = 0;
		HTTPFetchGlobalInit();

		#if defined(UNIX) || defined(_WIN32)
		mhHTTPDownloadThread = SysCreateThreadEx( (fnThreadFunction)HTTPCommonDownloadNewThread, NULL, 0, 0 );
		if ( mhHTTPDownloadThread == 0 )
		{
			HTTPFetchGlobalShutdown();
			mbHTTPDownloadKillThread = FALSE;
			HTTPUnlockState();
			return;
		}
		#else
		mhHTTPDownloadThread = (SYS_THREAD_HANDLE)SysCreateThread( (fnThreadFunction)HTTPCommonDownloadNewThread, NULL, 0, 0 );
		#endif
		mbHTTPInitialised = TRUE;
	}
	HTTPUnlockState();
}



void		HTTPShutdown( void )
{
SYS_THREAD_HANDLE hThread;

	HTTPLockState();
	if ( mbHTTPInitialised == FALSE || gbHTTPShutdownInProgress )
	{
		HTTPUnlockState();
		return;
	}
	gbHTTPShutdownInProgress = TRUE;
	mbHTTPDownloadKillThread = TRUE;
	hThread = mhHTTPDownloadThread;
	HTTPUnlockState();

	#if defined(UNIX) || defined(_WIN32)
	if ( hThread != 0 && SysJoinThread( hThread ) == FALSE )
	{
		HTTPLockState();
		gbHTTPShutdownInProgress = FALSE;
		HTTPUnlockState();
		SysUserPrint( 0, "ERROR: HTTP shutdown could not join its worker; retaining state" );
		return;
	}
	#else
	SysSleep(5);
	#endif

	for ( ;; )
	{
		HTTPLockState();
		if ( gnHTTPUpdatesInProgress == 0 )
		{
			HTTPFinalizeShutdownLocked();
			HTTPUnlockState();
			return;
		}
		if ( gnHTTPCallbackDepth > 0 )
		{
			gbHTTPShutdownDeferred = TRUE;
			HTTPUnlockState();
			return;
		}
		HTTPUnlockState();
		SysSleep( 1 );
	}
}


