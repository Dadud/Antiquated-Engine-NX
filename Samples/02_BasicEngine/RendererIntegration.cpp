#include <StdWinInclude.h>
#include <StandardDef.h>
#include <Interface.h>
#include <Rendering.h>

#include "RendererIntegration.h"
#include "Model.h"

#include "../../Pub/LibCode/Renderer/Renderer2DBatch.h"
#include "../../Pub/LibCode/Interface/Common/InterfaceInstance.h"
#include "../../Pub/LibCode/Interface/DirectX/InterfaceInternalsDX.h"
#include "../../Pub/LibCode/Engine/Renderer/EngineRendererModel.h"
#include "../../Pub/LibCode/Engine/Renderer/EngineRendererWICImageDecoder.h"
#include "../../Pub/LibCode/Engine/ModelRendering.h"
#include "../../Pub/LibCode/Engine/ModelMaterialData.h"
#include "../../Pub/LibCode/CodeUtil/Archive.h"
#include <EngineMaths.h>

#include <cstdio>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <math.h>
#include <utility>
#include <unordered_map>
#include <vector>

extern bool gbRendererParityMode;
extern bool gbRendererParity3DOnly;
extern bool gbRendererParityInterfaceOnly;
extern bool gbRendererParityShadowReceiver;
extern int gnRendererParityLODLevel;

#ifndef BASICENGINE_RENDERER_SHADER_DIR
#define BASICENGINE_RENDERER_SHADER_DIR "..\\build-engine-renderer-both-win32-root\\Pub\\LibCode\\Renderer\\renderer_sample_shaders"
#endif

namespace
{
	IRendererBackend* g_pRenderer = NULL;
	HWND g_hWindow = NULL;
	char g_szModelDirectory[MAX_PATH] = { 0 };
	EngineRendererWICImageDecoder g_xImageDecoder;
	EngineRendererATMAssetBridge g_xAssetBridge;
	EngineRendererBasicMaterialProvider g_xMaterialProvider;
	EngineRendererSceneAdapter g_xSceneAdapter;
	EngineRendererLegacyModelQueue g_xLegacyModelQueue;
	EngineRendererLoadedModel g_xLoadedModel;
	EngineRendererLoadedModel g_xSecondLoadedModel;
	ENGINEMATRIX g_xSecondWorld;
	bool g_bSecondModelInstanceActive = false;
	bool g_bArchiveMaterialFixtureActive = false;
	bool g_bArchiveMaterialFrameLogged = false;
	char g_szArchiveTextureFixture[MAX_PATH] = { 0 };
	bool g_bExternalMaterialFixtureActive = false;
	bool g_bExternalMaterialFrameLogged = false;
	bool g_bLegacyModelRenderFixtureActive = false;
	bool g_bLegacyModelAttachmentQueueFixtureActive = false;
	bool g_bLegacyModelAttachmentQueueLogged = false;
	bool g_bLegacyMaterialOnlyFixtureActive = false;
	bool g_bLegacyMaterialOnlyFixtureLogged = false;
	bool g_bLegacyWheelsOnlyFixtureActive = false;
	bool g_bLegacyWheelsOnlyFixtureLogged = false;
	bool g_bLegacyForceShadowcastFixtureActive = false;
	bool g_bLegacyForceShadowcastFixtureLogged = false;
	bool g_bLegacyShadowPassFlagFixtureActive = false;
	bool g_bLegacyShadowPassFlagFixtureLogged = false;
	bool g_bLegacyNoLightingFixtureActive = false;
	bool g_bLegacyLightingOverrideFixtureActive = false;
	bool g_bLegacyNoLightingFixtureLogged = false;
	char g_szGPUCapturePath[MAX_PATH] = { 0 };
	bool g_bLegacyShadowQueueLogged = false;
	bool g_bLegacyMainQueueLogged = false;
	bool g_bLightingFixtureStateLogged = false;
	Renderer2DBatch g_xUIDrawBatch;
	bool g_bUIDrawBatchInitialized = false;
	struct InterfaceDrawVertex
	{
		float x, y, z;
		uint32_t color;
		float u, v;
	};
	static_assert(sizeof(InterfaceDrawVertex) == 24, "Interface FLATVERTEX layout changed");
	struct InterfaceDrawCommand
	{
		int nLayer;
		int nPrimitiveType;
		int nBlendType;
		RendererTextureHandle hTexture;
		bool bTextured;
		bool bLinearFiltering;
		bool bWrapAddress;
		std::vector<InterfaceDrawVertex> vertices;
	};
	std::vector<InterfaceDrawCommand> g_axInterfaceDrawCommands;
	struct InterfaceFontTextureCache
	{
		RendererTextureHandle hTexture;
		uint32_t ulGeneration;
		int nWidth;
		int nHeight;
	};
	InterfaceFontTextureCache g_axInterfaceFontTextures[16] = {};
	struct InterfaceTextureCacheEntry
	{
		RendererTextureHandle hTexture;
		uint32_t ulLastSeenFrame;
		uint32_t ulWidth;
		uint32_t ulHeight;
	};
	std::unordered_map<void*, InterfaceTextureCacheEntry> g_axInterfaceTextures;
	uint32_t g_ulInterfaceCaptureFrame = 0;
	int g_nInterfaceSmokeTexture = NOTFOUND;
	IGRAPHICSSURFACE* g_pInterfaceSmokeSurface = NULL;
	uint32_t g_ulCapturedFontVertices = 0;
	uint32_t g_ulCapturedOverlayVertices = 0;
	uint32_t g_ulCapturedJpegVertices = 0;
	uint32_t g_ulCapturedTransformedVertices = 0;
	bool g_bInterfaceSinkFrameLogged = false;
	int g_nTextureArchiveHandle = NOTFOUND;
	RendererTextureHandle g_hShadowMapTarget = {};
	const uint32_t g_ulShadowMapSize = 1024;
	struct AttachedWheelInstance
	{
		int nRootHandle;
		int nHandle;
		int nAttachVertex;
		VECT xRootPosition;
		VECT xAttachOffset;
		VECT xRenderOffset;
		int nWheelSlot;
	};
	struct AttachedHorizontalTurret
	{
		int nHandle;
		int nAttachVertex;
		VECT xAttachOffset;
		bool bActive;
		bool bRegistered;
	};
	struct AttachedVerticalTurret
	{
		int nHandle;
		int nAttachVertex;
		VECT xAttachOffset;
		int nHorizontalAttachVertex;
		bool bUsesHorizontalAttach;
		bool bActive;
		bool bRegistered;
	};
	AttachedWheelInstance g_axWheelInstances[16] = {};
	int g_nWheelInstanceCount = 0;
	AttachedHorizontalTurret g_xHorizontalTurret = {};
	AttachedVerticalTurret g_xVerticalTurret = {};
	std::vector<VECT> g_xRootVertices;
	std::vector<VECT> g_xHorizontalTurretVertices;
	ENGINEMATRIX g_xWorld;
	ENGINEMATRIX g_xNormalTransform;
	ENGINEMATRIX g_xLightViewProjection;
	VECT g_xRootWorldPosition;
	VECT g_xSecondWorldPosition;
	VECT g_xRenderCameraPosition;
	EngineRendererEngineSceneState g_xEngineSceneState;
	EngineRendererBasicMaterialDrawContext g_xDrawContext;
	EngineMesh g_xParityShadowReceiverMesh;
	MODEL_RENDER_DATA g_xParityShadowReceiverData = {};
	ModelMaterialData g_xParityShadowReceiverMaterial;
	EngineRendererModel g_xParityShadowReceiverModel;
	bool g_bParityShadowReceiverMeshCreated = false;
	bool g_bParityShadowReceiverInitialized = false;
	bool g_bParityShadowReceiverFrameLogged = false;
	const char* g_pBackendName = "Renderer";
	bool g_bFrameStatusReported = false;
	bool g_bFirstFrameLogged = false;
	bool g_bUIFrameLogged = false;
	bool g_bTurretFrameLogged = false;
	bool g_bMultiInstanceFrameLogged = false;
	bool g_bCrossModelTransparencyFixtureActive = false;
	bool g_bCrossModelTransparencyFrameLogged = false;
	bool g_bLODOverrideFixtureActive = false;
	bool g_bAutomaticLODShadowLogged = false;
	bool g_bAutomaticLODMainLogged = false;
	bool g_bKeyframeAnimationFixtureActive = false;
	bool g_bSkinnedAnimationFixtureActive = false;
	bool g_bAnimatedPoseFrameLogged = false;
	bool g_bParitySkinnedPoseActive = false;
	bool g_bParitySkinnedPoseAnchored = false;
	std::vector<VECT> g_axInitialKeyframePositions;
	bool g_bLODOverrideFixtureSynthetic = false;
	int g_nLODOverrideRootHandle = NOTFOUND;
	int g_nExpectedLODModelHandle = NOTFOUND;
	uint32_t g_ulExpectedLODLevel = 0;
	int g_nSyntheticOriginalMediumLODHandle = NOTFOUND;
	int g_nSyntheticOriginalLowLODHandle = NOTFOUND;
	LOD_DATA g_xSyntheticOriginalLODData = {};
	BYTE g_bSyntheticOriginalLODOverride = 0;
	bool g_bLODFrameLogged = false;

	void DestroyInterfaceFontTextures()
	{
		if (g_pRenderer == NULL) return;
		for (int i = 0; i < 16; ++i)
		{
			if (g_axInterfaceFontTextures[i].hTexture.eBackend == g_pRenderer->GetBackendType())
				g_pRenderer->DestroyTexture(g_axInterfaceFontTextures[i].hTexture);
			g_axInterfaceFontTextures[i] = {};
		}
	}

	void DestroyInterfaceTextures()
	{
		if (g_pRenderer != NULL)
		{
			for (std::unordered_map<void*, InterfaceTextureCacheEntry>::iterator it = g_axInterfaceTextures.begin();
				it != g_axInterfaceTextures.end(); ++it)
			{
				if (it->second.hTexture.eBackend == g_pRenderer->GetBackendType())
					g_pRenderer->DestroyTexture(it->second.hTexture);
			}
		}
		g_axInterfaceTextures.clear();
	}

	bool ResolveInterfaceSurface(IGRAPHICSSURFACE* sourceSurface, void* cacheKey, RendererTextureHandle* texture)
	{
		if (sourceSurface == NULL || cacheKey == NULL || texture == NULL || g_pRenderer == NULL || mpLegacyInterfaceD3DDeviceSingleton == NULL)
			return false;
		D3DSURFACE_DESC sourceDescription = {};
		if (FAILED(sourceSurface->GetDesc(&sourceDescription)) || sourceDescription.Width == 0 || sourceDescription.Height == 0)
			return false;
		IGRAPHICSSURFACE* readbackSurface = NULL;
		HRESULT result = mpLegacyInterfaceD3DDeviceSingleton->CreateOffscreenPlainSurface(sourceDescription.Width,
			sourceDescription.Height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &readbackSurface, NULL);
		if (SUCCEEDED(result)) result = D3DXLoadSurfaceFromSurface(readbackSurface, NULL, NULL, sourceSurface, NULL, NULL,
			D3DX_FILTER_NONE, 0);
		if (FAILED(result) || readbackSurface == NULL)
		{
			if (readbackSurface != NULL) readbackSurface->Release();
			return false;
		}
		D3DLOCKED_RECT locked = {};
		result = readbackSurface->LockRect(&locked, NULL, D3DLOCK_READONLY);
		if (FAILED(result) || locked.pBits == NULL || locked.Pitch < static_cast<int>(sourceDescription.Width * 4))
		{
			readbackSurface->Release();
			return false;
		}
		const uint64_t pixelCount = static_cast<uint64_t>(sourceDescription.Width) * sourceDescription.Height;
		if (pixelCount > static_cast<uint64_t>(static_cast<size_t>(-1)) / 4)
		{
			readbackSurface->UnlockRect();
			readbackSurface->Release();
			return false;
		}
		std::vector<uint8_t> rgba(static_cast<size_t>(pixelCount * 4));
		for (uint32_t y = 0; y < sourceDescription.Height; ++y)
		{
			const uint8_t* bgra = static_cast<const uint8_t*>(locked.pBits) + static_cast<size_t>(locked.Pitch) * y;
			for (uint32_t x = 0; x < sourceDescription.Width; ++x)
			{
				const size_t offset = (static_cast<size_t>(y) * sourceDescription.Width + x) * 4;
				rgba[offset + 0] = bgra[x * 4 + 2];
				rgba[offset + 1] = bgra[x * 4 + 1];
				rgba[offset + 2] = bgra[x * 4 + 0];
				rgba[offset + 3] = bgra[x * 4 + 3];
			}
		}
		readbackSurface->UnlockRect();
		readbackSurface->Release();

		InterfaceTextureCacheEntry& cache = g_axInterfaceTextures[cacheKey];
		if (cache.hTexture.eBackend == g_pRenderer->GetBackendType() &&
			(cache.ulWidth != sourceDescription.Width || cache.ulHeight != sourceDescription.Height))
		{
			g_pRenderer->DestroyTexture(cache.hTexture);
			cache = {};
		}
		if (cache.hTexture.eBackend == RENDERER_BACKEND_NONE)
		{
			RendererTextureCreateInfo createInfo = {};
			createInfo.ulWidth = sourceDescription.Width;
			createInfo.ulHeight = sourceDescription.Height;
			createInfo.ullInitialDataSizeBytes = pixelCount * 4;
			createInfo.pInitialData = rgba.data();
			if (!g_pRenderer->CreateTexture(createInfo, &cache.hTexture)) return false;
			cache.ulWidth = sourceDescription.Width;
			cache.ulHeight = sourceDescription.Height;
		}
		else if (cache.ulLastSeenFrame != g_ulInterfaceCaptureFrame &&
			!g_pRenderer->UpdateTexture(cache.hTexture, rgba.data(), pixelCount * 4)) return false;
		cache.ulLastSeenFrame = g_ulInterfaceCaptureFrame;
		*texture = cache.hTexture;
		return true;
	}

	bool ResolveInterfaceTexture(void* nativeTexture, RendererTextureHandle* texture)
	{
		if (nativeTexture == NULL || mpLegacyInterfaceD3DDeviceSingleton == NULL) return false;
		LPGRAPHICSTEXTURE sourceTexture = static_cast<LPGRAPHICSTEXTURE>(nativeTexture);
		IGRAPHICSSURFACE* sourceSurface = NULL;
		if (FAILED(sourceTexture->GetSurfaceLevel(0, &sourceSurface))) return false;
		const bool resolved = ResolveInterfaceSurface(sourceSurface, nativeTexture, texture);
		sourceSurface->Release();
		return resolved;
	}

	bool TransformInterfaceVerticesToScreen(InterfaceDrawVertex* vertices, uint32_t vertexCount)
	{
		if (vertices == NULL || vertexCount == 0 || mpLegacyInterfaceD3DDeviceSingleton == NULL) return false;
		D3DXMATRIX world = {};
		D3DXMATRIX view = {};
		D3DXMATRIX projection = {};
		D3DXMATRIX worldView = {};
		D3DXMATRIX worldViewProjection = {};
		D3DVIEWPORT9 viewport = {};
		if (FAILED(mpLegacyInterfaceD3DDeviceSingleton->GetTransform(D3DTS_WORLD, &world)) ||
			FAILED(mpLegacyInterfaceD3DDeviceSingleton->GetTransform(D3DTS_VIEW, &view)) ||
			FAILED(mpLegacyInterfaceD3DDeviceSingleton->GetTransform(D3DTS_PROJECTION, &projection)) ||
			FAILED(mpLegacyInterfaceD3DDeviceSingleton->GetViewport(&viewport)) || viewport.Width == 0 || viewport.Height == 0)
			return false;
		D3DXMatrixMultiply(&worldView, &world, &view);
		D3DXMatrixMultiply(&worldViewProjection, &worldView, &projection);
		for (uint32_t i = 0; i < vertexCount; ++i)
		{
			D3DXVECTOR3 position(vertices[i].x, vertices[i].y, vertices[i].z);
			D3DXVec3TransformCoord(&position, &position, &worldViewProjection);
			vertices[i].x = static_cast<float>(viewport.X) + (position.x + 1.0f) * static_cast<float>(viewport.Width) * 0.5f;
			vertices[i].y = static_cast<float>(viewport.Y) + (1.0f - position.y) * static_cast<float>(viewport.Height) * 0.5f;
			vertices[i].z = position.z;
		}
		return true;
	}

	void LogIntegration(const char* message)
	{
		char path[MAX_PATH];
		FILE* file = NULL;
		const DWORD length = GetEnvironmentVariableA("BASICENGINE_RENDERER_LOG", path, MAX_PATH);
		if (length == 0 || length >= MAX_PATH) return;
		for (int attempt = 0; attempt < 10 && file == NULL; ++attempt)
		{
			if (fopen_s(&file, path, "a") == 0 && file != NULL) break;
			file = NULL;
			if (attempt < 9) Sleep(10);
		}
		if (file == NULL) return;
		fprintf(file, "%s\n", message);
		fclose(file);
	}

	bool WriteRendererCaptureBMP(const char* path, const std::vector<uint8_t>& rgba, uint32_t width, uint32_t height)
	{
		if (path == NULL || path[0] == 0 || width == 0 || height == 0 ||
			static_cast<uint64_t>(width) * height > (UINT32_MAX - 54) / 4 ||
			rgba.size() != static_cast<size_t>(width) * height * 4) return false;
		std::vector<uint8_t> header(54, 0);
		header[0] = 'B'; header[1] = 'M';
		const uint32_t pixelBytes = width * height * 4;
		const uint32_t fileBytes = pixelBytes + 54;
		auto write32 = [&header](size_t offset, uint32_t value)
		{
			header[offset] = static_cast<uint8_t>(value);
			header[offset + 1] = static_cast<uint8_t>(value >> 8);
			header[offset + 2] = static_cast<uint8_t>(value >> 16);
			header[offset + 3] = static_cast<uint8_t>(value >> 24);
		};
		auto write16 = [&header](size_t offset, uint16_t value)
		{
			header[offset] = static_cast<uint8_t>(value);
			header[offset + 1] = static_cast<uint8_t>(value >> 8);
		};
		write32(2, fileBytes); write32(10, 54); write32(14, 40);
		write32(18, width); write32(22, height); write16(26, 1); write16(28, 32);
		write32(34, pixelBytes);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		if (!file) return false;
		file.write(reinterpret_cast<const char*>(&header[0]), static_cast<std::streamsize>(header.size()));
		for (uint32_t y = 0; y < height; ++y)
		{
			const size_t rowStart = static_cast<size_t>(height - 1 - y) * width * 4;
			for (uint32_t x = 0; x < width; ++x)
			{
				const uint8_t bgra[4] = { rgba[rowStart + x * 4 + 2], rgba[rowStart + x * 4 + 1],
					rgba[rowStart + x * 4], rgba[rowStart + x * 4 + 3] };
				file.write(reinterpret_cast<const char*>(bgra), sizeof(bgra));
			}
		}
		return file.good();
	}

	BOOL CaptureInterfaceRendererCommand(void* context, int layer, int primitiveType,
		const void* vertices, uint32 vertexCount, int textureType, int textureHandle, void* nativeTexture,
		int blendType, BOOL linearFiltering, BOOL wrapAddress)
	{
		if (context == NULL || vertices == NULL || vertexCount == 0 ||
			(primitiveType != INTERFACE_RENDERER_TRIANGLE_LIST && primitiveType != INTERFACE_RENDERER_LINE_LIST)) return FALSE;
		if ((primitiveType == INTERFACE_RENDERER_TRIANGLE_LIST && vertexCount % 3 != 0) ||
			(primitiveType == INTERFACE_RENDERER_LINE_LIST && vertexCount % 2 != 0)) return FALSE;
		RendererTextureHandle texture = {};
		if (textureType == INTERFACE_RENDERER_FONT_TEXTURE)
		{
			if (primitiveType != INTERFACE_RENDERER_TRIANGLE_LIST || textureHandle < 0 || textureHandle >= 16 || nativeTexture == NULL ||
				g_pRenderer == NULL || vertexCount % 6 != 0) return FALSE;
			const InterfaceRendererFontAtlas* atlas = static_cast<const InterfaceRendererFontAtlas*>(nativeTexture);
			if (atlas->pCoverage == NULL || atlas->nWidth <= 0 || atlas->nHeight <= 0 || atlas->ulGeneration == 0) return FALSE;
			InterfaceFontTextureCache& cache = g_axInterfaceFontTextures[textureHandle];
			if (cache.hTexture.eBackend == g_pRenderer->GetBackendType() &&
				(cache.ulGeneration != atlas->ulGeneration || cache.nWidth != atlas->nWidth || cache.nHeight != atlas->nHeight))
			{
				g_pRenderer->DestroyTexture(cache.hTexture);
				cache = {};
			}
			if (cache.hTexture.eBackend != g_pRenderer->GetBackendType())
			{
				const uint64_t pixelCount = static_cast<uint64_t>(atlas->nWidth) * static_cast<uint64_t>(atlas->nHeight);
				if (pixelCount == 0 || pixelCount > (UINT64_MAX / 4) ||
					pixelCount > static_cast<uint64_t>(static_cast<size_t>(-1)) / 4) return FALSE;
				std::vector<uint8_t> rgba(static_cast<size_t>(pixelCount * 4));
				for (uint64_t i = 0; i < pixelCount; ++i)
				{
				rgba[static_cast<size_t>(i * 4)] = 255;
				rgba[static_cast<size_t>(i * 4 + 1)] = 255;
				rgba[static_cast<size_t>(i * 4 + 2)] = 255;
				rgba[static_cast<size_t>(i * 4 + 3)] = atlas->pCoverage[i];
				}
				RendererTextureCreateInfo createInfo = {};
				createInfo.ulWidth = static_cast<uint32_t>(atlas->nWidth);
				createInfo.ulHeight = static_cast<uint32_t>(atlas->nHeight);
				createInfo.ullInitialDataSizeBytes = pixelCount * 4;
				createInfo.pInitialData = rgba.data();
				if (!g_pRenderer->CreateTexture(createInfo, &cache.hTexture)) return FALSE;
				cache.ulGeneration = atlas->ulGeneration;
				cache.nWidth = atlas->nWidth;
				cache.nHeight = atlas->nHeight;
			}
			texture = cache.hTexture;
			g_ulCapturedFontVertices += vertexCount;
		}
		else if (textureType == INTERFACE_RENDERER_INTERFACE_TEXTURE)
		{
			if (primitiveType != INTERFACE_RENDERER_TRIANGLE_LIST || !ResolveInterfaceTexture(nativeTexture, &texture)) return FALSE;
			g_ulCapturedOverlayVertices += vertexCount;
		}
		else if (textureType == INTERFACE_RENDERER_SURFACE_TEXTURE)
		{
			if (primitiveType != INTERFACE_RENDERER_TRIANGLE_LIST ||
				!ResolveInterfaceSurface(static_cast<IGRAPHICSSURFACE*>(nativeTexture), nativeTexture, &texture)) return FALSE;
			g_ulCapturedJpegVertices += vertexCount;
		}
		else if (textureType != INTERFACE_RENDERER_NO_TEXTURE) return FALSE;
		InterfaceDrawCommand command = {};
		command.nLayer = layer;
		command.nPrimitiveType = primitiveType;
		command.nBlendType = blendType;
		command.hTexture = texture;
		command.bTextured = textureType == INTERFACE_RENDERER_FONT_TEXTURE ||
			textureType == INTERFACE_RENDERER_INTERFACE_TEXTURE || textureType == INTERFACE_RENDERER_SURFACE_TEXTURE;
		command.bLinearFiltering = linearFiltering != FALSE;
		command.bWrapAddress = wrapAddress != FALSE;
		command.vertices.resize(vertexCount);
		std::memcpy(command.vertices.data(), vertices, static_cast<size_t>(vertexCount) * sizeof(InterfaceDrawVertex));
		if (textureType != INTERFACE_RENDERER_SURFACE_TEXTURE &&
			!TransformInterfaceVerticesToScreen(command.vertices.data(), vertexCount)) return FALSE;
		if (textureType != INTERFACE_RENDERER_SURFACE_TEXTURE) g_ulCapturedTransformedVertices += vertexCount;
		static_cast<std::vector<InterfaceDrawCommand>*>(context)->push_back(std::move(command));
		return TRUE;
	}

	bool QueueInterfaceSmokeCommands(bool bCaptureForRenderer);

	bool CaptureInterfaceFrame()
	{
		InterfaceInstance* interfaceInstance = InterfaceInstanceMain();
		if (interfaceInstance == NULL)
		{
			LogIntegration("Interface smoke fixture has no Interface instance");
			return false;
		}
		if (InterfaceNewFrame(0x00000000) < 0) return false;
		const bool queued = QueueInterfaceSmokeCommands(true);
		InterfaceBeginRender();
		InterfaceDraw();
		InterfaceEndRender();
		if (!queued) LogIntegration("Interface smoke command queue failed");
		else if (interfaceInstance->DidRendererSubmitFail()) LogIntegration("Interface renderer callback reported failure");
		else if (g_axInterfaceDrawCommands.empty()) LogIntegration("Interface renderer callback captured no commands");
		for (std::unordered_map<void*, InterfaceTextureCacheEntry>::iterator it = g_axInterfaceTextures.begin();
			it != g_axInterfaceTextures.end(); )
		{
			if (it->second.ulLastSeenFrame != g_ulInterfaceCaptureFrame)
			{
				if (g_pRenderer != NULL) g_pRenderer->DestroyTexture(it->second.hTexture);
				it = g_axInterfaceTextures.erase(it);
			}
			else ++it;
		}
		return queued && !interfaceInstance->DidRendererSubmitFail() && !g_axInterfaceDrawCommands.empty();
	}

	bool QueueInterfaceSmokeCommands(bool bCaptureForRenderer)
	{
		InterfaceInstance* interfaceInstance = InterfaceInstanceMain();
		if (interfaceInstance == NULL)
		{
			LogIntegration("Interface smoke queue has no Interface instance");
			return false;
		}
		g_axInterfaceDrawCommands.clear();
		g_ulCapturedFontVertices = 0;
		g_ulCapturedOverlayVertices = 0;
		g_ulCapturedJpegVertices = 0;
		g_ulCapturedTransformedVertices = 0;
		if (bCaptureForRenderer)
		{
			++g_ulInterfaceCaptureFrame;
			if (g_ulInterfaceCaptureFrame == 0) ++g_ulInterfaceCaptureFrame;
			interfaceInstance->SetRendererSubmitCallback(CaptureInterfaceRendererCommand, &g_axInterfaceDrawCommands);
		}
		else
		{
			interfaceInstance->SetRendererSubmitCallback(NULL, NULL);
		}
		if (!InterfaceFontIsLoaded(0))
		{
			LogIntegration("Interface smoke fixture font 0 is not loaded");
			return false;
		}
		if (g_nInterfaceSmokeTexture == NOTFOUND)
		{
			std::vector<unsigned char> bitmap(54 + 4 * 4 * 3, 0);
			bitmap[0] = 'B'; bitmap[1] = 'M';
			auto write16 = [&bitmap](size_t offset, uint16_t value)
			{
				bitmap[offset] = static_cast<unsigned char>(value);
				bitmap[offset + 1] = static_cast<unsigned char>(value >> 8);
			};
			auto write32 = [&bitmap](size_t offset, uint32_t value)
			{
				bitmap[offset] = static_cast<unsigned char>(value);
				bitmap[offset + 1] = static_cast<unsigned char>(value >> 8);
				bitmap[offset + 2] = static_cast<unsigned char>(value >> 16);
				bitmap[offset + 3] = static_cast<unsigned char>(value >> 24);
			};
			write32(2, static_cast<uint32_t>(bitmap.size()));
			write32(10, 54);
			write32(14, 40);
			write32(18, 4);
			write32(22, 4);
			write16(26, 1);
			write16(28, 24);
			write32(34, 4 * 4 * 3);
			for (int y = 0; y < 4; ++y)
			{
				unsigned char* row = bitmap.data() + 54 + y * 12;
				for (int x = 0; x < 4; ++x)
				{
					const bool blueCell = ((x + y) & 1) != 0;
					row[x * 3] = blueCell ? 0xF4 : 0x2E;
					row[x * 3 + 1] = 0xA8;
					row[x * 3 + 2] = blueCell ? 0x35 : 0xFF;
				}
			}
			g_nInterfaceSmokeTexture = InterfaceGetTextureFromFileInMem("RendererParityChecker.bmp", bitmap.data(),
				static_cast<int>(bitmap.size()), 0x1);
			if (g_nInterfaceSmokeTexture == NOTFOUND)
			{
				LogIntegration("Interface smoke texture load failed");
				return false;
			}
		}
		const int textureOverlay = InterfaceCreateNewTexturedOverlay(1, g_nInterfaceSmokeTexture);
		if (textureOverlay == NOTFOUND)
		{
			LogIntegration("Interface smoke overlay creation failed");
			return false;
		}
		InterfaceOverlayRenderType(textureOverlay, RENDER_TYPE_NORMAL_NOCLAMP);
		InterfaceTexturedRect(textureOverlay, 176, 20, 40, 40, 0xFFFFFFFF, 0.0f, 0.0f, 1.0f, 1.0f);
		if (g_pInterfaceSmokeSurface == NULL)
		{
			if (mpLegacyInterfaceD3DDeviceSingleton == NULL || FAILED(mpLegacyInterfaceD3DDeviceSingleton->CreateOffscreenPlainSurface(
				4, 4, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_pInterfaceSmokeSurface, NULL)))
			{
				LogIntegration("Interface smoke JPEG surface creation failed");
				return false;
			}
			D3DLOCKED_RECT locked = {};
			if (FAILED(g_pInterfaceSmokeSurface->LockRect(&locked, NULL, 0)) || locked.pBits == NULL)
			{
				LogIntegration("Interface smoke JPEG surface lock failed");
				return false;
			}
			for (int y = 0; y < 4; ++y)
			{
				uint32_t* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(locked.pBits) + y * locked.Pitch);
				for (int x = 0; x < 4; ++x) row[x] = ((x ^ y) & 1) ? 0xFF62DB91 : 0xFFE75B79;
			}
			g_pInterfaceSmokeSurface->UnlockRect();
		}
		DrawJpegDirect(1, g_pInterfaceSmokeSurface, 220, 20, 32, 32, RENDER_TYPE_NORMAL);
		InterfaceShadedRect(0, 16, 16, 248, 32, 0xCC101A2B, 0xCC101A2B, 0xCC18263A, 0xCC18263A);
		InterfaceRect(0, 24, 24, 168, 4, 0xFF34B7F1);
		InterfaceRect(0, 200, 22, 12, 12, 0xFF55D889);
		InterfaceLine(1, 24, 40, 256, 40, 0xFF6E839F, 0xFF6E839F);
		InterfaceTxt(0, 24, 48, 0xFFFFFFFF, 0, "Engine Interface parity text");
		return true;
	}

	uint32_t ConvertInterfaceColor(uint32_t argb)
	{
		return (((argb >> 16) & 0xff) << 24) | (((argb >> 8) & 0xff) << 16) |
			((argb & 0xff) << 8) | ((argb >> 24) & 0xff);
	}

	bool AppendInterfaceDrawCommands()
	{
		for (size_t commandIndex = 0; commandIndex < g_axInterfaceDrawCommands.size(); ++commandIndex)
		{
			const InterfaceDrawCommand& command = g_axInterfaceDrawCommands[commandIndex];
			if (command.bTextured)
			{
				const RendererTextureFilter filter = command.bLinearFiltering ? RENDERER_TEXTURE_FILTER_LINEAR : RENDERER_TEXTURE_FILTER_POINT;
				for (size_t i = 0; i + 2 < command.vertices.size(); i += 3)
				{
					const InterfaceDrawVertex& a = command.vertices[i];
					const InterfaceDrawVertex& b = command.vertices[i + 1];
					const InterfaceDrawVertex& c = command.vertices[i + 2];
					if (!g_xUIDrawBatch.AddTexturedTriangle(a.x, a.y, ConvertInterfaceColor(a.color), a.u, a.v,
						b.x, b.y, ConvertInterfaceColor(b.color), b.u, b.v,
						c.x, c.y, ConvertInterfaceColor(c.color), c.u, c.v, command.hTexture,
						(command.nBlendType == INTERFACE_RENDERER_BLEND_OPAQUE ? RENDERER_BLEND_OPAQUE :
						 command.nBlendType == INTERFACE_RENDERER_BLEND_ADDITIVE ? RENDERER_BLEND_ADDITIVE :
						 command.nBlendType == INTERFACE_RENDERER_BLEND_SUBTRACTIVE ? RENDERER_BLEND_SUBTRACTIVE_COLOR :
						 command.nBlendType == INTERFACE_RENDERER_BLEND_SUBTRACTIVE_ALPHA ? RENDERER_BLEND_SUBTRACTIVE_ALPHA :
						 command.nBlendType == INTERFACE_RENDERER_BLEND_COLOR ? RENDERER_BLEND_COLOR :
						 command.nBlendType == INTERFACE_RENDERER_BLEND_ADDITIVE_COLOR ? RENDERER_BLEND_ADDITIVE_COLOR :
						 command.nBlendType == INTERFACE_RENDERER_BLEND_SUBTRACTIVE_COLOR ? RENDERER_BLEND_SUBTRACTIVE_COLOR :
						 RENDERER_BLEND_ALPHA), filter,
						command.bWrapAddress ? RENDERER_TEXTURE_ADDRESS_WRAP : RENDERER_TEXTURE_ADDRESS_CLAMP)) return false;
				}
				continue;
			}
			const RendererBlendMode blend = command.nBlendType == INTERFACE_RENDERER_BLEND_OPAQUE ? RENDERER_BLEND_OPAQUE :
				command.nBlendType == INTERFACE_RENDERER_BLEND_ADDITIVE ? RENDERER_BLEND_ADDITIVE :
				command.nBlendType == INTERFACE_RENDERER_BLEND_SUBTRACTIVE ? RENDERER_BLEND_SUBTRACTIVE_COLOR :
				command.nBlendType == INTERFACE_RENDERER_BLEND_SUBTRACTIVE_ALPHA ? RENDERER_BLEND_SUBTRACTIVE_ALPHA :
				command.nBlendType == INTERFACE_RENDERER_BLEND_COLOR ? RENDERER_BLEND_COLOR :
				command.nBlendType == INTERFACE_RENDERER_BLEND_ADDITIVE_COLOR ? RENDERER_BLEND_ADDITIVE_COLOR :
				command.nBlendType == INTERFACE_RENDERER_BLEND_SUBTRACTIVE_COLOR ? RENDERER_BLEND_SUBTRACTIVE_COLOR :
				RENDERER_BLEND_ALPHA;
			if (command.nPrimitiveType == INTERFACE_RENDERER_LINE_LIST)
			{
				for (size_t i = 0; i + 1 < command.vertices.size(); i += 2)
				{
					const InterfaceDrawVertex& a = command.vertices[i];
					const InterfaceDrawVertex& b = command.vertices[i + 1];
					if (!g_xUIDrawBatch.AddLine(a.x, a.y, ConvertInterfaceColor(a.color), b.x, b.y,
						ConvertInterfaceColor(b.color), blend)) return false;
				}
			}
			else
			{
				if (command.vertices.size() % 3 != 0) return false;
				for (size_t i = 0; i + 2 < command.vertices.size(); i += 3)
				{
					const InterfaceDrawVertex& a = command.vertices[i];
					const InterfaceDrawVertex& b = command.vertices[i + 1];
					const InterfaceDrawVertex& c = command.vertices[i + 2];
					if (!g_xUIDrawBatch.AddTriangle(a.x, a.y, ConvertInterfaceColor(a.color), b.x, b.y,
						ConvertInterfaceColor(b.color), c.x, c.y, ConvertInterfaceColor(c.color), blend)) return false;
				}
			}
		}
		return true;
	}

	void LogEngineDebug(const char* message)
	{
		LogIntegration(message);
	}
	bool ReadFile(const char* path, std::vector<unsigned char>* bytes)
	{
		if (path == NULL || bytes == NULL) return false;
		FILE* file = NULL;
		if (fopen_s(&file, path, "rb") != 0 || file == NULL) return false;
		if (fseek(file, 0, SEEK_END) != 0)
		{
			fclose(file);
			return false;
		}
		const long size = ftell(file);
		if (size <= 0 || fseek(file, 0, SEEK_SET) != 0)
		{
			fclose(file);
			return false;
		}
		std::vector<unsigned char> data(static_cast<size_t>(size));
		const bool success = fread(&data[0], 1, data.size(), file) == data.size();
		fclose(file);
		if (!success) return false;
		bytes->swap(data);
		return true;
	}

	bool ReadArchiveFile(int archiveHandle, const char* path, std::vector<unsigned char>* bytes)
	{
		if (archiveHandle <= 0 || path == NULL || bytes == NULL) return false;
		Archive* pArchive = ArchiveGetFromHandle(archiveHandle);
		if (pArchive == NULL) return false;
		const int fileHandle = pArchive->OpenFile(path);
		if (fileHandle <= 0) return false;
		const int fileSize = pArchive->GetFileSize(fileHandle);
		if (fileSize <= 0)
		{
			pArchive->CloseFile(fileHandle);
			return false;
		}
		std::vector<unsigned char> data(static_cast<size_t>(fileSize));
		const int bytesRead = pArchive->ReadFile(fileHandle, &data[0], fileSize);
		pArchive->CloseFile(fileHandle);
		if (bytesRead != fileSize) return false;
		bytes->swap(data);
		return true;
	}

	bool ReadTextureFile(void* context, const char* path, std::vector<unsigned char>* bytes)
	{
		if (ReadFile(path, bytes)) return true;
		if (path == NULL) return false;
		char modelRelativePath[MAX_PATH];
		if (g_szModelDirectory[0] != 0)
		{
			const int count = _snprintf_s(modelRelativePath, sizeof(modelRelativePath), _TRUNCATE,
				"%s\\%s", g_szModelDirectory, path);
			if (count > 0 && ReadFile(modelRelativePath, bytes)) return true;
		}
		const int archiveHandle = context != NULL ? *static_cast<int*>(context) : NOTFOUND;
		if (ReadArchiveFile(archiveHandle, path, bytes))
		{
			char message[MAX_PATH + 64];
			_snprintf_s(message, sizeof(message), _TRUNCATE, "Read texture from archive: %s", path);
			LogIntegration(message);
			return true;
		}
		if (g_szModelDirectory[0] != 0 && ReadArchiveFile(archiveHandle, modelRelativePath, bytes))
		{
			char message[MAX_PATH + 64];
			_snprintf_s(message, sizeof(message), _TRUNCATE, "Read model-relative texture from archive: %s", modelRelativePath);
			LogIntegration(message);
			return true;
		}
		return false;
	}

	bool ReadArchiveTextureFileOnly(void* context, const char* path, std::vector<unsigned char>* bytes)
	{
		const int archiveHandle = context != NULL ? *static_cast<int*>(context) : NOTFOUND;
		if (!ReadArchiveFile(archiveHandle, path, bytes)) return false;
		char message[MAX_PATH + 64];
		_snprintf_s(message, sizeof(message), _TRUNCATE, "Read texture from archive: %s", path);
		LogIntegration(message);
		return true;
	}

	bool ExerciseArchiveTextureLookup()
	{
		if (g_nTextureArchiveHandle <= 0 || g_pRenderer == NULL) return false;
		Archive* archive = ArchiveGetFromHandle(g_nTextureArchiveHandle);
		if (archive == NULL) return false;
		for (int i = 0; i < archive->GetNumFiles(); ++i)
		{
			int fileSize = 0;
			int fileOffset = 0;
			const char* filename = archive->GetFileName(i, &fileSize, &fileOffset);
			if (filename == NULL || fileSize <= 0) continue;
			const char* extension = strrchr(filename, '.');
			if (extension == NULL || (_stricmp(extension, ".png") != 0 && _stricmp(extension, ".jpg") != 0 &&
				_stricmp(extension, ".jpeg") != 0 && _stricmp(extension, ".bmp") != 0 &&
				_stricmp(extension, ".tif") != 0 && _stricmp(extension, ".tiff") != 0)) continue;

			uint32_t width = 0;
			uint32_t height = 0;
			std::vector<unsigned char> pixels;
			g_xImageDecoder.SetFileReadCallback(ReadArchiveTextureFileOnly, &g_nTextureArchiveHandle);
			const bool decoded = g_xImageDecoder.DecodeRGBA8(NULL, 0, filename, &width, &height, &pixels);
			g_xImageDecoder.SetFileReadCallback(ReadTextureFile, &g_nTextureArchiveHandle);
			if (!decoded || width == 0 || height == 0 || pixels.size() != static_cast<uint64_t>(width) * height * 4) continue;
			RendererTextureCreateInfo textureInfo = {};
			textureInfo.ulWidth = width;
			textureInfo.ulHeight = height;
			textureInfo.ullInitialDataSizeBytes = pixels.size();
			textureInfo.pInitialData = pixels.data();
			RendererTextureHandle texture = {};
			if (!g_pRenderer->CreateTexture(textureInfo, &texture)) continue;
			g_pRenderer->DestroyTexture(texture);
			char message[MAX_PATH + 96];
			_snprintf_s(message, sizeof(message), _TRUNCATE,
				"Archive texture decoded and uploaded: %s (%u x %u)", filename, width, height);
			LogIntegration(message);
			strncpy_s(g_szArchiveTextureFixture, filename, _TRUNCATE);
			return true;
		}
		g_xImageDecoder.SetFileReadCallback(ReadTextureFile, &g_nTextureArchiveHandle);
		return false;
	}

	bool BindArchiveTextureToModelMaterial(int modelHandle)
	{
		if (modelHandle < 0 || modelHandle >= MAX_MODELS_LOADED || g_szArchiveTextureFixture[0] == 0) return false;
		MODEL_RENDER_DATA* model = &maxModelRenderData[modelHandle];
		for (ModelMaterialData* material = model->pMaterialData; material != NULL; material = material->GetNext())
		{
			for (int channel = 0; channel < MAX_NUM_TEX_CHANNELS; ++channel)
			{
				int sourceSize = 0;
				byte* sourceData = material->GetSourceData(channel, &sourceSize);
				const char* filename = material->GetFilename(channel);
				if (material->GetTexture(channel) != NOTFOUND || (sourceData != NULL && sourceSize > 0) ||
					(filename != NULL && filename[0] != 0)) continue;
				material->SetFilename(channel, g_szArchiveTextureFixture);
				RendererTextureHandle rendererTexture = {};
				EngineRendererTextureResolver* resolver = g_xAssetBridge.GetTextureResolver();
				if (resolver == NULL || !resolver->ResolveMaterialTexture(material, channel, false, &rendererTexture)) return false;
				char message[MAX_PATH + 128];
				_snprintf_s(message, sizeof(message), _TRUNCATE,
					"Archive texture bound to model material channel %d (renderer texture %u)", channel, rendererTexture.ulIndex);
				LogIntegration(message);
				return true;
			}
		}
		return false;
	}

	bool BindExternalFilesystemTextureToModelMaterial(int modelHandle, const char* filename)
	{
		if (modelHandle < 0 || modelHandle >= MAX_MODELS_LOADED || filename == NULL || filename[0] == 0 ||
			GetFileAttributesA(filename) == INVALID_FILE_ATTRIBUTES) return false;
		MODEL_RENDER_DATA* model = &maxModelRenderData[modelHandle];
		for (ModelMaterialData* material = model->pMaterialData; material != NULL; material = material->GetNext())
		{
			for (int channel = 0; channel < MAX_NUM_TEX_CHANNELS; ++channel)
			{
				int sourceSize = 0;
				byte* sourceData = material->GetSourceData(channel, &sourceSize);
				const char* currentFilename = material->GetFilename(channel);
				if (material->GetTexture(channel) != NOTFOUND || (sourceData != NULL && sourceSize > 0) ||
					(currentFilename != NULL && currentFilename[0] != 0)) continue;
				material->SetFilename(channel, filename);
				RendererTextureHandle rendererTexture = {};
				EngineRendererTextureResolver* resolver = g_xAssetBridge.GetTextureResolver();
				if (resolver == NULL || !resolver->ResolveMaterialTexture(material, channel, false, &rendererTexture)) return false;
				char message[MAX_PATH + 128];
				_snprintf_s(message, sizeof(message), _TRUNCATE,
					"External texture decoded and uploaded: %s", filename);
				LogIntegration(message);
				_snprintf_s(message, sizeof(message), _TRUNCATE,
					"External filesystem texture bound to model material channel %d (renderer texture %u)",
					channel, rendererTexture.ulIndex);
				LogIntegration(message);
				return true;
			}
		}
		return false;
	}

	bool DrawLegacyModelRenderQueue(const EngineRendererSceneModelDraw* draws, uint32_t drawCount,
		bool shadowPass, EngineRendererSceneDrawStats* stats)
	{
		if (!g_bLegacyModelRenderFixtureActive)
			return g_xSceneAdapter.DrawModels(draws, drawCount, shadowPass, stats);
		if (draws == NULL || drawCount == 0) return false;
		const bool dynamicAttachedCount = g_bLegacyModelAttachmentQueueFixtureActive ||
			g_bLegacyWheelsOnlyFixtureActive;
		const uint32_t expectedDrawCount = dynamicAttachedCount ?
			ENGINE_RENDERER_LEGACY_MODEL_DRAW_COUNT_ANY : drawCount;
		if (!g_xLegacyModelQueue.BeginPass(shadowPass, expectedDrawCount)) return false;
		ModelRenderingSetShadowPass(shadowPass ? TRUE : FALSE);
		for (uint32_t i = 0; i < drawCount; ++i)
		{
			EngineRendererBasicMaterialDrawContext* context =
				static_cast<EngineRendererBasicMaterialDrawContext*>(draws[i].pDrawContext);
			if (context == NULL || context->pWorld == NULL ||
				!g_xLegacyModelQueue.SetDrawContext(context, draws[i].pCameraPosition))
			{
				ModelRenderingSetShadowPass(FALSE);
				g_xLegacyModelQueue.CancelPass();
				return false;
			}
			EngineSetWorldMatrix(context->pWorld);
			const uint32_t renderFlags = g_bLegacyWheelsOnlyFixtureActive ? RENDER_FLAGS_WHEELS_ONLY :
				(g_bLegacyModelAttachmentQueueFixtureActive ? RENDER_FLAGS_NO_EFFECTS : RENDER_FLAGS_NO_SUBMODELS);
			const uint32_t selectedRenderFlags = g_bLegacyMaterialOnlyFixtureActive ?
				(renderFlags | RENDER_FLAGS_MATERIAL1_ONLY) : renderFlags;
			const uint32_t shadowcastRenderFlags = g_bLegacyForceShadowcastFixtureActive ?
				(selectedRenderFlags | RENDER_FLAGS_FORCE_SHADOWCAST) : selectedRenderFlags;
			const uint32_t finalRenderFlags = g_bLegacyShadowPassFlagFixtureActive ?
				(shadowcastRenderFlags | RENDER_FLAGS_SHADOW_PASS) : shadowcastRenderFlags;
			const uint32_t lightingRenderFlags = g_bLegacyLightingOverrideFixtureActive ?
				(finalRenderFlags | RENDER_FLAGS_LIGHTING_OVERRIDE) : finalRenderFlags;
			MODEL_RENDER_DATA* modelData = &maxModelRenderData[draws[i].nModelHandle];
			const BYTE originalNoLighting = modelData->xGlobalProperties.bNoLighting;
			if (g_bLegacyNoLightingFixtureActive) modelData->xGlobalProperties.bNoLighting = 1;
			ModelRender(draws[i].nModelHandle, NULL, NULL, lightingRenderFlags);
			modelData->xGlobalProperties.bNoLighting = originalNoLighting;
			if (g_xLegacyModelQueue.HasFailed()) break;
		}
		ModelRenderingSetShadowPass(FALSE);
		uint32_t submittedDrawCount = 0;
		if (g_xLegacyModelQueue.HasFailed() || !g_xLegacyModelQueue.EndPass(stats, &submittedDrawCount) ||
			(g_bLegacyModelAttachmentQueueFixtureActive && submittedDrawCount <= drawCount) ||
			(g_bLegacyWheelsOnlyFixtureActive && submittedDrawCount == 0))
		{
			g_xLegacyModelQueue.CancelPass();
			return false;
		}
		if (g_bLegacyModelAttachmentQueueFixtureActive && !shadowPass && !g_bLegacyModelAttachmentQueueLogged)
		{
			char message[128];
			_snprintf_s(message, sizeof(message), _TRUNCATE,
				"Legacy attached ModelRender submissions verified: %u", submittedDrawCount);
			LogIntegration(message);
			g_bLegacyModelAttachmentQueueLogged = true;
		}
		if (g_bLegacyMaterialOnlyFixtureActive && !shadowPass && !g_bLegacyMaterialOnlyFixtureLogged)
		{
			if (stats == NULL || stats->ulOpaqueSubsetCount + stats->ulTransparentSubsetCount != drawCount) return false;
			LogIntegration("Legacy material-only subset flag verified");
			g_bLegacyMaterialOnlyFixtureLogged = true;
		}
		if (g_bLegacyWheelsOnlyFixtureActive && !shadowPass && !g_bLegacyWheelsOnlyFixtureLogged)
		{
			char message[128];
			_snprintf_s(message, sizeof(message), _TRUNCATE,
				"Legacy WHEELS_ONLY attached submissions verified: %u", submittedDrawCount);
			LogIntegration(message);
			g_bLegacyWheelsOnlyFixtureLogged = true;
		}
		if (g_bLegacyForceShadowcastFixtureActive && !shadowPass && !g_bLegacyForceShadowcastFixtureLogged)
		{
			LogIntegration("Legacy FORCE_SHADOWCAST flag preserved in renderer submission");
			g_bLegacyForceShadowcastFixtureLogged = true;
		}
		if (g_bLegacyShadowPassFlagFixtureActive && !shadowPass && !g_bLegacyShadowPassFlagFixtureLogged)
		{
			LogIntegration("Legacy SHADOW_PASS flag accepted by renderer queue");
			g_bLegacyShadowPassFlagFixtureLogged = true;
		}
		if (g_bLegacyNoLightingFixtureActive && !shadowPass && !g_bLegacyNoLightingFixtureLogged)
		{
			char message[128];
			_snprintf_s(message, sizeof(message), _TRUNCATE,
				"Legacy no-lighting fixture submitted, LIGHTING_OVERRIDE=%d",
				g_bLegacyLightingOverrideFixtureActive ? 1 : 0);
			LogIntegration(message);
			g_bLegacyNoLightingFixtureLogged = true;
		}
		if (shadowPass && !g_bLegacyShadowQueueLogged)
		{
			LogIntegration("Legacy Engine ModelRender calls submitted in shadow pass");
			g_bLegacyShadowQueueLogged = true;
		}
		if (!shadowPass && !g_bLegacyMainQueueLogged)
		{
			LogIntegration("Legacy Engine ModelRender calls submitted in main pass");
			g_bLegacyMainQueueLogged = true;
		}
		return true;
	}

	void MountRendererTextureArchiveFromEnvironment()
	{
		char archivePath[MAX_PATH];
		const DWORD length = GetEnvironmentVariableA("BASICENGINE_RENDERER_ARCHIVE", archivePath, MAX_PATH);
		if (length == 0 || length >= MAX_PATH) return;
		g_nTextureArchiveHandle = ArchiveMount(archivePath);
		char message[MAX_PATH + 64];
		_snprintf_s(message, sizeof(message), _TRUNCATE, "Renderer texture archive %s: %s (handle %d)",
			archivePath, g_nTextureArchiveHandle > 0 ? "mounted" : "unavailable", g_nTextureArchiveHandle);
		LogIntegration(message);
	}

	void SetModelDirectory(const char* modelPath)
	{
		g_szModelDirectory[0] = 0;
		if (modelPath == NULL) return;
		strncpy_s(g_szModelDirectory, modelPath, _TRUNCATE);
		char* backslash = strrchr(g_szModelDirectory, '\\');
		char* slash = strrchr(g_szModelDirectory, '/');
		char* separator = backslash;
		if (slash != NULL && (separator == NULL || slash > separator)) separator = slash;
		if (separator == NULL) g_szModelDirectory[0] = 0;
		else *separator = 0;
	}

	bool LoadShader(const char* filename, std::vector<unsigned char>* bytes)
	{
		char path[MAX_PATH];
		char shaderDirectory[MAX_PATH];
		DWORD directoryLength = GetEnvironmentVariableA("BASICENGINE_RENDERER_SHADER_DIR", shaderDirectory, MAX_PATH);
		if (directoryLength == 0 || directoryLength >= MAX_PATH)
		{
			strncpy_s(shaderDirectory, BASICENGINE_RENDERER_SHADER_DIR, _TRUNCATE);
		}
		const int count = _snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\%s", shaderDirectory, filename);
		return count > 0 && ReadFile(path, bytes);
	}

	void IdentityMatrix(ENGINEMATRIX* matrix)
	{
		std::memset(matrix, 0, sizeof(*matrix));
		matrix->_11 = matrix->_22 = matrix->_33 = matrix->_44 = 1.0f;
	}

	bool RendererKeyframePoseChanged()
	{
		const int modelHandle = g_xLoadedModel.GetHandle();
		if ((!g_bKeyframeAnimationFixtureActive && !g_bSkinnedAnimationFixtureActive) ||
			g_bAnimatedPoseFrameLogged || modelHandle < 0 ||
			g_axInitialKeyframePositions.empty()) return false;
		CUSTOMVERTEX* vertices = ModelLockVertexBuffer(modelHandle);
		if (vertices == NULL) return false;
		bool changed = false;
		for (size_t i = 0; i < g_axInitialKeyframePositions.size(); ++i)
		{
			const float dx = vertices[i].position.x - g_axInitialKeyframePositions[i].x;
			const float dy = vertices[i].position.y - g_axInitialKeyframePositions[i].y;
			const float dz = vertices[i].position.z - g_axInitialKeyframePositions[i].z;
			if (dx * dx + dy * dy + dz * dz > 0.00000001f)
			{
				changed = true;
				break;
			}
		}
		ModelUnlockVertexBuffer(modelHandle);
		return changed;
	}

	void BuildLightViewProjection(ENGINEMATRIX* lightViewProjection)
	{
		const float* lightDirection = g_xEngineSceneState.GetLightDirection();
		if (lightDirection == NULL) return;
		const float directionLength = sqrtf(lightDirection[0] * lightDirection[0] +
			lightDirection[1] * lightDirection[1] + lightDirection[2] * lightDirection[2]);
		const float direction[3] = {
			lightDirection[0] / directionLength,
			lightDirection[1] / directionLength,
			lightDirection[2] / directionLength
		};
		const float eye[3] = { -direction[0] * 40.0f, -direction[1] * 40.0f, -direction[2] * 40.0f };
		const float up[3] = { 0.0f, 0.0f, 1.0f };
		float x[3] = { up[1] * direction[2] - up[2] * direction[1],
			up[2] * direction[0] - up[0] * direction[2], up[0] * direction[1] - up[1] * direction[0] };
		const float xLength = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
		for (int i = 0; i < 3; ++i) x[i] /= xLength;
		const float y[3] = {
			direction[1] * x[2] - direction[2] * x[1],
			direction[2] * x[0] - direction[0] * x[2],
			direction[0] * x[1] - direction[1] * x[0]
		};

		ENGINEMATRIX lightView, lightProjection;
		IdentityMatrix(&lightView);
		lightView._11 = x[0]; lightView._12 = y[0]; lightView._13 = direction[0];
		lightView._21 = x[1]; lightView._22 = y[1]; lightView._23 = direction[1];
		lightView._31 = x[2]; lightView._32 = y[2]; lightView._33 = direction[2];
		lightView._41 = -(x[0] * eye[0] + x[1] * eye[1] + x[2] * eye[2]);
		lightView._42 = -(y[0] * eye[0] + y[1] * eye[1] + y[2] * eye[2]);
		lightView._43 = -(direction[0] * eye[0] + direction[1] * eye[1] + direction[2] * eye[2]);
		IdentityMatrix(&lightProjection);
		const float shadowExtent = 24.0f;
		const float nearPlane = 0.1f;
		const float farPlane = 80.0f;
		lightProjection._11 = 2.0f / shadowExtent;
		lightProjection._22 = 2.0f / shadowExtent;
		lightProjection._33 = 1.0f / (farPlane - nearPlane);
		lightProjection._43 = -nearPlane / (farPlane - nearPlane);
		*lightViewProjection = lightView;
		EngineMatrixMultiply(lightViewProjection, &lightProjection);
	}

	void ResetAttachedWheelModels()
	{
		// EngineRendererLoadedModel owns renderer registrations for its attached model tree.
		g_nWheelInstanceCount = 0;
		std::memset(&g_xHorizontalTurret, 0, sizeof(g_xHorizontalTurret));
		std::memset(&g_xVerticalTurret, 0, sizeof(g_xVerticalTurret));
		g_xRootVertices.clear();
		g_xHorizontalTurretVertices.clear();
	}

	bool RegisterAttachedWheelModels(int rootHandle, bool registerTurrets)
	{
		if (rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED) return false;
		MODEL_RENDER_DATA* pRoot = &maxModelRenderData[rootHandle];
		TURRET_ATTACH_DATA* attachData[4] = {
			&pRoot->xWheel1AttachData, &pRoot->xWheel2AttachData,
			&pRoot->xWheel3AttachData, &pRoot->xWheel4AttachData
		};
		const VECT* renderOffsets[4] = {
			&pRoot->axWheelRenderOffset[0], &pRoot->axWheelRenderOffset[1],
			&pRoot->axWheelRenderOffset[2], &pRoot->axWheelRenderOffset[3]
		};
		for (int slot = 0; slot < 4; ++slot)
		{
			TURRET_ATTACH_DATA* pAttach = attachData[slot];
			const int childHandle = pAttach->nModelHandle;
			if (childHandle <= 0 || childHandle >= MAX_MODELS_LOADED || pAttach->nAttachVertex <= 0) continue;
			if (g_nWheelInstanceCount >= static_cast<int>(_countof(g_axWheelInstances))) return false;
			g_axWheelInstances[g_nWheelInstanceCount].nHandle = childHandle;
			g_axWheelInstances[g_nWheelInstanceCount].nRootHandle = rootHandle;
			g_axWheelInstances[g_nWheelInstanceCount].nAttachVertex = pAttach->nAttachVertex;
			g_axWheelInstances[g_nWheelInstanceCount].xAttachOffset = pAttach->xAttachOffset;
			g_axWheelInstances[g_nWheelInstanceCount].xRenderOffset = *renderOffsets[slot];
			g_axWheelInstances[g_nWheelInstanceCount].nWheelSlot = slot;
			++g_nWheelInstanceCount;
		}
		if (registerTurrets)
		{
			const int turretHandle = pRoot->xHorizTurretData.nModelHandle;
			if (turretHandle > 0 && turretHandle < MAX_MODELS_LOADED)
			{
				g_xHorizontalTurret.nHandle = turretHandle;
				g_xHorizontalTurret.nAttachVertex = pRoot->xHorizTurretData.nAttachVertex;
				g_xHorizontalTurret.xAttachOffset = pRoot->xHorizTurretData.xAttachOffset;
				g_xHorizontalTurret.bActive = true;
			}
			const int verticalTurretHandle = pRoot->xVertTurretData.nModelHandle;
			if (verticalTurretHandle > 0 && verticalTurretHandle < MAX_MODELS_LOADED)
			{
				g_xVerticalTurret.nHandle = verticalTurretHandle;
				g_xVerticalTurret.nAttachVertex = pRoot->xVertTurretData.nAttachVertex;
				g_xVerticalTurret.xAttachOffset = pRoot->xVertTurretData.xAttachOffset;
				g_xVerticalTurret.bActive = true;
				if (g_xHorizontalTurret.nHandle > 0)
				{
					const int horizontalAttachVertex = maxModelRenderData[g_xHorizontalTurret.nHandle].xVertTurretData.nAttachVertex;
					if (horizontalAttachVertex > 0)
					{
						g_xVerticalTurret.bUsesHorizontalAttach = true;
						g_xVerticalTurret.nHorizontalAttachVertex = horizontalAttachVertex;
					}
				}
			}
		}
		if (pRoot->pxBaseMesh == NULL ||
			(g_nWheelInstanceCount == 0 && g_xHorizontalTurret.nHandle == 0 && g_xVerticalTurret.nHandle == 0)) return true;
		g_xRootVertices.resize(static_cast<size_t>(pRoot->pxBaseMesh->GetNumVertices()));
		if (g_xRootVertices.empty() || ModelGetVertexPositions(rootHandle, &g_xRootVertices[0],
			static_cast<int>(g_xRootVertices.size())) != static_cast<int>(g_xRootVertices.size()))
		{
			ResetAttachedWheelModels();
			return false;
		}
		for (int i = 0; i < g_nWheelInstanceCount; ++i)
		{
			AttachedWheelInstance& instance = g_axWheelInstances[i];
			if (instance.nRootHandle == rootHandle)
			{
				if (instance.nAttachVertex >= static_cast<int>(g_xRootVertices.size()))
				{
					ResetAttachedWheelModels();
					return false;
				}
				instance.xRootPosition = g_xRootVertices[instance.nAttachVertex];
			}
			if (maxModelRenderData[instance.nRootHandle].pxBaseMesh == NULL || instance.nAttachVertex < 0 ||
				instance.nAttachVertex >= maxModelRenderData[instance.nRootHandle].pxBaseMesh->GetNumVertices())
			{
				ResetAttachedWheelModels();
				return false;
			}
		}
		if (!registerTurrets) return true;
		if (g_xHorizontalTurret.nHandle > 0)
		{
			if (g_xHorizontalTurret.nAttachVertex < 0 ||
				g_xHorizontalTurret.nAttachVertex >= static_cast<int>(g_xRootVertices.size()))
			{
				ResetAttachedWheelModels();
				return false;
			}
			bool registeredEarlier = false;
			for (int i = 0; i < g_nWheelInstanceCount; ++i)
				if (g_axWheelInstances[i].nHandle == g_xHorizontalTurret.nHandle) registeredEarlier = true;
			if (!registeredEarlier)
			{
				g_xHorizontalTurret.bRegistered = true;
				if (!g_xAssetBridge.RegisterModel(g_xHorizontalTurret.nHandle) ||
					!g_xSceneAdapter.RegisterModel(g_xHorizontalTurret.nHandle))
				{
					ResetAttachedWheelModels();
					return false;
				}
			}
			char turretMessage[128];
			_snprintf_s(turretMessage, sizeof(turretMessage), _TRUNCATE,
				"Registered horizontal turret model handle %d", g_xHorizontalTurret.nHandle);
			LogIntegration(turretMessage);
		}
		if (g_xVerticalTurret.nHandle > 0)
		{
			if (!g_xVerticalTurret.bUsesHorizontalAttach && (g_xVerticalTurret.nAttachVertex < 0 ||
				g_xVerticalTurret.nAttachVertex >= static_cast<int>(g_xRootVertices.size())))
			{
				ResetAttachedWheelModels();
				return false;
			}
			if (g_xVerticalTurret.bUsesHorizontalAttach)
			{
				MODEL_RENDER_DATA* pHorizontalTurret = &maxModelRenderData[g_xHorizontalTurret.nHandle];
				if (pHorizontalTurret->pxBaseMesh == NULL || g_xVerticalTurret.nHorizontalAttachVertex < 0 ||
					g_xVerticalTurret.nHorizontalAttachVertex >= pHorizontalTurret->pxBaseMesh->GetNumVertices())
				{
					ResetAttachedWheelModels();
					return false;
				}
				g_xHorizontalTurretVertices.resize(static_cast<size_t>(pHorizontalTurret->pxBaseMesh->GetNumVertices()));
				if (ModelGetVertexPositions(g_xHorizontalTurret.nHandle, &g_xHorizontalTurretVertices[0],
					static_cast<int>(g_xHorizontalTurretVertices.size())) != static_cast<int>(g_xHorizontalTurretVertices.size()))
				{
					ResetAttachedWheelModels();
					return false;
				}
			}
			bool registeredEarlier = false;
			for (int i = 0; i < g_nWheelInstanceCount; ++i)
				if (g_axWheelInstances[i].nHandle == g_xVerticalTurret.nHandle) registeredEarlier = true;
			if (g_xHorizontalTurret.nHandle == g_xVerticalTurret.nHandle) registeredEarlier = true;
			if (!registeredEarlier)
			{
				g_xVerticalTurret.bRegistered = true;
				if (!g_xAssetBridge.RegisterModel(g_xVerticalTurret.nHandle) ||
					!g_xSceneAdapter.RegisterModel(g_xVerticalTurret.nHandle))
				{
					ResetAttachedWheelModels();
					return false;
				}
			}
			char turretMessage[128];
			_snprintf_s(turretMessage, sizeof(turretMessage), _TRUNCATE,
				"Registered vertical turret model handle %d (horizontal anchor %s)", g_xVerticalTurret.nHandle,
				g_xVerticalTurret.bUsesHorizontalAttach ? "enabled" : "disabled");
			LogIntegration(turretMessage);
		}
		char message[128];
		_snprintf_s(message, sizeof(message), _TRUNCATE, "Registered %d attached wheel instances (mode %d)",
			g_nWheelInstanceCount, pRoot->bWheelDisplayMode);
		LogIntegration(message);
		return true;
	}

	bool DrawAttachedHorizontalTurret(int rootHandle,
		EngineRendererBasicMaterialDrawContext* drawContext, bool shadowPass)
	{
		const AttachedHorizontalTurret& turret = g_xHorizontalTurret;
		if (!turret.bActive) return true;
		if (rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED || drawContext == NULL || turret.nAttachVertex < 0 ||
			turret.nAttachVertex >= static_cast<int>(g_xRootVertices.size())) return false;
		VECT localAnchor = {};
		if (turret.nAttachVertex > 0)
		{
			localAnchor = g_xRootVertices[turret.nAttachVertex];
			localAnchor.x += turret.xAttachOffset.x;
			localAnchor.y += turret.xAttachOffset.y;
			localAnchor.z += turret.xAttachOffset.z;
		}
		VECT worldAnchor = {};
		VectTransform(&worldAnchor, &localAnchor, &g_xWorld);
		ENGINEMATRIX turretRotation, childWorld;
		EngineMatrixRotationZ(&turretRotation, maxModelRenderData[rootHandle].xHorizTurretData.xCurrentRotations.z);
		childWorld = turretRotation;
		EngineMatrixMultiply(&childWorld, &g_xWorld);
		childWorld._41 = worldAnchor.x;
		childWorld._42 = worldAnchor.y;
		childWorld._43 = worldAnchor.z;
		EngineRendererBasicMaterialDrawContext childDrawContext = *drawContext;
		ENGINEMATRIX normalTransform = childWorld;
		normalTransform._41 = normalTransform._42 = normalTransform._43 = 0.0f;
		childDrawContext.pWorld = &childWorld;
		childDrawContext.pNormalTransform = &normalTransform;
		return g_xSceneAdapter.DrawModel(turret.nHandle, &childDrawContext, shadowPass, false);
	}

	bool DrawAttachedVerticalTurret(int rootHandle,
		EngineRendererBasicMaterialDrawContext* drawContext, bool shadowPass)
	{
		const AttachedVerticalTurret& turret = g_xVerticalTurret;
		if (!turret.bActive) return true;
		if (rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED || drawContext == NULL) return false;
		MODEL_RENDER_DATA* pRoot = &maxModelRenderData[rootHandle];
		VECT worldAnchor = {};
		if (turret.bUsesHorizontalAttach)
		{
			if (turret.nHorizontalAttachVertex < 0 ||
				turret.nHorizontalAttachVertex >= static_cast<int>(g_xHorizontalTurretVertices.size())) return false;
			ENGINEMATRIX horizontalRotation, horizontalWorld;
			EngineMatrixRotationZ(&horizontalRotation, pRoot->xHorizTurretData.xCurrentRotations.z);
			horizontalWorld = horizontalRotation;
			EngineMatrixMultiply(&horizontalWorld, &g_xWorld);
			VECT localHorizontalAnchor = g_xHorizontalTurretVertices[turret.nHorizontalAttachVertex];
			localHorizontalAnchor.x += pRoot->xHorizTurretData.xAttachOffset.x;
			localHorizontalAnchor.y += pRoot->xHorizTurretData.xAttachOffset.y;
			localHorizontalAnchor.z += pRoot->xHorizTurretData.xAttachOffset.z;
			VectTransform(&worldAnchor, &localHorizontalAnchor, &horizontalWorld);
			if (pRoot->xHorizTurretData.nAttachVertex > 0)
			{
				if (pRoot->xHorizTurretData.nAttachVertex >= static_cast<int>(g_xRootVertices.size())) return false;
				VECT localRootAnchor = g_xRootVertices[pRoot->xHorizTurretData.nAttachVertex];
				localRootAnchor.x += pRoot->xHorizTurretData.xAttachOffset.x;
				localRootAnchor.y += pRoot->xHorizTurretData.xAttachOffset.y;
				localRootAnchor.z += pRoot->xHorizTurretData.xAttachOffset.z;
				VECT transformedRootAnchor = {};
				VectTransform(&transformedRootAnchor, &localRootAnchor, &g_xWorld);
				VectAdd(&worldAnchor, &worldAnchor, &transformedRootAnchor);
			}
		}
		else if (turret.nAttachVertex > 0)
		{
			if (turret.nAttachVertex >= static_cast<int>(g_xRootVertices.size())) return false;
			VECT localAnchor = g_xRootVertices[turret.nAttachVertex];
			localAnchor.x += turret.xAttachOffset.x;
			localAnchor.y += turret.xAttachOffset.y;
			localAnchor.z += turret.xAttachOffset.z;
			VectTransform(&worldAnchor, &localAnchor, &g_xWorld);
		}
		ENGINEMATRIX rotateX, rotateY, rotateZ, childWorld;
		EngineMatrixRotationX(&rotateX, pRoot->xVertTurretData.xCurrentRotations.x);
		EngineMatrixRotationY(&rotateY, 0.0f);
		EngineMatrixRotationZ(&rotateZ, pRoot->xHorizTurretData.xCurrentRotations.z);
		childWorld = rotateX;
		EngineMatrixMultiply(&childWorld, &rotateY);
		EngineMatrixMultiply(&childWorld, &rotateZ);
		EngineMatrixMultiply(&childWorld, &g_xWorld);
		childWorld._41 = worldAnchor.x;
		childWorld._42 = worldAnchor.y;
		childWorld._43 = worldAnchor.z;
		EngineRendererBasicMaterialDrawContext childDrawContext = *drawContext;
		ENGINEMATRIX normalTransform = childWorld;
		normalTransform._41 = normalTransform._42 = normalTransform._43 = 0.0f;
		childDrawContext.pWorld = &childWorld;
		childDrawContext.pNormalTransform = &normalTransform;
		return g_xSceneAdapter.DrawModel(turret.nHandle, &childDrawContext, shadowPass, false);
	}

	bool ConfigureSyntheticTurretAttachments(int rootHandle)
	{
		char enabled[2] = {};
		if (GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_TURRETS", enabled, sizeof(enabled)) == 0 || enabled[0] != '1') return true;
		if (rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED) return false;
		MODEL_RENDER_DATA* pRoot = &maxModelRenderData[rootHandle];
		const TURRET_ATTACH_DATA& horizontalSource = pRoot->xWheel1AttachData;
		const TURRET_ATTACH_DATA& verticalSource = pRoot->xWheel3AttachData.nModelHandle > 0 ?
			pRoot->xWheel3AttachData : pRoot->xWheel1AttachData;
		if (horizontalSource.nModelHandle <= 0 || horizontalSource.nAttachVertex <= 0 ||
			verticalSource.nModelHandle <= 0 || verticalSource.nAttachVertex <= 0) return false;
		pRoot->xHorizTurretData.nModelHandle = horizontalSource.nModelHandle;
		pRoot->xHorizTurretData.nAttachVertex = horizontalSource.nAttachVertex;
		pRoot->xHorizTurretData.xAttachOffset = horizontalSource.xAttachOffset;
		pRoot->xHorizTurretData.xCurrentRotations.z = 0.35f;
		pRoot->xVertTurretData.nModelHandle = verticalSource.nModelHandle;
		pRoot->xVertTurretData.nAttachVertex = verticalSource.nAttachVertex;
		pRoot->xVertTurretData.xAttachOffset = verticalSource.xAttachOffset;
		pRoot->xVertTurretData.xCurrentRotations.x = 0.18f;
		MODEL_RENDER_DATA* pHorizontalChild = &maxModelRenderData[horizontalSource.nModelHandle];
		if (pHorizontalChild->pxBaseMesh == NULL || pHorizontalChild->pxBaseMesh->GetNumVertices() <= 1) return false;
		pHorizontalChild->xVertTurretData.nAttachVertex = 1;
		LogIntegration("Configured synthetic horizontal and nested vertical turret attachments");
		return true;
	}

	bool ConfigureLODOverrideFixture(int rootHandle)
	{
		if (rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED) return false;
		MODEL_RENDER_DATA& root = maxModelRenderData[rootHandle];
		g_nSyntheticOriginalMediumLODHandle = root.xMedLODAttachData.nModelHandle;
		g_nSyntheticOriginalLowLODHandle = root.xLowLODAttachData.nModelHandle;
		g_xSyntheticOriginalLODData = root.xLodData;
		g_bSyntheticOriginalLODOverride = root.bLODOverride;
		int lodHandle = root.xMedLODAttachData.nModelHandle;
		if (lodHandle != NOTFOUND)
		{
			g_ulExpectedLODLevel = 1;
		}
		else if (root.xLowLODAttachData.nModelHandle != NOTFOUND)
		{
			lodHandle = root.xLowLODAttachData.nModelHandle;
			g_ulExpectedLODLevel = 2;
		}
		else
		{
			for (int i = 0; i < g_nWheelInstanceCount; ++i)
			{
				if (g_axWheelInstances[i].nRootHandle == rootHandle)
				{
					lodHandle = g_axWheelInstances[i].nHandle;
					break;
				}
			}
			if (lodHandle == NOTFOUND) return false;
			g_bLODOverrideFixtureSynthetic = true;
			root.xMedLODAttachData.nModelHandle = lodHandle;
			g_ulExpectedLODLevel = 1;
		}
		g_nLODOverrideRootHandle = rootHandle;
		g_nExpectedLODModelHandle = lodHandle;
		ModelRenderLODOverride(rootHandle, 2);
		g_bLODOverrideFixtureActive = true;
		g_bAutomaticLODShadowLogged = false;
		g_bAutomaticLODMainLogged = false;
		char message[160];
		_snprintf_s(message, sizeof(message), _TRUNCATE,
			"LOD fixture configured using %s child handle %d (level %u), authored thresholds high=%.3f med=%.3f",
			g_bLODOverrideFixtureSynthetic ? "synthetic registered wheel" : "real ATM LOD", lodHandle,
			g_ulExpectedLODLevel, root.xLodData.fHighDist, root.xLodData.fMedDist);
		LogIntegration(message);
		return true;
	}

	bool VerifyAutomaticLODSelection(int rootHandle, EngineRendererBasicMaterialDrawContext* drawContext,
		bool shadowPass)
	{
		if (rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED || drawContext == NULL) return false;
		MODEL_RENDER_DATA& root = maxModelRenderData[rootHandle];
		const BYTE previousOverride = root.bLODOverride;
		const int anRequestedLevels[3] = { 0, 1, 2 };
		const bool useAuthoredThresholds = root.xLodData.fHighDist > 0.0f &&
			root.xLodData.fMedDist > root.xLodData.fHighDist;
		const float highDistance = useAuthoredThresholds ? root.xLodData.fHighDist : 10.0f;
		const float mediumDistance = useAuthoredThresholds ? root.xLodData.fMedDist : 20.0f;
		const float afDistances[3] = { highDistance * 0.5f, (highDistance + mediumDistance) * 0.5f,
			mediumDistance + (mediumDistance - highDistance) * 0.5f };
		VECT cameraPosition = {};
		bool success = true;
		ModelRenderLODOverride(rootHandle, 0);
		for (int i = 0; i < 3 && success; ++i)
		{
			VECT worldPosition = {};
			worldPosition.x = afDistances[i];
			int expectedHandle = rootHandle;
			uint32_t expectedLevel = 0;
			if (anRequestedLevels[i] == 1)
			{
				if (root.xMedLODAttachData.nModelHandle != NOTFOUND)
				{
					expectedHandle = root.xMedLODAttachData.nModelHandle;
					expectedLevel = 1;
				}
				else if (root.xLowLODAttachData.nModelHandle != NOTFOUND)
				{
					expectedHandle = root.xLowLODAttachData.nModelHandle;
					expectedLevel = 2;
				}
			}
			else if (anRequestedLevels[i] == 2)
			{
				if (root.xLowLODAttachData.nModelHandle != NOTFOUND)
				{
					expectedHandle = root.xLowLODAttachData.nModelHandle;
					expectedLevel = 2;
				}
				else if (root.xMedLODAttachData.nModelHandle != NOTFOUND)
				{
					expectedHandle = root.xMedLODAttachData.nModelHandle;
					expectedLevel = 1;
				}
			}
			MODEL_RENDER_DATA* expectedModelData = &maxModelRenderData[expectedHandle];
			const BYTE previousNoFiltering = expectedModelData->xGlobalProperties.bNoFiltering;
			const bool expectLowNoFiltering = anRequestedLevels[i] == 2 && expectedLevel == 2;
			if (expectLowNoFiltering) expectedModelData->xGlobalProperties.bNoFiltering = 0;
			EngineRendererSceneModelDraw draw = {};
			draw.nModelHandle = rootHandle;
			draw.pDrawContext = drawContext;
			draw.pWorldPosition = &worldPosition;
			draw.pCameraPosition = &cameraPosition;
			EngineRendererSceneDrawStats stats = {};
			success = g_xSceneAdapter.DrawModels(&draw, 1, shadowPass, &stats) &&
				stats.nLastSelectedLODModelHandle == expectedHandle && root.xStats.bLODUsed == expectedLevel &&
				stats.ulHighLODModelCount == (expectedLevel == 0 ? 1u : 0u) &&
				stats.ulMediumLODModelCount == (expectedLevel == 1 ? 1u : 0u) &&
				stats.ulLowLODModelCount == (expectedLevel == 2 ? 1u : 0u) &&
				(!expectLowNoFiltering || expectedModelData->xGlobalProperties.bNoFiltering == 1);
			expectedModelData->xGlobalProperties.bNoFiltering = previousNoFiltering;
		}
		ModelRenderLODOverride(rootHandle, previousOverride);
		if (success)
		{
			LogIntegration(useAuthoredThresholds ?
				(shadowPass ? "Automatic high/medium/low LOD selection verified at authored ATM distances in shadow pass" :
					"Automatic high/medium/low LOD selection verified at authored ATM distances in main pass") :
				(shadowPass ? "Automatic high/medium/low LOD distance selection verified with synthetic fallback distances in shadow pass" :
					"Automatic high/medium/low LOD distance selection verified with synthetic fallback distances in main pass"));
		}
		return success;
	}

	void RestoreLODOverrideFixture()
	{
		if (!g_bLODOverrideFixtureActive || g_nLODOverrideRootHandle < 0 ||
			g_nLODOverrideRootHandle >= MAX_MODELS_LOADED) return;
		MODEL_RENDER_DATA& root = maxModelRenderData[g_nLODOverrideRootHandle];
		root.xMedLODAttachData.nModelHandle = g_nSyntheticOriginalMediumLODHandle;
		root.xLowLODAttachData.nModelHandle = g_nSyntheticOriginalLowLODHandle;
		root.xLodData = g_xSyntheticOriginalLODData;
		root.bLODOverride = g_bSyntheticOriginalLODOverride;
		root.xStats.bLODUsed = 0;
		g_bLODOverrideFixtureActive = false;
		g_bAutomaticLODShadowLogged = false;
		g_bAutomaticLODMainLogged = false;
		g_bLODOverrideFixtureSynthetic = false;
		g_nLODOverrideRootHandle = NOTFOUND;
		g_nExpectedLODModelHandle = NOTFOUND;
		g_ulExpectedLODLevel = 0;
	}

	bool DrawAttachedWheel(const AttachedWheelInstance& instance, int rootHandle,
		EngineRendererBasicMaterialDrawContext* drawContext, bool shadowPass)
	{
		if (drawContext == NULL || rootHandle < 0 || rootHandle >= MAX_MODELS_LOADED || drawContext->pWorld == NULL) return false;
		MODEL_RENDER_DATA* pRoot = &maxModelRenderData[rootHandle];
		VECT localAnchor = instance.xRootPosition;
		localAnchor.x += instance.xAttachOffset.x + instance.xRenderOffset.x;
		localAnchor.y += instance.xAttachOffset.y + instance.xRenderOffset.y;
		localAnchor.z += instance.xAttachOffset.z + instance.xRenderOffset.z;
		VECT worldAnchor = {};
		VectTransform(&worldAnchor, &localAnchor, drawContext->pWorld);

		const TURRET_ATTACH_DATA* pWheel = instance.nWheelSlot == 0 ? &pRoot->xWheel1AttachData :
			instance.nWheelSlot == 1 ? &pRoot->xWheel2AttachData :
			instance.nWheelSlot == 2 ? &pRoot->xWheel3AttachData : &pRoot->xWheel4AttachData;
		float xRotation = 0.0f;
		float yRotation = 0.0f;
		float zRotation = 0.0f;
		const float twoPi = PI * 2.0f;
		switch (instance.nWheelSlot)
		{
		case 0:
			switch (pRoot->bWheelDisplayMode)
			{
			case 1:
			case 2: xRotation = pWheel->xCurrentRotations.x; break;
			case 3:
			case 4: zRotation = pWheel->xCurrentRotations.x; break;
			case 6:
			case 7:
			case 10: xRotation = twoPi - pWheel->xCurrentRotations.y; break;
			case 8:
			case 9: yRotation = pWheel->xCurrentRotations.x; break;
			case 0:
		case 5:
		default:
				yRotation = twoPi - pWheel->xCurrentRotations.y;
				zRotation = pWheel->xCurrentRotations.z;
				break;
			}
			if (pRoot->bWheelDisplayMode == 6 || pRoot->bWheelDisplayMode == 7)
				zRotation = pWheel->xCurrentRotations.z;
			break;
		case 1:
			if (pRoot->bWheelDisplayMode != 0 && pRoot->bWheelDisplayMode != 6 && pRoot->bWheelDisplayMode != 10)
				return true;
			if (pRoot->bWheelDisplayMode == 0) yRotation = twoPi - pWheel->xCurrentRotations.y;
			else xRotation = twoPi - pWheel->xCurrentRotations.y;
			zRotation = pWheel->xCurrentRotations.z + PI;
			break;
		case 2:
			if (pRoot->bWheelDisplayMode == 2) return true;
			if (pRoot->bWheelDisplayMode == 1) xRotation = pRoot->xWheel1AttachData.xCurrentRotations.x;
			else if (pRoot->bWheelDisplayMode == 6 || pRoot->bWheelDisplayMode == 7 ||
				pRoot->bWheelDisplayMode == 8 || pRoot->bWheelDisplayMode == 9 || pRoot->bWheelDisplayMode == 10)
				xRotation = twoPi - pWheel->xCurrentRotations.y;
			else yRotation = twoPi - pWheel->xCurrentRotations.y;
			break;
		case 3:
			if (pRoot->bWheelDisplayMode == 0) yRotation = twoPi - pWheel->xCurrentRotations.y;
			else if (pRoot->bWheelDisplayMode == 6 || pRoot->bWheelDisplayMode == 10)
				xRotation = twoPi - pWheel->xCurrentRotations.y;
			else return true;
			zRotation = PI;
			break;
		default:
			return false;
		}
		ENGINEMATRIX rotateX, rotateY, rotateZ, childWorld;
		EngineMatrixRotationX(&rotateX, xRotation);
		EngineMatrixRotationY(&rotateY, yRotation);
		EngineMatrixRotationZ(&rotateZ, zRotation);
		childWorld = rotateX;
		EngineMatrixMultiply(&childWorld, &rotateY);
		EngineMatrixMultiply(&childWorld, &rotateZ);
		EngineMatrixMultiply(&childWorld, drawContext->pWorld);
		childWorld._41 = worldAnchor.x;
		childWorld._42 = worldAnchor.y;
		childWorld._43 = worldAnchor.z;

		EngineRendererBasicMaterialDrawContext childDrawContext = *drawContext;
		ENGINEMATRIX normalTransform = childWorld;
		normalTransform._41 = normalTransform._42 = normalTransform._43 = 0.0f;
		childDrawContext.pWorld = &childWorld;
		childDrawContext.pNormalTransform = &normalTransform;
		return g_xSceneAdapter.DrawModel(instance.nHandle, &childDrawContext, shadowPass, false);
	}

	void SetIntegrationStatus(const char* status)
	{
		LogIntegration(status);
		if (g_hWindow != NULL) SetWindowTextA(g_hWindow, status);
	}

	bool BuildCamera()
	{
		if (!g_xEngineSceneState.Capture()) return false;
		const VECT* cameraPosition = g_xEngineSceneState.GetCameraPosition();
		if (cameraPosition == NULL) return false;
		g_xRenderCameraPosition = *cameraPosition;
		BuildLightViewProjection(&g_xLightViewProjection);
		return g_xEngineSceneState.Apply(&g_xDrawContext, &g_xWorld, &g_xNormalTransform,
			&g_xLightViewProjection);
	}

	bool InitialiseParityShadowReceiver()
	{
		g_xParityShadowReceiverMesh.Create(2, 4, 0);
		g_bParityShadowReceiverMeshCreated = true;
		unsigned char* data = NULL;
		if (g_xParityShadowReceiverMesh.GetNumVertices() != 4 ||
			g_xParityShadowReceiverMesh.LockVertexBuffer(kLock_Normal, &data) != 0 || data == NULL)
		{
			g_xParityShadowReceiverMesh.Release();
			g_bParityShadowReceiverMeshCreated = false;
			return false;
		}
		CUSTOMVERTEX* vertices = reinterpret_cast<CUSTOMVERTEX*>(data);
		const float positions[4][3] = { { -20.0f, -20.0f, 0.0f }, { 20.0f, -20.0f, 0.0f },
			{ 20.0f, 20.0f, 0.0f }, { -20.0f, 20.0f, 0.0f } };
		const float textureCoordinates[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
		for (int i = 0; i < 4; ++i)
		{
			vertices[i].position.x = positions[i][0];
			vertices[i].position.y = positions[i][1];
			vertices[i].position.z = positions[i][2];
			vertices[i].normal.x = 0.0f;
			vertices[i].normal.y = 0.0f;
			vertices[i].normal.z = 1.0f;
			vertices[i].color = 0xffffffff;
			vertices[i].tu = textureCoordinates[i][0];
			vertices[i].tv = textureCoordinates[i][1];
			vertices[i].tangent.x = 1.0f;
			vertices[i].tangent.y = 0.0f;
			vertices[i].tangent.z = 0.0f;
		}
		g_xParityShadowReceiverMesh.UnlockVertexBuffer();
		data = NULL;
		if (g_xParityShadowReceiverMesh.LockIndexBuffer(kLock_Normal, &data) != 0 || data == NULL)
		{
			g_xParityShadowReceiverMesh.Release();
			g_bParityShadowReceiverMeshCreated = false;
			return false;
		}
		const uint16_t indices[6] = { 0, 1, 2, 0, 2, 3 };
		if (g_xParityShadowReceiverMesh.Is32BitIndexBuffer())
		{
			const uint32_t indices32[6] = { 0, 1, 2, 0, 2, 3 };
			std::memcpy(data, indices32, sizeof(indices32));
		}
		else std::memcpy(data, indices, sizeof(indices));
		g_xParityShadowReceiverMesh.UnlockIndexBuffer();
		data = NULL;
		if (g_xParityShadowReceiverMesh.LockAttributeBuffer(kLock_Normal, &data) != 0 || data == NULL)
		{
			g_xParityShadowReceiverMesh.Release();
			g_bParityShadowReceiverMeshCreated = false;
			return false;
		}
		uint32_t* attributes = reinterpret_cast<uint32_t*>(data);
		attributes[0] = attributes[1] = 0;
		g_xParityShadowReceiverMesh.UnlockAttributeBuffer();

		g_xParityShadowReceiverData = {};
		g_xParityShadowReceiverData.pxBaseMesh = &g_xParityShadowReceiverMesh;
		g_xParityShadowReceiverData.bModelType = ASSETTYPE_STATIC_MESH;
		g_xParityShadowReceiverData.xStats.nNumVertices = 4;
		g_xParityShadowReceiverData.xStats.nNumIndices = 6;
		g_xParityShadowReceiverData.xStats.nNumMaterials = 1;
		g_xParityShadowReceiverData.pMaterialData = &g_xParityShadowReceiverMaterial;
		g_xParityShadowReceiverMaterial.SetAttrib(0);
		g_xParityShadowReceiverMaterial.SetBlendType(ModelMaterialData::NONE);
		g_xParityShadowReceiverMaterial.SetDoubleSided(true);
		const MATERIAL_COLOUR diffuse = { 0.75f, 0.76f, 0.72f, 1.0f };
		g_xParityShadowReceiverMaterial.SetColour(ModelMaterialData::DIFFUSE, &diffuse);
		if (!g_xParityShadowReceiverModel.Initialise(g_pRenderer, &g_xParityShadowReceiverData))
		{
			g_xParityShadowReceiverMesh.Release();
			g_bParityShadowReceiverMeshCreated = false;
			return false;
		}
		g_bParityShadowReceiverInitialized = true;
		return true;
	}
}

bool RendererIntegrationDrawLegacyInterfaceFixture()
{
	if (g_pRenderer != NULL) return false;
	return QueueInterfaceSmokeCommands(false);
}

bool RendererIntegrationInitialise(void* nativeWindow, RendererBackendType backendType, const char* modelPath)
{
	RendererIntegrationShutdown();
	HWND window = static_cast<HWND>(nativeWindow);
	if (window == NULL || modelPath == NULL || modelPath[0] == 0) return false;
	g_hWindow = window;
	g_pBackendName = backendType == RENDERER_BACKEND_VULKAN ? "Vulkan" : "DX12";
	g_bFrameStatusReported = false;
	g_bFirstFrameLogged = false;
	g_bLightingFixtureStateLogged = false;
	g_bParityShadowReceiverFrameLogged = false;
	g_bArchiveMaterialFixtureActive = false;
	g_bArchiveMaterialFrameLogged = false;
	g_bExternalMaterialFixtureActive = false;
	g_bExternalMaterialFrameLogged = false;
	g_bLegacyModelRenderFixtureActive = false;
	g_bLegacyModelAttachmentQueueFixtureActive = false;
	g_bLegacyModelAttachmentQueueLogged = false;
	g_bLegacyMaterialOnlyFixtureActive = false;
	g_bLegacyMaterialOnlyFixtureLogged = false;
	g_bLegacyWheelsOnlyFixtureActive = false;
	g_bLegacyWheelsOnlyFixtureLogged = false;
	g_bLegacyForceShadowcastFixtureActive = false;
	g_bLegacyForceShadowcastFixtureLogged = false;
	g_bLegacyShadowPassFlagFixtureActive = false;
	g_bLegacyShadowPassFlagFixtureLogged = false;
	g_bLegacyNoLightingFixtureActive = false;
	g_bLegacyLightingOverrideFixtureActive = false;
	g_bLegacyNoLightingFixtureLogged = false;
	g_bLegacyShadowQueueLogged = false;
	g_bLegacyMainQueueLogged = false;
	g_xLegacyModelQueue.CancelPass();
	g_szGPUCapturePath[0] = 0;
	g_bCrossModelTransparencyFrameLogged = false;
	g_szArchiveTextureFixture[0] = 0;
	SetModelDirectory(modelPath);
	char legacyModelRenderFixture[2];
	g_bLegacyModelRenderFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_MODEL_RENDER", legacyModelRenderFixture,
		sizeof(legacyModelRenderFixture)) > 0 && legacyModelRenderFixture[0] == '1';
	char legacyModelAttachmentFixture[2];
	g_bLegacyModelAttachmentQueueFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_MODEL_ATTACHMENTS", legacyModelAttachmentFixture,
		sizeof(legacyModelAttachmentFixture)) > 0 && legacyModelAttachmentFixture[0] == '1';
	g_bLegacyModelAttachmentQueueLogged = false;
	if (g_bLegacyModelAttachmentQueueFixtureActive) g_bLegacyModelRenderFixtureActive = true;
	char legacyMaterialOnlyFixture[2];
	g_bLegacyMaterialOnlyFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_MATERIAL_ONLY", legacyMaterialOnlyFixture,
		sizeof(legacyMaterialOnlyFixture)) > 0 && legacyMaterialOnlyFixture[0] == '1';
	g_bLegacyMaterialOnlyFixtureLogged = false;
	if (g_bLegacyMaterialOnlyFixtureActive) g_bLegacyModelRenderFixtureActive = true;
	char legacyWheelsOnlyFixture[2];
	g_bLegacyWheelsOnlyFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_WHEELS_ONLY", legacyWheelsOnlyFixture,
		sizeof(legacyWheelsOnlyFixture)) > 0 && legacyWheelsOnlyFixture[0] == '1';
	g_bLegacyWheelsOnlyFixtureLogged = false;
	if (g_bLegacyWheelsOnlyFixtureActive) g_bLegacyModelRenderFixtureActive = true;
	char legacyForceShadowcastFixture[2];
	g_bLegacyForceShadowcastFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_FORCE_SHADOWCAST", legacyForceShadowcastFixture,
		sizeof(legacyForceShadowcastFixture)) > 0 && legacyForceShadowcastFixture[0] == '1';
	g_bLegacyForceShadowcastFixtureLogged = false;
	if (g_bLegacyForceShadowcastFixtureActive) g_bLegacyModelRenderFixtureActive = true;
	char legacyShadowPassFlagFixture[2];
	g_bLegacyShadowPassFlagFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_SHADOW_PASS", legacyShadowPassFlagFixture,
		sizeof(legacyShadowPassFlagFixture)) > 0 && legacyShadowPassFlagFixture[0] == '1';
	g_bLegacyShadowPassFlagFixtureLogged = false;
	if (g_bLegacyShadowPassFlagFixtureActive) g_bLegacyModelRenderFixtureActive = true;
	char legacyNoLightingFixture[2];
	g_bLegacyNoLightingFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_NO_LIGHTING", legacyNoLightingFixture,
		sizeof(legacyNoLightingFixture)) > 0 && legacyNoLightingFixture[0] == '1';
	char legacyLightingOverrideFixture[2];
	g_bLegacyLightingOverrideFixtureActive = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_LEGACY_LIGHTING_OVERRIDE", legacyLightingOverrideFixture,
		sizeof(legacyLightingOverrideFixture)) > 0 && legacyLightingOverrideFixture[0] == '1';
	if (g_bLegacyNoLightingFixtureActive) g_bLegacyModelRenderFixtureActive = true;
	g_bLegacyNoLightingFixtureLogged = false;
	const DWORD capturePathLength = GetEnvironmentVariableA("BASICENGINE_RENDERER_GPU_CAPTURE_PATH",
		g_szGPUCapturePath, MAX_PATH);
	if (capturePathLength >= MAX_PATH) g_szGPUCapturePath[0] = 0;
	MountRendererTextureArchiveFromEnvironment();
	LogIntegration("RendererIntegrationInitialise entered");
	SetIntegrationStatus("BasicEngine renderer integration - initializing");
	g_pRenderer = RendererBackendCreate(backendType);
	if (g_pRenderer == NULL)
	{
		SetIntegrationStatus("BasicEngine renderer integration - backend creation failed");
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - backend created");

	RECT clientRect = {};
	if (!GetClientRect(window, &clientRect) || clientRect.right <= clientRect.left || clientRect.bottom <= clientRect.top)
	{
		RendererIntegrationShutdown();
		return false;
	}
	RendererDeviceCreateInfo createInfo = {};
	createInfo.eNativeWindowType = RENDERER_NATIVE_WINDOW_WIN32_HWND;
	createInfo.pNativeWindow = window;
	createInfo.pNativeDisplay = GetModuleHandleA(NULL);
	createInfo.ulWidth = static_cast<uint32_t>(clientRect.right - clientRect.left);
	createInfo.ulHeight = static_cast<uint32_t>(clientRect.bottom - clientRect.top);
	if (!g_pRenderer->Initialise(createInfo))
	{
		SetIntegrationStatus("BasicEngine renderer integration - backend initialization failed");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - backend initialized");

	const char* shaderFormat = backendType == RENDERER_BACKEND_VULKAN ? "spirv" : "dxil";
	char shaderName[128];
	std::vector<unsigned char> vertexShader, pixelShader, shadowVertexShader, shadowPixelShader, uiVertexShader, uiPixelShader;
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_VS.bin", shaderFormat);
	const bool loadedVertexShader = LoadShader(shaderName, &vertexShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_PS.bin", shaderFormat);
	const bool loadedPixelShader = LoadShader(shaderName, &pixelShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_SHADOW_VS.bin", shaderFormat);
	const bool loadedShadowVertexShader = LoadShader(shaderName, &shadowVertexShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_SHADOW_PS.bin", shaderFormat);
	const bool loadedShadowPixelShader = LoadShader(shaderName, &shadowPixelShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_2D_VS.bin", shaderFormat);
	const bool loadedUIVertexShader = LoadShader(shaderName, &uiVertexShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_2D_PS.bin", shaderFormat);
	const bool loadedUIPixelShader = LoadShader(shaderName, &uiPixelShader);
	if (!loadedVertexShader || !loadedPixelShader || !loadedShadowVertexShader || !loadedShadowPixelShader ||
		!loadedUIVertexShader || !loadedUIPixelShader)
	{
		SetIntegrationStatus("BasicEngine renderer integration - Engine shaders unavailable");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - Engine shaders loaded");
	if (!g_xUIDrawBatch.Initialise(g_pRenderer, uiVertexShader.data(), uiVertexShader.size(),
		uiPixelShader.data(), uiPixelShader.size(), 1024))
	{
		SetIntegrationStatus("BasicEngine renderer integration - 2D batch failed");
		RendererIntegrationShutdown();
		return false;
	}
	g_bUIDrawBatchInitialized = true;
	LogIntegration("Renderer 2D batch initialized");
	g_xImageDecoder.SetFileReadCallback(ReadTextureFile, &g_nTextureArchiveHandle);
	char archiveTextureFixture[2];
	if (GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_ARCHIVE_TEXTURE", archiveTextureFixture, sizeof(archiveTextureFixture)) > 0 &&
		archiveTextureFixture[0] == '1' && !ExerciseArchiveTextureLookup())
	{
		SetIntegrationStatus("BasicEngine renderer integration - archive texture fixture failed");
		RendererIntegrationShutdown();
		return false;
	}
	if (!g_xAssetBridge.Initialise(g_pRenderer, &g_xImageDecoder))
	{
		SetIntegrationStatus("BasicEngine renderer integration - asset bridge failed");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - asset bridge initialized");
	if (!g_xMaterialProvider.Initialise(g_pRenderer,
			&vertexShader[0], vertexShader.size(), &shadowVertexShader[0], shadowVertexShader.size(),
			&shadowPixelShader[0], shadowPixelShader.size(), &pixelShader[0], pixelShader.size(),
			g_xAssetBridge.GetTextureResolver()))
	{
		SetIntegrationStatus("BasicEngine renderer integration - material provider failed");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - material provider initialized");
	if (!g_xSceneAdapter.Initialise(g_pRenderer, &g_xMaterialProvider))
	{
		SetIntegrationStatus("BasicEngine renderer integration - scene adapter failed");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - scene adapter initialized");
	if (g_bLegacyModelRenderFixtureActive)
	{
		if (!g_xLegacyModelQueue.Initialise(&g_xSceneAdapter))
		{
			SetIntegrationStatus("BasicEngine renderer integration - ModelRender queue failed");
			RendererIntegrationShutdown();
			return false;
		}
		LogIntegration("Legacy Engine ModelRender interception enabled");
	}
	RendererRenderTargetCreateInfo shadowTargetInfo = {};
	shadowTargetInfo.ulWidth = g_ulShadowMapSize;
	shadowTargetInfo.ulHeight = g_ulShadowMapSize;
	shadowTargetInfo.bDepthOnly = 1;
	if (!g_pRenderer->CreateRenderTarget(shadowTargetInfo, &g_hShadowMapTarget))
	{
		SetIntegrationStatus("BasicEngine renderer integration - shadow target failed");
		RendererIntegrationShutdown();
		return false;
	}
	char captureEngineLog[2];
	const bool captureDebug = GetEnvironmentVariableA("BASICENGINE_RENDERER_CAPTURE_ENGINE_LOG", captureEngineLog, sizeof(captureEngineLog)) > 0;
	if (captureDebug) SysRegisterDebugPrintHandler(LogEngineDebug);
	const bool modelLoaded = g_xLoadedModel.Load(modelPath, 0, 1.0f, &g_xAssetBridge, &g_xSceneAdapter);
	if (captureDebug) SysRegisterDebugPrintHandler(NULL);
	const int modelHandle = g_xLoadedModel.GetHandle();
	char modelLoadResult[256];
	_snprintf_s(modelLoadResult, sizeof(modelLoadResult), _TRUNCATE, "EngineRendererLoadedModel returned %s (handle %d)",
		modelLoaded ? "success" : "failure", modelHandle);
	LogIntegration(modelLoadResult);
	if (!modelLoaded)
	{
		SetIntegrationStatus("BasicEngine renderer integration - ModelLoad failed");
		RendererIntegrationShutdown();
		return false;
	}
	char localLightingFixture[32];
	if (GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_LIGHTING", localLightingFixture, sizeof(localLightingFixture)) > 0)
	{
		if (!Model::SetLightingFixtureNormalMap(modelHandle))
		{
			LogIntegration("Could not load the flat normal map for the local-light fixture");
			RendererIntegrationShutdown();
			return false;
		}
		g_xAssetBridge.UnregisterModel(&maxModelRenderData[modelHandle]);
		if (!g_xAssetBridge.RegisterModel(&maxModelRenderData[modelHandle]))
		{
			LogIntegration("Could not prewarm the flat normal map for the local-light fixture");
			RendererIntegrationShutdown();
			return false;
		}
		LogIntegration("Flat normal map loaded for the local-light fixture");
	}
	if (g_szArchiveTextureFixture[0] != 0)
	{
		if (!BindArchiveTextureToModelMaterial(modelHandle))
		{
			SetIntegrationStatus("BasicEngine renderer integration - archive material binding failed");
			RendererIntegrationShutdown();
			return false;
		}
		g_bArchiveMaterialFixtureActive = true;
	}
	char externalTexturePath[MAX_PATH];
	const DWORD externalTexturePathLength = GetEnvironmentVariableA(
		"BASICENGINE_RENDERER_TEST_EXTERNAL_TEXTURE_FILE", externalTexturePath, MAX_PATH);
	if (externalTexturePathLength > 0)
	{
		if (externalTexturePathLength >= MAX_PATH ||
			!BindExternalFilesystemTextureToModelMaterial(modelHandle, externalTexturePath))
		{
			LogIntegration("External filesystem material binding failed");
			RendererIntegrationShutdown();
			return false;
		}
		g_bExternalMaterialFixtureActive = true;
	}
	MODEL_STATS* modelStats = ModelGetStats(modelHandle);
	if (modelStats == NULL)
	{
		LogIntegration("Engine model statistics unavailable after load");
		SetIntegrationStatus("BasicEngine renderer integration - model statistics unavailable");
		RendererIntegrationShutdown();
		return false;
	}
	char geometryMessage[512];
	_snprintf_s(geometryMessage, sizeof(geometryMessage), _TRUNCATE,
		"[EngineModel] loaded file=%s vertices=%d indices=%d materials=%d submodels=%d keyframes=%d bones=%d skeletonAnimations=%d",
		modelPath, modelStats->nNumVertices, modelStats->nNumIndices, modelStats->nNumMaterials,
		modelStats->nNumSubmodels, modelStats->nNumVertKeyframes,
		ModelSkeletonGetNumBones(modelHandle), ModelSkeletonGetNumAnimations(modelHandle));
	LogIntegration(geometryMessage);
	char keyframeParity[2];
	if (GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY", keyframeParity,
		sizeof(keyframeParity)) > 0 && keyframeParity[0] == '1' &&
		!Model::SetFixedKeyframeParityPose(modelHandle))
	{
		LogIntegration("Keyframe parity pose setup failed for Engine renderer model");
		SetIntegrationStatus("BasicEngine renderer integration - keyframe parity setup failed");
		RendererIntegrationShutdown();
		return false;
	}
	char keyframeFixture[2];
	g_bKeyframeAnimationFixtureActive = GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_KEYFRAME",
		keyframeFixture, sizeof(keyframeFixture)) > 0 && keyframeFixture[0] == '1';
	char skinnedFixture[2];
	g_bSkinnedAnimationFixtureActive = GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_SKINNED",
		skinnedFixture, sizeof(skinnedFixture)) > 0 && skinnedFixture[0] == '1';
	g_bAnimatedPoseFrameLogged = false;
	g_axInitialKeyframePositions.clear();
	if (g_bKeyframeAnimationFixtureActive || g_bSkinnedAnimationFixtureActive)
	{
		bool animationAvailable = false;
		if (g_bKeyframeAnimationFixtureActive)
			animationAvailable = ModelIsAnimated(modelHandle) && ModelAnimationIsPresent(modelHandle, ANIM_RUN);
		if (g_bSkinnedAnimationFixtureActive && ModelHasSkeleton(modelHandle) &&
			ModelSkeletonGetNumBones(modelHandle) > 0 && ModelSkeletonGetNumAnimations(modelHandle) > 0)
		{
			for (int i = 0; i < ModelSkeletonGetNumAnimations(modelHandle); ++i)
			{
				MODEL_SKELETON_ANIM_INFO animationInfo = {};
				if (ModelSkeletonGetAnimationInfo(modelHandle, i, &animationInfo) &&
					animationInfo.nAnimUse == ANIM_RUN && animationInfo.bLoaded && animationInfo.nNumFrames > 1)
					animationAvailable = true;
			}
		}
		if (!animationAvailable || modelStats->nNumVertices <= 0)
		{
			LogIntegration(g_bSkinnedAnimationFixtureActive ?
				"Skinned animation fixture requires an Engine skeleton with a loaded ANIM_RUN clip" :
				"Keyframe animation fixture requires an Engine model with ANIM_RUN keyframes");
			SetIntegrationStatus("BasicEngine renderer integration - animation fixture asset unsupported");
			RendererIntegrationShutdown();
			return false;
		}
		ModelSetAnimationImmediate(modelHandle, ANIM_RUN, 1, NULL, 0);
		CUSTOMVERTEX* vertices = ModelLockVertexBuffer(modelHandle);
		if (vertices == NULL)
		{
			SetIntegrationStatus("BasicEngine renderer integration - keyframe vertex read failed");
			RendererIntegrationShutdown();
			return false;
		}
		g_axInitialKeyframePositions.resize(modelStats->nNumVertices);
		for (int i = 0; i < modelStats->nNumVertices; ++i)
			g_axInitialKeyframePositions[i] = vertices[i].position;
		ModelUnlockVertexBuffer(modelHandle);
		LogIntegration(g_bSkinnedAnimationFixtureActive ? "Skinned model fixture selected ANIM_RUN" :
			"Keyframe animation fixture selected ANIM_RUN");
	}
	g_bParitySkinnedPoseActive = gbRendererParityMode && ModelHasSkeleton(modelHandle);
	g_bParitySkinnedPoseAnchored = false;
	if (g_bParitySkinnedPoseActive)
	{
		ModelSetAnimationImmediate(modelHandle, ANIM_RUN, 1, NULL, 0);
		ModelAnimationPause(modelHandle, TRUE);
		LogIntegration("Skeletal parity selected paused ANIM_RUN at 0.500 seconds");
	}
	if (!ConfigureSyntheticTurretAttachments(modelHandle))
	{
		SetIntegrationStatus("BasicEngine renderer integration - synthetic turret setup failed");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - Engine model lifecycle registered");
	char multiInstanceFixture[2];
	g_bSecondModelInstanceActive = false;
	char crossModelTransparencyFixture[2] = {};
	const bool exerciseMultipleModels =
		(GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_MULTI_INSTANCE", multiInstanceFixture, sizeof(multiInstanceFixture)) > 0 &&
			(multiInstanceFixture[0] == '1' || multiInstanceFixture[0] == '2')) ||
		(GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_CROSS_MODEL_TRANSPARENCY", crossModelTransparencyFixture,
			sizeof(crossModelTransparencyFixture)) > 0 && crossModelTransparencyFixture[0] == '1');
	g_bCrossModelTransparencyFixtureActive = crossModelTransparencyFixture[0] == '1' || multiInstanceFixture[0] == '2';
	if (exerciseMultipleModels)
	{
		if (!g_xSecondLoadedModel.Load(modelPath, 0, 1.0f, &g_xAssetBridge, &g_xSceneAdapter))
		{
			SetIntegrationStatus("BasicEngine renderer integration - second model instance load failed");
			RendererIntegrationShutdown();
			return false;
		}
		IdentityMatrix(&g_xSecondWorld);
		g_xSecondWorld._41 = 4.5f;
		g_xSecondWorldPosition.x = g_xSecondWorld._41;
		g_xSecondWorldPosition.y = g_xSecondWorld._42;
		g_xSecondWorldPosition.z = g_xSecondWorld._43;
		g_bSecondModelInstanceActive = true;
		std::vector<VECT> primaryRootVertices = g_xRootVertices;
		const AttachedHorizontalTurret primaryHorizontalTurret = g_xHorizontalTurret;
		const AttachedVerticalTurret primaryVerticalTurret = g_xVerticalTurret;
		if (!RegisterAttachedWheelModels(g_xSecondLoadedModel.GetHandle(), false))
		{
			SetIntegrationStatus("BasicEngine renderer integration - second instance attachments failed");
			RendererIntegrationShutdown();
			return false;
		}
		g_xRootVertices.swap(primaryRootVertices);
		g_xHorizontalTurret = primaryHorizontalTurret;
		g_xVerticalTurret = primaryVerticalTurret;
		if (g_bCrossModelTransparencyFixtureActive)
		{
			ModelMaterialData* primaryMaterial = maxModelRenderData[modelHandle].pMaterialData;
			ModelMaterialData* secondaryMaterial = maxModelRenderData[g_xSecondLoadedModel.GetHandle()].pMaterialData;
			if (primaryMaterial == NULL || secondaryMaterial == NULL)
			{
				SetIntegrationStatus("BasicEngine renderer integration - cross-model transparency fixture has no material");
				RendererIntegrationShutdown();
				return false;
			}
			primaryMaterial->SetBlendType(ModelMaterialData::ALPHABLEND);
			secondaryMaterial->SetBlendType(ModelMaterialData::ALPHABLEND);
			LogIntegration("Configured separated transparent subsets on two model roots");
		}
		LogIntegration("Registered translated second top-level model instance");
	}
	if (!RegisterAttachedWheelModels(modelHandle, true))
	{
		SetIntegrationStatus("BasicEngine renderer integration - attached wheel registration failed");
		RendererIntegrationShutdown();
		return false;
	}
	char lodFixture[2];
	if (GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_LOD", lodFixture, sizeof(lodFixture)) > 0 && lodFixture[0] == '1')
	{
		if (!ConfigureLODOverrideFixture(modelHandle))
		{
			SetIntegrationStatus("BasicEngine renderer integration - LOD fixture setup failed");
			RendererIntegrationShutdown();
			return false;
		}
	}
	if (gbRendererParityMode && gnRendererParityLODLevel > 0)
		ModelRenderLODOverride(modelHandle, gnRendererParityLODLevel);
	char wheelMotionFixture[2];
	if ((GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_WHEEL_MOTION", wheelMotionFixture, sizeof(wheelMotionFixture)) > 0 &&
		wheelMotionFixture[0] == '1') || (gbRendererParityMode && ModelGetWheelDisplayMode(modelHandle) == 6))
	{
		if (ModelGetWheelDisplayMode(modelHandle) != 6)
		{
			LogIntegration("Wheel motion fixture skipped: model is not wheel display mode 6");
		}
		else
		{
			ModelSetFrontWheelTurnRotation(modelHandle, 0.35f);
			ModelSetWheelSpinRotation(modelHandle, 1.1f);
			LogIntegration("Applied synthetic nonzero front wheel steering and wheel spin rotations");
		}
	}

	IdentityMatrix(&g_xWorld);
	IdentityMatrix(&g_xNormalTransform);
	ZeroMemory(&g_xDrawContext, sizeof(g_xDrawContext));
	g_xDrawContext.pWorld = &g_xWorld;
	g_xDrawContext.pNormalTransform = &g_xNormalTransform;
	g_xDrawContext.fAlphaCutoff = 0.5f;
	g_xDrawContext.bEnableRelief = false;
	g_xDrawContext.fReliefDepthScale = 1.0f;
	g_xDrawContext.hShadowMapTarget = g_hShadowMapTarget;
	g_xDrawContext.afShadowAtlas[0] = 0.0f;
	g_xDrawContext.afShadowAtlas[1] = 0.0f;
	g_xDrawContext.afShadowAtlas[2] = 1.0f;
	g_xDrawContext.afShadowAtlas[3] = 1.0f;
	g_xDrawContext.fShadowDepthBias = 0.005f;
	g_xDrawContext.fShadowStrength = 0.85f;
	g_xDrawContext.fShadowFloor = 0.35f;
	g_xDrawContext.bEnableShadows = true;
	g_xDrawContext.bEnableLighting = false;
	char lightingFixture[32];
	if (GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_LIGHTING", lightingFixture, sizeof(lightingFixture)) > 0)
	{
		g_xDrawContext.bEnableLighting = true;
		LogIntegration("Local-light parity fixture enabled material lighting");
	}
	if (g_bLegacyNoLightingFixtureActive) g_xDrawContext.bEnableLighting = true;
	if (gbRendererParityShadowReceiver)
	{
		if (!InitialiseParityShadowReceiver())
		{
			LogIntegration("Parity shadow receiver mesh initialization failed");
			RendererIntegrationShutdown();
			return false;
		}
		LogIntegration("Parity shadow receiver initialized");
	}
	return true;
}

void RendererIntegrationShutdown()
{
	g_xLegacyModelQueue.Shutdown();
	g_bLegacyModelRenderFixtureActive = false;
	g_szGPUCapturePath[0] = 0;
	InterfaceInstance* interfaceInstance = InterfaceInstanceMain();
	if (interfaceInstance != NULL) interfaceInstance->SetRendererSubmitCallback(NULL, NULL);
	g_axInterfaceDrawCommands.clear();
	RestoreLODOverrideFixture();
	ResetAttachedWheelModels();
	g_xParityShadowReceiverModel.Shutdown();
	if (g_bParityShadowReceiverMeshCreated) g_xParityShadowReceiverMesh.Release();
	g_bParityShadowReceiverMeshCreated = false;
	g_bParityShadowReceiverInitialized = false;
	g_xSecondLoadedModel.Free();
	g_bSecondModelInstanceActive = false;
	g_xLoadedModel.Free();
	g_xSceneAdapter.Shutdown();
	g_xMaterialProvider.Shutdown();
	g_xAssetBridge.Shutdown();
	if (g_bUIDrawBatchInitialized) g_xUIDrawBatch.Shutdown();
	g_bUIDrawBatchInitialized = false;
	if (g_nTextureArchiveHandle > 0) ArchiveRelease(g_nTextureArchiveHandle);
	g_nTextureArchiveHandle = NOTFOUND;
	if (g_pRenderer != NULL)
	{
		DestroyInterfaceTextures();
		DestroyInterfaceFontTextures();
		if (g_hShadowMapTarget.ulGeneration != 0) g_pRenderer->DestroyTexture(g_hShadowMapTarget);
		std::memset(&g_hShadowMapTarget, 0, sizeof(g_hShadowMapTarget));
		g_pRenderer->Shutdown();
		RendererBackendDestroy(g_pRenderer);
		g_pRenderer = NULL;
	}
	if (g_nInterfaceSmokeTexture != NOTFOUND)
	{
		InterfaceReleaseTexture(g_nInterfaceSmokeTexture);
		g_nInterfaceSmokeTexture = NOTFOUND;
	}
	if (g_pInterfaceSmokeSurface != NULL)
	{
		g_pInterfaceSmokeSurface->Release();
		g_pInterfaceSmokeSurface = NULL;
	}
	g_hWindow = NULL;
	g_bFrameStatusReported = false;
	g_bFirstFrameLogged = false;
	g_bUIFrameLogged = false;
	g_bTurretFrameLogged = false;
	g_bMultiInstanceFrameLogged = false;
	g_bInterfaceSinkFrameLogged = false;
}

void RendererIntegrationResize(uint32_t width, uint32_t height)
{
	if (g_pRenderer != NULL && width > 0 && height > 0) g_pRenderer->ResizeRenderSurface(width, height);
}

bool RendererIntegrationDraw()
{
	const bool parityPoseAnchoredAtFrameStart = g_bParitySkinnedPoseAnchored;
	if (!g_bFirstFrameLogged) LogIntegration("RendererIntegrationDraw entered");
	if (g_hWindow != NULL && !g_bFrameStatusReported)
		SetWindowTextA(g_hWindow, "BasicEngine renderer integration - drawing model");
	if (g_pRenderer == NULL)
	{
		if (!g_bFirstFrameLogged) LogIntegration("RendererIntegrationDraw has no backend");
		g_bFirstFrameLogged = true;
		if (g_hWindow != NULL) SetWindowTextA(g_hWindow, "BasicEngine renderer integration - backend unavailable");
		return false;
	}
	RECT clientRect = {};
	if (g_hWindow == NULL || !GetClientRect(g_hWindow, &clientRect) || clientRect.right <= 0 || clientRect.bottom <= 0) return false;
	if (!BuildCamera())
	{
		if (!g_bFirstFrameLogged) LogIntegration("Engine camera or primary directional light capture failed");
		g_bFirstFrameLogged = true;
		return false;
	}
	char lightingFixture[32];
	if (!g_bLightingFixtureStateLogged && GetEnvironmentVariableA("BASICENGINE_RENDERER_TEST_LIGHTING",
		lightingFixture, sizeof(lightingFixture)) > 0)
	{
		char message[128];
		_snprintf_s(message, sizeof(message), _TRUNCATE, "Lighting fixture state: point=%u spot=%u",
			g_xDrawContext.ulPointLightCount, g_xDrawContext.ulSpotLightCount);
		LogIntegration(message);
		g_bLightingFixtureStateLogged = true;
	}
	if (!gbRendererParity3DOnly && !CaptureInterfaceFrame())
	{
		if (!g_bInterfaceSinkFrameLogged) LogIntegration("Interface renderer command capture failed");
		SetWindowTextA(g_hWindow, "BasicEngine renderer integration - Interface capture failed");
		return false;
	}
	if (!g_pRenderer->BeginRenderFrame(0.035f, 0.055f, 0.086f, 1.0f))
	{
		if (!g_bFirstFrameLogged) LogIntegration("BeginRenderFrame failed");
		g_bFirstFrameLogged = true;
		SetWindowTextA(g_hWindow, "BasicEngine renderer integration - frame begin failed");
		return false;
	}
	bool drew = gbRendererParityInterfaceOnly ? true : g_xMaterialProvider.BeginRenderFrame();
	bool shadowPassComplete = false;
	RendererScissorRect surfaceScissor = { 0, 0, static_cast<uint32_t>(clientRect.right), static_cast<uint32_t>(clientRect.bottom) };
	if (!gbRendererParityInterfaceOnly)
	{
	const int rootHandle = g_xLoadedModel.GetHandle();
	RendererViewport shadowViewport = { 0, 0, g_ulShadowMapSize, g_ulShadowMapSize };
	RendererScissorRect shadowScissor = { 0, 0, g_ulShadowMapSize, g_ulShadowMapSize };
	RendererViewport surfaceViewport = { 0, 0, static_cast<uint32_t>(clientRect.right), static_cast<uint32_t>(clientRect.bottom) };
	EngineRendererBasicMaterialDrawContext shadowContext = g_xDrawContext;
	shadowContext.bShadowPass = true;
	shadowContext.bEnableShadows = false;
	EngineRendererBasicMaterialDrawContext secondShadowContext = shadowContext;
	secondShadowContext.pWorld = &g_xSecondWorld;
	EngineRendererSceneModelDraw shadowDraws[2] = {
		{ rootHandle, &shadowContext, false, &g_xRootWorldPosition, &g_xRenderCameraPosition },
		{ g_xSecondLoadedModel.GetHandle(), &secondShadowContext, false, &g_xSecondWorldPosition, &g_xRenderCameraPosition }
	};
	const uint32_t rootDrawCount = g_bSecondModelInstanceActive ? 2 : 1;
	EngineRendererSceneDrawStats shadowStats = {};
	if (drew)
	{
		drew = g_pRenderer->SetRenderTarget(g_hShadowMapTarget, 1.0f, 1.0f, 1.0f, 1.0f) &&
			g_pRenderer->SetViewport(shadowViewport) && g_pRenderer->SetScissorRect(shadowScissor);
		if (drew && g_bLODOverrideFixtureActive && !g_bAutomaticLODShadowLogged)
		{
			drew = VerifyAutomaticLODSelection(rootHandle, &shadowContext, true);
			if (drew) g_bAutomaticLODShadowLogged = true;
		}
		if (drew) drew = DrawLegacyModelRenderQueue(shadowDraws, rootDrawCount, true, &shadowStats);
		if (drew && g_bLODOverrideFixtureActive &&
			(shadowStats.ulHighLODModelCount != (rootDrawCount - 1) ||
			 (rootDrawCount == 1 && shadowStats.nLastSelectedLODModelHandle != g_nExpectedLODModelHandle) ||
			 maxModelRenderData[rootHandle].xStats.bLODUsed != g_ulExpectedLODLevel ||
			 (g_ulExpectedLODLevel == 1 && shadowStats.ulMediumLODModelCount != 1) ||
			 (g_ulExpectedLODLevel == 2 && shadowStats.ulLowLODModelCount != 1))) drew = false;
		if (!drew && !g_bFirstFrameLogged) LogIntegration("Primary model shadow draw failed");
		if (drew && rootHandle >= 0 && !g_bLegacyModelAttachmentQueueFixtureActive &&
			!g_bLegacyWheelsOnlyFixtureActive)
		{
			for (int i = 0; i < g_nWheelInstanceCount; ++i)
			{
				EngineRendererBasicMaterialDrawContext wheelShadowContext = shadowContext;
				if (g_bSecondModelInstanceActive && g_axWheelInstances[i].nRootHandle == g_xSecondLoadedModel.GetHandle())
					wheelShadowContext.pWorld = &g_xSecondWorld;
				if (!DrawAttachedWheel(g_axWheelInstances[i], g_axWheelInstances[i].nRootHandle, &wheelShadowContext, true)) drew = false;
			}
			if (drew && !DrawAttachedHorizontalTurret(rootHandle, &shadowContext, true)) drew = false;
			if (drew && !DrawAttachedVerticalTurret(rootHandle, &shadowContext, true)) drew = false;
		}
		shadowPassComplete = drew;
		const bool restoredSurface = g_pRenderer->SetDefaultRenderTarget() &&
			g_pRenderer->SetViewport(surfaceViewport) && g_pRenderer->SetScissorRect(surfaceScissor);
		drew = drew && restoredSurface;
	}
	if (drew)
	{
		g_xDrawContext.bShadowPass = false;
		EngineRendererBasicMaterialDrawContext secondDrawContext = g_xDrawContext;
		secondDrawContext.pWorld = &g_xSecondWorld;
		EngineRendererSceneModelDraw sceneDraws[2] = {
			{ rootHandle, &g_xDrawContext, false, &g_xRootWorldPosition, &g_xRenderCameraPosition },
			{ g_xSecondLoadedModel.GetHandle(), &secondDrawContext, false, &g_xSecondWorldPosition, &g_xRenderCameraPosition }
		};
		EngineRendererSceneDrawStats sceneStats = {};
		if (g_bLODOverrideFixtureActive && !g_bAutomaticLODMainLogged)
		{
			drew = VerifyAutomaticLODSelection(rootHandle, &g_xDrawContext, false);
			if (drew) g_bAutomaticLODMainLogged = true;
		}
		if (drew && g_bParityShadowReceiverInitialized)
		{
			const float receiverAmbient[4] = { 0.42f, 0.42f, 0.42f, 1.0f };
			const float receiverLightColor[4] = { 0.9f, 0.9f, 0.9f, 1.0f };
			EngineRendererBasicMaterialDrawContext receiverContext = g_xDrawContext;
			receiverContext.pfAmbient = receiverAmbient;
			receiverContext.pfLightColor = receiverLightColor;
			receiverContext.fShadowDepthBias = 0.002f;
			receiverContext.fShadowStrength = 1.0f;
			receiverContext.fShadowFloor = 0.15f;
			receiverContext.bEnableLighting = true;
			drew = g_xParityShadowReceiverModel.Draw(&g_xParityShadowReceiverData, &g_xMaterialProvider,
				&receiverContext, false, false);
			if (!drew && !g_bFirstFrameLogged) LogIntegration("Parity shadow receiver draw failed");
			if (drew && !g_bParityShadowReceiverFrameLogged)
			{
				LogIntegration("Parity shadow receiver draw completed");
				g_bParityShadowReceiverFrameLogged = true;
			}
		}
		if (drew) drew = DrawLegacyModelRenderQueue(sceneDraws, rootDrawCount, false, &sceneStats);
		if (drew && g_bParitySkinnedPoseActive && !g_bParitySkinnedPoseAnchored)
		{
			ModelSkeletonSetAnimationTime(rootHandle, 0.5f);
			g_bParitySkinnedPoseAnchored = true;
		}
		if (drew && RendererKeyframePoseChanged())
		{
			LogIntegration(g_bSkinnedAnimationFixtureActive ? "Renderer submitted changed skeletal skin pose" :
				"Renderer submitted changed keyframe pose");
			g_bAnimatedPoseFrameLogged = true;
		}
		if (!g_bFirstFrameLogged)
		{
			char sceneMessage[256];
			_snprintf_s(sceneMessage, sizeof(sceneMessage), _TRUNCATE,
				"Scene draw state: result=%d roots=%u multi=%d cross=%d opaque=%u transparent=%u highLOD=%u mediumLOD=%u lowLOD=%u",
				drew ? 1 : 0, rootDrawCount, g_bSecondModelInstanceActive ? 1 : 0,
				g_bCrossModelTransparencyFixtureActive ? 1 : 0,
				sceneStats.ulOpaqueSubsetCount, sceneStats.ulTransparentSubsetCount,
				sceneStats.ulHighLODModelCount, sceneStats.ulMediumLODModelCount,
				sceneStats.ulLowLODModelCount);
			LogIntegration(sceneMessage);
		}
		if (drew && g_bLODOverrideFixtureActive)
		{
			if (sceneStats.ulHighLODModelCount != (rootDrawCount - 1) ||
				(rootDrawCount == 1 && sceneStats.nLastSelectedLODModelHandle != g_nExpectedLODModelHandle) ||
				maxModelRenderData[rootHandle].xStats.bLODUsed != g_ulExpectedLODLevel ||
				(g_ulExpectedLODLevel == 1 && sceneStats.ulMediumLODModelCount != 1) ||
				(g_ulExpectedLODLevel == 2 && sceneStats.ulLowLODModelCount != 1)) drew = false;
			else if (!g_bLODFrameLogged)
			{
				LogIntegration("Forced LOD child selected in shadow and main scene passes");
				g_bLODFrameLogged = true;
			}
		}
		if (drew && g_bCrossModelTransparencyFixtureActive)
		{
			const bool verifiedOrder = sceneStats.bGlobalBlendOrderApplied && sceneStats.ulOpaqueSubsetCount > 0 &&
				sceneStats.ulTransparentSubsetCount >= 2 && sceneStats.nLastOpaqueModelHandle == g_xSecondLoadedModel.GetHandle() &&
				sceneStats.nFirstTransparentModelHandle == rootHandle &&
				sceneStats.nLastTransparentModelHandle == g_xSecondLoadedModel.GetHandle();
			if (!verifiedOrder)
			{
				char orderMessage[256];
				_snprintf_s(orderMessage, sizeof(orderMessage), _TRUNCATE,
					"Cross-model sort evidence failed: global=%d opaque=%u transparent=%u lastOpaque=%d firstBlend=%d lastBlend=%d",
					sceneStats.bGlobalBlendOrderApplied ? 1 : 0, sceneStats.ulOpaqueSubsetCount,
					sceneStats.ulTransparentSubsetCount, sceneStats.nLastOpaqueModelHandle,
					sceneStats.nFirstTransparentModelHandle, sceneStats.nLastTransparentModelHandle);
				LogIntegration(orderMessage);
				drew = false;
			}
			else if (!g_bCrossModelTransparencyFrameLogged)
			{
				LogIntegration("Cross-model opaque and back-to-front blend ordering verified");
				g_bCrossModelTransparencyFrameLogged = true;
			}
		}
		if (!drew && !g_bFirstFrameLogged) LogIntegration("Primary model main draw failed");
		if (drew && g_bArchiveMaterialFixtureActive && !g_bArchiveMaterialFrameLogged)
		{
			LogIntegration("Archive-backed material channel submitted in model draw");
			g_bArchiveMaterialFrameLogged = true;
		}
		if (drew && g_bExternalMaterialFixtureActive && !g_bExternalMaterialFrameLogged)
		{
			LogIntegration("External filesystem material channel submitted in model draw");
			g_bExternalMaterialFrameLogged = true;
		}
		if (drew && g_bSecondModelInstanceActive)
		{
			if (!g_bMultiInstanceFrameLogged)
			{
				LogIntegration("Multi-instance scene draw pass completed");
				g_bMultiInstanceFrameLogged = true;
			}
		}
		if (drew && rootHandle >= 0 && !g_bLegacyModelAttachmentQueueFixtureActive &&
			!g_bLegacyWheelsOnlyFixtureActive)
		{
			for (int i = 0; i < g_nWheelInstanceCount; ++i)
			{
				EngineRendererBasicMaterialDrawContext wheelDrawContext = g_xDrawContext;
				if (g_bSecondModelInstanceActive && g_axWheelInstances[i].nRootHandle == g_xSecondLoadedModel.GetHandle())
					wheelDrawContext.pWorld = &g_xSecondWorld;
				if (!DrawAttachedWheel(g_axWheelInstances[i], g_axWheelInstances[i].nRootHandle, &wheelDrawContext, false)) drew = false;
			}
			if (drew && !DrawAttachedHorizontalTurret(rootHandle, &g_xDrawContext, false)) drew = false;
			if (drew && !DrawAttachedVerticalTurret(rootHandle, &g_xDrawContext, false)) drew = false;
			if (drew && g_xHorizontalTurret.bActive && g_xVerticalTurret.bActive && !g_bTurretFrameLogged)
			{
				LogIntegration("Turret attachment draw pass completed");
				g_bTurretFrameLogged = true;
			}
		}
	}
	}
	if (drew && g_bUIDrawBatchInitialized && !gbRendererParity3DOnly)
	{
		drew = g_xUIDrawBatch.Begin(static_cast<uint32_t>(clientRect.right),
			static_cast<uint32_t>(clientRect.bottom), surfaceScissor) &&
			AppendInterfaceDrawCommands() && g_xUIDrawBatch.Flush();
		if (drew && !g_bUIFrameLogged)
		{
			LogIntegration("Renderer 2D overlay pass completed");
			LogIntegration("Interface command sink pass completed");
			if (g_ulCapturedFontVertices > 0) LogIntegration("Interface font sink pass completed");
			if (g_ulCapturedOverlayVertices > 0) LogIntegration("Interface textured overlay sink pass completed");
			if (g_ulCapturedJpegVertices > 0) LogIntegration("Interface buffered JPEG sink pass completed");
			if (g_ulCapturedTransformedVertices > 0) LogIntegration("Interface transform handoff completed");
			g_bUIFrameLogged = true;
			g_bInterfaceSinkFrameLogged = true;
		}
	}
	const bool captureRequested = g_szGPUCapturePath[0] != 0;
	const bool captureDeferred = captureRequested && g_bParitySkinnedPoseActive && !parityPoseAnchoredAtFrameStart;
	const bool captureQueued = captureDeferred || !captureRequested || g_pRenderer->RequestFrameReadback();
	if (captureRequested && !captureQueued)
	{
		LogIntegration("GPU frame readback request failed");
		g_szGPUCapturePath[0] = 0;
	}
	const bool presented = g_pRenderer->EndRenderFrame();
	if (captureRequested && captureQueued && !captureDeferred && presented)
	{
		std::vector<uint8_t> pixels;
		uint32_t width = 0, height = 0;
		if (g_pRenderer->GetFrameReadback(&pixels, &width, &height) &&
			WriteRendererCaptureBMP(g_szGPUCapturePath, pixels, width, height))
			LogIntegration("GPU frame readback capture written");
		else
			LogIntegration("GPU frame readback capture failed");
		g_szGPUCapturePath[0] = 0;
	}
	if (!g_bFirstFrameLogged)
	{
		char frameResult[128];
		_snprintf_s(frameResult, sizeof(frameResult), _TRUNCATE, "First frame: provider/draw=%s present=%s",
			drew ? "true" : "false", presented ? "true" : "false");
		LogIntegration(frameResult);
		if (gbRendererParityInterfaceOnly) LogIntegration("Interface-only parity frame completed");
		else LogIntegration(shadowPassComplete ? "Shadow pass: completed" : "Shadow pass: failed");
		g_bFirstFrameLogged = true;
	}
	if (!g_bFrameStatusReported || !drew || !presented)
	{
		if (drew && presented)
		{
			char status[128];
			_snprintf_s(status, sizeof(status), _TRUNCATE, "BasicEngine %s renderer - model draw active", g_pBackendName);
			SetWindowTextA(g_hWindow, status);
			g_bFrameStatusReported = true;
		}
		else
		{
			SetWindowTextA(g_hWindow, "BasicEngine renderer integration - model draw failed");
		}
	}
	return drew && presented;
}
