

#include <StandardDef.h>		// This specifies a minimal set of 'standard' defines like BOOL
#include <Engine.h>				// The 3d graphics engine
#include <Rendering.h>

#include "../../Pub/LibCode/Engine/ModelRendering.h"
#include "../../Pub/LibCode/Engine/ModelMaterialData.h"

#include "Model.h"
#include "Scene.h"

static bool mbParitySkeletonAnimationSelected = false;
static bool mbParityWheelPoseSelected = false;


Model::Model()
{
	m_ModelHandle = NOTFOUND;
}


Model::~Model()
{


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
	ModelMaterialData*	pMaterial = maxModelRenderData[m_ModelHandle].pMaterialData;
		// Keep the one-material ATM sample on the material Apply path so DX9 binds its diffuse texture.
		for ( ; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
		{
			pMaterial->SetActiveMaterialProperties( true );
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

	ModelRender( m_ModelHandle, &xPos, &xRot, 0 );
	if ( bFixedSkeletonParityPose ) ModelSkeletonSetAnimationTime( m_ModelHandle, 0.5f );

}
