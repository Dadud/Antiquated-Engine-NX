#include "EngineRendererModel.h"

EngineRendererModel::EngineRendererModel()
	: m_pRenderer(NULL)
	, m_pSourceMesh(NULL)
{
}

EngineRendererModel::~EngineRendererModel()
{
	Shutdown();
}

bool EngineRendererModel::Initialise(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData)
{
	Shutdown();
	if (pRenderer == NULL || pModelData == NULL || pModelData->pxBaseMesh == NULL ||
		pModelData->pSkinnedModel != NULL ||
		(pModelData->bModelType != ASSETTYPE_STATIC_MESH && pModelData->bModelType != ASSETTYPE_KEYFRAME_ANIMATION)) return false;
	if (!m_xMesh.Initialise(pRenderer, pModelData->pxBaseMesh)) return false;
	m_pRenderer = pRenderer;
	m_pSourceMesh = pModelData->pxBaseMesh;
	return true;
}

void EngineRendererModel::Shutdown()
{
	m_xMesh.Shutdown();
	m_pRenderer = NULL;
	m_pSourceMesh = NULL;
}

bool EngineRendererModel::Draw(MODEL_RENDER_DATA* pModelData,
	EngineRendererMaterialProvider* pMaterialProvider, void* pDrawContext, bool bShadowPass, bool bRefreshVertices)
{
	if (m_pRenderer == NULL || pModelData == NULL || pMaterialProvider == NULL ||
		pModelData->pxBaseMesh != m_pSourceMesh || pModelData->pSkinnedModel != NULL ||
		(bRefreshVertices && !m_xMesh.UpdateVertices(pModelData->pxBaseMesh))) return false;
	for (uint32_t subset = 0; subset < m_xMesh.GetSubsetCount(); ++subset)
	{
		const uint32_t materialId = m_xMesh.GetSubsetMaterialId(subset);
		ModelMaterialData* pMaterial = FindMaterial(pModelData, static_cast<int>(materialId));
		RendererPipelineHandle pipeline = {};
		bool skip = false;
		if (!pMaterialProvider->ResolvePipeline(pModelData, pMaterial, materialId, bShadowPass, &pipeline, &skip))
			return false;
		if (skip) continue;
		if (!m_xMesh.BindSubset(pipeline, subset) ||
			!pMaterialProvider->BindMaterial(m_pRenderer, pModelData, pMaterial, materialId, pDrawContext) ||
			!m_xMesh.DrawSubset(subset)) return false;
	}
	return true;
}
