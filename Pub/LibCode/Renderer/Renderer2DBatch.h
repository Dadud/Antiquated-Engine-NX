#ifndef PUB_RENDERER_RENDERER2DBATCH_H
#define PUB_RENDERER_RENDERER2DBATCH_H

#include "IRendererBackend.h"

#include <vector>

struct Renderer2DGlyph
{
	float offsetX;
	float offsetY;
	float width;
	float height;
	float advance;
	float u0;
	float v0;
	float u1;
	float v1;
};

class Renderer2DBatch
{
public:
	Renderer2DBatch();
	~Renderer2DBatch();

	// maxPrimitiveCount reserves space for quads, triangles, and lines; quad capacity is limited to 16,384.
	bool Initialise(IRendererBackend* renderer, const void* vertexShader, uint64_t vertexShaderSizeBytes,
		const void* pixelShader, uint64_t pixelShaderSizeBytes, uint32_t maxPrimitiveCount);
	// Call after the renderer frame closes, or after an open batch has been discarded by ending the renderer.
	void Shutdown();
	// Build and flush one ordered UI batch during each open renderer frame.
	bool Begin(uint32_t width, uint32_t height, const RendererScissorRect& scissor);
	// rgba is 0xRRGGBBAA; a NONE texture handle selects the batch's white pixel.
	bool AddQuad(float x, float y, float width, float height, uint32_t rgba,
		float u0, float v0, float u1, float v1, RendererTextureHandle texture,
		RendererBlendMode blendMode, RendererTextureFilter filter = RENDERER_TEXTURE_FILTER_LINEAR,
		RendererTextureAddressMode addressMode = RENDERER_TEXTURE_ADDRESS_CLAMP);
	bool AddTriangle(float x1, float y1, uint32_t rgba1, float x2, float y2, uint32_t rgba2,
		float x3, float y3, uint32_t rgba3, RendererBlendMode blendMode);
	bool AddTexturedTriangle(float x1, float y1, uint32_t rgba1, float u1, float v1,
		float x2, float y2, uint32_t rgba2, float u2, float v2,
		float x3, float y3, uint32_t rgba3, float u3, float v3, RendererTextureHandle texture,
		RendererBlendMode blendMode, RendererTextureFilter filter = RENDERER_TEXTURE_FILTER_LINEAR,
		RendererTextureAddressMode addressMode = RENDERER_TEXTURE_ADDRESS_CLAMP);
	// Lines use the backend's one-pixel line-list rasterization.
	bool AddLine(float x1, float y1, uint32_t rgba1, float x2, float y2, uint32_t rgba2,
		RendererBlendMode blendMode);
	// Glyph positions are relative to a baseline; bytes index the caller's 256-entry glyph table.
	bool AddText(float x, float baselineY, const char* text, const Renderer2DGlyph* glyphs,
		float lineHeight, float scale, uint32_t rgba, RendererTextureHandle atlas, RendererBlendMode blendMode,
		RendererTextureFilter filter = RENDERER_TEXTURE_FILTER_LINEAR,
		RendererTextureAddressMode addressMode = RENDERER_TEXTURE_ADDRESS_CLAMP);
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
		RendererTextureFilter filter;
		RendererTextureAddressMode addressMode;
		RendererPrimitiveTopology topology;
		uint32_t firstVertex;
		uint32_t vertexCount;
		bool indexed;
	};

	bool CreatePipeline(const void* vertexShader, uint64_t vertexShaderSizeBytes,
		const void* pixelShader, uint64_t pixelShaderSizeBytes, RendererBlendMode blendMode,
		RendererPrimitiveTopology topology, RendererPipelineHandle* pipeline);
	RendererPipelineHandle GetPipeline(RendererBlendMode blendMode, RendererPrimitiveTopology topology) const;
	bool AppendPrimitive(const Vertex* vertices, uint32_t vertexCount, RendererTextureHandle texture,
		RendererBlendMode blendMode, RendererPrimitiveTopology topology, bool indexed,
		RendererTextureFilter filter = RENDERER_TEXTURE_FILTER_LINEAR,
		RendererTextureAddressMode addressMode = RENDERER_TEXTURE_ADDRESS_CLAMP);

	IRendererBackend* m_renderer;
	RendererBufferHandle m_vertexBuffer;
	RendererBufferHandle m_indexBuffer;
	RendererTextureHandle m_whiteTexture;
	RendererPipelineHandle m_opaquePipeline;
	RendererPipelineHandle m_alphaPipeline;
	RendererPipelineHandle m_additivePipeline;
	RendererPipelineHandle m_opaqueLinePipeline;
	RendererPipelineHandle m_alphaLinePipeline;
	RendererPipelineHandle m_additiveLinePipeline;
	std::vector<Vertex> m_vertices;
	std::vector<DrawItem> m_drawItems;
	RendererScissorRect m_scissor;
	uint32_t m_width;
	uint32_t m_height;
	uint32_t m_maxPrimitiveCount;
	bool m_batchOpen;
};

#endif
