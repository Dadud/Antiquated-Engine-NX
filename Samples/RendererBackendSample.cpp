#include <SDL3/SDL.h>
#include <StandardDef.h>
#include <Rendering.h>

#include "../Pub/LibCode/Renderer/IRendererBackend.h"
#include "../Pub/LibCode/Renderer/Renderer2DBatch.h"
#include "../Pub/LibCode/Engine/EngineMesh.h"
#include "../Pub/LibCode/Engine/Renderer/EngineRendererModel.h"

#include <cstdio>
#include <cstddef>
#include <cstring>
#include <vector>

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

struct SampleEngineBasicConstants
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
	float alphaCutoff;
	float specularPower;
	float reliefDepth;
	float reliefEnabled;
};

static_assert(sizeof(SampleEngineBasicConstants) == 416, "EngineModelBasic.hlsl constant layout changed");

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

class RendererSampleMaterialProvider : public EngineRendererMaterialProvider
{
public:
	RendererSampleMaterialProvider(RendererPipelineHandle mainPipeline, RendererPipelineHandle shadowPipeline,
		RendererBufferHandle uniformBuffer, const RendererTextureHandle* textures)
		: m_xMainPipeline(mainPipeline), m_xShadowPipeline(shadowPipeline), m_xUniformBuffer(uniformBuffer), m_pTextures(textures) {}

	bool ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial, uint32_t ulMaterialId,
		bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip)
	{
		(void)pModelData;
		(void)pMaterial;
		(void)ulMaterialId;
		if (pPipeline == NULL || pbSkip == NULL) return false;
		*pPipeline = bShadowPass ? m_xShadowPipeline : m_xMainPipeline;
		*pbSkip = false;
		return true;
	}

	bool BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
		uint32_t ulMaterialId, void* pDrawContext)
	{
		(void)pModelData;
		(void)pMaterial;
		(void)ulMaterialId;
		(void)pDrawContext;
		if (pRenderer == NULL || m_pTextures == NULL || !pRenderer->SetUniformBuffer(m_xUniformBuffer)) return false;
		for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
			if (!pRenderer->SetTexture(m_pTextures[slot], slot, RENDERER_TEXTURE_FILTER_LINEAR,
				RENDERER_TEXTURE_ADDRESS_WRAP)) return false;
		return true;
	}

private:
	RendererPipelineHandle m_xMainPipeline;
	RendererPipelineHandle m_xShadowPipeline;
	RendererBufferHandle m_xUniformBuffer;
	const RendererTextureHandle* m_pTextures;
};

static bool DrawEngineModelSample(EngineRendererModel* model, MODEL_RENDER_DATA* pModelData,
	EngineRendererMaterialProvider* pMaterialProvider, bool bShadowPass)
{
	return model != NULL && pModelData != NULL && pMaterialProvider != NULL &&
		model->Draw(pModelData, pMaterialProvider, NULL, bShadowPass, false);
}

// The standalone sample keeps Engine model storage out of this target while exercising the wrapper's lookup flow.
ModelMaterialData* FindMaterial(MODEL_RENDER_DATA* pModelData, int nAttrib)
{
	return pModelData != NULL && nAttrib == 0 ? pModelData->pMaterialData : NULL;
}

MATERIAL_COLOUR ModelMaterialData::GetColour(eCOLOUR_CHANNELS channel)
{
	(void)channel;
	const MATERIAL_COLOUR color = { 1.0f, 1.0f, 1.0f, 1.0f };
	return color;
}

bool ModelMaterialData::IsActiveGlass(void)
{
	return false;
}

static bool PopulateSampleEngineMesh(EngineMesh* mesh)
{
	if (mesh == NULL) return false;
	mesh->Create(1, 3, 0);
	unsigned char* data = NULL;
	if (mesh->LockVertexBuffer(kLock_Normal, &data) != 0 || data == NULL) return false;
	CUSTOMVERTEX* vertices = reinterpret_cast<CUSTOMVERTEX*>(data);
	const float positions[3][3] = { { 0.2f, 0.55f, 0.1f }, { 0.85f, -0.5f, 0.1f }, { 0.15f, -0.5f, 0.1f } };
	const float uvs[3][2] = { { 0.5f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
	for (uint32_t i = 0; i < 3; ++i)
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
	indices[0] = 0;
	indices[1] = 1;
	indices[2] = 2;
	mesh->UnlockIndexBuffer();
	data = NULL;
	if (mesh->LockAttributeBuffer(kLock_Normal, &data) != 0 || data == NULL) return false;
	*reinterpret_cast<uint32_t*>(data) = 0;
	mesh->UnlockAttributeBuffer();
	return true;
}

int main(int argc, char** argv)
{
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

	if (backendType == RENDERER_BACKEND_DX12)
	{
#if !defined(_WIN32)
		std::fprintf(stderr, "DX12 is only available on Windows.\n");
		return 2;
#endif
	}
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	SDL_WindowFlags windowFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
	if (backendType == RENDERER_BACKEND_VULKAN) windowFlags |= SDL_WINDOW_VULKAN;
	SDL_Window* window = SDL_CreateWindow("Antiquated Engine Renderer", 960, 540, windowFlags);
	if (window == NULL)
	{
		std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}
	int width = 0;
	int height = 0;
	if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0)
	{
		std::fprintf(stderr, "SDL_GetWindowSizeInPixels failed: %s\n", SDL_GetError());
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 1;
	}

	RendererDeviceCreateInfo createInfo = {};
	createInfo.ulWidth = static_cast<uint32_t>(width);
	createInfo.ulHeight = static_cast<uint32_t>(height);
	if (backendType == RENDERER_BACKEND_VULKAN)
	{
		createInfo.eNativeWindowType = RENDERER_NATIVE_WINDOW_SDL3;
		createInfo.pNativeWindow = window;
	}
#if defined(_WIN32)
	else
	{
		createInfo.eNativeWindowType = RENDERER_NATIVE_WINDOW_WIN32_HWND;
		SDL_PropertiesID properties = SDL_GetWindowProperties(window);
		createInfo.pNativeWindow = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
	}
#endif
	IRendererBackend* renderer = RendererBackendCreate(backendType);
	if (renderer == NULL || createInfo.eNativeWindowType == RENDERER_NATIVE_WINDOW_NONE ||
		createInfo.pNativeWindow == NULL || !renderer->Initialise(createInfo))
	{
		std::fprintf(stderr, "Renderer initialization failed: %s\n", SDL_GetError());
		RendererBackendDestroy(renderer);
		SDL_DestroyWindow(window);
		SDL_Quit();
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
	RendererBufferHandle engineModelUniformBuffer = {};
	EngineMesh engineMesh;
	EngineRendererModel engineRendererModel;
	MODEL_RENDER_DATA engineModelData = {};
	bool engineMeshCreated = false;
	RendererTextureHandle textures[RENDERER_TEXTURE_SLOT_COUNT] = {};
	RendererTextureHandle fontAtlasTexture = {};
	RendererTextureHandle renderTarget = {};
	RendererTextureHandle linearDepthTarget = {};
	RendererPipelineHandle pipeline = {};
	RendererPipelineHandle alphaPipeline = {};
	RendererPipelineHandle additivePipeline = {};
	RendererPipelineHandle shadowPipeline = {};
	RendererPipelineHandle linearDepthPipeline = {};
	RendererPipelineHandle engineModelPipeline = {};
	RendererPipelineHandle engineModelShadowPipeline = {};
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
	}
	Renderer2DBatch uiBatch;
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
	SampleEngineBasicConstants engineModelConstants = {};
	for (int i = 0; i < 4; ++i)
	{
		engineModelConstants.world[i * 4 + i] = 1.0f;
		engineModelConstants.normalTransform[i * 4 + i] = 1.0f;
		engineModelConstants.view[i * 4 + i] = 1.0f;
		engineModelConstants.projection[i * 4 + i] = 1.0f;
		engineModelConstants.lightViewProjection[i * 4 + i] = 1.0f;
	}
	engineModelConstants.diffuse[0] = engineModelConstants.diffuse[1] = engineModelConstants.diffuse[2] = engineModelConstants.diffuse[3] = 1.0f;
	engineModelConstants.ambient[0] = engineModelConstants.ambient[1] = engineModelConstants.ambient[2] = 0.25f;
	engineModelConstants.lightDirection[2] = 1.0f;
	engineModelConstants.lightColor[0] = engineModelConstants.lightColor[1] = engineModelConstants.lightColor[2] = 0.75f;
	engineModelConstants.specular[0] = engineModelConstants.specular[1] = engineModelConstants.specular[2] = 0.25f;
	engineModelConstants.specularPower = 16.0f;
	engineModelConstants.reliefDepth = 0.03f;
	engineModelConstants.reliefEnabled = 1.0f;
	engineModelConstants.alphaCutoff = 0.5f;
	bufferInfo.ullSizeBytes = sizeof(engineModelConstants);
	bufferInfo.ullInitialDataSizeBytes = sizeof(engineModelConstants);
	bufferInfo.pInitialData = &engineModelConstants;
	resourcesReady = resourcesReady && renderer->CreateBuffer(bufferInfo, &engineModelUniformBuffer);
	resourcesReady = resourcesReady && engineRendererModel.Initialise(renderer, &engineModelData);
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
	RendererVertexAttribute engineModelAttributes[5] = {};
	EngineRendererMesh::GetVertexAttributes(engineModelAttributes, 5);
	RendererGraphicsPipelineCreateInfo engineModelPipelineInfo = {};
	engineModelPipelineInfo.pVertexShader = engineModelVertexShader.data();
	engineModelPipelineInfo.ullVertexShaderSizeBytes = engineModelVertexShader.size();
	engineModelPipelineInfo.pPixelShader = engineModelPixelShader.data();
	engineModelPipelineInfo.ullPixelShaderSizeBytes = engineModelPixelShader.size();
	engineModelPipelineInfo.pVertexAttributes = engineModelAttributes;
	engineModelPipelineInfo.ulVertexAttributeCount = 5;
	engineModelPipelineInfo.ulVertexStrideBytes = EngineRendererMesh::GetVertexStrideBytes();
	engineModelPipelineInfo.eTopology = RENDERER_TOPOLOGY_TRIANGLE_LIST;
	engineModelPipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE;
	engineModelPipelineInfo.eCullMode = RENDERER_CULL_NONE;
	resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(engineModelPipelineInfo, &engineModelPipeline);
	RendererGraphicsPipelineCreateInfo engineModelShadowPipelineInfo = engineModelPipelineInfo;
	engineModelShadowPipelineInfo.pVertexShader = engineModelShadowVertexShader.data();
	engineModelShadowPipelineInfo.ullVertexShaderSizeBytes = engineModelShadowVertexShader.size();
	engineModelShadowPipelineInfo.pPixelShader = engineModelShadowPixelShader.data();
	engineModelShadowPipelineInfo.ullPixelShaderSizeBytes = engineModelShadowPixelShader.size();
	engineModelShadowPipelineInfo.bDepthOnly = 1;
	resourcesReady = resourcesReady && renderer->CreateGraphicsPipeline(engineModelShadowPipelineInfo, &engineModelShadowPipeline);
	RendererSampleMaterialProvider sampleMaterialProvider(engineModelPipeline, engineModelShadowPipeline,
		engineModelUniformBuffer, textures);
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
		engineRendererModel.Shutdown();
		if (engineMeshCreated) engineMesh.Release();
		renderer->DestroyGraphicsPipeline(pipeline);
		renderer->DestroyGraphicsPipeline(alphaPipeline);
		renderer->DestroyGraphicsPipeline(additivePipeline);
		renderer->DestroyGraphicsPipeline(shadowPipeline);
		renderer->DestroyGraphicsPipeline(linearDepthPipeline);
		renderer->DestroyGraphicsPipeline(engineModelPipeline);
		renderer->DestroyGraphicsPipeline(engineModelShadowPipeline);
		renderer->DestroyTexture(renderTarget);
		renderer->DestroyTexture(linearDepthTarget);
		renderer->DestroyTexture(fontAtlasTexture);
		for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) renderer->DestroyTexture(textures[i]);
		renderer->DestroyBuffer(uniformBuffer);
		renderer->DestroyBuffer(engineModelUniformBuffer);
		renderer->DestroyBuffer(indexBuffer);
		renderer->DestroyBuffer(vertexBuffer);
		renderer->Shutdown();
		RendererBackendDestroy(renderer);
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 1;
	}

	bool running = true;
	bool surfaceSuspended = false;
	while (running)
	{
		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_EVENT_QUIT ||
				(event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window)))
			{
				running = false;
			}
			else if (event.type == SDL_EVENT_WINDOW_MINIMIZED && event.window.windowID == SDL_GetWindowID(window))
			{
				surfaceSuspended = true;
			}
			else if ((event.type == SDL_EVENT_WINDOW_RESTORED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
				event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) &&
				event.window.windowID == SDL_GetWindowID(window))
			{
				if (SDL_GetWindowSizeInPixels(window, &width, &height) && width > 0 && height > 0)
				{
					if (!renderer->ResizeRenderSurface(static_cast<uint32_t>(width), static_cast<uint32_t>(height)))
					{
						std::fprintf(stderr, "Renderer surface resize failed.\n");
						running = false;
					}
					surfaceSuspended = false;
				}
				else
				{
					surfaceSuspended = true;
				}
			}
		}
		if (!running) break;
		if (surfaceSuspended)
		{
			SDL_Delay(16);
			continue;
		}
		if (renderer->BeginRenderFrame(0.035f, 0.055f, 0.085f, 1.0f))
		{
			RendererScissorRect targetScissor = { 0, 0, renderTargetInfo.ulWidth, renderTargetInfo.ulHeight };
			RendererScissorRect targetClearRegion = { 0, 0, renderTargetInfo.ulWidth / 2, renderTargetInfo.ulHeight };
			RendererScissorRect surfaceScissor = { 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
			RendererViewport targetViewport = { 0, 0, renderTargetInfo.ulWidth, renderTargetInfo.ulHeight };
			RendererViewport surfaceViewport = { 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height) };
			bool frameReady = renderer->UpdateBuffer(vertexBuffer, 0, vertices, sizeof(vertices)) &&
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
				!renderer->DrawIndexed(3, 3, 0) ||
				!DrawEngineModelSample(&engineRendererModel, &engineModelData, &sampleMaterialProvider, true) ||
				(hasR32FloatTarget && (!renderer->SetRenderTarget(linearDepthTarget, 1.0f, 1.0f, 1.0f, 1.0f) ||
					!renderer->SetGraphicsPipeline(linearDepthPipeline) ||
					!renderer->SetViewport(targetViewport) ||
					!renderer->SetScissorRect(targetScissor) ||
					!renderer->SetVertexBuffer(vertexBuffer, 0) ||
					!renderer->SetIndexBuffer(indexBuffer, RENDERER_INDEX_UINT16, 0) ||
					!renderer->SetUniformBuffer(uniformBuffer) ||
					!renderer->SetPushConstants(transform, sizeof(transform)) ||
					!renderer->DrawIndexed(3, 3, 0))) ||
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
				!renderer->DrawIndexed(3, 0, 0) ||
				!DrawEngineModelSample(&engineRendererModel, &engineModelData, &sampleMaterialProvider, false) ||
				!BindSampleDrawResources(renderer, alphaPipeline, vertexBuffer, indexBuffer, uniformBuffer, textures,
					linearDepthTarget, renderTarget, hasR32FloatTarget, hasStencil, transform, sizeof(transform)) ||
				!renderer->DrawIndexed(3, 3, 0) ||
				!BindSampleDrawResources(renderer, additivePipeline, vertexBuffer, indexBuffer, uniformBuffer, textures,
					linearDepthTarget, renderTarget, hasR32FloatTarget, false, transform, sizeof(transform)) ||
				!renderer->DrawIndexed(3, 3, 0) ||
				!uiBatch.Begin(static_cast<uint32_t>(width), static_cast<uint32_t>(height), surfaceScissor) ||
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
				!uiBatch.Flush() || !renderer->EndRenderFrame())
			{
				std::fprintf(stderr, "Renderer frame submission failed.\n");
				running = false;
			}
		}
		SDL_Delay(1);
	}

	uiBatch.Shutdown();
	engineRendererModel.Shutdown();
	if (engineMeshCreated) engineMesh.Release();
	renderer->DestroyGraphicsPipeline(pipeline);
	renderer->DestroyGraphicsPipeline(alphaPipeline);
	renderer->DestroyGraphicsPipeline(additivePipeline);
	renderer->DestroyGraphicsPipeline(shadowPipeline);
	renderer->DestroyGraphicsPipeline(linearDepthPipeline);
	renderer->DestroyGraphicsPipeline(engineModelPipeline);
	renderer->DestroyGraphicsPipeline(engineModelShadowPipeline);
	renderer->DestroyTexture(renderTarget);
	renderer->DestroyTexture(linearDepthTarget);
	renderer->DestroyTexture(fontAtlasTexture);
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) renderer->DestroyTexture(textures[i]);
	renderer->DestroyBuffer(uniformBuffer);
	renderer->DestroyBuffer(engineModelUniformBuffer);
	renderer->DestroyBuffer(indexBuffer);
	renderer->DestroyBuffer(vertexBuffer);
	renderer->Shutdown();
	RendererBackendDestroy(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
