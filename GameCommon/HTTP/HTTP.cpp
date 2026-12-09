
#include <stdio.h>
#include <limits.h>
#include "StandardDef.h"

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
};

//#define HTTP_POST_LOGGING

HTTPDownloadDetails		maHTTPDownloadDetails[MAX_HTTP_DOWNLOADS];		// Ahh, the old days
SYS_THREAD_HANDLE		mhHTTPDownloadThread = 0;
volatile BOOL			mbHTTPDownloadJobPending = FALSE;
HTTPDownloadDetails*	mpxHTTPDownloadNextJob = NULL;
BOOL					mbHTTPDownloadKillThread = FALSE;
BOOL					mbHTTPInitialised = FALSE;
int						mnHTTPNumDownloadsInProgress = 0;

BOOL		HTTPThreadShutdownRequested( void )
{
	return( mbHTTPDownloadKillThread );
}

HTTPDownloadDetails*	HTTPDownloadGetNewDetails( void )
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

	if ( !HTTPStringFitsAllocation( szURL ) || !mbHTTPInitialised || mbHTTPDownloadKillThread || nBodyLen < 0 || nBodyLen == INT_MAX || ( nBodyLen > 0 && pbBody == NULL ) )
	{
		return( NULL );
	}
	if ( szLocalFilename && ( szLocalFilename[0] == 0 || strlen( szLocalFilename ) >= sizeof( maHTTPDownloadDetails[0].acLocalFilename ) ) )
	{
		return( NULL );
	}

	pxDetails = HTTPDownloadGetNewDetails();
	if ( pxDetails == NULL ) return( NULL );

	nURLLength = strlen( szURL );
	pcURL = (char*)SystemMalloc( (int)nURLLength + 1 );
	if ( pcURL == NULL ) return( NULL );
	strcpy( pcURL, szURL );

	if ( bPost )
	{
		pcPostBody = (char*)SystemMalloc( nBodyLen + 1 );
		if ( pcPostBody == NULL )
		{
			SystemFree( pcURL );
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

	HTTPFetchSystemInit();

	while( mbHTTPDownloadKillThread == FALSE )
	{
		if ( mbHTTPDownloadJobPending == TRUE )
		{
			pxDetails = mpxHTTPDownloadNextJob;
			pxDetails->nState = HTTP_DOWNLOAD_STATE_IN_PROGRESS;
			mpxHTTPDownloadNextJob = NULL;

#ifdef HTTP_POST_LOGGING
			HTTPLog( pxDetails->pcFullURL, pxDetails->pcPostFields, pxDetails->nPostBodyLen );
#endif
			mbHTTPDownloadJobPending = FALSE;
			nRet = HTTPPerformFetch( pxDetails->pcFullURL, pxDetails );
			pxDetails->nResponseCode = nRet;
			pxDetails->nState = HTTP_DOWNLOAD_COMPLETED;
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

//------------------------------------------------------------------------------------
//-  HTTPUpdate ---------- Must be called regularly to receive callbacks
//   (When a download gets to HTTP_DOWNLOAD_COMPLETED state, this frees up allocated data within the details
//  and set back to HTTP_DOWNLOAD_STATE_NONE
//----------------------------------------------------------------
void		HTTPUpdate( float fDelta )
{
	if ( mnHTTPNumDownloadsInProgress > 0 )
	{
	HTTPDownloadDetails*	pxDownloadDetails;
	int		nLoop;

		for( nLoop = 0; nLoop < MAX_HTTP_DOWNLOADS; nLoop++ )
		{
			pxDownloadDetails = maHTTPDownloadDetails + nLoop;

			switch( pxDownloadDetails->nState )
			{
			case HTTP_DOWNLOAD_STATE_QUEUED:
				if ( mbHTTPDownloadJobPending == FALSE )
				{
					mpxHTTPDownloadNextJob = pxDownloadDetails;
					mbHTTPDownloadJobPending = TRUE;
				}
				break;
			case HTTP_DOWNLOAD_COMPLETED:
				if ( pxDownloadDetails->fnResponseCallback )
				{
					pxDownloadDetails->fnResponseCallback( pxDownloadDetails->nResponseCode, pxDownloadDetails->pbResponseBuffer, pxDownloadDetails->nTotalBytes, pxDownloadDetails->vpCBParam );
				}
			
				HTTPResetDownloadDetails( pxDownloadDetails );
				mnHTTPNumDownloadsInProgress--;
				break;
			default:
				break;
			}
		}
	}
}

//------------------------------------------------------------------------------------
void		HTTPInitialise( void )
{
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
			return;
		}
		#else
		mhHTTPDownloadThread = (SYS_THREAD_HANDLE)SysCreateThread( (fnThreadFunction)HTTPCommonDownloadNewThread, NULL, 0, 0 );
		#endif
		mbHTTPInitialised = TRUE;
	}
}



void		HTTPShutdown( void )
{
int		nLoop;

	if ( mbHTTPInitialised == FALSE ) return;
	mbHTTPDownloadKillThread = TRUE;
	#if defined(UNIX) || defined(_WIN32)
	if ( mhHTTPDownloadThread != 0 && SysJoinThread( mhHTTPDownloadThread ) == FALSE )
	{
		SysUserPrint( 0, "ERROR: HTTP shutdown could not join its worker; retaining state" );
		return;
	}
	#else
	SysSleep(5);
	#endif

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
}


