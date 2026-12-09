#ifndef ENGINE_RENDERER_MODEL_H
#define ENGINE_RENDERER_MODEL_H

#include "EngineRendererMesh.h"
#include <Rendering.h>
#include "../ModelMaterialData.h"

struct EngineRendererBasicMaterialConstants
{
	float world[16];
	float normalTransform[16];
	float view[16];
	float projection[16];
	float lightViewProjection[16];
	float diffuse[4];
	float ambient[4];
	float lightDirection[4];
	float lightColor[4];
	float alphaCutoff;
	float padding[3];
};

// Packs caller-owned transforms/lighting and material data into the EngineModelBasic.hlsl uniform block.
bool EngineRendererBuildBasicMaterialConstants(ModelMaterialData* pMaterial, const ENGINEMATRIX* pWorld,
	const ENGINEMATRIX* pNormalTransform, const ENGINEMATRIX* pView, const ENGINEMATRIX* pProjection,
	const ENGINEMATRIX* pLightViewProjection,
	const float* pfAmbient, const float* pfLightDirection, const float* pfLightColor, float fAlphaCutoff,
	EngineRendererBasicMaterialConstants* pConstants);

class EngineRendererTextureResolver
{
public:
	virtual ~EngineRendererTextureResolver() {}
	virtual bool ResolveTexture(TEXTURE_HANDLE hEngineTexture, RendererTextureHandle* pRendererTexture) = 0;
};

struct EngineRendererBasicMaterialDrawContext
{
	const ENGINEMATRIX* pWorld;
	const ENGINEMATRIX* pNormalTransform;
	const ENGINEMATRIX* pView;
	const ENGINEMATRIX* pProjection;
	const ENGINEMATRIX* pLightViewProjection;
	const float* pfAmbient;
	const float* pfLightDirection;
	const float* pfLightColor;
	float fAlphaCutoff;
	bool bShadowPass;
};

class EngineRendererMaterialProvider
{
public:
	virtual ~EngineRendererMaterialProvider() {}
	virtual bool ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip) = 0;
	virtual bool BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
		ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext) = 0;
};

// Basic provider. It supports diffuse texture/color, ambient+directional lighting, alpha/additive blending,
// double-sided materials, and opaque shadow casters. Legacy blend/effect modes outside that set are skipped/rejected.
class EngineRendererBasicMaterialProvider : public EngineRendererMaterialProvider
{
public:
	EngineRendererBasicMaterialProvider();
	~EngineRendererBasicMaterialProvider();
	bool Initialise(IRendererBackend* pRenderer, const void* pVertexShader, uint64_t ullVertexShaderSizeBytes,
		const void* pShadowVertexShader, uint64_t ullShadowVertexShaderSizeBytes,
		const void* pPixelShader, uint64_t ullPixelShaderSizeBytes, EngineRendererTextureResolver* pTextureResolver);
	void Shutdown();
	bool ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip);
	bool BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
		ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext);

private:
	IRendererBackend* m_pRenderer;
	EngineRendererTextureResolver* m_pTextureResolver;
	RendererBufferHandle m_xConstantsBuffer;
	RendererTextureHandle m_xWhiteTexture;
	RendererPipelineHandle m_axPipelines[8];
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
