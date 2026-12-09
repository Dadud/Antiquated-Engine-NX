#include <stdio.h>
#include <string.h>

#include "StandardDef.h"
#include "../../GameCommon/Util/SortedList.h"
#include "../../GameCommon/Util/StringFunctions.h"

static int Check( BOOL bCondition, const char* szMessage )
{
	if ( bCondition ) return( 0 );
	fprintf( stderr, "GameCommonUtilities smoke test failed: %s\n", szMessage );
	return( 1 );
}

int main( void )
{
SortedList xList;
int anValues[3] = { 1, 2, 3 };
char acNumber[64];
char acDuration[64];
int nFailed = 0;

	xList.Add( &anValues[0], 1.0f );
	xList.Add( &anValues[1], 3.0f );
	xList.Add( &anValues[2], 2.0f );
	nFailed += Check( xList.GetNumInList() == 3, "descending list count" );
	nFailed += Check( xList.GetEntry( 0 ) == &anValues[1] && xList.GetEntry( 1 ) == &anValues[2] && xList.GetEntry( 2 ) == &anValues[0], "descending score order" );
	nFailed += Check( xList.GetLowestScore() == 1.0f, "lowest score" );
	nFailed += Check( xList.GetEntry( -1 ) == NULL && xList.GetEntry( 3 ) == NULL, "out-of-range list access" );
	xList.Reset();
	xList.SetSortOrder( FALSE );
	xList.Add( &anValues[0], 3.0f );
	xList.Add( &anValues[1], 1.0f );
	xList.Add( &anValues[2], 2.0f );
	nFailed += Check( xList.GetEntry( 0 ) == &anValues[1] && xList.GetEntry( 1 ) == &anValues[2] && xList.GetEntry( 2 ) == &anValues[0], "ascending score order" );

	GetNumberStringWithCommas( 1234567890u, acNumber );
	nFailed += Check( strcmp( acNumber, "1,234,567,890" ) == 0, "32-bit comma formatting" );
	GetNumberStringWithCommas( 0xFFFFFFFFu, acNumber );
	nFailed += Check( strcmp( acNumber, "4,294,967,295" ) == 0, "maximum uint32 comma formatting" );
	GetShortTimeString( 120, acDuration, FALSE );
	nFailed += Check( strcmp( acDuration, "2 mins" ) == 0, "short duration formatting" );

	if ( nFailed == 0 ) printf( "GameCommonUtilities smoke test passed.\n" );
	return( nFailed ? 1 : 0 );
}
