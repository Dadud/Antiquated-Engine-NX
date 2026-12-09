#ifndef ENGINE_RENDERER_MODEL_H
#define ENGINE_RENDERER_MODEL_H

#include "EngineRendererMesh.h"
#include <Rendering.h>
#include "../ModelMaterialData.h"

class EngineRendererMaterialProvider
{
public:
	virtual ~EngineRendererMaterialProvider() {}
	virtual bool ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip) = 0;
	virtual bool BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
		ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext) = 0;
};

// Opt-in static/keyframe mesh submission. The provider owns shader, texture, blend, and uniform mapping.
class EngineRendererModel
{
public:
	EngineRendererModel();
	~EngineRendererModel();

	bool Initialise(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData);
	void Shutdown();
	bool Draw(MODEL_RENDER_DATA* pModelData, EngineRendererMaterialProvider* pMaterialProvider,
		void* pDrawContext, bool bShadowPass, bool bRefreshVertices);

private:
	IRendererBackend* m_pRenderer;
	EngineMesh* m_pSourceMesh;
	EngineRendererMesh m_xMesh;
};

#endif // ENGINE_RENDERER_MODEL_H
