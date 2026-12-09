#ifndef RENDERER_SAMPLE_ATM_MODEL_H
#define RENDERER_SAMPLE_ATM_MODEL_H

#include <cstddef>
#include <StandardDef.h>
#include <Rendering.h>

#include "../Pub/LibCode/Engine/EngineMesh.h"
#include "../Pub/LibCode/Engine/ModelMaterialData.h"

// Sample-only loader for one static ATM model with a single material.
// Supports the repository v1 ball1/caveman layouts (first keyframe only) and limited v2 TreeModel1 layout.
bool RendererSampleLoadStaticATMModel(const unsigned char* pbFileData, size_t fileSize,
	EngineMesh* pMesh, MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial);

// Copies the first embedded diffuse image from a legacy ATM material into the sample material.
bool RendererSampleLoadEmbeddedATMTexture(const unsigned char* pbFileData, size_t fileSize,
	ModelMaterialData* pMaterial);

#endif // RENDERER_SAMPLE_ATM_MODEL_H
