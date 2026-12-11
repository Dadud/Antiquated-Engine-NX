#include "../DirectX/EngineDX.h"

#include "EngineRendererModel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

static MODEL_RENDER_DATA* EngineRendererGetLoadedModelData(int nModelHandle)
{
	// ModelRenderingInit starts with slot zero; only after wraparound is zero reserved for sub-model links.
	if (nModelHandle < 0 || nModelHandle >= MAX_MODELS_LOADED) return NULL;
	MODEL_RENDER_DATA* pModelData = &maxModelRenderData[nModelHandle];
	return pModelData->pxBaseMesh != NULL ? pModelData : NULL;
}

static bool EngineRendererRegisterAttachedDescendants(int nModelHandle, EngineRendererATMAssetBridge* pAssetBridge,
	EngineRendererSceneAdapter* pSceneAdapter, std::vector<int>* panRegisteredHandles,
	std::vector<int>* panVisitedHandles, std::vector<int>* panNewHandles)
{
	MODEL_RENDER_DATA* pModelData = EngineRendererGetLoadedModelData(nModelHandle);
	if (pModelData == NULL || pAssetBridge == NULL || pSceneAdapter == NULL || panRegisteredHandles == NULL ||
		panVisitedHandles == NULL || panNewHandles == NULL) return false;
	if (std::find(panVisitedHandles->begin(), panVisitedHandles->end(), nModelHandle) != panVisitedHandles->end()) return true;
	try { panVisitedHandles->push_back(nModelHandle); }
	catch (...) { return false; }
	const int anAttachedHandles[] = {
		pModelData->xMedLODAttachData.nModelHandle,
		pModelData->xLowLODAttachData.nModelHandle,
		pModelData->xWheel1AttachData.nModelHandle,
		pModelData->xWheel2AttachData.nModelHandle,
		pModelData->xWheel3AttachData.nModelHandle,
		pModelData->xWheel4AttachData.nModelHandle,
		pModelData->xHorizTurretData.nModelHandle,
		pModelData->xVertTurretData.nModelHandle
	};
	for (size_t i = 0; i < sizeof(anAttachedHandles) / sizeof(anAttachedHandles[0]); ++i)
	{
		const int childHandle = anAttachedHandles[i];
		if (childHandle == NOTFOUND) continue;
		if (childHandle == nModelHandle || EngineRendererGetLoadedModelData(childHandle) == NULL) return false;
		if (std::find(panRegisteredHandles->begin(), panRegisteredHandles->end(), childHandle) == panRegisteredHandles->end())
		{
			if (!pAssetBridge->RegisterModel(childHandle)) return false;
			if (!pSceneAdapter->RegisterModel(childHandle))
			{
				pAssetBridge->UnregisterModel(childHandle);
				return false;
			}
			try
			{
				panRegisteredHandles->push_back(childHandle);
				panNewHandles->push_back(childHandle);
			}
			catch (...)
			{
				pSceneAdapter->UnregisterModel(childHandle);
				pAssetBridge->UnregisterModel(childHandle);
				return false;
			}
		}
		if (!EngineRendererRegisterAttachedDescendants(childHandle, pAssetBridge, pSceneAdapter,
			panRegisteredHandles, panVisitedHandles, panNewHandles)) return false;
	}
	return true;
}

static void EngineRendererUnregisterAttachedModels(EngineRendererATMAssetBridge* pAssetBridge,
	EngineRendererSceneAdapter* pSceneAdapter, std::vector<int>* panRegisteredHandles)
{
	if (panRegisteredHandles == NULL) return;
	for (std::vector<int>::reverse_iterator it = panRegisteredHandles->rbegin(); it != panRegisteredHandles->rend(); ++it)
	{
		pSceneAdapter->UnregisterModel(*it);
		pAssetBridge->UnregisterModel(*it);
	}
	panRegisteredHandles->clear();
}

bool EngineRendererATMAssetBridge::RegisterModel(int nModelHandle)
{
	return RegisterModel(EngineRendererGetLoadedModelData(nModelHandle));
}

void EngineRendererATMAssetBridge::UnregisterModel(int nModelHandle)
{
	UnregisterModel(EngineRendererGetLoadedModelData(nModelHandle));
}

void EngineRendererATMAssetBridge::InvalidateModel(int nModelHandle)
{
	InvalidateModel(EngineRendererGetLoadedModelData(nModelHandle));
}

bool EngineRendererSceneAdapter::RegisterModel(int nModelHandle)
{
	return RegisterModel(EngineRendererGetLoadedModelData(nModelHandle));
}

void EngineRendererSceneAdapter::UnregisterModel(int nModelHandle)
{
	UnregisterModel(EngineRendererGetLoadedModelData(nModelHandle));
}

bool EngineRendererSceneAdapter::DrawModel(int nModelHandle, void* pDrawContext,
	bool bShadowPass, bool bRefreshVertices, const VECT* pWorldPosition, const VECT* pCameraPosition)
{
	if (pWorldPosition != NULL && pCameraPosition != NULL)
	{
		EngineRendererSceneModelDraw draw = {};
		draw.nModelHandle = nModelHandle;
		draw.pDrawContext = pDrawContext;
		draw.bRefreshVertices = bRefreshVertices;
		draw.pWorldPosition = pWorldPosition;
		draw.pCameraPosition = pCameraPosition;
		return DrawModels(&draw, 1, bShadowPass);
	}
	return DrawModel(EngineRendererGetLoadedModelData(nModelHandle), pDrawContext, bShadowPass, bRefreshVertices);
}

EngineRendererLoadedModel::EngineRendererLoadedModel()
	: m_pAssetBridge(NULL)
	, m_pSceneAdapter(NULL)
	, m_nModelHandle(NOTFOUND)
{
}

EngineRendererLoadedModel::~EngineRendererLoadedModel()
{
	Free();
}

bool EngineRendererLoadedModel::Load(const char* szFilename, uint32 ulLoadFlags, float fScale,
	EngineRendererATMAssetBridge* pAssetBridge, EngineRendererSceneAdapter* pSceneAdapter)
{
	Free();
	if (szFilename == NULL || szFilename[0] == 0 || pAssetBridge == NULL || pSceneAdapter == NULL) return false;

	const int modelHandle = ModelLoad(szFilename, ulLoadFlags, fScale);
	if (modelHandle == NOTFOUND) return false;
	if (!pAssetBridge->RegisterModel(modelHandle))
	{
		ModelFree(modelHandle);
		return false;
	}
	if (!pSceneAdapter->RegisterModel(modelHandle))
	{
		pAssetBridge->UnregisterModel(modelHandle);
		ModelFree(modelHandle);
		return false;
	}
	m_pAssetBridge = pAssetBridge;
	m_pSceneAdapter = pSceneAdapter;
	m_nModelHandle = modelHandle;
	if (!RegisterAttachedModels())
	{
		Free();
		return false;
	}
	return true;
}

bool EngineRendererLoadedModel::RegisterAttachedModels()
{
	if (m_nModelHandle == NOTFOUND || m_pAssetBridge == NULL || m_pSceneAdapter == NULL) return false;
	std::vector<int> registeredHandles = m_anRegisteredChildHandles;
	std::vector<int> newHandles;
	std::vector<int> visitedHandles;
	try
	{
		registeredHandles.reserve(registeredHandles.size() + 16);
		newHandles.reserve(16);
		visitedHandles.reserve(16);
	}
	catch (...) { return false; }
	if (!EngineRendererRegisterAttachedDescendants(m_nModelHandle, m_pAssetBridge, m_pSceneAdapter,
		&registeredHandles, &visitedHandles, &newHandles))
	{
		EngineRendererUnregisterAttachedModels(m_pAssetBridge, m_pSceneAdapter, &newHandles);
		return false;
	}
	m_anRegisteredChildHandles.swap(registeredHandles);
	return true;
}

void EngineRendererLoadedModel::Free()
{
	if (m_nModelHandle == NOTFOUND) return;
	// Remove renderer references while the Engine model and all of its materials remain alive.
	EngineRendererUnregisterAttachedModels(m_pAssetBridge, m_pSceneAdapter, &m_anRegisteredChildHandles);
	m_pSceneAdapter->UnregisterModel(m_nModelHandle);
	m_pAssetBridge->UnregisterModel(m_nModelHandle);
	ModelFree(m_nModelHandle);
	m_pSceneAdapter = NULL;
	m_pAssetBridge = NULL;
	m_nModelHandle = NOTFOUND;
}

bool EngineRendererLoadedModel::Draw(void* pDrawContext, bool bShadowPass, bool bRefreshVertices,
	const VECT* pWorldPosition, const VECT* pCameraPosition)
{
	return m_pSceneAdapter != NULL && m_nModelHandle != NOTFOUND &&
		m_pSceneAdapter->DrawModel(m_nModelHandle, pDrawContext, bShadowPass, bRefreshVertices,
			pWorldPosition, pCameraPosition);
}

int EngineRendererLoadedModel::GetHandle() const
{
	return m_nModelHandle;
}

bool EngineRendererDX9TextureSource::ReadRGBA8(TEXTURE_HANDLE hEngineTexture, uint32_t* pulWidth,
	uint32_t* pulHeight, std::vector<unsigned char>* pPixels)
{
#ifdef TUD9
	if (hEngineTexture <= 0 || pulWidth == NULL || pulHeight == NULL || pPixels == NULL ||
		mpEngineDevice == NULL || !EngineTextureIsFullyLoaded(hEngineTexture)) return false;
	LPDIRECT3DTEXTURE9 pTexture = EngineGetTextureDirectDX(hEngineTexture);
	if (pTexture == NULL) return false;
	D3DSURFACE_DESC description;
	if (FAILED(pTexture->GetLevelDesc(0, &description)) || description.Width == 0 || description.Height == 0 ||
		static_cast<uint64_t>(description.Width) > (std::numeric_limits<uint64_t>::max)() / description.Height / 4)
		return false;
	const uint64_t byteCount = static_cast<uint64_t>(description.Width) * description.Height * 4;
	if (byteCount > (std::numeric_limits<size_t>::max)()) return false;
	std::vector<unsigned char> rgba(static_cast<size_t>(byteCount));
	IDirect3DSurface9* pSourceSurface = NULL;
	IDirect3DSurface9* pSystemSurface = NULL;
	if (FAILED(pTexture->GetSurfaceLevel(0, &pSourceSurface))) return false;
	HRESULT hr = mpEngineDevice->CreateOffscreenPlainSurface(description.Width, description.Height,
		D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &pSystemSurface, NULL);
	if (FAILED(hr) || pSystemSurface == NULL)
	{
		pSourceSurface->Release();
		return false;
	}
	hr = D3DXLoadSurfaceFromSurface(pSystemSurface, NULL, NULL, pSourceSurface, NULL, NULL,
		D3DX_FILTER_NONE, 0);
	pSourceSurface->Release();
	if (FAILED(hr))
	{
		pSystemSurface->Release();
		return false;
	}
	D3DLOCKED_RECT lockedRect;
	hr = pSystemSurface->LockRect(&lockedRect, NULL, D3DLOCK_READONLY);
	if (FAILED(hr) || lockedRect.pBits == NULL || lockedRect.Pitch < static_cast<int>(description.Width * 4))
	{
		if (SUCCEEDED(hr)) pSystemSurface->UnlockRect();
		pSystemSurface->Release();
		return false;
	}
	for (uint32_t y = 0; y < description.Height; ++y)
	{
		const unsigned char* pSource = static_cast<const unsigned char*>(lockedRect.pBits) +
			static_cast<size_t>(y) * lockedRect.Pitch;
		unsigned char* pDestination = &rgba[static_cast<size_t>(y) * description.Width * 4];
		for (uint32_t x = 0; x < description.Width; ++x)
		{
			pDestination[x * 4] = pSource[x * 4 + 2];
			pDestination[x * 4 + 1] = pSource[x * 4 + 1];
			pDestination[x * 4 + 2] = pSource[x * 4];
			pDestination[x * 4 + 3] = pSource[x * 4 + 3];
		}
	}
	pSystemSurface->UnlockRect();
	pSystemSurface->Release();
	*pulWidth = description.Width;
	*pulHeight = description.Height;
	pPixels->swap(rgba);
	return true;
#else
	(void)hEngineTexture;
	(void)pulWidth;
	(void)pulHeight;
	(void)pPixels;
	return false;
#endif
}

EngineRendererEngineSceneState::EngineRendererEngineSceneState()
	: m_bCaptured(false)
	, m_ulPointLightCount(0)
	, m_ulSpotLightCount(0)
{
	std::memset(&m_xView, 0, sizeof(m_xView));
	std::memset(&m_xProjection, 0, sizeof(m_xProjection));
	std::memset(&m_xCameraPosition, 0, sizeof(m_xCameraPosition));
	std::memset(m_afAmbient, 0, sizeof(m_afAmbient));
	std::memset(m_afLightDirection, 0, sizeof(m_afLightDirection));
	std::memset(m_afLightColor, 0, sizeof(m_afLightColor));
}

bool EngineRendererEngineSceneState::Capture()
{
	VECT* pCameraPosition = EngineCameraGetPos();
	if (pCameraPosition == NULL) return m_bCaptured = false;
	ENGINE_LIGHT light = {};
	EngineGetPrimaryLight(&light);
	if (light.Type != DIRECTIONAL_LIGHT) return m_bCaptured = false;
	const float directionLength = std::sqrt(light.Direction.x * light.Direction.x +
		light.Direction.y * light.Direction.y + light.Direction.z * light.Direction.z);
	if (directionLength <= 0.000001f) return m_bCaptured = false;
	EngineGetViewMatrix(&m_xView);
	EngineGetProjectionMatrix(&m_xProjection);
	m_xCameraPosition = *pCameraPosition;
	m_afAmbient[0] = light.Ambient.r;
	m_afAmbient[1] = light.Ambient.g;
	m_afAmbient[2] = light.Ambient.b;
	m_afAmbient[3] = light.Ambient.a;
	m_afLightDirection[0] = light.Direction.x / directionLength;
	m_afLightDirection[1] = light.Direction.y / directionLength;
	m_afLightDirection[2] = light.Direction.z / directionLength;
	m_afLightDirection[3] = 0.0f;
	m_afLightColor[0] = light.Diffuse.r;
	m_afLightColor[1] = light.Diffuse.g;
	m_afLightColor[2] = light.Diffuse.b;
	m_afLightColor[3] = light.Diffuse.a;
	VECT pointPositions[ENGINE_RENDERER_MAX_POINT_LIGHTS] = {};
	VECT pointColours[ENGINE_RENDERER_MAX_POINT_LIGHTS] = {};
	float pointRanges[ENGINE_RENDERER_MAX_POINT_LIGHTS] = {};
	VECT spotPositions[ENGINE_RENDERER_MAX_SPOT_LIGHTS] = {};
	VECT spotDirections[ENGINE_RENDERER_MAX_SPOT_LIGHTS] = {};
	VECT spotColours[ENGINE_RENDERER_MAX_SPOT_LIGHTS] = {};
	float spotRanges[ENGINE_RENDERER_MAX_SPOT_LIGHTS] = {};
	int pointCount = 0;
	int spotCount = 0;
	EngineDXGetShaderLights(&pointCount, pointPositions, pointColours, pointRanges, &spotCount,
		spotPositions, spotDirections, spotColours, spotRanges);
	m_ulPointLightCount = static_cast<uint32_t>(pointCount);
	m_ulSpotLightCount = static_cast<uint32_t>(spotCount);
	for (uint32_t i = 0; i < m_ulPointLightCount; ++i)
	{
		m_axPointLights[i].position[0] = pointPositions[i].x;
		m_axPointLights[i].position[1] = pointPositions[i].y;
		m_axPointLights[i].position[2] = pointPositions[i].z;
		m_axPointLights[i].color[0] = pointColours[i].x;
		m_axPointLights[i].color[1] = pointColours[i].y;
		m_axPointLights[i].color[2] = pointColours[i].z;
		m_axPointLights[i].rangeSquared = pointRanges[i];
	}
	for (uint32_t i = 0; i < m_ulSpotLightCount; ++i)
	{
		m_axSpotLights[i].position[0] = spotPositions[i].x;
		m_axSpotLights[i].position[1] = spotPositions[i].y;
		m_axSpotLights[i].position[2] = spotPositions[i].z;
		m_axSpotLights[i].direction[0] = spotDirections[i].x;
		m_axSpotLights[i].direction[1] = spotDirections[i].y;
		m_axSpotLights[i].direction[2] = spotDirections[i].z;
		m_axSpotLights[i].color[0] = spotColours[i].x;
		m_axSpotLights[i].color[1] = spotColours[i].y;
		m_axSpotLights[i].color[2] = spotColours[i].z;
		m_axSpotLights[i].range = spotRanges[i];
	}
	return m_bCaptured = true;
}

bool EngineRendererEngineSceneState::Apply(EngineRendererBasicMaterialDrawContext* pDrawContext,
	const ENGINEMATRIX* pWorld, const ENGINEMATRIX* pNormalTransform,
	const ENGINEMATRIX* pLightViewProjection) const
{
	if (!m_bCaptured || pDrawContext == NULL || pWorld == NULL || pNormalTransform == NULL ||
		pLightViewProjection == NULL) return false;
	pDrawContext->pWorld = pWorld;
	pDrawContext->pNormalTransform = pNormalTransform;
	pDrawContext->pView = &m_xView;
	pDrawContext->pProjection = &m_xProjection;
	pDrawContext->pLightViewProjection = pLightViewProjection;
	pDrawContext->pfAmbient = m_afAmbient;
	pDrawContext->pfLightDirection = m_afLightDirection;
	pDrawContext->pfLightColor = m_afLightColor;
	pDrawContext->pPointLights = m_axPointLights;
	pDrawContext->ulPointLightCount = m_ulPointLightCount;
	pDrawContext->pSpotLights = m_axSpotLights;
	pDrawContext->ulSpotLightCount = m_ulSpotLightCount;
	return true;
}

const VECT* EngineRendererEngineSceneState::GetCameraPosition() const
{
	return m_bCaptured ? &m_xCameraPosition : NULL;
}

const float* EngineRendererEngineSceneState::GetLightDirection() const
{
	return m_bCaptured ? m_afLightDirection : NULL;
}

EngineRendererLegacyModelQueue::EngineRendererLegacyModelQueue()
	: m_pSceneAdapter(NULL)
	, m_pCurrentDrawContext(NULL)
	, m_bHasCurrentCameraPosition(false)
	, m_bPassActive(false)
	, m_bShadowPass(false)
	, m_bFailed(false)
	, m_ulExpectedDrawCount(0)
{
}

EngineRendererLegacyModelQueue::~EngineRendererLegacyModelQueue()
{
	Shutdown();
}

bool EngineRendererLegacyModelQueue::Initialise(EngineRendererSceneAdapter* pSceneAdapter)
{
	Shutdown();
	if (pSceneAdapter == NULL) return false;
	m_pSceneAdapter = pSceneAdapter;
	EngineRendererSetLegacyModelSubmitCallback(Submit, this);
	return true;
}

void EngineRendererLegacyModelQueue::Shutdown()
{
	CancelPass();
	if (m_pSceneAdapter != NULL) EngineRendererSetLegacyModelSubmitCallback(NULL, NULL);
	m_pSceneAdapter = NULL;
}

bool EngineRendererLegacyModelQueue::BeginPass(bool bShadowPass, uint32_t ulExpectedDrawCount)
{
	if (m_pSceneAdapter == NULL || m_bPassActive ||
		(ulExpectedDrawCount != ENGINE_RENDERER_LEGACY_MODEL_DRAW_COUNT_ANY &&
		ulExpectedDrawCount > m_xEntries.max_size())) return false;
	m_xEntries.clear();
	try
	{
		m_xEntries.reserve(ulExpectedDrawCount == ENGINE_RENDERER_LEGACY_MODEL_DRAW_COUNT_ANY ? 16 : ulExpectedDrawCount);
	}
	catch (...)
	{
		return false;
	}
	m_bShadowPass = bShadowPass;
	m_bFailed = false;
	m_ulExpectedDrawCount = ulExpectedDrawCount;
	m_pCurrentDrawContext = NULL;
	m_bHasCurrentCameraPosition = false;
	m_bPassActive = true;
	return true;
}

bool EngineRendererLegacyModelQueue::SetDrawContext(const EngineRendererBasicMaterialDrawContext* pDrawContext,
	const VECT* pCameraPosition)
{
	if (!m_bPassActive || pDrawContext == NULL || pDrawContext->pView == NULL ||
		pDrawContext->pProjection == NULL || pDrawContext->pLightViewProjection == NULL ||
		pDrawContext->pfAmbient == NULL || pDrawContext->pfLightDirection == NULL || pDrawContext->pfLightColor == NULL)
	{
		m_bFailed = true;
		return false;
	}
	m_pCurrentDrawContext = pDrawContext;
	m_bHasCurrentCameraPosition = pCameraPosition != NULL;
	if (pCameraPosition != NULL) m_xCurrentCameraPosition = *pCameraPosition;
	return true;
}

EngineRendererLegacyModelSubmitResult EngineRendererLegacyModelQueue::Submit(void* pContext,
	MODEL_RENDER_DATA* pModelData, const ENGINEMATRIX* pWorldMatrix, uint32_t ulRenderFlags,
	bool bShadowPass, int* pnPolyCount)
{
	EngineRendererLegacyModelQueue* queue = static_cast<EngineRendererLegacyModelQueue*>(pContext);
	if (queue == NULL || !queue->m_bPassActive) return ENGINE_RENDERER_LEGACY_MODEL_NOT_HANDLED;
	const uint32_t supportedRenderFlags = RENDER_FLAGS_NO_EFFECTS | RENDER_FLAGS_NO_FLUSH |
		RENDER_FLAGS_LIGHTING_OVERRIDE | RENDER_FLAGS_FORCE_SHADOWCAST | RENDER_FLAGS_NO_SUBMODELS | RENDER_FLAGS_NO_STATE_CHANGE |
		RENDER_FLAGS_DONT_RECEIVE_SHADOWS | RENDER_FLAGS_SHADOW_PASS |
		RENDER_FLAGS_NO_FRONT_WHEELS | RENDER_FLAGS_NO_REAR_WHEELS |
		RENDER_FLAGS_MATERIAL1_ONLY | RENDER_FLAGS_MATERIAL2_ONLY |
		RENDER_FLAGS_MATERIAL3_ONLY | RENDER_FLAGS_MATERIAL4_ONLY;
	if ((ulRenderFlags & ~supportedRenderFlags) != 0) return ENGINE_RENDERER_LEGACY_MODEL_NOT_HANDLED;
	if (pModelData == NULL || pWorldMatrix == NULL || pnPolyCount == NULL ||
		queue->m_pCurrentDrawContext == NULL || bShadowPass != queue->m_bShadowPass)
	{
		queue->m_bFailed = true;
		return ENGINE_RENDERER_LEGACY_MODEL_FAILED;
	}
	const uintptr_t modelArray = reinterpret_cast<uintptr_t>(maxModelRenderData);
	const uintptr_t modelAddress = reinterpret_cast<uintptr_t>(pModelData);
	const uint64_t modelArrayBytes = static_cast<uint64_t>(sizeof(MODEL_RENDER_DATA)) * MAX_MODELS_LOADED;
	if (modelAddress < modelArray || modelAddress - modelArray >= modelArrayBytes ||
		(modelAddress - modelArray) % sizeof(MODEL_RENDER_DATA) != 0 || pModelData->pxBaseMesh == NULL ||
		pModelData->pSkinnedModel != NULL || (pModelData->bModelType != ASSETTYPE_STATIC_MESH &&
		pModelData->bModelType != ASSETTYPE_KEYFRAME_ANIMATION))
	{
		queue->m_bFailed = true;
		return ENGINE_RENDERER_LEGACY_MODEL_FAILED;
	}
	Entry entry = {};
	entry.nModelHandle = static_cast<int>((modelAddress - modelArray) / sizeof(MODEL_RENDER_DATA));
	entry.ulRenderFlags = ulRenderFlags;
	entry.xWorld = *pWorldMatrix;
	entry.xNormal = entry.xWorld;
	entry.xNormal._41 = entry.xNormal._42 = entry.xNormal._43 = 0.0f;
	entry.xView = *queue->m_pCurrentDrawContext->pView;
	entry.xProjection = *queue->m_pCurrentDrawContext->pProjection;
	entry.xLightViewProjection = *queue->m_pCurrentDrawContext->pLightViewProjection;
	std::memcpy(entry.afAmbient, queue->m_pCurrentDrawContext->pfAmbient, sizeof(entry.afAmbient));
	std::memcpy(entry.afLightDirection, queue->m_pCurrentDrawContext->pfLightDirection, sizeof(entry.afLightDirection));
	std::memcpy(entry.afLightColor, queue->m_pCurrentDrawContext->pfLightColor, sizeof(entry.afLightColor));
	entry.xWorldPosition.x = entry.xWorld._41;
	entry.xWorldPosition.y = entry.xWorld._42;
	entry.xWorldPosition.z = entry.xWorld._43;
	entry.bHasCameraPosition = queue->m_bHasCurrentCameraPosition;
	if (entry.bHasCameraPosition) entry.xCameraPosition = queue->m_xCurrentCameraPosition;
	entry.xDrawContext = *queue->m_pCurrentDrawContext;
	entry.xDrawContext.pWorld = &entry.xWorld;
	entry.xDrawContext.pNormalTransform = &entry.xNormal;
	entry.xDrawContext.pView = &entry.xView;
	entry.xDrawContext.pProjection = &entry.xProjection;
	entry.xDrawContext.pLightViewProjection = &entry.xLightViewProjection;
	entry.xDrawContext.pfAmbient = entry.afAmbient;
	entry.xDrawContext.pfLightDirection = entry.afLightDirection;
	entry.xDrawContext.pfLightColor = entry.afLightColor;
	entry.xDrawContext.bShadowPass = bShadowPass;
	if (pModelData->xGlobalProperties.bNoLighting == 1 &&
		(ulRenderFlags & RENDER_FLAGS_LIGHTING_OVERRIDE) == 0)
	{
		entry.xDrawContext.bEnableLighting = false;
	}
	if ((ulRenderFlags & RENDER_FLAGS_DONT_RECEIVE_SHADOWS) != 0) entry.xDrawContext.bEnableShadows = false;
	try
	{
		queue->m_xEntries.push_back(entry);
	}
	catch (...)
	{
		queue->m_bFailed = true;
		return ENGINE_RENDERER_LEGACY_MODEL_FAILED;
	}
	*pnPolyCount = (ulRenderFlags & (RENDER_FLAGS_MATERIAL1_ONLY | RENDER_FLAGS_MATERIAL2_ONLY |
		RENDER_FLAGS_MATERIAL3_ONLY | RENDER_FLAGS_MATERIAL4_ONLY)) != 0 ? 1 :
		pModelData->xStats.nNumIndices / 3;
	return ENGINE_RENDERER_LEGACY_MODEL_SUBMITTED;
}

bool EngineRendererLegacyModelQueue::EndPass(EngineRendererSceneDrawStats* pStats, uint32_t* pSubmittedDrawCount)
{
	if (pSubmittedDrawCount != NULL) *pSubmittedDrawCount = 0;
	if (!m_bPassActive) return false;
	m_bPassActive = false;
	m_pCurrentDrawContext = NULL;
	m_bHasCurrentCameraPosition = false;
	if (m_bFailed || (m_ulExpectedDrawCount != ENGINE_RENDERER_LEGACY_MODEL_DRAW_COUNT_ANY &&
		m_xEntries.size() != m_ulExpectedDrawCount) || m_pSceneAdapter == NULL)
	{
		CancelPass();
		return false;
	}
	std::vector<EngineRendererSceneModelDraw> draws;
	try
	{
		draws.reserve(m_xEntries.size());
	}
	catch (...)
	{
		CancelPass();
		return false;
	}
	for (std::vector<Entry>::iterator it = m_xEntries.begin(); it != m_xEntries.end(); ++it)
	{
		it->xDrawContext.pWorld = &it->xWorld;
		it->xDrawContext.pNormalTransform = &it->xNormal;
		it->xDrawContext.pView = &it->xView;
		it->xDrawContext.pProjection = &it->xProjection;
		it->xDrawContext.pLightViewProjection = &it->xLightViewProjection;
		it->xDrawContext.pfAmbient = it->afAmbient;
		it->xDrawContext.pfLightDirection = it->afLightDirection;
		it->xDrawContext.pfLightColor = it->afLightColor;
		EngineRendererSceneModelDraw draw = {};
		draw.nModelHandle = it->nModelHandle;
		draw.pDrawContext = &it->xDrawContext;
		draw.bRefreshVertices = false;
		draw.pWorldPosition = &it->xWorldPosition;
		draw.pCameraPosition = it->bHasCameraPosition ? &it->xCameraPosition : NULL;
		draw.ulRenderFlags = it->ulRenderFlags;
		draws.push_back(draw);
	}
	const bool success = m_pSceneAdapter->DrawModels(draws.empty() ? NULL : &draws[0],
		static_cast<uint32_t>(draws.size()), m_bShadowPass, pStats);
	if (success && pSubmittedDrawCount != NULL) *pSubmittedDrawCount = static_cast<uint32_t>(draws.size());
	CancelPass();
	return success;
}

void EngineRendererLegacyModelQueue::CancelPass()
{
	m_xEntries.clear();
	m_pCurrentDrawContext = NULL;
	m_bHasCurrentCameraPosition = false;
	m_bPassActive = false;
	m_bFailed = false;
	m_ulExpectedDrawCount = 0;
}

bool EngineRendererLegacyModelQueue::IsPassActive() const
{
	return m_bPassActive;
}

bool EngineRendererLegacyModelQueue::HasFailed() const
{
	return m_bFailed;
}
