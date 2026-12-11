
#include <StdWinInclude.h>
#include <StandardDef.h>		// This specifies a minimal set of 'standard' defines like BOOL
#include <Engine.h>				// The 3d graphics engine
#include <Rendering.h>

#include "../../Pub/LibCode/Engine/ModelRendering.h"
#include "../../Pub/LibCode/Engine/ModelMaterialData.h"

#include "Model.h"
#include "Scene.h"

#include <vector>
#include <math.h>

static bool mbParitySkeletonAnimationSelected = false;
static bool mbParityWheelPoseSelected = false;

bool Model::SetFixedKeyframeParityPose( int nModelHandle )
{
	if ( nModelHandle < 0 || nModelHandle >= MAX_MODELS_LOADED || ModelHasSkeleton( nModelHandle ) ||
		!ModelIsAnimated( nModelHandle ) || !ModelAnimationIsPresent( nModelHandle, ANIM_RUN ) ) return( false );
	ModelSetAnimationImmediate( nModelHandle, ANIM_RUN, 1, NULL, 0 );
	MODEL_RENDER_DATA* pModelData = &maxModelRenderData[nModelHandle];
	const uint32 ulLastFrame = pModelData->xAnimationState.uwAnimLastFrame;
	if ( ulLastFrame >= static_cast<uint32>( pModelData->xStats.nNumVertKeyframes ) ||
		pModelData->xAnimationState.uwAnimNextFrame >= static_cast<uint32>( pModelData->xStats.nNumVertKeyframes )) return( false );
	uint32 ulFrameDuration = pModelData->axKeyframeData[ulLastFrame].uwKeyframeTime;
	if ( ulFrameDuration == 0 ) ulFrameDuration = 100;
	pModelData->xAnimationState.ulLastFrameTick = mulLastRenderingTick;
	pModelData->xAnimationState.ulNextFrameTick = mulLastRenderingTick + ulFrameDuration;
	uint32 ulElapsedMilliseconds = 0;
	char elapsedMilliseconds[16] = {};
	const DWORD elapsedLength = GetEnvironmentVariableA( "BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY_MS",
		elapsedMilliseconds, sizeof(elapsedMilliseconds) );
	if ( elapsedLength > 0 && elapsedLength < sizeof(elapsedMilliseconds) )
	{
		char* end = NULL;
		const unsigned long parsed = strtoul( elapsedMilliseconds, &end, 10 );
		if ( end == elapsedMilliseconds || *end != 0 || parsed > 60000 ) return( false );
		ulElapsedMilliseconds = static_cast<uint32>( parsed );
	}
	if ( ulElapsedMilliseconds == 0 ) ulElapsedMilliseconds = ulFrameDuration / 2;
	std::vector<VECT> originalPositions( static_cast<size_t>( pModelData->xStats.nNumVertices ) );
	if ( originalPositions.empty() || ModelGetVertexPositions( nModelHandle, originalPositions.data(),
		static_cast<int>( originalPositions.size() ) ) != static_cast<int>( originalPositions.size() )) return( false );
	ModelRenderKeyframeAnimationGenerateBaseMesh( pModelData, mulLastRenderingTick + ulElapsedMilliseconds );
	ModelAnimationPause( nModelHandle, TRUE );
	std::vector<VECT> fixedPositions( originalPositions.size() );
	if ( ModelGetVertexPositions( nModelHandle, fixedPositions.data(), static_cast<int>( fixedPositions.size() )) !=
		static_cast<int>( fixedPositions.size() )) return( false );
	bool poseChanged = false;
	for ( size_t i = 0; i < fixedPositions.size(); ++i )
	{
		if ( fabsf( fixedPositions[i].x - originalPositions[i].x ) > 0.0001f ||
			fabsf( fixedPositions[i].y - originalPositions[i].y ) > 0.0001f ||
			fabsf( fixedPositions[i].z - originalPositions[i].z ) > 0.0001f )
		{
			poseChanged = true;
			break;
		}
	}
	if ( !poseChanged ) return( false );
	char logPath[MAX_PATH];
	const DWORD logPathLength = GetEnvironmentVariableA( "BASICENGINE_RENDERER_LOG", logPath, MAX_PATH );
	if ( logPathLength > 0 && logPathLength < MAX_PATH )
	{
		FILE* pLog = NULL;
		if ( fopen_s( &pLog, logPath, "a" ) == 0 && pLog != NULL )
		{
			fprintf( pLog, "Keyframe parity pose fixed at elapsed %u ms of ANIM_RUN\n", ulElapsedMilliseconds );
			fclose( pLog );
		}
	}
	return( true );
}


Model::Model()
{
	m_ModelHandle = NOTFOUND;
}


Model::~Model()
{


}

bool Model::SetLightingFixtureNormalMap( int nModelHandle )
{
	char fixture[2];
	if ( nModelHandle < 0 || nModelHandle >= MAX_MODELS_LOADED ||
		GetEnvironmentVariableA( "BASICENGINE_RENDERER_TEST_LIGHTING", fixture, sizeof(fixture) ) == 0 ) return( false );
	char normalMapPath[MAX_PATH];
	const DWORD pathLength = GetEnvironmentVariableA( "BASICENGINE_RENDERER_TEST_FLAT_NORMAL", normalMapPath,
		sizeof(normalMapPath) );
	if ( pathLength == 0 || pathLength >= sizeof(normalMapPath) ) return( false );
	for ( ModelMaterialData* material = maxModelRenderData[nModelHandle].pMaterialData;
		material != NULL; material = material->GetNext() )
	{
		if ( material->GetTexture(NORMALMAP) == NOTFOUND &&
			(material->GetFilename(NORMALMAP) == NULL || material->GetFilename(NORMALMAP)[0] == 0) )
		{
			material->LoadTextureFilename( NORMALMAP, normalMapPath );
		}
	}
	return( true );
}

//-------------------------------------------------------------------------
// Function    : Model::Load
// Description : 
//-------------------------------------------------------------------------
int		Model::Load( const char* szFilename )
{
	m_ModelHandle = ModelLoad( szFilename, 0, 1.0f );
	mbParitySkeletonAnimationSelected = false;
	mbParityWheelPoseSelected = false;
	if ( m_ModelHandle != NOTFOUND )
	{
		SetLightingFixtureNormalMap( m_ModelHandle );
	ModelMaterialData*	pMaterial = maxModelRenderData[m_ModelHandle].pMaterialData;
		// Keep the one-material ATM sample on the material Apply path so DX9 binds its diffuse texture.
		for ( ; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
		{
			pMaterial->SetActiveMaterialProperties( true );
		}
		char keyframeParity[2];
		if ( GetEnvironmentVariableA( "BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY", keyframeParity,
			sizeof(keyframeParity) ) > 0 && keyframeParity[0] == '1' &&
			!SetFixedKeyframeParityPose( m_ModelHandle ))
		{
			OutputDebugStringA( "Keyframe parity pose setup failed.\n" );
		}
	}

	return( m_ModelHandle );
}


//-------------------------------------------------------------------------
// Function    : Model::Render
// Description : 
//-------------------------------------------------------------------------
void	Model::Render( void )
{
VECT	xPos = { 0.0f, 0.0f, 0.0f };
VECT	xRot = { 0.0f, 0.0f, 0.0f };
	const bool bFixedSkeletonParityPose = gbRendererParityMode && ModelHasSkeleton( m_ModelHandle );
	if ( gbRendererParityMode && !mbParityWheelPoseSelected && ModelGetWheelDisplayMode( m_ModelHandle ) == 6 )
	{
		ModelSetFrontWheelTurnRotation( m_ModelHandle, 0.35f );
		ModelSetWheelSpinRotation( m_ModelHandle, 1.1f );
		mbParityWheelPoseSelected = true;
	}
	if ( gbRendererParityMode && gnRendererParityLODLevel > 0 ) ModelRenderLODOverride( m_ModelHandle, gnRendererParityLODLevel );

	if ( bFixedSkeletonParityPose )
	{
		if ( !mbParitySkeletonAnimationSelected )
		{
			ModelSetAnimationImmediate( m_ModelHandle, ANIM_RUN, 1, NULL, 0 );
			ModelAnimationPause( m_ModelHandle, TRUE );
			mbParitySkeletonAnimationSelected = true;
		}
	}
	else if ( !gbRendererParityMode ) ModelSetAnimationNext( m_ModelHandle, ANIM_WALK, 0, NULL, 0 );

	char lightingFixture[2];
	const bool lightingFixtureActive = GetEnvironmentVariableA( "BASICENGINE_RENDERER_TEST_LIGHTING",
		lightingFixture, sizeof(lightingFixture) ) > 0;
	if ( lightingFixtureActive ) EngineEnableLighting( TRUE );
	ModelRender( m_ModelHandle, &xPos, &xRot,
		lightingFixtureActive ? RENDER_FLAGS_LIGHTING_OVERRIDE : 0 );
	if ( bFixedSkeletonParityPose ) ModelSkeletonSetAnimationTime( m_ModelHandle, 0.5f );

}
