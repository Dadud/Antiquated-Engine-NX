#ifndef RENDERER_SAMPLE_ATM_MODEL_H
#define RENDERER_SAMPLE_ATM_MODEL_H

#include <cstddef>
#include <StandardDef.h>
#include <Rendering.h>

#include "../Pub/LibCode/Engine/EngineMesh.h"
#include "../Pub/LibCode/Engine/ModelMaterialData.h"

// Sample-only loader for one static ATM model with one untextured material.
bool RendererSampleLoadStaticATMModel(const unsigned char* pbFileData, size_t fileSize,
	EngineMesh* pMesh, MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial);

#endif // RENDERER_SAMPLE_ATM_MODEL_H
