#ifndef RENDERER_SAMPLE_ATM_MODEL_H
#define RENDERER_SAMPLE_ATM_MODEL_H

#include <cstddef>
#include <cstdint>
#include <StandardDef.h>
#include <Rendering.h>

#include "../Pub/LibCode/Engine/EngineMesh.h"
#include "../Pub/LibCode/Engine/ModelMaterialData.h"

// Sample-only loader for a static ATM submodel with up to the caller's material capacity.
// Supports repository v1 ball1/caveman layouts (first keyframe only) and limited v2 TreeModel1/atTractor layouts.
bool RendererSampleLoadStaticATMModel(const unsigned char* pbFileData, size_t fileSize,
	EngineMesh* pMesh, MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterials, uint32_t ulMaterialCapacity);

// Copies the first embedded diffuse image from a legacy ATM material into the sample material.
bool RendererSampleLoadEmbeddedATMTexture(const unsigned char* pbFileData, size_t fileSize,
	ModelMaterialData* pMaterial);

#endif // RENDERER_SAMPLE_ATM_MODEL_H
