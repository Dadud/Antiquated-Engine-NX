//-----------------------------------------------------------------------------------------------------------------------
// main.cpp
//
//  BasicEngine sample for Engine library
//
// Note for this sample we need to expand the libraries included in the project. 
//  This sample adds..
//
//      Engine.lib   - TheUniversal graphics engine library, containing function for rendering models etc
//
//		d3dx8.lib    - For various DirectX helper stuff that the Engine.lib uses
//      CodeUtil.lib - Access to some standard game utilities and system stuff such as printing text and creating files/directories
//	    zlibstat.lib - Version of zlib compression code which the Engine.lib uses to compress and decompress models
//    {Debug only}
//		dxerr8.lib   - Extra error reporting if a model fails to load etc
//
//-----------------------------------------------------------------------------------------------------------------------

#include <StdWinInclude.h>		// If we need to know about windows stuff like HWNDs, HINSTANCEs etc, then we need to include this first
#include <StandardDef.h>		// This specifies a minimal set of 'standard' defines like BOOL
#include <Interface.h>			// The 2d graphics interface library
#include <Engine.h>				// The 3d graphics engine library
#include <Rendering.h>				// The 3d graphics engine library

#include "OSD.h"
#include "RendererIntegration.h"
#include "Scene.h"
#ifdef BASICENGINE_RENDERER_INTEGRATION
#include "EngineRendererModel.h"
#endif

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

bool gbRendererParityMode = false;
bool gbRendererParity3DOnly = false;
bool gbRendererParityInterface = false;
bool gbRendererParityInterfaceOnly = false;
bool gbRendererParityShadowReceiver = false;
char gszRendererParityModelPath[512] = "Data\\Samples\\caveman1.atm";
float gfRendererParityCameraDistanceScale = 1.0f;
int gnRendererParityLODLevel = 0;
int gnRendererParityCaptureDelayFrames = 0;
#ifdef BASICENGINE_RENDERER_INTEGRATION
bool gbRendererBackendMode = false;
RendererBackendType geRendererBackendType = RENDERER_BACKEND_NONE;
#endif

#ifdef BASICENGINE_RENDERER_INTEGRATION
static void LogParityCaptureMessage( const char* message )
{
	char logPath[MAX_PATH];
	const DWORD length = GetEnvironmentVariableA( "BASICENGINE_RENDERER_LOG", logPath, MAX_PATH );
	if ( length == 0 || length >= MAX_PATH ) return;
	FILE* file = NULL;
	if ( fopen_s( &file, logPath, "a" ) == 0 && file != NULL )
	{
		fprintf( file, "%s\n", message );
		fclose( file );
	}
}
#endif

//-----------------------------------------------------------------------------------------------------------------------


//-----------------------------------------------------------------------------------------------------------------------
// ------------------------------------------- Windows specific stuff

HWND	ghwndMain;		// Global window handle

//-------------------------------------------------------------------------
// Function    : WindowsMsgProc
// Description : 
//-------------------------------------------------------------------------
LRESULT WINAPI WindowsMsgProc( HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
    switch( msg )
    {
	case WM_KEYDOWN:
		//Handle a key press event
		switch (wParam)
		{
		case VK_ESCAPE:
			PostQuitMessage( 0 );
			return( DefWindowProc( hWnd, msg, wParam, lParam ) );
			break;
		}
		break;
	case WM_SIZE:
#ifdef BASICENGINE_RENDERER_INTEGRATION
		if ( gbRendererBackendMode && wParam != SIZE_MINIMIZED )
		{
			RendererIntegrationResize( LOWORD(lParam), HIWORD(lParam) );
		}
#endif
		break;
	case WM_DESTROY:
		// Handle close & quit
		PostQuitMessage( 0 );
		return 0;
		break;
	default:
		break;
	}

    return( DefWindowProc( hWnd, msg, wParam, lParam ) );
}


//-------------------------------------------------------------------------
// Function    : InitialiseWindow
// Description : 
//-------------------------------------------------------------------------
void		InitialiseWindow( void )
{

WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, WindowsMsgProc, 0L, 0L,
                  GetModuleHandle(NULL), NULL, NULL, NULL, NULL,
                  "UniversalHelloWorldSample", NULL };

	// Create window
#ifdef USING_OPENGL
	InterfaceInitWindow( "Universal - Engine Library - BasicEngine sample [OpenGL]", (void*)&wc, TRUE );
#else
#ifdef BASICENGINE_RENDERER_INTEGRATION
	const char* windowTitle = gbRendererBackendMode ?
		( geRendererBackendType == RENDERER_BACKEND_VULKAN ? "Universal - BasicEngine renderer integration [Vulkan]" : "Universal - BasicEngine renderer integration [DX12]" ) :
		"Universal - Engine Library - BasicEngine sample [DirectX9]";
	InterfaceInitWindow( windowTitle, (void*)&wc, TRUE );
#else
	InterfaceInitWindow( "Universal - Engine Library - BasicEngine sample [DirectX9]", (void*)&wc, TRUE );
#endif
#endif
	ghwndMain = InterfaceGetWindow();

}
//-----------------------------------------------------------------------------------------------------------------------




//-------------------------------------------------------------------------
// Function    : MainInitialise
// Description : 
//-------------------------------------------------------------------------
void	MainInitialise( void )
{
	// Create the window for viewing things in
	InitialiseWindow();

	// Initialise display device
	InterfaceInitDisplayDevice( 0 );

	// Initialise the interface 
	InterfaceInit( TRUE );

	// Now init the engine library
	EngineInitFromInterface();
	// D3D9Ex rejects the managed pool used by embedded ATM textures; use the compatible default pool in this sample.
	EngineSetLoadTextureFromFileInMemUsesDefaultPool( TRUE );

	// Initialise the scene that holds our example
	SceneInitialise();

}


//-------------------------------------------------------------------------
// Function    : MainDrawBackground
// Description : 
//-------------------------------------------------------------------------
void	MainDrawBackground( void )
{
int		width = InterfaceGetWidth();		// Get the width and height of the interface
int		height = InterfaceGetHeight();

	InterfaceBeginRender();

	// Lets draw a shaded box over the entire background to give it a bit of colour
	InterfaceShadedRect( 0, 0, 0, width, height, 0xFF101010, 0xFF101010, 0xFF303030, 0xFF303030 );  // dark red at the top, a slightly less dark red at the bottom

	// Flush the Interface renderer
	#ifdef BASICENGINE_RENDERER_INTEGRATION
	static bool bLoggedParityInterfaceDraw = false;
	if ( gbRendererParityMode && gbRendererParityInterfaceOnly && !bLoggedParityInterfaceDraw )
		LogParityCaptureMessage( "DX9 parity InterfaceDraw started" );
	#endif
	InterfaceDraw();
	#ifdef BASICENGINE_RENDERER_INTEGRATION
	if ( gbRendererParityMode && gbRendererParityInterfaceOnly && !bLoggedParityInterfaceDraw )
	{
		LogParityCaptureMessage( "DX9 parity InterfaceDraw completed" );
		bLoggedParityInterfaceDraw = true;
	}
	#endif
			
	// Signal end of this pass
	InterfaceEndRender();
}


//-------------------------------------------------------------------------
// Function    : MainUpdate
// Params	   : The time elapsed since the last update (in milliseconds)
// Description : 
//-------------------------------------------------------------------------
void	MainUpdate( uint32 ulUpdateTime )
{

	EngineUpdate( TRUE );
	ModelRenderingUpdate(ulUpdateTime);
	#ifdef BASICENGINE_RENDERER_INTEGRATION
	if ( gbRendererBackendMode )
	{
		SceneUpdate();
		return;
	}
	#endif

	// New frame - use a matching clear color and hide sample UI for image comparison.
	InterfaceNewFrame( gbRendererParityMode ? 0xFF090E16 : 0x80808080 );
	if ( !gbRendererParityMode ) MainDrawBackground();

	// Signal start of rendering pass
	InterfaceBeginRender();

	#ifdef BASICENGINE_RENDERER_INTEGRATION
	if ( gbRendererParityInterfaceOnly )
	{
		if ( !RendererIntegrationDrawLegacyInterfaceFixture() ) PostQuitMessage( 3 );
	}
	else
	{
		SceneUpdate();
		if ( gbRendererParityInterface && !RendererIntegrationDrawLegacyInterfaceFixture() ) PostQuitMessage( 3 );
	}
	#else
	SceneUpdate();
	#endif

	// Draw stuff here
	if ( !gbRendererParityMode ) InterfaceText( 0, 10, 10, "Basic Engine Sample", 0xFFFFFFFF, 1 );

	if ( !gbRendererParityMode ) OSDRender();

	// Flush the Interface renderer
	InterfaceDraw();
			
	// Signal end of this pass
	InterfaceEndRender();
	#ifdef BASICENGINE_RENDERER_INTEGRATION
	if ( gbRendererParityMode )
	{
		char capturePath[MAX_PATH];
		const DWORD capturePathLength = GetEnvironmentVariableA("BASICENGINE_RENDERER_GPU_CAPTURE_PATH",
			capturePath, MAX_PATH);
		if ( capturePathLength > 0 && capturePathLength < MAX_PATH && gnRendererParityCaptureDelayFrames > 0 )
		{
			--gnRendererParityCaptureDelayFrames;
		}
		else if ( capturePathLength > 0 && capturePathLength < MAX_PATH )
		{
			LogParityCaptureMessage( "DX9 parity backbuffer readback requested" );
			if ( EngineRendererCaptureDX9BackBuffer(capturePath) )
			{
				LogParityCaptureMessage( "DX9 parity backbuffer readback written" );
				SetEnvironmentVariableA("BASICENGINE_RENDERER_GPU_CAPTURE_PATH", "");
			}
			else
			{
				LogParityCaptureMessage( "DX9 parity backbuffer readback failed" );
				OutputDebugStringA("DX9 parity backbuffer readback failed.\n");
			}
		}
	}
	#endif

	// Present the results to the user
	InterfacePresent();

}


//-------------------------------------------------------------------------
// Function    : MainShutdown
// Description : 
//-------------------------------------------------------------------------
void	MainShutdown( void )
{
	SceneFree();
	
	InterfaceFree();
}



//-------------------------------------------------------------------------
// Function    : WinMain
// Description : The application's entry point
//-------------------------------------------------------------------------
INT WINAPI WinMain( HINSTANCE hInst, HINSTANCE, LPSTR lpCmdLine, INT )
{
//	ghInstance = hInst;
	gbRendererParityMode = lpCmdLine != NULL && strstr( lpCmdLine, "-parity" ) != NULL;
#ifdef BASICENGINE_RENDERER_INTEGRATION
	if ( lpCmdLine != NULL && strstr( lpCmdLine, "-renderer-dx12" ) != NULL )
	{
		gbRendererBackendMode = true;
		geRendererBackendType = RENDERER_BACKEND_DX12;
	}
	else if ( lpCmdLine != NULL && strstr( lpCmdLine, "-renderer-vulkan" ) != NULL )
	{
		gbRendererBackendMode = true;
		geRendererBackendType = RENDERER_BACKEND_VULKAN;
	}
#endif
	if ( gbRendererParityMode )
	{
		const char* pModelPath = strstr( lpCmdLine, "-parity" ) + 7;
		while ( *pModelPath == ' ' || *pModelPath == '\t' ) ++pModelPath;
		if ( *pModelPath == '"' )
		{
			const char* pEnd = strchr( ++pModelPath, '"' );
			if ( pEnd != NULL && pEnd > pModelPath )
			{
				size_t uLength = (size_t)( pEnd - pModelPath );
				if ( uLength < sizeof(gszRendererParityModelPath) )
				{
					memcpy( gszRendererParityModelPath, pModelPath, uLength );
					gszRendererParityModelPath[uLength] = 0;
				}
			}
		}
		else if ( *pModelPath != 0 )
		{
			size_t uLength = strcspn( pModelPath, " \t" );
			if ( uLength < sizeof(gszRendererParityModelPath) )
			{
				memcpy( gszRendererParityModelPath, pModelPath, uLength );
				gszRendererParityModelPath[uLength] = 0;
			}
		}
		const char* pZoomScale = strstr( lpCmdLine, "-parity-zoom" );
		if ( pZoomScale != NULL )
		{
			float fScale = (float)atof( pZoomScale + 12 );
			if ( fScale > 0.01f && fScale < 1000.0f ) gfRendererParityCameraDistanceScale = fScale;
		}
		gbRendererParity3DOnly = strstr( lpCmdLine, "-parity-3d" ) != NULL;
		gbRendererParityInterface = strstr( lpCmdLine, "-parity-ui" ) != NULL;
		gbRendererParityInterfaceOnly = strstr( lpCmdLine, "-parity-ui-only" ) != NULL;
		gbRendererParityShadowReceiver = strstr( lpCmdLine, "-parity-shadow-receiver" ) != NULL;
		const char* pLODLevel = strstr( lpCmdLine, "-parity-lod" );
		if ( pLODLevel != NULL )
		{
			int nLevel = atoi( pLODLevel + 11 );
			if ( nLevel >= 0 && nLevel <= 3 ) gnRendererParityLODLevel = nLevel;
		}
		char capturePath[MAX_PATH];
		const DWORD capturePathLength = GetEnvironmentVariableA("BASICENGINE_RENDERER_GPU_CAPTURE_PATH",
			capturePath, MAX_PATH);
		if ( capturePathLength > 0 && capturePathLength < MAX_PATH ) gnRendererParityCaptureDelayFrames = 1;
	}

	MainInitialise();

	MSG		msg;
	uint32	ulTimer = SysGetTick();
	uint32	ulLastTimer = SysGetTick();
	ZeroMemory( &msg, sizeof(msg) );
		
	// Do the main loop
	while( msg.message != WM_QUIT )
	{
		if ( PeekMessage( &msg, NULL, 0U, 0U, PM_REMOVE ) )
		{
			TranslateMessage( &msg );
			DispatchMessage( &msg );
		}
		else 
		{	
			ulTimer = SysGetTick();

			if ( ulTimer != ulLastTimer )
			{
				MainUpdate( ulTimer - ulLastTimer );
				ulLastTimer = ulTimer;
			}
		}
	}

	MainShutdown();

	return 0;
}


 

