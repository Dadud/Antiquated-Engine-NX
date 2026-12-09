#include <StandardDef.h>
#include <CodeUtil.h>
#include <System.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int TestUnixFolderCopyAndPanicFormatting( void )
{
char acTempRoot[] = "/tmp/antiquated-codeutil-XXXXXX";
char acFolderName[121];
char acDestinationName[121];
char acSourceParent[512] = { 0 };
char acDestinationParent[512] = { 0 };
char acSourceFolder[512] = { 0 };
char acDestinationFolder[512] = { 0 };
char acSourceFile[512] = { 0 };
char acDestinationFile[512] = { 0 };
char acContents[16] = { 0 };
char* pcTempRoot;
FILE* pFile;
int nResult = 0;

	pcTempRoot = mkdtemp( acTempRoot );
	if ( pcTempRoot == NULL ) return( 1 );
	memset( acFolderName, 'x', sizeof( acFolderName ) - 1 );
	acFolderName[sizeof( acFolderName ) - 1] = 0;
	memset( acDestinationName, 'y', sizeof( acDestinationName ) - 1 );
	acDestinationName[sizeof( acDestinationName ) - 1] = 0;
	if ( snprintf( acSourceParent, sizeof( acSourceParent ), "%s/%s", pcTempRoot, acFolderName ) >= (int)sizeof( acSourceParent ) ||
		 snprintf( acDestinationParent, sizeof( acDestinationParent ), "%s/%s", pcTempRoot, acDestinationName ) >= (int)sizeof( acDestinationParent ) ||
		 mkdir( acSourceParent, 0700 ) != 0 || mkdir( acDestinationParent, 0700 ) != 0 ||
		 snprintf( acSourceFolder, sizeof( acSourceFolder ), "%s/%s", acSourceParent, acFolderName ) >= (int)sizeof( acSourceFolder ) ||
		 snprintf( acDestinationFolder, sizeof( acDestinationFolder ), "%s/%s", acDestinationParent, acDestinationName ) >= (int)sizeof( acDestinationFolder ) ||
		 mkdir( acSourceFolder, 0700 ) != 0 || mkdir( acDestinationFolder, 0700 ) != 0 )
	{
		nResult = 2;
		goto cleanup;
	}
	if ( snprintf( acSourceFile, sizeof( acSourceFile ), "%s/100%%-safe.txt", acSourceFolder ) >= (int)sizeof( acSourceFile ) ||
		 snprintf( acDestinationFile, sizeof( acDestinationFile ), "%s/100%%-safe.txt", acDestinationFolder ) >= (int)sizeof( acDestinationFile ) )
	{
		nResult = 3;
		goto cleanup;
	}
	pFile = fopen( acSourceFile, "wb" );
	if ( pFile == NULL )
	{
		nResult = 4;
		goto cleanup;
	}
	fwrite( "copy", 1, 4, pFile );
	fclose( pFile );

	SysCopyFolderContents( acSourceFolder, acDestinationFolder );
	pFile = fopen( acDestinationFile, "rb" );
	if ( pFile == NULL )
	{
		nResult = 5;
		goto cleanup;
	}
	if ( fread( acContents, 1, 4, pFile ) != 4 )
	{
		fclose( pFile );
		nResult = 6;
		goto cleanup;
	}
	fclose( pFile );
	if ( strcmp( acContents, "copy" ) != 0 ) nResult = 7;

	SysPanicIf( TRUE, "literal %% marker: %s", "100% safe" );

cleanup:
	unlink( acDestinationFile );
	unlink( acSourceFile );
	if ( acDestinationFolder[0] ) rmdir( acDestinationFolder );
	if ( acSourceFolder[0] ) rmdir( acSourceFolder );
	if ( acDestinationParent[0] ) rmdir( acDestinationParent );
	if ( acSourceParent[0] ) rmdir( acSourceParent );
	rmdir( pcTempRoot );
	return( nResult );
}

static long CodeUtilSmokeThread( long lParam )
{
	return( lParam );
}

typedef struct
{
	uintptr_t	ulExpected;
	uintptr_t	ulObserved;
} CODEUTIL_THREAD_CONTEXT_TEST;

static void CodeUtilSmokeThreadWithContext( void* pContext )
{
CODEUTIL_THREAD_CONTEXT_TEST* pxContext = (CODEUTIL_THREAD_CONTEXT_TEST*)pContext;
	pxContext->ulObserved = pxContext->ulExpected;
}

int main( void )
{
	char acLower[16] = { 0 };

	StringToLower( "MiT's Engine", acLower );
	if ( strcmp( acLower, "mit's engine" ) != 0 )
	{
		fprintf( stderr, "StringToLower returned an unexpected result: %s\n", acLower );
		return( 1 );
	}
	if ( tinstrcmp( "ATM-v2", "ATM-v2" ) != 0 || tinstrcmp( "ATM-v2", "ATM-v1" ) == 0 )
	{
		fprintf( stderr, "tinstrcmp returned an unexpected result.\n" );
		return( 1 );
	}
	if ( TestUnixFolderCopyAndPanicFormatting() != 0 )
	{
		fprintf( stderr, "Unix platform helper test failed.\n" );
		return( 2 );
	}
	SYS_THREAD_HANDLE hThread = SysCreateThreadEx( CodeUtilSmokeThread, NULL, 0, 0 );
	if ( hThread == 0 || SysJoinThread( hThread ) == FALSE )
	{
		fprintf( stderr, "Joinable thread API test failed.\n" );
		return( 3 );
	}
	CODEUTIL_THREAD_CONTEXT_TEST xThreadContext = { (uintptr_t)0x12345678u, 0 };
	hThread = SysCreateThreadExWithContext( CodeUtilSmokeThreadWithContext, &xThreadContext, 0, 0 );
	if ( hThread == 0 || SysJoinThread( hThread ) == FALSE || xThreadContext.ulObserved != xThreadContext.ulExpected )
	{
		fprintf( stderr, "Pointer-safe thread context API test failed.\n" );
		return( 4 );
	}

	return( 0 );
}
