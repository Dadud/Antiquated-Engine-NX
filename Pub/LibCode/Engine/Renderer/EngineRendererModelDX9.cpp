#include "../DirectX/EngineDX.h"

#include "EngineRendererModel.h"

#include <limits>

static MODEL_RENDER_DATA* EngineRendererGetLoadedModelData(int nModelHandle)
{
	// ModelRenderingInit starts with slot zero; only after wraparound is zero reserved for sub-model links.
	if (nModelHandle < 0 || nModelHandle >= MAX_MODELS_LOADED) return NULL;
	MODEL_RENDER_DATA* pModelData = &maxModelRenderData[nModelHandle];
	return pModelData->pxBaseMesh != NULL ? pModelData : NULL;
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
	bool bShadowPass, bool bRefreshVertices)
{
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
	return true;
}

void EngineRendererLoadedModel::Free()
{
	if (m_nModelHandle == NOTFOUND) return;
	// Remove renderer references while the Engine model and all of its materials remain alive.
	m_pSceneAdapter->UnregisterModel(m_nModelHandle);
	m_pAssetBridge->UnregisterModel(m_nModelHandle);
	ModelFree(m_nModelHandle);
	m_pSceneAdapter = NULL;
	m_pAssetBridge = NULL;
	m_nModelHandle = NOTFOUND;
}

bool EngineRendererLoadedModel::Draw(void* pDrawContext, bool bShadowPass, bool bRefreshVertices)
{
	return m_pSceneAdapter != NULL && m_nModelHandle != NOTFOUND &&
		m_pSceneAdapter->DrawModel(m_nModelHandle, pDrawContext, bShadowPass, bRefreshVertices);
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
