#include "StandardDef.h"
#include "HTTP.h"
#include "HTTPFetch.h"

#include <stdio.h>
#include <stdlib.h>
void SysSleep( int nMilliseconds )
{
	(void)nMilliseconds;
}

int main( int nArgc, char** ppszArgv )
{
	if ( nArgc != 3 )
	{
		fprintf( stderr, "Usage: HTTPFetchTlsProbe <https-url> <expected-result>\n" );
		return( 2 );
	}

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
