#include "EngineRendererModel.h"

#include <cstring>

static_assert(sizeof(EngineRendererBasicMaterialConstants) == 400, "EngineModelBasic.hlsl constant layout changed");

bool EngineRendererBuildBasicMaterialConstants(ModelMaterialData* pMaterial, const ENGINEMATRIX* pWorld,
	const ENGINEMATRIX* pNormalTransform, const ENGINEMATRIX* pView, const ENGINEMATRIX* pProjection,
	const ENGINEMATRIX* pLightViewProjection,
	const float* pfAmbient, const float* pfLightDirection, const float* pfLightColor, float fAlphaCutoff,
	EngineRendererBasicMaterialConstants* pConstants)
{
	if (pMaterial == NULL || pWorld == NULL || pNormalTransform == NULL || pView == NULL || pProjection == NULL || pLightViewProjection == NULL ||
		pfAmbient == NULL || pfLightDirection == NULL || pfLightColor == NULL || pConstants == NULL) return false;
	std::memset(pConstants, 0, sizeof(*pConstants));
	std::memcpy(pConstants->world, pWorld, sizeof(*pWorld));
	std::memcpy(pConstants->normalTransform, pNormalTransform, sizeof(*pNormalTransform));
	std::memcpy(pConstants->view, pView, sizeof(*pView));
	std::memcpy(pConstants->projection, pProjection, sizeof(*pProjection));
	std::memcpy(pConstants->lightViewProjection, pLightViewProjection, sizeof(*pLightViewProjection));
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

EngineRendererBasicMaterialProvider::EngineRendererBasicMaterialProvider()
	: m_pRenderer(NULL)
	, m_pTextureResolver(NULL)
{
	std::memset(&m_xConstantsBuffer, 0, sizeof(m_xConstantsBuffer));
	std::memset(&m_xWhiteTexture, 0, sizeof(m_xWhiteTexture));
	std::memset(m_axPipelines, 0, sizeof(m_axPipelines));
}

EngineRendererBasicMaterialProvider::~EngineRendererBasicMaterialProvider()
{
	Shutdown();
}

bool EngineRendererBasicMaterialProvider::Initialise(IRendererBackend* pRenderer, const void* pVertexShader,
	uint64_t ullVertexShaderSizeBytes, const void* pShadowVertexShader, uint64_t ullShadowVertexShaderSizeBytes,
	const void* pPixelShader, uint64_t ullPixelShaderSizeBytes,
	EngineRendererTextureResolver* pTextureResolver)
{
	Shutdown();
	if (pRenderer == NULL || pVertexShader == NULL || ullVertexShaderSizeBytes == 0 || pPixelShader == NULL ||
		ullPixelShaderSizeBytes == 0 || pShadowVertexShader == NULL || ullShadowVertexShaderSizeBytes == 0 ||
		pTextureResolver == NULL) return false;
	m_pRenderer = pRenderer;
	m_pTextureResolver = pTextureResolver;
	const unsigned char whitePixel[4] = { 255, 255, 255, 255 };
	RendererTextureCreateInfo textureInfo = {};
	textureInfo.ulWidth = 1;
	textureInfo.ulHeight = 1;
	textureInfo.ullInitialDataSizeBytes = sizeof(whitePixel);
	textureInfo.pInitialData = whitePixel;
	if (!m_pRenderer->CreateTexture(textureInfo, &m_xWhiteTexture))
	{
		Shutdown();
		return false;
	}
	RendererBufferCreateInfo bufferInfo = {};
	bufferInfo.ullSizeBytes = sizeof(EngineRendererBasicMaterialConstants);
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_UNIFORM | RENDERER_BUFFER_USAGE_DYNAMIC;
	if (!m_pRenderer->CreateBuffer(bufferInfo, &m_xConstantsBuffer))
	{
		Shutdown();
		return false;
	}
	RendererVertexAttribute attributes[5] = {};
	EngineRendererMesh::GetVertexAttributes(attributes, 5);
	for (uint32_t blend = 0; blend < 3; ++blend)
	{
		for (uint32_t cull = 0; cull < 2; ++cull)
		{
			RendererGraphicsPipelineCreateInfo pipelineInfo = {};
			pipelineInfo.pVertexShader = pVertexShader;
			pipelineInfo.ullVertexShaderSizeBytes = ullVertexShaderSizeBytes;
			pipelineInfo.pPixelShader = pPixelShader;
			pipelineInfo.ullPixelShaderSizeBytes = ullPixelShaderSizeBytes;
			pipelineInfo.pVertexAttributes = attributes;
			pipelineInfo.ulVertexAttributeCount = 5;
			pipelineInfo.ulVertexStrideBytes = EngineRendererMesh::GetVertexStrideBytes();
			pipelineInfo.eTopology = RENDERER_TOPOLOGY_TRIANGLE_LIST;
			pipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST | (blend == 0 ? RENDERER_DEPTH_WRITE : 0);
			pipelineInfo.eCullMode = cull == 0 ? RENDERER_CULL_BACK : RENDERER_CULL_NONE;
			pipelineInfo.eBlendMode = blend == 0 ? RENDERER_BLEND_OPAQUE :
				(blend == 1 ? RENDERER_BLEND_ALPHA : RENDERER_BLEND_ADDITIVE);
			if (!m_pRenderer->CreateGraphicsPipeline(pipelineInfo, &m_axPipelines[blend * 2 + cull]))
			{
				Shutdown();
				return false;
			}
		}
	}
	for (uint32_t cull = 0; cull < 2; ++cull)
	{
		RendererGraphicsPipelineCreateInfo pipelineInfo = {};
		pipelineInfo.pVertexShader = pShadowVertexShader;
		pipelineInfo.ullVertexShaderSizeBytes = ullShadowVertexShaderSizeBytes;
		pipelineInfo.pVertexAttributes = attributes;
		pipelineInfo.ulVertexAttributeCount = 5;
		pipelineInfo.ulVertexStrideBytes = EngineRendererMesh::GetVertexStrideBytes();
		pipelineInfo.eTopology = RENDERER_TOPOLOGY_TRIANGLE_LIST;
		pipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE;
		pipelineInfo.bDepthOnly = 1;
		pipelineInfo.eCullMode = cull == 0 ? RENDERER_CULL_BACK : RENDERER_CULL_NONE;
		if (!m_pRenderer->CreateGraphicsPipeline(pipelineInfo, &m_axPipelines[6 + cull]))
		{
			Shutdown();
			return false;
		}
	}
	return true;
}

void EngineRendererBasicMaterialProvider::Shutdown()
{
	if (m_pRenderer != NULL)
	{
		for (uint32_t i = 0; i < 8; ++i)
		{
			if (m_axPipelines[i].ulGeneration != 0) m_pRenderer->DestroyGraphicsPipeline(m_axPipelines[i]);
			std::memset(&m_axPipelines[i], 0, sizeof(m_axPipelines[i]));
		}
		if (m_xConstantsBuffer.ulGeneration != 0) m_pRenderer->DestroyBuffer(m_xConstantsBuffer);
		if (m_xWhiteTexture.ulGeneration != 0) m_pRenderer->DestroyTexture(m_xWhiteTexture);
	}
	std::memset(&m_xConstantsBuffer, 0, sizeof(m_xConstantsBuffer));
	std::memset(&m_xWhiteTexture, 0, sizeof(m_xWhiteTexture));
	m_pTextureResolver = NULL;
	m_pRenderer = NULL;
}

bool EngineRendererBasicMaterialProvider::ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
	uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip)
{
	(void)pModelData;
	(void)ulMaterialId;
	if (pPipeline == NULL || pbSkip == NULL || m_pRenderer == NULL) return false;
	*pbSkip = false;
	if (pMaterial == NULL) return false;
	if (bShadowPass)
	{
		if (pMaterial->IsActiveGlass() || pMaterial->GetBlendType() != ModelMaterialData::NONE)
		{
			*pbSkip = true;
			return true;
		}
		const uint32_t cull = pMaterial->IsDoubledSided() ? 1 : 0;
		*pPipeline = m_axPipelines[6 + cull];
		return pPipeline->ulGeneration != 0;
	}
	uint32_t blend = 0;
	switch (pMaterial->GetBlendType())
	{
	case ModelMaterialData::NONE:
		blend = 0;
		break;
	case ModelMaterialData::ALPHABLEND:
	case ModelMaterialData::ALPHABLEND_NOCUTOFF:
		blend = 1;
		break;
	case ModelMaterialData::ADDITIVE_ALPHA:
		blend = 2;
		break;
	default:
		return false;
	}
	const uint32_t cull = pMaterial->IsDoubledSided() ? 1 : 0;
	*pPipeline = m_axPipelines[blend * 2 + cull];
	return pPipeline->ulGeneration != 0;
}

bool EngineRendererBasicMaterialProvider::BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
	ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext)
{
	(void)pModelData;
	(void)ulMaterialId;
	if (pRenderer == NULL || pRenderer != m_pRenderer || pMaterial == NULL || pDrawContext == NULL ||
		m_pTextureResolver == NULL || m_xConstantsBuffer.ulGeneration == 0) return false;
	const EngineRendererBasicMaterialDrawContext* pContext =
		static_cast<const EngineRendererBasicMaterialDrawContext*>(pDrawContext);
	EngineRendererBasicMaterialConstants constants = {};
	if (!EngineRendererBuildBasicMaterialConstants(pMaterial, pContext->pWorld, pContext->pNormalTransform,
		pContext->pView, pContext->pProjection, pContext->pLightViewProjection, pContext->pfAmbient, pContext->pfLightDirection,
		pContext->pfLightColor, pContext->fAlphaCutoff, &constants)) return false;
	if (!m_pRenderer->UpdateBuffer(m_xConstantsBuffer, 0, &constants, sizeof(constants)) ||
		!m_pRenderer->SetUniformBuffer(m_xConstantsBuffer)) return false;
	if (pContext->bShadowPass) return true;
	RendererTextureHandle texture = m_xWhiteTexture;
	const TEXTURE_HANDLE engineTexture = pMaterial->GetTexture(DIFFUSEMAP);
	if (engineTexture != NOTFOUND && !m_pTextureResolver->ResolveTexture(engineTexture, &texture)) return false;
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
		if (!m_pRenderer->SetTexture(texture, slot, RENDERER_TEXTURE_FILTER_LINEAR, RENDERER_TEXTURE_ADDRESS_WRAP)) return false;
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
