//------------------------------------------------------------------------------------------------
// UIXTests_Renderer.cpp
//
// A deterministic DX9 image contract for the production ATM model renderer.
//------------------------------------------------------------------------------------------------

#include "UIXTestCore.h"
#include "StandardDef.h"
#include "Engine.h"
#include "Rendering.h"

static int	msnRenderModel = NOTFOUND;

static void	UIXTestRenderATMScene( void )
{
VECT	xPos = { 0.0f, 0.0f, 0.0f };
VECT	xRot = { 0.0f, 0.0f, 0.0f };

	if ( msnRenderModel != NOTFOUND ) ModelRender( msnRenderModel, &xPos, &xRot, 0 );
}

UIX_TEST( Renderer_ATMV1CavemanScene )
{
VECT	xLightDir = { -1.0f, 1.0f, -0.1f };

	EngineInitFromInterface();
	msnRenderModel = ModelLoad( "Data/Samples/caveman1.atm", 0, 1.0f );
	UIX_CHECK( msnRenderModel != NOTFOUND, "Renderer: load production ATM v1 scene model" );
	if ( msnRenderModel != NOTFOUND )
	{
		EngineCameraSetPos( 5.0f, -2.0f, 1.5f );
		EngineCameraSetDirection( -5.0f, 2.0f, -0.5f );
		EngineCameraSetUpVect( 0.0f, 0.0f, 1.0f );
		EngineCameraSetProjection( PI / 4.0f, 0.01f, 10000.0f );
		EngineCameraUpdate();
		EngineActivateSimpleLight( 0, 0, 0xFF404040, &xLightDir );
		EngineDefaultState();

		UIXTestSetFrameRenderHook( UIXTestRenderATMScene );
		UIXTestSnapshot( "caveman_v1" );
		UIXTestSetFrameRenderHook( NULL );

		ModelFree( msnRenderModel );
		msnRenderModel = NOTFOUND;
	}
	EngineFree( TRUE );
}
