#ifndef ENGINE_RENDERER_MODEL_H
#define ENGINE_RENDERER_MODEL_H

#include "EngineRendererMesh.h"
#include <Rendering.h>
#include "../ModelMaterialData.h"

#include <map>
#include <vector>

enum
{
	ENGINE_RENDERER_MAX_POINT_LIGHTS = 16,
	ENGINE_RENDERER_MAX_SPOT_LIGHTS = 8,
};

struct EngineRendererPointLight
{
	float position[3];
	float color[3];
	float rangeSquared;
};

struct EngineRendererSpotLight
{
	float position[3];
	float direction[3];
	float color[3];
	float range;
};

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
	float specular[4];
	float emissive[4];
	float alphaCutoff;
	float specularPower;
	float reliefDepth;
	float reliefEnabled;
	float shadowAtlas[4];
	float shadowParams[4];
	float lightingEnabled;
	float pointLightCount;
	float spotLightCount;
	float padding[1];
	float pointLightPositions[ENGINE_RENDERER_MAX_POINT_LIGHTS][4];
	float pointLightColors[ENGINE_RENDERER_MAX_POINT_LIGHTS][4];
	float pointLightRanges[ENGINE_RENDERER_MAX_POINT_LIGHTS / 4][4];
	float spotLightPositions[ENGINE_RENDERER_MAX_SPOT_LIGHTS][4];
	float spotLightDirections[ENGINE_RENDERER_MAX_SPOT_LIGHTS][4];
	float spotLightColors[ENGINE_RENDERER_MAX_SPOT_LIGHTS][4];
	float spotLightRanges[ENGINE_RENDERER_MAX_SPOT_LIGHTS / 4][4];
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
	virtual bool ResolveMaterialTexture(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief,
		RendererTextureHandle* pRendererTexture);
};

class EngineRendererTextureSource
{
public:
	virtual ~EngineRendererTextureSource() {}
	virtual bool ReadRGBA8(TEXTURE_HANDLE hEngineTexture, uint32_t* pulWidth, uint32_t* pulHeight,
		std::vector<unsigned char>* pPixels) = 0;
	virtual bool ReadMaterialRGBA8(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief,
		uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels);
};

// Implemented by the application asset layer. When pEncodedData is NULL, resolve szFilename through the
// application's normal filesystem/archive rules. Successful output is tightly packed RGBA8.
class EngineRendererImageDecoder
{
public:
	virtual ~EngineRendererImageDecoder() {}
	virtual bool DecodeRGBA8(const byte* pbEncodedData, uint32_t ulEncodedSize, const char* szFilename,
		uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels) = 0;
};

// Reads material images from registered loaded models. Unregister a model before releasing its render data.
// Embedded ATM bytes require ENGINE_RENDERER_RETAIN_CPU_ASSETS when ModelFiles.cpp is compiled.
class EngineRendererATMTextureSource : public EngineRendererTextureSource
{
public:
	EngineRendererATMTextureSource();
	void Initialise(EngineRendererImageDecoder* pDecoder);
	bool RegisterModel(MODEL_RENDER_DATA* pModelData);
	void UnregisterModel(MODEL_RENDER_DATA* pModelData);
	void Shutdown();
	bool ReadRGBA8(TEXTURE_HANDLE hEngineTexture, uint32_t* pulWidth, uint32_t* pulHeight,
		std::vector<unsigned char>* pPixels);
	bool ReadMaterialRGBA8(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief,
		uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels);

private:
	EngineRendererImageDecoder* m_pDecoder;
	std::vector<MODEL_RENDER_DATA*> m_xModels;
};

// Transitional Windows source that converts an already-loaded Engine D3D9 texture into tightly packed RGBA8.
class EngineRendererDX9TextureSource : public EngineRendererTextureSource
{
public:
	bool ReadRGBA8(TEXTURE_HANDLE hEngineTexture, uint32_t* pulWidth, uint32_t* pulHeight,
		std::vector<unsigned char>* pPixels);
};

// Caches renderer-owned RGBA8 copies. Resolve new handles before BeginRenderFrame because backends may forbid resource creation mid-frame.
// Call Shutdown and all Invalidate methods only while the backend frame is closed; both backends ignore DestroyTexture during an open frame.
// Invalidate before an Engine handle is released/reused, or before a registered material/model is released or changes pixels.
class EngineRendererTextureCache : public EngineRendererTextureResolver
{
public:
	EngineRendererTextureCache();
	~EngineRendererTextureCache();
	bool Initialise(IRendererBackend* pRenderer, EngineRendererTextureSource* pSource);
	void Shutdown();
	bool ResolveTexture(TEXTURE_HANDLE hEngineTexture, RendererTextureHandle* pRendererTexture);
	bool ResolveMaterialTexture(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief,
		RendererTextureHandle* pRendererTexture);
	// Resolve every material map on a loaded model before BeginRenderFrame so the first draw cannot upload late.
	bool PrewarmModel(MODEL_RENDER_DATA* pModelData);
	void InvalidateTexture(TEXTURE_HANDLE hEngineTexture);
	void InvalidateMaterialTexture(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief);
	void InvalidateModel(MODEL_RENDER_DATA* pModelData);

private:
	IRendererBackend* m_pRenderer;
	EngineRendererTextureSource* m_pSource;
	std::map<TEXTURE_HANDLE, RendererTextureHandle> m_xTextures;
	std::map<std::pair<ModelMaterialData*, int>, RendererTextureHandle> m_xMaterialTextures;
};

// Coordinates production ATM asset lookup for opt-in renderers. Register/Unregister/Shutdown must run
// while the backend frame is closed. Unregister before releasing the Engine model or its materials.
class EngineRendererATMAssetBridge
{
public:
	EngineRendererATMAssetBridge();
	~EngineRendererATMAssetBridge();
	bool Initialise(IRendererBackend* pRenderer, EngineRendererImageDecoder* pDecoder);
	void Shutdown();
	// Registers the loaded model and prewarms every available material map before the next render frame.
	bool RegisterModel(MODEL_RENDER_DATA* pModelData);
	// Handle overloads let application code pass the value returned by ModelLoad without indexing Engine internals.
	bool RegisterModel(int nModelHandle);
	void UnregisterModel(MODEL_RENDER_DATA* pModelData);
	void UnregisterModel(int nModelHandle);
	void InvalidateModel(MODEL_RENDER_DATA* pModelData);
	void InvalidateModel(int nModelHandle);
	EngineRendererTextureResolver* GetTextureResolver();

private:
	EngineRendererATMAssetBridge(const EngineRendererATMAssetBridge&);
	EngineRendererATMAssetBridge& operator=(const EngineRendererATMAssetBridge&);
	EngineRendererATMTextureSource m_xTextureSource;
	EngineRendererTextureCache m_xTextureCache;
	bool m_bInitialized;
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
	float afEmissiveBoost[3]; // Per-draw RGB boost, matching EngineSetModelEmissiveBoost.
	float fAlphaCutoff;
	bool bShadowPass;
	// Relief mapping is opt-in so the caller can preserve the Engine's global relief toggle.
	bool bEnableRelief;
	// Multiplies ModelMaterialData::GetReliefDepth(); use 1.0 for the stored depth.
	float fReliefDepthScale;
	// Optional depth-only target rendered by the caller before the receiver pass.
	RendererTextureHandle hShadowMapTarget;
	float afShadowAtlas[4]; // Normalized offset X/Y and scale X/Y within the depth texture.
	float fShadowDepthBias; // Light clip depth units.
	float fShadowStrength; // 0 = unshadowed, 1 = full shadow comparison.
	float fShadowFloor; // Minimum visibility for a fully occluded tap.
	bool bEnableShadows;
	bool bEnableLighting; // False matches the Engine's default unlit ModelRender path.
	const EngineRendererPointLight* pPointLights;
	uint32_t ulPointLightCount;
	const EngineRendererSpotLight* pSpotLights;
	uint32_t ulSpotLightCount;
};

// Captures the active Engine camera and primary directional light for renderer-owned scene passes.
// The application still supplies world/normal and light-view-projection matrices, since the Engine
// does not expose an API-neutral shadow-camera contract.
class EngineRendererEngineSceneState
{
public:
	EngineRendererEngineSceneState();
	bool Capture();
	bool Apply(EngineRendererBasicMaterialDrawContext* pDrawContext, const ENGINEMATRIX* pWorld,
		const ENGINEMATRIX* pNormalTransform, const ENGINEMATRIX* pLightViewProjection) const;
	const VECT* GetCameraPosition() const;
	const float* GetLightDirection() const;

private:
	ENGINEMATRIX m_xView;
	ENGINEMATRIX m_xProjection;
	VECT m_xCameraPosition;
	float m_afAmbient[4];
	float m_afLightDirection[4];
	float m_afLightColor[4];
	EngineRendererPointLight m_axPointLights[ENGINE_RENDERER_MAX_POINT_LIGHTS];
	EngineRendererSpotLight m_axSpotLights[ENGINE_RENDERER_MAX_SPOT_LIGHTS];
	uint32_t m_ulPointLightCount;
	uint32_t m_ulSpotLightCount;
	bool m_bCaptured;
};

class EngineRendererMaterialProvider
{
public:
	virtual ~EngineRendererMaterialProvider() {}
	// Return false to preserve the mesh's source subset order. When supported, blended subsets are drawn after opaque ones.
	virtual bool GetMaterialSortInfo(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		const float afLocalCenter[3], void* pDrawContext, bool bShadowPass,
		bool* pbTransparent, float* pfViewDepth)
	{
		(void)pModelData; (void)pMaterial; (void)afLocalCenter; (void)pDrawContext; (void)bShadowPass;
		(void)pbTransparent; (void)pfViewDepth; return false;
	}
	virtual bool ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip) = 0;
	virtual bool BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
		ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext) = 0;
};

// Basic provider. It supports diffuse/normal/specular/relief textures and color, ambient+directional lighting, every legacy non-glass blend mode,
// double-sided materials, opaque or alpha-tested shadow casters, and optional depth-map receiver shading. Legacy effect modes outside that set are skipped/rejected.
class EngineRendererBasicMaterialProvider : public EngineRendererMaterialProvider
{
public:
	EngineRendererBasicMaterialProvider();
	~EngineRendererBasicMaterialProvider();
	bool Initialise(IRendererBackend* pRenderer, const void* pVertexShader, uint64_t ullVertexShaderSizeBytes,
		const void* pShadowVertexShader, uint64_t ullShadowVertexShaderSizeBytes,
		const void* pShadowPixelShader, uint64_t ullShadowPixelShaderSizeBytes,
		const void* pPixelShader, uint64_t ullPixelShaderSizeBytes, EngineRendererTextureResolver* pTextureResolver);
	// Call once after the backend begins each render frame; material constants are allocated from a per-frame ring.
	bool BeginRenderFrame();
	void Shutdown();
	bool GetMaterialSortInfo(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		const float afLocalCenter[3], void* pDrawContext, bool bShadowPass,
		bool* pbTransparent, float* pfViewDepth);
	bool ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip);
	bool BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
		ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext);

private:
	IRendererBackend* m_pRenderer;
	EngineRendererTextureResolver* m_pTextureResolver;
	RendererBufferHandle m_xConstantsBuffer;
	uint64_t m_ullConstantsCapacity;
	uint64_t m_ullConstantsOffset;
	uint64_t m_ullUniformAlignment;
	RendererTextureHandle m_xWhiteTexture;
	RendererTextureHandle m_xFlatNormalTexture;
	RendererPipelineHandle m_axPipelines[16];
};

// Opt-in static/keyframe mesh submission. Keyframe poses are generated from the Engine render clock and refreshed each draw pass. The provider owns shader, texture, blend, and uniform mapping; providers that supply sort info draw blended material subsets back-to-front.
class EngineRendererModel
{
public:
	EngineRendererModel();
	~EngineRendererModel();

	bool Initialise(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData);
	void Shutdown();
	bool Draw(MODEL_RENDER_DATA* pModelData, EngineRendererMaterialProvider* pMaterialProvider,
		void* pDrawContext, bool bShadowPass, bool bRefreshVertices);
	bool Prepare(MODEL_RENDER_DATA* pModelData, bool bRefreshVertices);
	uint32_t GetSubsetCount() const;
	uint32_t GetSubsetMaterialId(uint32_t ulSubset) const;
	bool GetSubsetSortInfo(MODEL_RENDER_DATA* pModelData, EngineRendererMaterialProvider* pMaterialProvider,
		uint32_t ulSubset, void* pDrawContext, bool bShadowPass, bool* pbTransparent, float* pfViewDepth) const;
	bool DrawSubset(MODEL_RENDER_DATA* pModelData, EngineRendererMaterialProvider* pMaterialProvider,
		uint32_t ulSubset, void* pDrawContext, bool bShadowPass);

private:
	IRendererBackend* m_pRenderer;
	EngineMesh* m_pSourceMesh;
	EngineRendererMesh m_xMesh;
};

enum EngineRendererLegacyModelSubmitResult
{
	ENGINE_RENDERER_LEGACY_MODEL_NOT_HANDLED = 0,
	ENGINE_RENDERER_LEGACY_MODEL_SUBMITTED = 1,
	ENGINE_RENDERER_LEGACY_MODEL_FAILED = 2,
};

typedef EngineRendererLegacyModelSubmitResult (*fnEngineRendererLegacyModelSubmit)(
	void* pContext, MODEL_RENDER_DATA* pModelData, const ENGINEMATRIX* pWorldMatrix,
	uint32_t ulRenderFlags, bool bShadowPass, int* pnPolyCount);

static const uint32_t ENGINE_RENDERER_LEGACY_MODEL_DRAW_COUNT_ANY = 0xFFFFFFFFu;

// Internal DX9 ModelRender bridge. A null callback preserves the original D3D9 draw path.
void EngineRendererSetLegacyModelSubmitCallback(fnEngineRendererLegacyModelSubmit pCallback, void* pContext);
EngineRendererLegacyModelSubmitResult EngineRendererSubmitLegacyModelDraw(MODEL_RENDER_DATA* pModelData,
	const ENGINEMATRIX* pWorldMatrix, uint32_t ulRenderFlags, bool bShadowPass, int* pnPolyCount);
bool EngineRendererCaptureDX9BackBuffer(const char* szPath);

struct EngineRendererSceneModelDraw
{
	int nModelHandle;
	void* pDrawContext;
	bool bRefreshVertices;
	const VECT* pWorldPosition; // Model origin; NULL keeps the high-detail mesh.
	const VECT* pCameraPosition; // World-space camera position used with the Engine LOD thresholds.
	uint32_t ulRenderFlags; // Supported ModelRender selection flags, including MATERIAL1_ONLY through MATERIAL4_ONLY.
};

struct EngineRendererSceneDrawStats
{
	uint32_t ulOpaqueSubsetCount;
	uint32_t ulTransparentSubsetCount;
	int nLastOpaqueModelHandle;
	int nFirstTransparentModelHandle;
	int nLastTransparentModelHandle;
	int nLastSelectedLODModelHandle;
	uint32_t ulHighLODModelCount;
	uint32_t ulMediumLODModelCount;
	uint32_t ulLowLODModelCount;
	bool bGlobalBlendOrderApplied;
};

// Opt-in registry for Engine-loaded static/keyframe models. DrawModel preserves caller model order;
// DrawModels selects registered LOD children from each draw's world/camera positions, then sorts opaque subsets before blended subsets and blends across models back-to-front.
// Register/Unregister/Shutdown require a closed frame.
class EngineRendererSceneAdapter
{
public:
	EngineRendererSceneAdapter();
	~EngineRendererSceneAdapter();
	bool Initialise(IRendererBackend* pRenderer, EngineRendererMaterialProvider* pMaterialProvider);
	void Shutdown();
	bool RegisterModel(MODEL_RENDER_DATA* pModelData);
	// Handle overloads let application code pass the value returned by ModelLoad without indexing Engine internals.
	bool RegisterModel(int nModelHandle);
	void UnregisterModel(MODEL_RENDER_DATA* pModelData);
	void UnregisterModel(int nModelHandle);
	bool DrawModel(MODEL_RENDER_DATA* pModelData, void* pDrawContext, bool bShadowPass, bool bRefreshVertices);
	bool DrawModel(int nModelHandle, void* pDrawContext, bool bShadowPass, bool bRefreshVertices,
		const VECT* pWorldPosition = NULL, const VECT* pCameraPosition = NULL);
	bool DrawModels(const EngineRendererSceneModelDraw* pDraws, uint32_t ulDrawCount, bool bShadowPass,
		EngineRendererSceneDrawStats* pStats = NULL);

private:
	EngineRendererSceneAdapter(const EngineRendererSceneAdapter&);
	EngineRendererSceneAdapter& operator=(const EngineRendererSceneAdapter&);
	IRendererBackend* m_pRenderer;
	EngineRendererMaterialProvider* m_pMaterialProvider;
	std::map<MODEL_RENDER_DATA*, EngineRendererModel*> m_xModels;
};

// Captures supported legacy ModelRender mesh submissions and flushes them through DrawModels so applications
// can preserve global subset ordering without changing the public Engine API. Unsupported flags retain the
// DX9 fallback. Use DRAW_COUNT_ANY when a call may recursively submit attached models; every model must be
// registered and the backend frame must be open at EndPass.
class EngineRendererLegacyModelQueue
{
public:
	EngineRendererLegacyModelQueue();
	~EngineRendererLegacyModelQueue();
	bool Initialise(EngineRendererSceneAdapter* pSceneAdapter);
	void Shutdown();
	bool BeginPass(bool bShadowPass, uint32_t ulExpectedDrawCount);
	bool SetDrawContext(const EngineRendererBasicMaterialDrawContext* pDrawContext,
		const VECT* pCameraPosition = NULL);
	bool EndPass(EngineRendererSceneDrawStats* pStats = NULL, uint32_t* pSubmittedDrawCount = NULL);
	void CancelPass();
	bool IsPassActive() const;
	bool HasFailed() const;

private:
	struct Entry
	{
		int nModelHandle;
		uint32_t ulRenderFlags;
		ENGINEMATRIX xWorld;
		ENGINEMATRIX xNormal;
		ENGINEMATRIX xView;
		ENGINEMATRIX xProjection;
		ENGINEMATRIX xLightViewProjection;
		float afAmbient[4];
		float afLightDirection[4];
		float afLightColor[4];
		VECT xWorldPosition;
		VECT xCameraPosition;
		bool bHasCameraPosition;
		EngineRendererBasicMaterialDrawContext xDrawContext;
	};
	static EngineRendererLegacyModelSubmitResult Submit(void* pContext, MODEL_RENDER_DATA* pModelData,
		const ENGINEMATRIX* pWorldMatrix, uint32_t ulRenderFlags, bool bShadowPass, int* pnPolyCount);
	EngineRendererSceneAdapter* m_pSceneAdapter;
	const EngineRendererBasicMaterialDrawContext* m_pCurrentDrawContext;
	VECT m_xCurrentCameraPosition;
	bool m_bHasCurrentCameraPosition;
	bool m_bPassActive;
	bool m_bShadowPass;
	bool m_bFailed;
	uint32_t m_ulExpectedDrawCount;
	std::vector<Entry> m_xEntries;
};

// Opt-in Engine-owned model lifetime. Loads through ModelLoad, registers both renderer adapters,
// and unregisters GPU/model references before ModelFree. Adapters must outlive this object;
// Load/Free must run with the backend frame closed.
class EngineRendererLoadedModel
{
public:
	EngineRendererLoadedModel();
	~EngineRendererLoadedModel();
	bool Load(const char* szFilename, uint32 ulLoadFlags, float fScale,
		EngineRendererATMAssetBridge* pAssetBridge, EngineRendererSceneAdapter* pSceneAdapter);
	// Call again after changing wheel/turret handles through the Engine. Child resources are registered
	// automatically, but ModelFree remains the Engine's responsibility when Free releases the root.
	bool RegisterAttachedModels();
	void Free();
	bool Draw(void* pDrawContext, bool bShadowPass, bool bRefreshVertices,
		const VECT* pWorldPosition = NULL, const VECT* pCameraPosition = NULL);
	int GetHandle() const;

private:
	EngineRendererLoadedModel(const EngineRendererLoadedModel&);
	EngineRendererLoadedModel& operator=(const EngineRendererLoadedModel&);
	EngineRendererATMAssetBridge* m_pAssetBridge;
	EngineRendererSceneAdapter* m_pSceneAdapter;
	int m_nModelHandle;
	std::vector<int> m_anRegisteredChildHandles;
};

#endif // ENGINE_RENDERER_MODEL_H
