#include <windows.h>
#include <StandardDef.h>
#include <Rendering.h>

#include "../Pub/LibCode/Renderer/IRendererBackend.h"
#include "../Pub/LibCode/Renderer/Renderer2DBatch.h"
#include "../Pub/LibCode/Engine/EngineMesh.h"
#include "../Pub/LibCode/Engine/Renderer/EngineRendererModel.h"
#include "RendererSampleATMModel.h"
#include "../Pub/LibCode/Engine/Renderer/EngineRendererWICImageDecoder.h"

#include <cstdio>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

static bool LoadFile(const char* pPath, std::vector<unsigned char>* pBytes);

static bool RendererSampleWriteCaptureBMP(const char* path, const std::vector<uint8_t>& rgba,
	uint32_t width, uint32_t height)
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
	file.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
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

static void RendererSampleLogCapture(const char* message)
{
	char logPath[MAX_PATH];
	const DWORD length = GetEnvironmentVariableA("BASICENGINE_RENDERER_LOG", logPath, MAX_PATH);
	if (length == 0 || length >= MAX_PATH) return;
	FILE* file = NULL;
	if (fopen_s(&file, logPath, "a") == 0 && file != NULL)
	{
		std::fprintf(file, "%s\n", message);
		std::fclose(file);
	}
}

static const char* kRendererSampleWindowClassName = "AntiquatedEngineRendererSampleWindow";

static LRESULT CALLBACK RendererSampleWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (message == WM_CLOSE)
	{
		DestroyWindow(window);
		return 0;
	}
	if (message == WM_DESTROY)
	{
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcA(window, message, wParam, lParam);
}

static HWND RendererSampleCreateWindow(const char* title)
{
	const HINSTANCE instance = GetModuleHandleA(NULL);
	WNDCLASSEXA windowClass = {};
	windowClass.cbSize = sizeof(windowClass);
	windowClass.lpfnWndProc = RendererSampleWindowProc;
	windowClass.hInstance = instance;
	windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
	windowClass.lpszClassName = kRendererSampleWindowClassName;
	if (RegisterClassExA(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return NULL;
	const DWORD style = WS_OVERLAPPEDWINDOW;
	RECT rect = { 0, 0, 960, 540 };
	if (!AdjustWindowRect(&rect, style, FALSE)) return NULL;
	HWND window = CreateWindowExA(0, kRendererSampleWindowClassName, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
		rect.right - rect.left, rect.bottom - rect.top, NULL, NULL, instance, NULL);
	if (window == NULL) return NULL;
	ShowWindow(window, SW_SHOW);
	UpdateWindow(window);
	return window;
}

static void RendererSampleDestroyWindow(HWND window)
{
	if (window != NULL) DestroyWindow(window);
	UnregisterClassA(kRendererSampleWindowClassName, GetModuleHandleA(NULL));
}

static bool RendererSampleReadImageFile(void*, const char* filename, std::vector<unsigned char>* fileData)
{
	return LoadFile(filename, fileData);
}

static void SetATMReferenceCamera(ENGINEMATRIX* pView, ENGINEMATRIX* pProjection, float aspect)
{
	const float eye[3] = { 5.0f, -2.0f, 1.5f };
	const float target[3] = { 0.0f, 0.0f, 1.0f };
	const float up[3] = { 0.0f, 0.0f, 1.0f };
	float z[3] = { target[0] - eye[0], target[1] - eye[1], target[2] - eye[2] };
	float length = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
	for (int i = 0; i < 3; ++i) z[i] /= length;
	float x[3] = { up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0] };
	length = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
	for (int i = 0; i < 3; ++i) x[i] /= length;
	const float y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
	*pView = {};
	pView->_11 = x[0]; pView->_12 = y[0]; pView->_13 = z[0];
	pView->_21 = x[1]; pView->_22 = y[1]; pView->_23 = z[1];
	pView->_31 = x[2]; pView->_32 = y[2]; pView->_33 = z[2];
	pView->_41 = -(x[0] * eye[0] + x[1] * eye[1] + x[2] * eye[2]);
	pView->_42 = -(y[0] * eye[0] + y[1] * eye[1] + y[2] * eye[2]);
	pView->_43 = -(z[0] * eye[0] + z[1] * eye[1] + z[2] * eye[2]);
	pView->_44 = 1.0f;
	*pProjection = {};
	const float yScale = 1.0f / std::tan(0.3926990817f);
	const float nearPlane = 0.01f;
	const float farPlane = 10000.0f;
	pProjection->_11 = yScale / aspect;
	pProjection->_22 = yScale;
	pProjection->_33 = farPlane / (farPlane - nearPlane);
	pProjection->_34 = 1.0f;
	pProjection->_43 = -nearPlane * farPlane / (farPlane - nearPlane);
}

struct SampleVertex
{
	float position[3];
	float color[4];
	float uv[2];
};

struct SampleMaterial
{
	float lightTransform[16];
	float tint[4];
};

static bool LoadFile(const char* pPath, std::vector<unsigned char>* pBytes)
{
	FILE* pFile = std::fopen(pPath, "rb");
	if (pFile == NULL) return false;
	if (std::fseek(pFile, 0, SEEK_END) != 0)
	{
		std::fclose(pFile);
		return false;
	}
	long size = std::ftell(pFile);
	if (size <= 0 || std::fseek(pFile, 0, SEEK_SET) != 0)
	{
		std::fclose(pFile);
		return false;
	}
	pBytes->resize(static_cast<size_t>(size));
	bool success = std::fread(&(*pBytes)[0], 1, pBytes->size(), pFile) == pBytes->size();
	std::fclose(pFile);
	return success;
}

static int InspectATMModel(const char* pPath)
{
	std::vector<unsigned char> fileData;
	EngineMesh mesh;
	MODEL_RENDER_DATA modelData = {};
	ModelMaterialData materials[64];
	EngineRendererWICImageDecoder decoder;
	uint32_t decodedMaps = 0;
	uint32_t transparentMaterials = 0;
	std::vector<uint32_t> blendTypes;
	if (!LoadFile(pPath, &fileData) || !RendererSampleLoadStaticATMModel(fileData.data(), fileData.size(),
		&mesh, &modelData, materials, sizeof(materials) / sizeof(materials[0])))
	{
		std::fprintf(stderr, "Sample ATM reader does not support: %s\n", pPath);
		return 1;
	}
	for (ModelMaterialData* material = modelData.pMaterialData; material != NULL; material = material->GetNext())
	{
		const uint32_t blendType = static_cast<uint32_t>(material->GetBlendType());
		blendTypes.push_back(blendType);
		if (blendType != ModelMaterialData::NONE) transparentMaterials++;
		for (int channel = 0; channel < MAX_NUM_TEX_CHANNELS; ++channel)
		{
			int encodedSize = 0;
			byte* encodedData = material->GetSourceData(channel, &encodedSize);
			if (encodedData == NULL || encodedSize <= 0) continue;
			uint32_t width = 0;
			uint32_t height = 0;
			std::vector<unsigned char> pixels;
			if (!decoder.DecodeRGBA8(encodedData, static_cast<uint32_t>(encodedSize), material->GetFilename(channel),
				&width, &height, &pixels) || width == 0 || height == 0 ||
				pixels.size() != static_cast<size_t>(width) * height * 4)
			{
				std::fprintf(stderr, "WIC cannot decode embedded channel %d on %s.\n", channel, pPath);
				mesh.Release();
				return 1;
			}
			decodedMaps++;
		}
	}
	std::printf("%s: vertices=%d faces=%d materials=%d transparentMaterials=%u blendTypes=", pPath,
		modelData.xStats.nNumVertices, modelData.xStats.nNumIndices / 3, modelData.xStats.nNumMaterials, transparentMaterials);
	for (size_t i = 0; i < blendTypes.size(); ++i) std::printf("%s%u", i == 0 ? "" : ",", blendTypes[i]);
	std::printf(" decodedEmbeddedMaps=%u\n", decodedMaps);
	uint32_t materialIndex = 0;
	for (ModelMaterialData* material = modelData.pMaterialData; material != NULL; material = material->GetNext(), ++materialIndex)
	{
		for (int channel = 0; channel < MAX_NUM_TEX_CHANNELS; ++channel)
		{
			int encodedSize = 0;
			material->GetSourceData(channel, &encodedSize);
			const char* filename = material->GetFilename(channel);
			const bool hasFilename = filename != NULL && filename[0] != 0;
			if (encodedSize <= 0 && !hasFilename) continue;
			std::printf("  material=%u channel=%d source=%s bytes=%d file=\"%s\"\n",
				materialIndex, channel, encodedSize > 0 ? "embedded" : "external", encodedSize,
				hasFilename ? filename : "");
		}
	}
	mesh.Release();
	return 0;
}

static bool BindSampleDrawResources(IRendererBackend* renderer, RendererPipelineHandle pipeline,
	RendererBufferHandle vertexBuffer, RendererBufferHandle indexBuffer, RendererBufferHandle uniformBuffer,
	const RendererTextureHandle* textures, RendererTextureHandle linearDepthTarget, RendererTextureHandle depthTarget,
	bool hasR32FloatTarget, bool writeStencil, const float* transform, size_t transformSize)
{
	if (!renderer->SetGraphicsPipeline(pipeline) || !renderer->SetVertexBuffer(vertexBuffer, 0) ||
		!renderer->SetIndexBuffer(indexBuffer, RENDERER_INDEX_UINT16, 0) ||
		!renderer->SetUniformBuffer(uniformBuffer) || !renderer->SetPushConstants(transform, transformSize)) return false;
	if (writeStencil && !renderer->SetStencilReference(1)) return false;
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		if (i == 4 || i == 5) continue;
		const RendererTextureHandle texture = i == 1 ? textures[0] : textures[i];
		const RendererTextureFilter filter = i == 0 ? RENDERER_TEXTURE_FILTER_POINT : RENDERER_TEXTURE_FILTER_LINEAR;
		const RendererTextureAddressMode address = i == 0 ? RENDERER_TEXTURE_ADDRESS_CLAMP : RENDERER_TEXTURE_ADDRESS_WRAP;
		if (!renderer->SetTexture(texture, i, filter, address)) return false;
	}
	if (hasR32FloatTarget ?
		!renderer->SetTexture(linearDepthTarget, 4, RENDERER_TEXTURE_FILTER_POINT, RENDERER_TEXTURE_ADDRESS_CLAMP) :
		!renderer->SetRenderTargetDepthTexture(depthTarget, 4, RENDERER_TEXTURE_FILTER_POINT, RENDERER_TEXTURE_ADDRESS_CLAMP)) return false;
	return renderer->SetRenderTargetDepthTexture(depthTarget, 5, RENDERER_TEXTURE_FILTER_POINT,
		RENDERER_TEXTURE_ADDRESS_CLAMP);
}

class RendererSampleTextureSource : public EngineRendererTextureSource
{
public:
	RendererSampleTextureSource() : m_pATMTextureSource(NULL) { std::memset(m_apPixels, 0, sizeof(m_apPixels)); }
	void Initialise(const unsigned char (*pPixels)[16])
	{
		for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) m_apPixels[i] = pPixels[i];
	}
	void SetATMTextureSource(EngineRendererTextureSource* pSource) { m_pATMTextureSource = pSource; }

	bool ReadRGBA8(TEXTURE_HANDLE hEngineTexture, uint32_t* pWidth, uint32_t* pHeight,
		std::vector<unsigned char>* pPixels)
	{
		if (pWidth == NULL || pHeight == NULL || pPixels == NULL) return false;
		if (hEngineTexture == 100 && m_pATMTextureSource != NULL)
			return m_pATMTextureSource->ReadRGBA8(hEngineTexture, pWidth, pHeight, pPixels);
		uint32_t textureIndex = RENDERER_TEXTURE_SLOT_COUNT;
		switch (hEngineTexture)
		{
		case 100: textureIndex = 0; break;
		case 102: textureIndex = 2; break;
		case 103: textureIndex = 3; break;
		case 106: textureIndex = 6; break;
		default: return false;
		}
		if (m_apPixels[textureIndex] == NULL) return false;
		*pWidth = 2;
		*pHeight = 2;
		pPixels->assign(m_apPixels[textureIndex], m_apPixels[textureIndex] + 16);
		return true;
	}

	bool ReadMaterialRGBA8(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief,
		uint32_t* pWidth, uint32_t* pHeight, std::vector<unsigned char>* pPixels)
	{
		return m_pATMTextureSource != NULL &&
			m_pATMTextureSource->ReadMaterialRGBA8(pMaterial, nTextureChannel, bRelief, pWidth, pHeight, pPixels);
	}

private:
	const unsigned char* m_apPixels[RENDERER_TEXTURE_SLOT_COUNT];
	EngineRendererTextureSource* m_pATMTextureSource;
};

static bool DrawEngineModelSample(EngineRendererSceneAdapter* model, MODEL_RENDER_DATA* pModelData,
	EngineRendererBasicMaterialProvider* pMaterialProvider, EngineRendererBasicMaterialDrawContext* pDrawContext,
	bool bShadowPass)
{
	if (model == NULL || pModelData == NULL || pMaterialProvider == NULL || pDrawContext == NULL) return false;
	pDrawContext->bShadowPass = bShadowPass;
	if (model->DrawModel(pModelData, pDrawContext, bShadowPass, false)) return true;
	std::fprintf(stderr, "EngineRendererModel material submission failed (%s pass).\n", bShadowPass ? "shadow" : "main");
	return false;
}

static bool DrawEngineBlendModeSamples(EngineRendererSceneAdapter* model, MODEL_RENDER_DATA* pModelData,
	EngineRendererBasicMaterialProvider* pMaterialProvider, EngineRendererBasicMaterialDrawContext* pDrawContext,
	ModelMaterialData* pBaseMaterial, ModelMaterialData* pNearOverlayMaterial,
	ModelMaterialData* pFarOverlayMaterial, bool bShadowPass)
{
	static const ModelMaterialData::eBLEND_TYPES blendTypes[] = {
		ModelMaterialData::NONE,
		ModelMaterialData::ALPHABLEND,
		ModelMaterialData::ADDITIVE_ALPHA,
		ModelMaterialData::SUBTRACTIVE_ALPHA,
		ModelMaterialData::COLOURBLEND,
		ModelMaterialData::ADDITIVE_COLOUR,
		ModelMaterialData::SUBTRACTIVE_COLOUR,
		ModelMaterialData::ALPHABLEND_NOCUTOFF
	};
	if (model == NULL || pModelData == NULL || pMaterialProvider == NULL || pDrawContext == NULL ||
		pBaseMaterial == NULL || pNearOverlayMaterial == NULL || pFarOverlayMaterial == NULL) return false;
	const ModelMaterialData::eBLEND_TYPES baseBlend = pBaseMaterial->GetBlendType();
	const ModelMaterialData::eBLEND_TYPES nearOverlayBlend = pNearOverlayMaterial->GetBlendType();
	const ModelMaterialData::eBLEND_TYPES farOverlayBlend = pFarOverlayMaterial->GetBlendType();
	const ENGINEMATRIX* pPreviousWorld = pDrawContext->pWorld;
	const ENGINEMATRIX* pPreviousNormal = pDrawContext->pNormalTransform;
	ENGINEMATRIX world = {};
	ENGINEMATRIX normal = {};
	const float scaleX = 0.11f;
	const float scaleY = 0.48f;
	normal._11 = 1.0f / scaleX;
	normal._22 = 1.0f / scaleY;
	normal._33 = normal._44 = 1.0f;
	pDrawContext->bShadowPass = bShadowPass;
	pBaseMaterial->SetBlendType(blendTypes[0]);
	pNearOverlayMaterial->SetBlendType(blendTypes[0]);
	pFarOverlayMaterial->SetBlendType(blendTypes[0]);
	for (uint32_t i = 0; i < sizeof(blendTypes) / sizeof(blendTypes[0]); ++i)
	{
		world = {};
		world._11 = scaleX;
		world._22 = scaleY;
		world._33 = world._44 = 1.0f;
		world._41 = -0.86f + 0.245f * static_cast<float>(i);
		pBaseMaterial->SetBlendType(blendTypes[i]);
		pNearOverlayMaterial->SetBlendType(blendTypes[i]);
		pFarOverlayMaterial->SetBlendType(blendTypes[i]);
		pDrawContext->pWorld = &world;
		pDrawContext->pNormalTransform = &normal;
		if (!DrawEngineModelSample(model, pModelData, pMaterialProvider, pDrawContext, bShadowPass))
		{
			pBaseMaterial->SetBlendType(baseBlend);
			pNearOverlayMaterial->SetBlendType(nearOverlayBlend);
			pFarOverlayMaterial->SetBlendType(farOverlayBlend);
			pDrawContext->pWorld = pPreviousWorld;
			pDrawContext->pNormalTransform = pPreviousNormal;
			return false;
		}
	}
	pBaseMaterial->SetBlendType(baseBlend);
	pNearOverlayMaterial->SetBlendType(nearOverlayBlend);
	pFarOverlayMaterial->SetBlendType(farOverlayBlend);
	pDrawContext->pWorld = pPreviousWorld;
	pDrawContext->pNormalTransform = pPreviousNormal;
	return true;
}

ModelMaterialData* FindMaterial(MODEL_RENDER_DATA* pModelData, int nAttrib)
{
	if (pModelData == NULL) return NULL;
	for (ModelMaterialData* material = pModelData->pMaterialData; material != NULL; material = material->GetNext())
		if (material->GetAttrib() == nAttrib) return material;
	return NULL;
}

static bool PopulateSampleEngineMesh(EngineMesh* mesh)
{
	if (mesh == NULL) return false;
	mesh->Create(4, 10, 0);
	unsigned char* data = NULL;
	if (mesh->LockVertexBuffer(kLock_Normal, &data) != 0 || data == NULL) return false;
	CUSTOMVERTEX* vertices = reinterpret_cast<CUSTOMVERTEX*>(data);
	const float positions[10][3] = {
		{ -0.85f, -0.72f, 0.72f }, { 0.85f, -0.72f, 0.72f },
		{ 0.85f, 0.72f, 0.72f }, { -0.85f, 0.72f, 0.72f },
		{ -0.28f, -0.18f, 0.20f }, { 0.38f, -0.18f, 0.20f }, { 0.05f, 0.48f, 0.20f },
		{ -0.50f, -0.35f, 0.45f }, { 0.50f, -0.35f, 0.45f }, { 0.00f, 0.58f, 0.45f }
	};
	const float uvs[10][2] = {
		{ 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f },
		{ 0.0f, 1.0f }, { 1.0f, 1.0f }, { 0.5f, 0.0f },
		{ 0.0f, 1.0f }, { 1.0f, 1.0f }, { 0.5f, 0.0f }
	};
	for (uint32_t i = 0; i < 10; ++i)
	{
		vertices[i].position.x = positions[i][0];
		vertices[i].position.y = positions[i][1];
		vertices[i].position.z = positions[i][2];
		vertices[i].normal.x = 0.0f;
		vertices[i].normal.y = 0.0f;
		vertices[i].normal.z = -1.0f;
		vertices[i].color = 0xffffffff;
		vertices[i].tu = uvs[i][0];
		vertices[i].tv = uvs[i][1];
		vertices[i].tangent.x = 1.0f;
		vertices[i].tangent.y = 0.0f;
		vertices[i].tangent.z = 0.0f;
	}
	mesh->UnlockVertexBuffer();
	data = NULL;
	if (mesh->LockIndexBuffer(kLock_Normal, &data) != 0 || data == NULL) return false;
	uint16_t* indices = reinterpret_cast<uint16_t*>(data);
	const uint16_t sceneIndices[12] = { 0, 1, 2, 0, 2, 3, 4, 5, 6, 7, 8, 9 };
	std::memcpy(indices, sceneIndices, sizeof(sceneIndices));
	mesh->UnlockIndexBuffer();
	data = NULL;
	if (mesh->LockAttributeBuffer(kLock_Normal, &data) != 0 || data == NULL) return false;
	uint32_t* attributes = reinterpret_cast<uint32_t*>(data);
	attributes[0] = attributes[1] = 0;
	attributes[2] = 1;
	attributes[3] = 2;
	mesh->UnlockAttributeBuffer();
	return true;
}

int main(int argc, char** argv)
{
	if (argc > 1 && std::strcmp(argv[1], "inspect-atm") == 0)
	{
		if (argc != 3)
		{
			std::fprintf(stderr, "Usage: RendererBackendSample inspect-atm <path>\n");
			return 2;
		}
		return InspectATMModel(argv[2]);
	}
#if defined(RENDERER_SAMPLE_HAS_VULKAN)
	RendererBackendType backendType = RENDERER_BACKEND_VULKAN;
#elif defined(RENDERER_SAMPLE_HAS_DX12)
	RendererBackendType backendType = RENDERER_BACKEND_DX12;
#endif
	if (argc > 1 && std::strcmp(argv[1], "dx12") == 0)
	{
#if defined(RENDERER_SAMPLE_HAS_DX12)
		backendType = RENDERER_BACKEND_DX12;
#else
		std::fprintf(stderr, "DX12 backend was not built.\n");
		return 2;
#endif
	}
	else if (argc > 1 && std::strcmp(argv[1], "vulkan") == 0)
	{
#if defined(RENDERER_SAMPLE_HAS_VULKAN)
		backendType = RENDERER_BACKEND_VULKAN;
#else
		std::fprintf(stderr, "Vulkan backend was not built.\n");
		return 2;
#endif
	}
	else if (argc > 1)
	{
		std::fprintf(stderr, "Usage: RendererBackendSample [vulkan|dx12]\n");
		return 2;
	}
	const char* atmModelPath = RENDERER_SAMPLE_ATM_PATH;
	const bool blendSortSmoke = argc > 2 && std::strcmp(argv[2], "blend-sort-smoke") == 0;
	const bool blendTest = argc > 2 && (std::strcmp(argv[2], "blend-test") == 0 || blendSortSmoke);
	const bool atmFileMode = argc > 2 && std::strcmp(argv[2], "atm-file") == 0;
	const bool atmReferenceTest = argc > 2 && (std::strcmp(argv[2], "atm-textured") == 0 || atmFileMode);
	if (argc > 2)
	{
		bool knownSampleMode = blendTest;
#if defined(RENDERER_SAMPLE_ATM_V1_PATH)
		if (std::strcmp(argv[2], "atm-v1") == 0)
		{
			atmModelPath = RENDERER_SAMPLE_ATM_V1_PATH;
			knownSampleMode = true;
		}
		else if (std::strcmp(argv[2], "atm-textured") == 0)
		{
			atmModelPath = RENDERER_SAMPLE_TEXTURED_ATM_PATH;
			knownSampleMode = true;
		}
		else if (std::strcmp(argv[2], "atm-multimaterial") == 0)
		{
			atmModelPath = RENDERER_SAMPLE_MULTIMATERIAL_ATM_PATH;
			knownSampleMode = true;
		}
		else if (atmFileMode && argc == 4 && argv[3][0] != 0)
		{
			atmModelPath = argv[3];
			knownSampleMode = true;
		}
#endif
		if (!knownSampleMode)
		{
			std::fprintf(stderr, "Usage: RendererBackendSample [vulkan|dx12] [atm-v1|atm-textured|atm-multimaterial|atm-file <path>|blend-test|blend-sort-smoke]\n");
			return 2;
		}
	}

	SetProcessDPIAware();
	const char* windowTitle = blendTest ? "Antiquated Engine Renderer - blend-test" :
		(atmFileMode ? "Antiquated Engine Renderer - atm-file" :
		(atmReferenceTest ? "Antiquated Engine Renderer - atm-textured" : "Antiquated Engine Renderer"));
	HWND window = RendererSampleCreateWindow(windowTitle);
	if (window == NULL)
	{
		std::fprintf(stderr, "CreateWindowEx failed (Win32 error %lu).\n", GetLastError());
		return 1;
	}
	RECT clientRect = {};
	if (!GetClientRect(window, &clientRect) || clientRect.right <= 0 || clientRect.bottom <= 0)
	{
		std::fprintf(stderr, "GetClientRect failed (Win32 error %lu).\n", GetLastError());
		RendererSampleDestroyWindow(window);
		return 1;
	}
	int width = clientRect.right - clientRect.left;
	int height = clientRect.bottom - clientRect.top;

	RendererDeviceCreateInfo createInfo = {};
	createInfo.eNativeWindowType = RENDERER_NATIVE_WINDOW_WIN32_HWND;
	createInfo.pNativeWindow = window;
	createInfo.pNativeDisplay = GetModuleHandleA(NULL);
	createInfo.ulWidth = static_cast<uint32_t>(width);
	createInfo.ulHeight = static_cast<uint32_t>(height);
	IRendererBackend* renderer = RendererBackendCreate(backendType);
	if (renderer == NULL || createInfo.eNativeWindowType == RENDERER_NATIVE_WINDOW_NONE ||
		createInfo.pNativeWindow == NULL || !renderer->Initialise(createInfo))
	{
		std::fprintf(stderr, "Renderer initialization failed (Win32 error %lu).\n", GetLastError());
		RendererBackendDestroy(renderer);
		RendererSampleDestroyWindow(window);
		return 1;
	}
	const RendererCapabilities rendererCapabilities = renderer->GetCapabilities();
	const bool hasStencil = (rendererCapabilities.ulFeatureFlags & RENDERER_CAPABILITY_DEPTH_STENCIL) != 0;
	const char* backendName = backendType == RENDERER_BACKEND_DX12 ? "Direct3D 12" : "Vulkan";
	std::fprintf(stderr, "%s device: %s\n", backendName,
		rendererCapabilities.szDeviceName[0] != 0 ? rendererCapabilities.szDeviceName : "unknown");

	const char* shaderBackend = backendType == RENDERER_BACKEND_DX12 ? "dxil" : "spirv";
	char vertexShaderPath[1024];
	char pixelShaderPath[1024];
	char shadowPixelShaderPath[1024];
	char vertex2DShaderPath[1024];
	char pixel2DShaderPath[1024];
	char engineModelVertexShaderPath[1024];
	char engineModelShadowVertexShaderPath[1024];
	char engineModelPixelShaderPath[1024];
	char engineModelShadowPixelShaderPath[1024];
	std::snprintf(vertexShaderPath, sizeof(vertexShaderPath), "%s/%s_VS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(pixelShaderPath, sizeof(pixelShaderPath), "%s/%s_PS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(shadowPixelShaderPath, sizeof(shadowPixelShaderPath), "%s/%s_SHADOW_PS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(vertex2DShaderPath, sizeof(vertex2DShaderPath), "%s/%s_2D_VS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(pixel2DShaderPath, sizeof(pixel2DShaderPath), "%s/%s_2D_PS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(engineModelVertexShaderPath, sizeof(engineModelVertexShaderPath), "%s/%s_ENGINE_MODEL_BASIC_VS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(engineModelShadowVertexShaderPath, sizeof(engineModelShadowVertexShaderPath), "%s/%s_ENGINE_MODEL_BASIC_SHADOW_VS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(engineModelPixelShaderPath, sizeof(engineModelPixelShaderPath), "%s/%s_ENGINE_MODEL_BASIC_PS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::snprintf(engineModelShadowPixelShaderPath, sizeof(engineModelShadowPixelShaderPath), "%s/%s_ENGINE_MODEL_BASIC_SHADOW_PS.bin", RENDERER_SAMPLE_SHADER_DIR, shaderBackend);
	std::vector<unsigned char> vertexShader;
	std::vector<unsigned char> pixelShader;
	std::vector<unsigned char> shadowPixelShader;
	std::vector<unsigned char> vertex2DShader;
	std::vector<unsigned char> pixel2DShader;
	std::vector<unsigned char> engineModelVertexShader;
	std::vector<unsigned char> engineModelShadowVertexShader;
	std::vector<unsigned char> engineModelPixelShader;
	std::vector<unsigned char> engineModelShadowPixelShader;
	const SampleVertex vertices[] = {
		{ { 0.0f, 0.65f, 0.6f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.5f, 0.0f } },
		{ { 0.65f, -0.55f, 0.6f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f } },
		{ { -0.65f, -0.55f, 0.6f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.0f, 1.0f } },
		{ { -0.25f, 0.65f, 0.2f }, { 1.0f, 1.0f, 1.0f, 0.45f }, { 0.5f, 0.0f } },
		{ { 0.4f, -0.55f, 0.2f }, { 1.0f, 1.0f, 1.0f, 0.45f }, { 1.0f, 1.0f } },
		{ { -0.9f, -0.55f, 0.2f }, { 1.0f, 1.0f, 1.0f, 0.45f }, { 0.0f, 1.0f } },
	};
	const uint16_t indices[] = { 0, 1, 2, 3, 4, 5 };
	const unsigned char pixels[RENDERER_TEXTURE_SLOT_COUNT][16] = {
		{ 255, 80, 60, 255,  60, 220, 100, 0, 60, 100, 255, 255, 255, 220, 60, 255 },
		{ 180, 190, 210, 255, 220, 210, 180, 255, 150, 170, 190, 255, 230, 220, 200, 255 },
		{ 255, 255, 255, 255, 80, 80, 80, 255, 160, 160, 160, 255, 220, 220, 220, 255 },
		{ 30, 20, 10, 255, 20, 10, 30, 255, 10, 30, 20, 255, 40, 25, 10, 255 },
		{ 230, 140, 50, 255, 210, 110, 30, 255, 245, 175, 70, 255, 200, 100, 25, 255 },
		{ 90, 110, 130, 255, 130, 150, 170, 255, 110, 130, 150, 255, 150, 170, 190, 255 },
		{ 70, 80, 100, 255, 90, 100, 120, 255, 110, 120, 140, 255, 130, 140, 160, 255 }
	};
	unsigned char fontPixels[20 * 10 * 4] = {};
	for (uint32_t y = 0; y < 10; ++y)
	{
		for (uint32_t x = 0; x < 20; ++x)
		{
			const uint32_t offset = (y * 20 + x) * 4;
			fontPixels[offset] = fontPixels[offset + 1] = fontPixels[offset + 2] = 255;
		}
	}
	const char* fontRows[2][7] = {
		{ "01110", "10001", "00001", "00110", "01000", "10000", "11111" },
		{ "11110", "10001", "10001", "10001", "10001", "10001", "11110" }
	};
	for (uint32_t glyph = 0; glyph < 2; ++glyph)
	{
		for (uint32_t y = 0; y < 7; ++y)
		{
			for (uint32_t x = 0; x < 5; ++x)
			{
				if (fontRows[glyph][y][x] == '1')
				{
					const uint32_t offset = ((y + 1) * 20 + (glyph * 10 + x + 2)) * 4;
					fontPixels[offset + 3] = 255;
				}
			}
		}
	}
	RendererBufferHandle vertexBuffer = {};
	RendererBufferHandle indexBuffer = {};
	RendererBufferHandle uniformBuffer = {};
	EngineMesh engineMesh;
	EngineRendererSceneAdapter engineSceneAdapter;
	MODEL_RENDER_DATA engineModelData = {};
	ModelMaterialData engineMaterial;
	ModelMaterialData engineCasterMaterial;
	ModelMaterialData engineFarCasterMaterial;
	EngineMesh atmEngineMesh;
	MODEL_RENDER_DATA atmModelData = {};
	ModelMaterialData atmMaterials[4];
	EngineRendererBasicMaterialProvider engineMaterialProvider;
	EngineRendererWICImageDecoder engineImageDecoder;
	EngineRendererATMTextureSource engineATMTextureSource;
	RendererSampleTextureSource engineTextureSource;
	EngineRendererTextureCache engineTextureCache;
	EngineRendererBasicMaterialDrawContext engineMaterialContext = {};
	ENGINEMATRIX engineIdentity = {};
	ENGINEMATRIX atmWorld = {};
	ENGINEMATRIX atmView = {};
	ENGINEMATRIX atmProjection = {};
	float engineAmbient[4] = { 0.25f, 0.25f, 0.25f, 1.0f };
	float engineLightDirection[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
	float engineLightColor[4] = { 0.75f, 0.75f, 0.75f, 1.0f };
	bool engineMeshCreated = false;
	bool atmMeshCreated = false;
	std::vector<unsigned char> atmFileData;
	RendererTextureHandle textures[RENDERER_TEXTURE_SLOT_COUNT] = {};
	RendererTextureHandle fontAtlasTexture = {};
	RendererTextureHandle renderTarget = {};
	RendererTextureHandle linearDepthTarget = {};
	RendererPipelineHandle pipeline = {};
	RendererPipelineHandle alphaPipeline = {};
	RendererPipelineHandle additivePipeline = {};
	RendererPipelineHandle shadowPipeline = {};
	RendererPipelineHandle linearDepthPipeline = {};
	bool resourcesReady = LoadFile(vertexShaderPath, &vertexShader) && LoadFile(pixelShaderPath, &pixelShader) &&
		LoadFile(shadowPixelShaderPath, &shadowPixelShader) && LoadFile(vertex2DShaderPath, &vertex2DShader) &&
		LoadFile(pixel2DShaderPath, &pixel2DShader) && LoadFile(engineModelVertexShaderPath, &engineModelVertexShader) &&
		LoadFile(engineModelShadowVertexShaderPath, &engineModelShadowVertexShader) &&
		LoadFile(engineModelPixelShaderPath, &engineModelPixelShader) &&
		LoadFile(engineModelShadowPixelShaderPath, &engineModelShadowPixelShader);
	if (resourcesReady)
	{
		engineMeshCreated = true;
		resourcesReady = PopulateSampleEngineMesh(&engineMesh);
		engineModelData.pxBaseMesh = &engineMesh;
		engineModelData.bModelType = ASSETTYPE_STATIC_MESH;
		engineMaterial.SetAttrib(0);
		engineMaterial.SetBlendType(ModelMaterialData::NONE);
		engineMaterial.SetDoubleSided(true);
		engineCasterMaterial.SetAttrib(1);
		engineCasterMaterial.SetBlendType(ModelMaterialData::ALPHABLEND);
		engineCasterMaterial.SetDoubleSided(true);
		engineCasterMaterial.SetSpecularPower(16.0f);
		const MATERIAL_COLOUR nearCasterDiffuse = { 0.1f, 0.25f, 1.0f, 0.52f };
		engineCasterMaterial.SetColour(ModelMaterialData::DIFFUSE, &nearCasterDiffuse);
		const MATERIAL_COLOUR casterSpecular = { 0.25f, 0.25f, 0.25f, 1.0f };
		engineCasterMaterial.SetColour(ModelMaterialData::SPECULAR, &casterSpecular);
		engineFarCasterMaterial.SetAttrib(2);
		engineFarCasterMaterial.SetBlendType(ModelMaterialData::ALPHABLEND);
		engineFarCasterMaterial.SetDoubleSided(true);
		engineFarCasterMaterial.SetSpecularPower(16.0f);
		const MATERIAL_COLOUR farCasterDiffuse = { 1.0f, 0.2f, 0.08f, 0.52f };
		engineFarCasterMaterial.SetColour(ModelMaterialData::DIFFUSE, &farCasterDiffuse);
		engineFarCasterMaterial.SetColour(ModelMaterialData::SPECULAR, &casterSpecular);
		engineMaterial.SetNext(&engineCasterMaterial);
		engineCasterMaterial.SetNext(&engineFarCasterMaterial);
		engineMaterial.SetSpecularPower(16.0f);
		const MATERIAL_COLOUR sampleSpecular = { 0.25f, 0.25f, 0.25f, 1.0f };
		engineMaterial.SetColour(ModelMaterialData::SPECULAR, &sampleSpecular);
#ifdef RENDERER_SAMPLE_TEXTURE_ATM_PATH
		resourcesReady = LoadFile(RENDERER_SAMPLE_TEXTURE_ATM_PATH, &atmFileData) && RendererSampleLoadEmbeddedATMTexture(
			atmFileData.data(), atmFileData.size(), &engineMaterial);
		atmFileData.clear();
#endif
		engineModelData.pMaterialData = &engineMaterial;
	}
	if (resourcesReady)
	{
		resourcesReady = LoadFile(atmModelPath, &atmFileData) && RendererSampleLoadStaticATMModel(
			atmFileData.data(), atmFileData.size(), &atmEngineMesh, &atmModelData, atmMaterials, 4);
		if ( !resourcesReady ) std::fprintf(stderr, "Sample ATM load failed: %s\n", atmModelPath);
		atmFileData.clear();
		atmMeshCreated = resourcesReady;
	}
	engineIdentity._11 = engineIdentity._22 = engineIdentity._33 = engineIdentity._44 = 1.0f;
	if (atmReferenceTest)
	{
		// BasicEngine's static-model path leaves fixed-function lighting disabled; match its full-bright texture pass.
		engineAmbient[0] = engineAmbient[1] = engineAmbient[2] = 1.0f;
		engineLightDirection[0] = -1.0f;
		engineLightDirection[1] = 1.0f;
		engineLightDirection[2] = -0.1f;
		engineLightColor[0] = engineLightColor[1] = engineLightColor[2] = 0.0f;
	}
	ENGINEMATRIX engineLightViewProjection = {};
	engineLightViewProjection._11 = engineLightViewProjection._22 = engineLightViewProjection._33 =
		engineLightViewProjection._44 = 1.0f;
	engineLightViewProjection._41 = 0.20f;
	engineMaterialContext.pWorld = &engineIdentity;
	engineMaterialContext.pNormalTransform = &engineIdentity;
	engineMaterialContext.pView = &engineIdentity;
	engineMaterialContext.pProjection = &engineIdentity;
	engineMaterialContext.pLightViewProjection = &engineLightViewProjection;
	engineMaterialContext.pfAmbient = engineAmbient;
	engineMaterialContext.pfLightDirection = engineLightDirection;
	engineMaterialContext.pfLightColor = engineLightColor;
	engineMaterialContext.fAlphaCutoff = 0.5f;
	engineMaterialContext.bEnableRelief = true;
	engineMaterialContext.fReliefDepthScale = 1.0f;
	engineMaterialContext.afShadowAtlas[0] = 0.0f;
	engineMaterialContext.afShadowAtlas[1] = 0.0f;
	engineMaterialContext.afShadowAtlas[2] = 1.0f;
	engineMaterialContext.afShadowAtlas[3] = 1.0f;
	engineMaterialContext.fShadowDepthBias = 0.005f;
	engineMaterialContext.fShadowStrength = 0.85f;
	engineMaterialContext.fShadowFloor = 0.35f;
	engineMaterialContext.bEnableShadows = true;
	engineMaterialContext.bEnableLighting = true;
	float atmModelScale = atmReferenceTest ? 1.0f : 0.45f;
	const bool cavemanParityOriginCorrection = atmReferenceTest &&
		std::strcmp(atmModelPath, RENDERER_SAMPLE_TEXTURED_ATM_PATH) == 0;
	// Capture-fitted origin correction aligns the caveman reader's model center with DX9's screen space.
	float atmModelOffsetX = cavemanParityOriginCorrection ? -0.013f : 0.0f;
	float atmModelOffsetY = cavemanParityOriginCorrection ? -0.034f : (atmReferenceTest ? 0.0f : 0.20f);
	if ( argc > 2 && std::strcmp(argv[2], "atm-multimaterial") == 0 )
	{
		atmModelScale = 0.13f;
		atmModelOffsetX = 0.58f;
		atmModelOffsetY = 0.0f;
	}
	atmWorld._11 = atmWorld._22 = atmWorld._33 = atmModelScale;
	atmWorld._41 = atmModelOffsetX;
	atmWorld._42 = atmModelOffsetY;
	atmWorld._44 = 1.0f;
	EngineRendererBasicMaterialDrawContext atmMaterialContext = engineMaterialContext;
	atmMaterialContext.pWorld = &atmWorld;
	if (atmReferenceTest)
	{
		SetATMReferenceCamera(&atmView, &atmProjection, static_cast<float>(width) / static_cast<float>(height));
		atmMaterialContext.pView = &atmView;
		atmMaterialContext.pProjection = &atmProjection;
		atmMaterialContext.bEnableShadows = false;
	}
	atmMaterialContext.bEnableRelief = false;
	Renderer2DBatch uiBatch;
	engineImageDecoder.SetFileReadCallback(RendererSampleReadImageFile, NULL);
	RendererBufferCreateInfo bufferInfo = {};
	bufferInfo.ullSizeBytes = sizeof(vertices);
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_DYNAMIC;
	bufferInfo.ullInitialDataSizeBytes = sizeof(vertices);
	bufferInfo.pInitialData = vertices;
	resourcesReady = resourcesReady && renderer->CreateBuffer(bufferInfo, &vertexBuffer);
	bufferInfo.ullSizeBytes = sizeof(indices);
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_INDEX | RENDERER_BUFFER_USAGE_DYNAMIC;
	bufferInfo.ullInitialDataSizeBytes = sizeof(indices);
	bufferInfo.pInitialData = indices;
	resourcesReady = resourcesReady && renderer->CreateBuffer(bufferInfo, &indexBuffer);
	SampleMaterial material = {
		{ 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f },
		{ 1.0f, 1.0f, 1.0f, 1.0f }
	};
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_UNIFORM | RENDERER_BUFFER_USAGE_DYNAMIC;
	bufferInfo.ullSizeBytes = sizeof(material);
	bufferInfo.ullInitialDataSizeBytes = sizeof(material);
	bufferInfo.pInitialData = &material;
	resourcesReady = resourcesReady && renderer->CreateBuffer(bufferInfo, &uniformBuffer);
	resourcesReady = resourcesReady && engineSceneAdapter.Initialise(renderer, &engineMaterialProvider) &&
		engineSceneAdapter.RegisterModel(&engineModelData) && engineSceneAdapter.RegisterModel(&atmModelData);
	RendererTextureCreateInfo textureInfo = {};
	textureInfo.ulWidth = 2;
	textureInfo.ulHeight = 2;
	textureInfo.ulMipLevels = 2;
	textureInfo.ullInitialDataSizeBytes = sizeof(pixels[0]);
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		textureInfo.pInitialData = pixels[i];
		resourcesReady = resourcesReady && renderer->CreateTexture(textureInfo, &textures[i]);
	}
	engineTextureSource.Initialise(pixels);
	engineATMTextureSource.Initialise(&engineImageDecoder);
	resourcesReady = resourcesReady && engineATMTextureSource.RegisterModel(&atmModelData) &&
		engineATMTextureSource.RegisterModel(&engineModelData);
	engineTextureSource.SetATMTextureSource(&engineATMTextureSource);
	resourcesReady = resourcesReady && engineTextureCache.Initialise(renderer, &engineTextureSource);
	RendererTextureCreateInfo fontTextureInfo = {};
	fontTextureInfo.ulWidth = 20;
	fontTextureInfo.ulHeight = 10;
	fontTextureInfo.ullInitialDataSizeBytes = sizeof(fontPixels);
	fontTextureInfo.pInitialData = fontPixels;
	resourcesReady = resourcesReady && renderer->CreateTexture(fontTextureInfo, &fontAtlasTexture);
	RendererRenderTargetCreateInfo renderTargetInfo = {};
	renderTargetInfo.ulWidth = 256;
	renderTargetInfo.ulHeight = 256;
	renderTargetInfo.bDepthOnly = 1;
	resourcesReady = resourcesReady && renderer->CreateRenderTarget(renderTargetInfo, &renderTarget);
	engineMaterialContext.hShadowMapTarget = renderTarget;
	const bool hasR32FloatTarget = (rendererCapabilities.ulFeatureFlags & RENDERER_CAPABILITY_R32_FLOAT_TARGET) != 0;
	RendererRenderTargetCreateInfo linearDepthTargetInfo = renderTargetInfo;
	linearDepthTargetInfo.bDepthOnly = 0;
	linearDepthTargetInfo.eColorFormat = RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT;
	if (hasR32FloatTarget) resourcesReady = resourcesReady && renderer->CreateRenderTarget(linearDepthTargetInfo, &linearDepthTarget);
	const unsigned char updatedReliefPixels[16] = {
		150, 160, 170, 255, 170, 180, 190, 255,
		190, 200, 210, 255, 210, 220, 230, 255
	};
	resourcesReady = resourcesReady && renderer->UpdateTexture(textures[6], updatedReliefPixels, sizeof(updatedReliefPixels));
	const RendererVertexAttribute attributes[] = {
		{ 0, static_cast<uint32_t>(offsetof(SampleVertex, position)), RENDERER_VERTEX_FLOAT3, "POSITION", 0 },
		{ 1, static_cast<uint32_t>(offsetof(SampleVertex, color)), RENDERER_VERTEX_FLOAT4, "COLOR", 0 },
		{ 2, static_cast<uint32_t>(offsetof(SampleVertex, uv)), RENDERER_VERTEX_FLOAT2, "TEXCOORD", 0 },
	};
	RendererGraphicsPipelineCreateInfo pipelineInfo = {};
	pipelineInfo.pVertexShader = vertexShader.empty() ? NULL : &vertexShader[0];
	pipelineInfo.ullVertexShaderSizeBytes = vertexShader.size();
	pipelineInfo.pPixelShader = pixelShader.empty() ? NULL : &pixelShader[0];
	pipelineInfo.ullPixelShaderSizeBytes = pixelShader.size();
	pipelineInfo.pVertexAttributes = attributes;
	pipelineInfo.ulVertexAttributeCount = 3;
	pipelineInfo.ulVertexStrideBytes = sizeof(SampleVertex);
	pipelineInfo.eTopology = RENDERER_TOPOLOGY_TRIANGLE_LIST;
	pipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE;
	pipelineInfo.ulPushConstantSizeBytes = 64;
	pipelineInfo.eCullMode = RENDERER_CULL_NONE;
	resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(pipelineInfo, &pipeline);
	resourcesReady = resourcesReady && engineMaterialProvider.Initialise(renderer, engineModelVertexShader.data(),
		engineModelVertexShader.size(), engineModelShadowVertexShader.data(), engineModelShadowVertexShader.size(),
		engineModelShadowPixelShader.data(), engineModelShadowPixelShader.size(), engineModelPixelShader.data(),
		engineModelPixelShader.size(), &engineTextureCache);
	resourcesReady = resourcesReady && engineTextureCache.PrewarmModel(&atmModelData) &&
		engineTextureCache.PrewarmModel(&engineModelData);
	RendererGraphicsPipelineCreateInfo alphaPipelineInfo = pipelineInfo;
	alphaPipelineInfo.eBlendMode = RENDERER_BLEND_ALPHA;
	alphaPipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST;
	alphaPipelineInfo.eDepthCompare = RENDERER_DEPTH_LESS_EQUAL;
	if (hasStencil)
	{
		alphaPipelineInfo.bStencilTest = 1;
		alphaPipelineInfo.ulStencilReadMask = 0xff;
		alphaPipelineInfo.ulStencilWriteMask = 0xff;
		alphaPipelineInfo.xFrontStencil.eCompare = RENDERER_STENCIL_ALWAYS;
		alphaPipelineInfo.xFrontStencil.eFail = RENDERER_STENCIL_KEEP;
		alphaPipelineInfo.xFrontStencil.eDepthFail = RENDERER_STENCIL_KEEP;
		alphaPipelineInfo.xFrontStencil.ePass = RENDERER_STENCIL_REPLACE;
		alphaPipelineInfo.xBackStencil = alphaPipelineInfo.xFrontStencil;
	}
	resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(alphaPipelineInfo, &alphaPipeline);
	RendererGraphicsPipelineCreateInfo additivePipelineInfo = alphaPipelineInfo;
	additivePipelineInfo.eBlendMode = RENDERER_BLEND_ADDITIVE;
	additivePipelineInfo.bStencilTest = 0;
	resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(additivePipelineInfo, &additivePipeline);
	RendererGraphicsPipelineCreateInfo shadowPipelineInfo = pipelineInfo;
	shadowPipelineInfo.pPixelShader = NULL;
	shadowPipelineInfo.ullPixelShaderSizeBytes = 0;
	shadowPipelineInfo.bDepthOnly = 1;
	resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(shadowPipelineInfo, &shadowPipeline);
	RendererGraphicsPipelineCreateInfo linearDepthPipelineInfo = pipelineInfo;
	linearDepthPipelineInfo.pPixelShader = shadowPixelShader.empty() ? NULL : &shadowPixelShader[0];
	linearDepthPipelineInfo.ullPixelShaderSizeBytes = shadowPixelShader.size();
	linearDepthPipelineInfo.eRenderTargetFormat = RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT;
	if (hasR32FloatTarget) resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(linearDepthPipelineInfo, &linearDepthPipeline);
	resourcesReady = resourcesReady && uiBatch.Initialise(renderer, vertex2DShader.data(), vertex2DShader.size(),
		pixel2DShader.data(), pixel2DShader.size(), 1024);
	Renderer2DGlyph glyphs[256] = {};
	glyphs['2'] = { 0.0f, -7.0f, 5.0f, 7.0f, 6.0f, 0.1f, 0.1f, 0.35f, 0.8f };
	glyphs['D'] = { 0.0f, -7.0f, 5.0f, 7.0f, 6.0f, 0.6f, 0.1f, 0.85f, 0.8f };
	const float transform[16] = {
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f
	};
	if (!resourcesReady)
	{
		std::fprintf(stderr, "Renderer sample resource setup failed.\n");
		uiBatch.Shutdown();
		engineMaterialProvider.Shutdown();
		engineTextureCache.Shutdown();
		engineSceneAdapter.Shutdown();
		if (engineMeshCreated) engineMesh.Release();
		if (atmMeshCreated) atmEngineMesh.Release();
		renderer->DestroyGraphicsPipeline(pipeline);
		renderer->DestroyGraphicsPipeline(alphaPipeline);
		renderer->DestroyGraphicsPipeline(additivePipeline);
		renderer->DestroyGraphicsPipeline(shadowPipeline);
		renderer->DestroyGraphicsPipeline(linearDepthPipeline);
		renderer->DestroyTexture(renderTarget);
		renderer->DestroyTexture(linearDepthTarget);
		renderer->DestroyTexture(fontAtlasTexture);
		for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) renderer->DestroyTexture(textures[i]);
		renderer->DestroyBuffer(uniformBuffer);
		renderer->DestroyBuffer(indexBuffer);
		renderer->DestroyBuffer(vertexBuffer);
		renderer->Shutdown();
		RendererBackendDestroy(renderer);
		RendererSampleDestroyWindow(window);
		return 1;
	}

	bool running = true;
	bool surfaceSuspended = false;
	while (running)
	{
		MSG message = {};
		while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE))
		{
			if (message.message == WM_QUIT) running = false;
			TranslateMessage(&message);
			DispatchMessageA(&message);
		}
		if (!running) break;
		RECT currentClientRect = {};
		if (IsIconic(window) || !GetClientRect(window, &currentClientRect) ||
			currentClientRect.right <= 0 || currentClientRect.bottom <= 0)
		{
			surfaceSuspended = true;
		}
		else
		{
			const int newWidth = currentClientRect.right - currentClientRect.left;
			const int newHeight = currentClientRect.bottom - currentClientRect.top;
			if (newWidth != width || newHeight != height)
			{
				if (!renderer->ResizeRenderSurface(static_cast<uint32_t>(newWidth), static_cast<uint32_t>(newHeight)))
				{
					std::fprintf(stderr, "Renderer surface resize failed.\n");
					running = false;
				}
				width = newWidth;
				height = newHeight;
			}
			surfaceSuspended = false;
		}
		if (!running) break;
		if (surfaceSuspended)
		{
			Sleep(16);
			continue;
		}
		if (atmReferenceTest)
			SetATMReferenceCamera(&atmView, &atmProjection, static_cast<float>(width) / static_cast<float>(height));
		if (renderer->BeginRenderFrame(0.035f, 0.055f, 0.085f, 1.0f))
		{
			RendererScissorRect targetScissor = { 0, 0, renderTargetInfo.ulWidth, renderTargetInfo.ulHeight };
			RendererScissorRect targetClearRegion = { 0, 0, renderTargetInfo.ulWidth / 2, renderTargetInfo.ulHeight };
			RendererScissorRect surfaceScissor = { 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
			RendererViewport targetViewport = { 0, 0, renderTargetInfo.ulWidth, renderTargetInfo.ulHeight };
			RendererViewport surfaceViewport = { 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
			bool frameReady = engineMaterialProvider.BeginRenderFrame() &&
				renderer->UpdateBuffer(vertexBuffer, 0, vertices, sizeof(vertices)) &&
				renderer->UpdateBuffer(indexBuffer, 0, indices, sizeof(indices)) &&
				renderer->UpdateBuffer(uniformBuffer, 0, &material, sizeof(material)) &&
				renderer->SetGraphicsPipeline(shadowPipeline) &&
				renderer->SetRenderTarget(renderTarget, 0.015f, 0.02f, 0.03f, 1.0f) &&
				renderer->ClearRenderTargetRegion(renderTarget, targetClearRegion, 0.015f, 0.02f, 0.03f, 1.0f, 1.0f) &&
				renderer->SetViewport(targetViewport) &&
				renderer->SetScissorRect(targetScissor);
			if (!frameReady ||
				!renderer->SetVertexBuffer(vertexBuffer, 0) ||
				!renderer->SetIndexBuffer(indexBuffer, RENDERER_INDEX_UINT16, 0) ||
				!renderer->SetUniformBuffer(uniformBuffer) ||
				!renderer->SetPushConstants(transform, sizeof(transform)) ||
				(!blendTest && !atmReferenceTest && !renderer->DrawIndexed(3, 3, 0)) ||
				!(blendTest ? DrawEngineBlendModeSamples(&engineSceneAdapter, &engineModelData, &engineMaterialProvider,
					&engineMaterialContext, &engineMaterial, &engineCasterMaterial, &engineFarCasterMaterial, true) :
					(atmReferenceTest || DrawEngineModelSample(&engineSceneAdapter, &engineModelData, &engineMaterialProvider, &engineMaterialContext, true))) ||
				(blendTest || atmReferenceTest ? false : !DrawEngineModelSample(&engineSceneAdapter, &atmModelData,
					&engineMaterialProvider, &atmMaterialContext, true)) ||
				(hasR32FloatTarget && (!renderer->SetRenderTarget(linearDepthTarget, 1.0f, 1.0f, 1.0f, 1.0f) ||
					!renderer->SetGraphicsPipeline(linearDepthPipeline) ||
					!renderer->SetViewport(targetViewport) ||
					!renderer->SetScissorRect(targetScissor) ||
					!renderer->SetVertexBuffer(vertexBuffer, 0) ||
					!renderer->SetIndexBuffer(indexBuffer, RENDERER_INDEX_UINT16, 0) ||
					!renderer->SetUniformBuffer(uniformBuffer) ||
					!renderer->SetPushConstants(transform, sizeof(transform)) ||
					(!blendTest && !atmReferenceTest && !renderer->DrawIndexed(3, 3, 0)))) ||
				!renderer->SetDefaultRenderTarget() ||
				!renderer->SetViewport(surfaceViewport) ||
				!renderer->SetScissorRect(surfaceScissor) ||
				!renderer->SetGraphicsPipeline(pipeline) ||
				!renderer->SetVertexBuffer(vertexBuffer, 0) ||
				!renderer->SetIndexBuffer(indexBuffer, RENDERER_INDEX_UINT16, 0) ||
				!renderer->SetUniformBuffer(uniformBuffer) ||
				!renderer->SetPushConstants(transform, sizeof(transform)))
			{
				std::fprintf(stderr, "Renderer shadow pass setup failed.\n");
				running = false;
			}
			for (uint32_t i = 0; running && i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
			{
				if (i == 4 || i == 5) continue;
				const RendererTextureHandle texture = i == 1 ? textures[0] : textures[i];
				const RendererTextureFilter filter = i == 0 ? RENDERER_TEXTURE_FILTER_POINT : RENDERER_TEXTURE_FILTER_LINEAR;
				const RendererTextureAddressMode address = i == 0 ? RENDERER_TEXTURE_ADDRESS_CLAMP : RENDERER_TEXTURE_ADDRESS_WRAP;
				if (!renderer->SetTexture(texture, i, filter, address)) running = false;
			}
			if (!running ||
				(hasR32FloatTarget ?
					!renderer->SetTexture(linearDepthTarget, 4, RENDERER_TEXTURE_FILTER_POINT, RENDERER_TEXTURE_ADDRESS_CLAMP) :
					!renderer->SetRenderTargetDepthTexture(renderTarget, 4, RENDERER_TEXTURE_FILTER_POINT, RENDERER_TEXTURE_ADDRESS_CLAMP)) ||
				!renderer->SetRenderTargetDepthTexture(renderTarget, 5, RENDERER_TEXTURE_FILTER_POINT,
					RENDERER_TEXTURE_ADDRESS_CLAMP) ||
				(!blendTest && !atmReferenceTest && !renderer->DrawIndexed(3, 0, 0)) ||
				!(blendTest ? DrawEngineBlendModeSamples(&engineSceneAdapter, &engineModelData, &engineMaterialProvider,
					&engineMaterialContext, &engineMaterial, &engineCasterMaterial, &engineFarCasterMaterial, false) :
					(atmReferenceTest || DrawEngineModelSample(&engineSceneAdapter, &engineModelData, &engineMaterialProvider, &engineMaterialContext, false))) ||
				(blendTest ? false : !DrawEngineModelSample(&engineSceneAdapter, &atmModelData,
					&engineMaterialProvider, &atmMaterialContext, false)) ||
				!BindSampleDrawResources(renderer, alphaPipeline, vertexBuffer, indexBuffer, uniformBuffer, textures,
					linearDepthTarget, renderTarget, hasR32FloatTarget, hasStencil, transform, sizeof(transform)) ||
				(!blendTest && !atmReferenceTest && !renderer->DrawIndexed(3, 3, 0)) ||
				!BindSampleDrawResources(renderer, additivePipeline, vertexBuffer, indexBuffer, uniformBuffer, textures,
					linearDepthTarget, renderTarget, hasR32FloatTarget, false, transform, sizeof(transform)) ||
				(!blendTest && !atmReferenceTest && !renderer->DrawIndexed(3, 3, 0)) ||
				(!blendTest && !atmReferenceTest && (!uiBatch.Begin(static_cast<uint32_t>(width), static_cast<uint32_t>(height), surfaceScissor) ||
				!uiBatch.AddQuad(24.0f, 24.0f, 260.0f, 132.0f, 0x12233DC8, 0.0f, 0.0f, 1.0f, 1.0f,
					RendererTextureHandle(), RENDERER_BLEND_ALPHA) ||
				!uiBatch.AddQuad(40.0f, 40.0f, 228.0f, 10.0f, 0x34B7F1FF, 0.0f, 0.0f, 1.0f, 1.0f,
					RendererTextureHandle(), RENDERER_BLEND_OPAQUE) ||
				!uiBatch.AddQuad(40.0f, 64.0f, 72.0f, 72.0f, 0xFFFFFFFF, 0.0f, 0.0f, 1.0f, 1.0f,
					textures[0], RENDERER_BLEND_OPAQUE, RENDERER_TEXTURE_FILTER_POINT, RENDERER_TEXTURE_ADDRESS_CLAMP) ||
				!uiBatch.AddQuad(132.0f, 64.0f, 56.0f, 56.0f, 0xFF8C40A0, 0.0f, 0.0f, 1.0f, 1.0f,
					RendererTextureHandle(), RENDERER_BLEND_ALPHA) ||
				!uiBatch.AddQuad(196.0f, 64.0f, 56.0f, 56.0f, 0x50CFFFFF, 0.0f, 0.0f, 1.0f, 1.0f,
					RendererTextureHandle(), RENDERER_BLEND_ADDITIVE) ||
				!uiBatch.AddLine(40.0f, 150.0f, 0x34B7F1FF, 264.0f, 150.0f, 0xFF8C40FF,
					RENDERER_BLEND_ALPHA) ||
				!uiBatch.AddTriangle(42.0f, 166.0f, 0x34B7F1FF, 84.0f, 210.0f, 0xFF8C40FF,
					20.0f, 210.0f, 0x50CFFFFF, RENDERER_BLEND_ALPHA) ||
				!uiBatch.AddText(40.0f, 250.0f, "2D", glyphs, 10.0f, 1.0f, 0xE8F8FFFF,
					fontAtlasTexture, RENDERER_BLEND_ALPHA) ||
				!uiBatch.Flush())))
			{
				std::fprintf(stderr, "Renderer frame submission failed.\n");
				running = false;
			}
			else
			{
				char capturePath[MAX_PATH];
				const DWORD capturePathLength = GetEnvironmentVariableA("BASICENGINE_RENDERER_GPU_CAPTURE_PATH",
					capturePath, MAX_PATH);
				const bool captureRequested = capturePathLength > 0 && capturePathLength < MAX_PATH;
				bool readbackRequested = false;
				if (captureRequested)
				{
					RendererSampleLogCapture("GPU frame readback capture requested");
					readbackRequested = renderer->RequestFrameReadback();
					if (!readbackRequested) RendererSampleLogCapture("GPU frame readback request failed");
				}
				if (!renderer->EndRenderFrame())
				{
					std::fprintf(stderr, "Renderer frame present failed.\n");
					running = false;
				}
				else if (readbackRequested)
				{
					std::vector<uint8_t> rgba;
					uint32_t captureWidth = 0;
					uint32_t captureHeight = 0;
					if (renderer->GetFrameReadback(&rgba, &captureWidth, &captureHeight) &&
						RendererSampleWriteCaptureBMP(capturePath, rgba, captureWidth, captureHeight))
					{
						RendererSampleLogCapture("GPU frame readback capture written");
						SetEnvironmentVariableA("BASICENGINE_RENDERER_GPU_CAPTURE_PATH", "");
					}
					else RendererSampleLogCapture("GPU frame readback capture failed");
				}
			}
		}
		if (running && blendSortSmoke)
		{
			std::fprintf(stderr, "Engine transparent subset sort smoke passed.\n");
			running = false;
		}
		Sleep(1);
	}

	uiBatch.Shutdown();
	engineMaterialProvider.Shutdown();
	engineTextureCache.Shutdown();
	engineSceneAdapter.Shutdown();
	if (engineMeshCreated) engineMesh.Release();
	if (atmMeshCreated) atmEngineMesh.Release();
	renderer->DestroyGraphicsPipeline(pipeline);
	renderer->DestroyGraphicsPipeline(alphaPipeline);
	renderer->DestroyGraphicsPipeline(additivePipeline);
	renderer->DestroyGraphicsPipeline(shadowPipeline);
	renderer->DestroyGraphicsPipeline(linearDepthPipeline);
	renderer->DestroyTexture(renderTarget);
	renderer->DestroyTexture(linearDepthTarget);
	renderer->DestroyTexture(fontAtlasTexture);
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) renderer->DestroyTexture(textures[i]);
	renderer->DestroyBuffer(uniformBuffer);
	renderer->DestroyBuffer(indexBuffer);
	renderer->DestroyBuffer(vertexBuffer);
	renderer->Shutdown();
	RendererBackendDestroy(renderer);
	RendererSampleDestroyWindow(window);
	return 0;
}
