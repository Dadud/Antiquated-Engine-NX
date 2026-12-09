#include <StandardDef.h>
#include <CodeUtil.h>

#include <stdio.h>
#include <string.h>

static long __stdcall CodeUtilSmokeThread( long lParam )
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
	SYS_THREAD_HANDLE hThread = SysCreateThreadEx( (fnThreadFunction)CodeUtilSmokeThread, NULL, 0, 0 );
	if ( hThread == 0 || SysJoinThread( hThread ) == FALSE )
	{
		fprintf( stderr, "Joinable thread API test failed.\n" );
		return( 2 );
	}
	CODEUTIL_THREAD_CONTEXT_TEST xThreadContext = { (uintptr_t)0x12345678u, 0 };
	hThread = SysCreateThreadExWithContext( CodeUtilSmokeThreadWithContext, &xThreadContext, 0, 0 );
	if ( hThread == 0 || SysJoinThread( hThread ) == FALSE || xThreadContext.ulObserved != xThreadContext.ulExpected )
	{
		fprintf( stderr, "Pointer-safe thread context API test failed.\n" );
		return( 3 );
	}

	return( 0 );
}
