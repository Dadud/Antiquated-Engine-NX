#ifndef PUB_RENDERER_RENDERER2DBATCH_H
#define PUB_RENDERER_RENDERER2DBATCH_H

#include "IRendererBackend.h"

#include <vector>

class Renderer2DBatch
{
public:
	Renderer2DBatch();
	~Renderer2DBatch();

	bool Initialise(IRendererBackend* renderer, const void* vertexShader, uint64_t vertexShaderSizeBytes,
		const void* pixelShader, uint64_t pixelShaderSizeBytes, uint32_t maxQuadCount);
	// Call after the renderer frame closes, or after an open batch has been discarded by ending the renderer.
	void Shutdown();
	// Build and flush one ordered UI batch during each open renderer frame.
	bool Begin(uint32_t width, uint32_t height, const RendererScissorRect& scissor);
	// rgba is 0xRRGGBBAA; a NONE texture handle selects the batch's white pixel.
	bool AddQuad(float x, float y, float width, float height, uint32_t rgba,
		float u0, float v0, float u1, float v1, RendererTextureHandle texture,
		RendererBlendMode blendMode);
	bool Flush();

private:
	struct Vertex
	{
		float x;
		float y;
		uint8_t color[4];
		float u;
		float v;
	};

	struct DrawItem
	{
		RendererTextureHandle texture;
		RendererBlendMode blendMode;
	};

	bool CreatePipeline(const void* vertexShader, uint64_t vertexShaderSizeBytes,
		const void* pixelShader, uint64_t pixelShaderSizeBytes, RendererBlendMode blendMode,
		RendererPipelineHandle* pipeline);
	RendererPipelineHandle GetPipeline(RendererBlendMode blendMode) const;

	IRendererBackend* m_renderer;
	RendererBufferHandle m_vertexBuffer;
	RendererBufferHandle m_indexBuffer;
	RendererTextureHandle m_whiteTexture;
	RendererPipelineHandle m_opaquePipeline;
	RendererPipelineHandle m_alphaPipeline;
	RendererPipelineHandle m_additivePipeline;
	std::vector<Vertex> m_vertices;
	std::vector<DrawItem> m_drawItems;
	RendererScissorRect m_scissor;
	uint32_t m_width;
	uint32_t m_height;
	uint32_t m_maxQuadCount;
	bool m_batchOpen;
};

#endif
