#include <StdWinInclude.h>
#include <StandardDef.h>

#include "RendererIntegration.h"

#include "../../Pub/LibCode/Engine/Renderer/EngineRendererModel.h"
#include "../../Pub/LibCode/Engine/Renderer/EngineRendererWICImageDecoder.h"

#include <cstdio>
#include <cstring>
#include <math.h>
#include <vector>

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
	EngineRendererLoadedModel g_xLoadedModel;
	ENGINEMATRIX g_xWorld;
	ENGINEMATRIX g_xNormalTransform;
	ENGINEMATRIX g_xView;
	ENGINEMATRIX g_xProjection;
	ENGINEMATRIX g_xLightViewProjection;
	EngineRendererBasicMaterialDrawContext g_xDrawContext;
	const char* g_pBackendName = "Renderer";
	bool g_bFrameStatusReported = false;
	bool g_bFirstFrameLogged = false;

	void LogIntegration(const char* message)
	{
		char path[MAX_PATH];
		const DWORD length = GetEnvironmentVariableA("BASICENGINE_RENDERER_LOG", path, MAX_PATH);
		if (length == 0 || length >= MAX_PATH) return;
		FILE* file = NULL;
		if (fopen_s(&file, path, "a") != 0 || file == NULL) return;
		fprintf(file, "%s\n", message);
		fclose(file);
	}

	void LogEngineDebug(const char* message)
	{
		LogIntegration(message);
	}
	float g_afAmbient[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float g_afLightDirection[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float g_afLightColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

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

	bool ReadTextureFile(void*, const char* path, std::vector<unsigned char>* bytes)
	{
		if (ReadFile(path, bytes)) return true;
		if (g_szModelDirectory[0] == 0 || path == NULL) return false;
		char modelRelativePath[MAX_PATH];
		const int count = _snprintf_s(modelRelativePath, sizeof(modelRelativePath), _TRUNCATE,
			"%s\\%s", g_szModelDirectory, path);
		return count > 0 && ReadFile(modelRelativePath, bytes);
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

	void SetIntegrationStatus(const char* status)
	{
		LogIntegration(status);
		if (g_hWindow != NULL) SetWindowTextA(g_hWindow, status);
	}

	void BuildCamera(float aspect)
	{
		const float eye[3] = { 5.0f, -2.0f, 1.5f };
		const float target[3] = { 0.0f, 0.0f, 1.0f };
		const float up[3] = { 0.0f, 0.0f, 1.0f };
		float z[3] = { target[0] - eye[0], target[1] - eye[1], target[2] - eye[2] };
		float length = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
		for (int i = 0; i < 3; ++i) z[i] /= length;
		float x[3] = { up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0] };
		length = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
		for (int i = 0; i < 3; ++i) x[i] /= length;
		const float y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
		IdentityMatrix(&g_xView);
		g_xView._11 = x[0]; g_xView._12 = y[0]; g_xView._13 = z[0];
		g_xView._21 = x[1]; g_xView._22 = y[1]; g_xView._23 = z[1];
		g_xView._31 = x[2]; g_xView._32 = y[2]; g_xView._33 = z[2];
		g_xView._41 = -(x[0] * eye[0] + x[1] * eye[1] + x[2] * eye[2]);
		g_xView._42 = -(y[0] * eye[0] + y[1] * eye[1] + y[2] * eye[2]);
		g_xView._43 = -(z[0] * eye[0] + z[1] * eye[1] + z[2] * eye[2]);
		IdentityMatrix(&g_xProjection);
		const float yScale = 1.0f / tanf(0.3926990817f);
		const float nearPlane = 0.01f;
		const float farPlane = 10000.0f;
		g_xProjection._11 = yScale / aspect;
		g_xProjection._22 = yScale;
		g_xProjection._33 = farPlane / (farPlane - nearPlane);
		g_xProjection._34 = 1.0f;
		g_xProjection._43 = -nearPlane * farPlane / (farPlane - nearPlane);
	}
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
	SetModelDirectory(modelPath);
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
	std::vector<unsigned char> vertexShader, pixelShader, shadowVertexShader, shadowPixelShader;
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_VS.bin", shaderFormat);
	const bool loadedVertexShader = LoadShader(shaderName, &vertexShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_PS.bin", shaderFormat);
	const bool loadedPixelShader = LoadShader(shaderName, &pixelShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_SHADOW_VS.bin", shaderFormat);
	const bool loadedShadowVertexShader = LoadShader(shaderName, &shadowVertexShader);
	_snprintf_s(shaderName, sizeof(shaderName), _TRUNCATE, "%s_ENGINE_MODEL_BASIC_SHADOW_PS.bin", shaderFormat);
	const bool loadedShadowPixelShader = LoadShader(shaderName, &shadowPixelShader);
	if (!loadedVertexShader || !loadedPixelShader || !loadedShadowVertexShader || !loadedShadowPixelShader)
	{
		SetIntegrationStatus("BasicEngine renderer integration - Engine shaders unavailable");
		RendererIntegrationShutdown();
		return false;
	}
	SetIntegrationStatus("BasicEngine renderer integration - Engine shaders loaded");
	g_xImageDecoder.SetFileReadCallback(ReadTextureFile, NULL);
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
	SetIntegrationStatus("BasicEngine renderer integration - Engine model lifecycle registered");

	IdentityMatrix(&g_xWorld);
	IdentityMatrix(&g_xNormalTransform);
	IdentityMatrix(&g_xLightViewProjection);
	ZeroMemory(&g_xDrawContext, sizeof(g_xDrawContext));
	g_xDrawContext.pWorld = &g_xWorld;
	g_xDrawContext.pNormalTransform = &g_xNormalTransform;
	g_xDrawContext.pLightViewProjection = &g_xLightViewProjection;
	g_xDrawContext.pfAmbient = g_afAmbient;
	g_xDrawContext.pfLightDirection = g_afLightDirection;
	g_xDrawContext.pfLightColor = g_afLightColor;
	g_xDrawContext.fAlphaCutoff = 0.5f;
	g_xDrawContext.bEnableRelief = false;
	g_xDrawContext.fReliefDepthScale = 1.0f;
	g_xDrawContext.bEnableShadows = false;
	return true;
}

void RendererIntegrationShutdown()
{
	g_xLoadedModel.Free();
	g_xSceneAdapter.Shutdown();
	g_xMaterialProvider.Shutdown();
	g_xAssetBridge.Shutdown();
	if (g_pRenderer != NULL)
	{
		g_pRenderer->Shutdown();
		RendererBackendDestroy(g_pRenderer);
		g_pRenderer = NULL;
	}
	g_hWindow = NULL;
	g_bFrameStatusReported = false;
	g_bFirstFrameLogged = false;
}

void RendererIntegrationResize(uint32_t width, uint32_t height)
{
	if (g_pRenderer != NULL && width > 0 && height > 0) g_pRenderer->ResizeRenderSurface(width, height);
}

bool RendererIntegrationDraw()
{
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
	BuildCamera(static_cast<float>(clientRect.right) / static_cast<float>(clientRect.bottom));
	g_xDrawContext.pView = &g_xView;
	g_xDrawContext.pProjection = &g_xProjection;
	if (!g_pRenderer->BeginRenderFrame(0.035f, 0.055f, 0.086f, 1.0f))
	{
		if (!g_bFirstFrameLogged) LogIntegration("BeginRenderFrame failed");
		g_bFirstFrameLogged = true;
		SetWindowTextA(g_hWindow, "BasicEngine renderer integration - frame begin failed");
		return false;
	}
	const bool drew = g_xMaterialProvider.BeginRenderFrame() &&
		g_xLoadedModel.Draw(&g_xDrawContext, false, false);
	const bool presented = g_pRenderer->EndRenderFrame();
	if (!g_bFirstFrameLogged)
	{
		char frameResult[128];
		_snprintf_s(frameResult, sizeof(frameResult), _TRUNCATE, "First frame: provider/draw=%s present=%s",
			drew ? "true" : "false", presented ? "true" : "false");
		LogIntegration(frameResult);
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
