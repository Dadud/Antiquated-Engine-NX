#include "EngineRendererModel.h"

#include <cstring>

static_assert(sizeof(EngineRendererBasicMaterialConstants) == 336, "EngineModelBasic.hlsl constant layout changed");

bool EngineRendererBuildBasicMaterialConstants(ModelMaterialData* pMaterial, const ENGINEMATRIX* pNormalTransform,
	const float* pfAmbient, const float* pfLightDirection, const float* pfLightColor, float fAlphaCutoff,
	EngineRendererBasicMaterialConstants* pConstants)
{
	if (pMaterial == NULL || pNormalTransform == NULL || pfAmbient == NULL || pfLightDirection == NULL ||
		pfLightColor == NULL || pConstants == NULL) return false;
	ENGINEMATRIX world;
	ENGINEMATRIX view;
	ENGINEMATRIX projection;
	EngineGetWorldMatrix(&world);
	EngineGetViewMatrix(&view);
	EngineGetProjectionMatrix(&projection);
	std::memset(pConstants, 0, sizeof(*pConstants));
	std::memcpy(pConstants->world, &world, sizeof(world));
	std::memcpy(pConstants->normalTransform, pNormalTransform, sizeof(*pNormalTransform));
	std::memcpy(pConstants->view, &view, sizeof(view));
	std::memcpy(pConstants->projection, &projection, sizeof(projection));
	const MATERIAL_COLOUR diffuse = pMaterial->GetColour(ModelMaterialData::DIFFUSE);
	pConstants->diffuse[0] = diffuse.fRed;
	pConstants->diffuse[1] = diffuse.fGreen;
	pConstants->diffuse[2] = diffuse.fBlue;
	pConstants->diffuse[3] = diffuse.fAlpha;
	std::memcpy(pConstants->ambient, pfAmbient, sizeof(pConstants->ambient));
	std::memcpy(pConstants->lightDirection, pfLightDirection, sizeof(pConstants->lightDirection));
	std::memcpy(pConstants->lightColor, pfLightColor, sizeof(pConstants->lightColor));
	pConstants->alphaCutoff = fAlphaCutoff;
	return true;
}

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
