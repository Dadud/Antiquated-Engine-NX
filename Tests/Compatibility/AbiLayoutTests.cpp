#include <stddef.h>
#include <stdio.h>

#include "StandardDef.h"
#include "Engine.h"
#include "Interface.h"
#include "System.h"

#if defined( _WIN64 )
static_assert( sizeof( void* ) == 8, "x64 consumer pointer width changed" );
static_assert( sizeof( BOOL ) == 4, "BOOL is part of the public ABI" );
static_assert( sizeof( VECT ) == 12, "x64 VECT layout changed" );
static_assert( sizeof( ENGINE_OPTIONS ) == 4, "x64 ENGINE_OPTIONS layout changed" );
static_assert( offsetof( ENGINE_OPTIONS, bDoCacheImagesToDDS ) == 0, "x64 ENGINE_OPTIONS field moved" );
static_assert( sizeof( ENGINE_COLOUR ) == 16, "x64 ENGINE_COLOUR layout changed" );
static_assert( sizeof( ENGINE_LIGHT ) == 104, "x64 ENGINE_LIGHT layout changed" );
static_assert( offsetof( ENGINE_LIGHT, Position ) == 52, "x64 ENGINE_LIGHT::Position moved" );
static_assert( offsetof( ENGINE_LIGHT, Direction ) == 64, "x64 ENGINE_LIGHT::Direction moved" );
static_assert( offsetof( ENGINE_LIGHT, Range ) == 76, "x64 ENGINE_LIGHT::Range moved" );
static_assert( sizeof( ENGINEBUFFERVERTEX ) == 48, "x64 ENGINEBUFFERVERTEX layout changed" );
static_assert( offsetof( ENGINEBUFFERVERTEX, color ) == 24, "x64 ENGINEBUFFERVERTEX::color moved" );
static_assert( offsetof( ENGINEBUFFERVERTEX, tangent ) == 36, "x64 ENGINEBUFFERVERTEX::tangent moved" );
static_assert( sizeof( ENGINEMATERIAL ) == 68, "x64 ENGINEMATERIAL layout changed" );
static_assert( sizeof( FONT_UVCHAR ) == 28, "x64 FONT_UVCHAR layout changed" );
static_assert( sizeof( INTERFACE_TRUETYPE_PARAMS ) == 40, "x64 pointer-bearing interface layout changed" );
static_assert( offsetof( INTERFACE_TRUETYPE_PARAMS, szFallbackImage ) == 24, "x64 fallback pointer moved" );
static_assert( sizeof( SYS_LOCALTIME ) == 14, "x64 SYS_LOCALTIME layout changed" );
static_assert( sizeof( SYS_PROFILE_STAT ) == 288, "x64 SYS_PROFILE_STAT layout changed" );
#else
static_assert( sizeof( BOOL ) == 4, "BOOL is part of the Win32 public ABI" );
static_assert( sizeof( VECT ) == 12, "VECT layout changed" );
static_assert( sizeof( ENGINE_OPTIONS ) == 4, "ENGINE_OPTIONS layout changed" );
static_assert( offsetof( ENGINE_OPTIONS, bDoCacheImagesToDDS ) == 0, "ENGINE_OPTIONS field moved" );
static_assert( sizeof( ENGINE_COLOUR ) == 16, "ENGINE_COLOUR layout changed" );
static_assert( sizeof( ENGINE_LIGHT ) == 104, "ENGINE_LIGHT layout changed" );
static_assert( offsetof( ENGINE_LIGHT, Position ) == 52, "ENGINE_LIGHT::Position moved" );
static_assert( offsetof( ENGINE_LIGHT, Direction ) == 64, "ENGINE_LIGHT::Direction moved" );
static_assert( offsetof( ENGINE_LIGHT, Range ) == 76, "ENGINE_LIGHT::Range moved" );
static_assert( sizeof( ENGINEBUFFERVERTEX ) == 48, "ENGINEBUFFERVERTEX layout changed" );
static_assert( offsetof( ENGINEBUFFERVERTEX, color ) == 24, "ENGINEBUFFERVERTEX::color moved" );
static_assert( offsetof( ENGINEBUFFERVERTEX, tangent ) == 36, "ENGINEBUFFERVERTEX::tangent moved" );
static_assert( sizeof( ENGINEMATERIAL ) == 68, "ENGINEMATERIAL layout changed" );
static_assert( sizeof( FONT_UVCHAR ) == 28, "FONT_UVCHAR layout changed" );
static_assert( sizeof( INTERFACE_TRUETYPE_PARAMS ) == 28, "INTERFACE_TRUETYPE_PARAMS layout changed on Win32" );
static_assert( offsetof( INTERFACE_TRUETYPE_PARAMS, szFallbackImage ) == 20, "INTERFACE_TRUETYPE_PARAMS pointer moved" );
static_assert( sizeof( SYS_LOCALTIME ) == 14, "SYS_LOCALTIME layout changed" );
static_assert( sizeof( SYS_PROFILE_STAT ) == 288, "SYS_PROFILE_STAT layout changed" );
#endif

static_assert( POINT_LIGHT == 1 && SPOT_LIGHT == 2 && DIRECTIONAL_LIGHT == 3, "light enum values changed" );
static_assert( TRIANGLE_LIST == 0, "triangle-list enum value changed" );
static_assert( INTF_LINES_ALPHA == 0 && INTF_TEXTURERECT_LIMIT == 4, "interface enum values changed" );

int main()
{
	printf( "ABI pointer=%u BOOL=%u VECT=%u OPTIONS=%u COLOUR=%u LIGHT=%u LIGHT.Position=%u LIGHT.Direction=%u LIGHT.Range=%u BUFFER_VERTEX=%u MATERIAL=%u FONT_UVCHAR=%u TRUETYPE_PARAMS=%u TRUETYPE.fallback=%u SYS_LOCALTIME=%u SYS_PROFILE_STAT=%u\n",
			(unsigned)sizeof( void* ), (unsigned)sizeof( BOOL ), (unsigned)sizeof( VECT ),
			(unsigned)sizeof( ENGINE_OPTIONS ), (unsigned)sizeof( ENGINE_COLOUR ), (unsigned)sizeof( ENGINE_LIGHT ),
			(unsigned)offsetof( ENGINE_LIGHT, Position ), (unsigned)offsetof( ENGINE_LIGHT, Direction ),
			(unsigned)offsetof( ENGINE_LIGHT, Range ), (unsigned)sizeof( ENGINEBUFFERVERTEX ),
			(unsigned)sizeof( ENGINEMATERIAL ), (unsigned)sizeof( FONT_UVCHAR ),
			(unsigned)sizeof( INTERFACE_TRUETYPE_PARAMS ),
			(unsigned)offsetof( INTERFACE_TRUETYPE_PARAMS, szFallbackImage ),
			(unsigned)sizeof( SYS_LOCALTIME ), (unsigned)sizeof( SYS_PROFILE_STAT ) );
	return 0;
}
