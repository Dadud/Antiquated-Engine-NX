#include "Renderer2DBatch.h"

#include <cmath>
#include <cstddef>

Renderer2DBatch::Renderer2DBatch()
	: m_renderer(NULL)
	, m_vertexBuffer()
	, m_indexBuffer()
	, m_whiteTexture()
	, m_opaquePipeline()
	, m_alphaPipeline()
	, m_additivePipeline()
	, m_opaqueLinePipeline()
	, m_alphaLinePipeline()
	, m_additiveLinePipeline()
	, m_width(0)
	, m_height(0)
	, m_maxPrimitiveCount(0)
	, m_batchOpen(false)
{
}

Renderer2DBatch::~Renderer2DBatch()
{
	Shutdown();
}

bool Renderer2DBatch::Initialise(IRendererBackend* renderer, const void* vertexShader, uint64_t vertexShaderSizeBytes,
	const void* pixelShader, uint64_t pixelShaderSizeBytes, uint32_t maxPrimitiveCount)
{
	if (m_renderer != NULL || renderer == NULL || vertexShader == NULL || vertexShaderSizeBytes == 0 ||
		pixelShader == NULL || pixelShaderSizeBytes == 0 || maxPrimitiveCount == 0 || maxPrimitiveCount > 16384) return false;

	m_renderer = renderer;
	m_maxPrimitiveCount = maxPrimitiveCount;
	m_vertices.reserve(static_cast<size_t>(maxPrimitiveCount) * 4);
	m_drawItems.reserve(maxPrimitiveCount);
	const uint64_t vertexBufferSize = static_cast<uint64_t>(maxPrimitiveCount) * 4 * sizeof(Vertex);
	std::vector<uint16_t> indices(static_cast<size_t>(maxPrimitiveCount) * 6);
	for (uint32_t quad = 0; quad < maxPrimitiveCount; ++quad)
	{
		const uint16_t vertex = static_cast<uint16_t>(quad * 4);
		const size_t index = static_cast<size_t>(quad) * 6;
		indices[index + 0] = vertex + 0;
		indices[index + 1] = vertex + 1;
		indices[index + 2] = vertex + 2;
		indices[index + 3] = vertex + 0;
		indices[index + 4] = vertex + 2;
		indices[index + 5] = vertex + 3;
	}

	RendererBufferCreateInfo bufferInfo = {};
	bufferInfo.ullSizeBytes = vertexBufferSize;
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_DYNAMIC;
	if (!m_renderer->CreateBuffer(bufferInfo, &m_vertexBuffer))
	{
		Shutdown();
		return false;
	}
	bufferInfo.ullSizeBytes = static_cast<uint64_t>(indices.size()) * sizeof(uint16_t);
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_INDEX;
	bufferInfo.ullInitialDataSizeBytes = bufferInfo.ullSizeBytes;
	bufferInfo.pInitialData = indices.data();
	if (!m_renderer->CreateBuffer(bufferInfo, &m_indexBuffer))
	{
		Shutdown();
		return false;
	}

	const unsigned char whitePixel[4] = { 255, 255, 255, 255 };
	RendererTextureCreateInfo textureInfo = {};
	textureInfo.ulWidth = 1;
	textureInfo.ulHeight = 1;
	textureInfo.ullInitialDataSizeBytes = sizeof(whitePixel);
	textureInfo.pInitialData = whitePixel;
	if (!m_renderer->CreateTexture(textureInfo, &m_whiteTexture) ||
		!CreatePipeline(vertexShader, vertexShaderSizeBytes, pixelShader, pixelShaderSizeBytes,
			RENDERER_BLEND_OPAQUE, RENDERER_TOPOLOGY_TRIANGLE_LIST, &m_opaquePipeline) ||
		!CreatePipeline(vertexShader, vertexShaderSizeBytes, pixelShader, pixelShaderSizeBytes,
			RENDERER_BLEND_ALPHA, RENDERER_TOPOLOGY_TRIANGLE_LIST, &m_alphaPipeline) ||
		!CreatePipeline(vertexShader, vertexShaderSizeBytes, pixelShader, pixelShaderSizeBytes,
			RENDERER_BLEND_ADDITIVE, RENDERER_TOPOLOGY_TRIANGLE_LIST, &m_additivePipeline) ||
		!CreatePipeline(vertexShader, vertexShaderSizeBytes, pixelShader, pixelShaderSizeBytes,
			RENDERER_BLEND_OPAQUE, RENDERER_TOPOLOGY_LINE_LIST, &m_opaqueLinePipeline) ||
		!CreatePipeline(vertexShader, vertexShaderSizeBytes, pixelShader, pixelShaderSizeBytes,
			RENDERER_BLEND_ALPHA, RENDERER_TOPOLOGY_LINE_LIST, &m_alphaLinePipeline) ||
		!CreatePipeline(vertexShader, vertexShaderSizeBytes, pixelShader, pixelShaderSizeBytes,
			RENDERER_BLEND_ADDITIVE, RENDERER_TOPOLOGY_LINE_LIST, &m_additiveLinePipeline))
	{
		Shutdown();
		return false;
	}
	return true;
}

void Renderer2DBatch::Shutdown()
{
	m_batchOpen = false;
	if (m_renderer != NULL)
	{
		m_renderer->DestroyGraphicsPipeline(m_additivePipeline);
		m_renderer->DestroyGraphicsPipeline(m_alphaPipeline);
		m_renderer->DestroyGraphicsPipeline(m_opaquePipeline);
		m_renderer->DestroyGraphicsPipeline(m_additiveLinePipeline);
		m_renderer->DestroyGraphicsPipeline(m_alphaLinePipeline);
		m_renderer->DestroyGraphicsPipeline(m_opaqueLinePipeline);
		m_renderer->DestroyTexture(m_whiteTexture);
		m_renderer->DestroyBuffer(m_indexBuffer);
		m_renderer->DestroyBuffer(m_vertexBuffer);
	}
	m_drawItems.clear();
	m_vertices.clear();
	m_renderer = NULL;
	m_maxPrimitiveCount = 0;
	m_width = 0;
	m_height = 0;
}

bool Renderer2DBatch::Begin(uint32_t width, uint32_t height, const RendererScissorRect& scissor)
{
	if (m_renderer == NULL || m_batchOpen || width == 0 || height == 0) return false;
	m_width = width;
	m_height = height;
	m_scissor = scissor;
	m_vertices.clear();
	m_drawItems.clear();
	m_batchOpen = true;
	return true;
}

bool Renderer2DBatch::AddQuad(float x, float y, float width, float height, uint32_t rgba,
	float u0, float v0, float u1, float v1, RendererTextureHandle texture, RendererBlendMode blendMode,
	RendererTextureFilter filter, RendererTextureAddressMode addressMode)
{
	if (width <= 0.0f || height <= 0.0f ||
		!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height) ||
		!std::isfinite(x + width) || !std::isfinite(y + height) ||
		!std::isfinite(u0) || !std::isfinite(v0) || !std::isfinite(u1) || !std::isfinite(v1)) return false;

	Vertex vertices[4] = {};
	const float positions[4][2] = {
		{ x, y }, { x + width, y }, { x + width, y + height }, { x, y + height }
	};
	const float texCoords[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
	for (uint32_t i = 0; i < 4; ++i)
	{
		vertices[i].x = positions[i][0];
		vertices[i].y = positions[i][1];
		vertices[i].color[0] = static_cast<uint8_t>((rgba >> 24) & 0xff);
		vertices[i].color[1] = static_cast<uint8_t>((rgba >> 16) & 0xff);
		vertices[i].color[2] = static_cast<uint8_t>((rgba >> 8) & 0xff);
		vertices[i].color[3] = static_cast<uint8_t>(rgba & 0xff);
		vertices[i].u = texCoords[i][0];
		vertices[i].v = texCoords[i][1];
	}
	return AppendPrimitive(vertices, 4, texture, blendMode, RENDERER_TOPOLOGY_TRIANGLE_LIST, true, filter, addressMode);
}

bool Renderer2DBatch::AddTriangle(float x1, float y1, uint32_t rgba1, float x2, float y2, uint32_t rgba2,
	float x3, float y3, uint32_t rgba3, RendererBlendMode blendMode)
{
	if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(x2) || !std::isfinite(y2) ||
		!std::isfinite(x3) || !std::isfinite(y3)) return false;
	Vertex vertices[3] = {};
	const float positions[3][2] = { { x1, y1 }, { x2, y2 }, { x3, y3 } };
	const uint32_t colors[3] = { rgba1, rgba2, rgba3 };
	for (uint32_t i = 0; i < 3; ++i)
	{
		vertices[i].x = positions[i][0];
		vertices[i].y = positions[i][1];
		vertices[i].color[0] = static_cast<uint8_t>((colors[i] >> 24) & 0xff);
		vertices[i].color[1] = static_cast<uint8_t>((colors[i] >> 16) & 0xff);
		vertices[i].color[2] = static_cast<uint8_t>((colors[i] >> 8) & 0xff);
		vertices[i].color[3] = static_cast<uint8_t>(colors[i] & 0xff);
	}
	return AppendPrimitive(vertices, 3, RendererTextureHandle(), blendMode, RENDERER_TOPOLOGY_TRIANGLE_LIST, false);
}

bool Renderer2DBatch::AddTexturedTriangle(float x1, float y1, uint32_t rgba1, float u1, float v1,
	float x2, float y2, uint32_t rgba2, float u2, float v2,
	float x3, float y3, uint32_t rgba3, float u3, float v3, RendererTextureHandle texture,
	RendererBlendMode blendMode, RendererTextureFilter filter, RendererTextureAddressMode addressMode)
{
	if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(x2) || !std::isfinite(y2) ||
		!std::isfinite(x3) || !std::isfinite(y3) || !std::isfinite(u1) || !std::isfinite(v1) ||
		!std::isfinite(u2) || !std::isfinite(v2) || !std::isfinite(u3) || !std::isfinite(v3)) return false;
	Vertex vertices[3] = {};
	const float positions[3][2] = { { x1, y1 }, { x2, y2 }, { x3, y3 } };
	const float texCoords[3][2] = { { u1, v1 }, { u2, v2 }, { u3, v3 } };
	const uint32_t colors[3] = { rgba1, rgba2, rgba3 };
	for (uint32_t i = 0; i < 3; ++i)
	{
		vertices[i].x = positions[i][0];
		vertices[i].y = positions[i][1];
		vertices[i].color[0] = static_cast<uint8_t>((colors[i] >> 24) & 0xff);
		vertices[i].color[1] = static_cast<uint8_t>((colors[i] >> 16) & 0xff);
		vertices[i].color[2] = static_cast<uint8_t>((colors[i] >> 8) & 0xff);
		vertices[i].color[3] = static_cast<uint8_t>(colors[i] & 0xff);
		vertices[i].u = texCoords[i][0];
		vertices[i].v = texCoords[i][1];
	}
	return AppendPrimitive(vertices, 3, texture, blendMode, RENDERER_TOPOLOGY_TRIANGLE_LIST, false, filter, addressMode);
}

bool Renderer2DBatch::AddLine(float x1, float y1, uint32_t rgba1, float x2, float y2, uint32_t rgba2,
	RendererBlendMode blendMode)
{
	if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(x2) || !std::isfinite(y2)) return false;
	Vertex vertices[2] = {};
	const float positions[2][2] = { { x1, y1 }, { x2, y2 } };
	const uint32_t colors[2] = { rgba1, rgba2 };
	for (uint32_t i = 0; i < 2; ++i)
	{
		vertices[i].x = positions[i][0];
		vertices[i].y = positions[i][1];
		vertices[i].color[0] = static_cast<uint8_t>((colors[i] >> 24) & 0xff);
		vertices[i].color[1] = static_cast<uint8_t>((colors[i] >> 16) & 0xff);
		vertices[i].color[2] = static_cast<uint8_t>((colors[i] >> 8) & 0xff);
		vertices[i].color[3] = static_cast<uint8_t>(colors[i] & 0xff);
	}
	return AppendPrimitive(vertices, 2, RendererTextureHandle(), blendMode, RENDERER_TOPOLOGY_LINE_LIST, false);
}

bool Renderer2DBatch::AddText(float x, float baselineY, const char* text, const Renderer2DGlyph* glyphs,
	float lineHeight, float scale, uint32_t rgba, RendererTextureHandle atlas, RendererBlendMode blendMode,
	RendererTextureFilter filter, RendererTextureAddressMode addressMode)
{
	if (!m_batchOpen || text == NULL || glyphs == NULL || !std::isfinite(x) || !std::isfinite(baselineY) ||
		!std::isfinite(lineHeight) || lineHeight <= 0.0f || !std::isfinite(scale) || scale <= 0.0f ||
		static_cast<uint32_t>(blendMode) > RENDERER_BLEND_ADDITIVE || atlas.eBackend != m_renderer->GetBackendType()) return false;
	const float lineAdvance = lineHeight * scale;
	float penX = x;
	float penY = baselineY;
	while (*text != 0)
	{
		const uint8_t character = static_cast<uint8_t>(*text++);
		if (character == '\r') continue;
		if (character == '\n')
		{
			penX = x;
			penY += lineAdvance;
			if (!std::isfinite(penY)) return false;
			continue;
		}
		if (character == '\t')
		{
			const float tabAdvance = glyphs[static_cast<uint8_t>(' ')].advance * scale * 4.0f;
			if (!std::isfinite(tabAdvance) || tabAdvance < 0.0f) return false;
			penX += tabAdvance;
			if (!std::isfinite(penX)) return false;
			continue;
		}

		const Renderer2DGlyph& glyph = glyphs[character];
		if (!std::isfinite(glyph.offsetX) || !std::isfinite(glyph.offsetY) || !std::isfinite(glyph.width) ||
			!std::isfinite(glyph.height) || !std::isfinite(glyph.advance) || glyph.width < 0.0f || glyph.height < 0.0f)
		{
			return false;
		}
		if (glyph.width > 0.0f && glyph.height > 0.0f &&
			!AddQuad(penX + glyph.offsetX * scale, penY + glyph.offsetY * scale,
				glyph.width * scale, glyph.height * scale, rgba, glyph.u0, glyph.v0, glyph.u1, glyph.v1,
				atlas, blendMode, filter, addressMode)) return false;
		penX += glyph.advance * scale;
		if (!std::isfinite(penX)) return false;
	}
	return true;
}

bool Renderer2DBatch::AppendPrimitive(const Vertex* vertices, uint32_t vertexCount, RendererTextureHandle texture,
	RendererBlendMode blendMode, RendererPrimitiveTopology topology, bool indexed,
	RendererTextureFilter filter, RendererTextureAddressMode addressMode)
{
	if (!m_batchOpen || m_drawItems.size() >= m_maxPrimitiveCount || m_vertices.size() >
		static_cast<size_t>(m_maxPrimitiveCount) * 4 - vertexCount ||
		static_cast<uint32_t>(blendMode) > RENDERER_BLEND_ADDITIVE ||
		static_cast<uint32_t>(filter) > RENDERER_TEXTURE_FILTER_LINEAR ||
		static_cast<uint32_t>(addressMode) > RENDERER_TEXTURE_ADDRESS_CLAMP ||
		(texture.eBackend != RENDERER_BACKEND_NONE && texture.eBackend != m_renderer->GetBackendType())) return false;
	if (texture.eBackend == RENDERER_BACKEND_NONE) texture = m_whiteTexture;
	DrawItem item = {};
	item.texture = texture;
	item.blendMode = blendMode;
	item.filter = filter;
	item.addressMode = addressMode;
	item.topology = topology;
	item.firstVertex = static_cast<uint32_t>(m_vertices.size());
	item.vertexCount = vertexCount;
	item.indexed = indexed;
	m_vertices.insert(m_vertices.end(), vertices, vertices + vertexCount);
	m_drawItems.push_back(item);
	return true;
}

bool Renderer2DBatch::Flush()
{
	if (!m_batchOpen || m_renderer == NULL) return false;
	m_batchOpen = false;
	if (m_drawItems.empty()) return true;

	RendererViewport viewport = { 0, 0, m_width, m_height };
	const uint64_t vertexBytes = static_cast<uint64_t>(m_vertices.size()) * sizeof(Vertex);
	if (!m_renderer->UpdateBuffer(m_vertexBuffer, 0, m_vertices.data(), vertexBytes) ||
		!m_renderer->SetViewport(viewport) || !m_renderer->SetScissorRect(m_scissor)) return false;
	const float projection[2] = { static_cast<float>(m_width), static_cast<float>(m_height) };
	uint32_t firstQuad = 0;
	while (firstQuad < m_drawItems.size())
	{
		const DrawItem& firstItem = m_drawItems[firstQuad];
		uint32_t endQuad = firstQuad + 1;
		while (endQuad < m_drawItems.size())
		{
			const DrawItem& nextItem = m_drawItems[endQuad];
			if (nextItem.texture.ulIndex != firstItem.texture.ulIndex ||
				nextItem.texture.ulGeneration != firstItem.texture.ulGeneration ||
				nextItem.texture.eBackend != firstItem.texture.eBackend || nextItem.blendMode != firstItem.blendMode ||
				nextItem.filter != firstItem.filter || nextItem.addressMode != firstItem.addressMode ||
				nextItem.topology != firstItem.topology || nextItem.indexed != firstItem.indexed) break;
			++endQuad;
		}
		if (!m_renderer->SetGraphicsPipeline(GetPipeline(firstItem.blendMode, firstItem.topology)) ||
			!m_renderer->SetVertexBuffer(m_vertexBuffer, 0) ||
			!m_renderer->SetTexture(firstItem.texture, 0, firstItem.filter, firstItem.addressMode) ||
			!m_renderer->SetPushConstants(projection, sizeof(projection))) return false;
		if (firstItem.indexed)
		{
			if (!m_renderer->SetIndexBuffer(m_indexBuffer, RENDERER_INDEX_UINT16, 0) ||
				!m_renderer->DrawIndexed((endQuad - firstQuad) * 6, 0, static_cast<int32_t>(firstItem.firstVertex))) return false;
		}
		else if (!m_renderer->Draw((endQuad - firstQuad) * firstItem.vertexCount, firstItem.firstVertex)) return false;
		firstQuad = endQuad;
	}
	m_drawItems.clear();
	m_vertices.clear();
	return true;
}

bool Renderer2DBatch::CreatePipeline(const void* vertexShader, uint64_t vertexShaderSizeBytes,
	const void* pixelShader, uint64_t pixelShaderSizeBytes, RendererBlendMode blendMode,
	RendererPrimitiveTopology topology, RendererPipelineHandle* pipeline)
{
	const RendererVertexAttribute attributes[] = {
		{ 0, static_cast<uint32_t>(offsetof(Vertex, x)), RENDERER_VERTEX_FLOAT2, "POSITION", 0 },
		{ 1, static_cast<uint32_t>(offsetof(Vertex, color)), RENDERER_VERTEX_UNORM8X4, "COLOR", 0 },
		{ 2, static_cast<uint32_t>(offsetof(Vertex, u)), RENDERER_VERTEX_FLOAT2, "TEXCOORD", 0 },
	};
	RendererGraphicsPipelineCreateInfo createInfo = {};
	createInfo.pVertexShader = vertexShader;
	createInfo.ullVertexShaderSizeBytes = vertexShaderSizeBytes;
	createInfo.pPixelShader = pixelShader;
	createInfo.ullPixelShaderSizeBytes = pixelShaderSizeBytes;
	createInfo.pVertexAttributes = attributes;
	createInfo.ulVertexAttributeCount = 3;
	createInfo.ulVertexStrideBytes = sizeof(Vertex);
	createInfo.eTopology = topology;
	createInfo.ulPushConstantSizeBytes = sizeof(float) * 2;
	createInfo.eCullMode = RENDERER_CULL_NONE;
	createInfo.eBlendMode = blendMode;
	createInfo.eDepthCompare = RENDERER_DEPTH_ALWAYS;
	return m_renderer->CreateGraphicsPipeline(createInfo, pipeline);
}

RendererPipelineHandle Renderer2DBatch::GetPipeline(RendererBlendMode blendMode, RendererPrimitiveTopology topology) const
{
	if (topology == RENDERER_TOPOLOGY_LINE_LIST)
	{
		if (blendMode == RENDERER_BLEND_ALPHA) return m_alphaLinePipeline;
		if (blendMode == RENDERER_BLEND_ADDITIVE) return m_additiveLinePipeline;
		return m_opaqueLinePipeline;
	}
	if (blendMode == RENDERER_BLEND_ALPHA) return m_alphaPipeline;
	if (blendMode == RENDERER_BLEND_ADDITIVE) return m_additivePipeline;
	return m_opaquePipeline;
}
