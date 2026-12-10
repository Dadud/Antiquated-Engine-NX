#include "EngineRendererMesh.h"

#include <Rendering.h>

#include <cstddef>
#include <cstring>
#include <limits>
#include <map>
#include <vector>

namespace
{
	struct RendererEngineVertex
	{
		float position[3];
		float normal[3];
		uint32_t colorRGBA;
		float uv[2];
		float tangent[3];
	};

	bool ReadEngineVertices(EngineMesh* pMesh, std::vector<RendererEngineVertex>* pVertices)
	{
		if (pMesh == NULL || pVertices == NULL || pMesh->GetNumVertices() <= 0) return false;
		const uint32_t vertexCount = static_cast<uint32_t>(pMesh->GetNumVertices());
		pVertices->resize(vertexCount);
		unsigned char* pVertexData = NULL;
		pMesh->LockVertexBuffer(kLock_ReadOnly, &pVertexData);
		if (pVertexData == NULL) return false;
		const CUSTOMVERTEX* pSourceVertices = reinterpret_cast<const CUSTOMVERTEX*>(pVertexData);
		for (uint32_t i = 0; i < vertexCount; ++i)
		{
			RendererEngineVertex& vertex = (*pVertices)[i];
			vertex.position[0] = pSourceVertices[i].position.x;
			vertex.position[1] = pSourceVertices[i].position.y;
			vertex.position[2] = pSourceVertices[i].position.z;
			vertex.normal[0] = pSourceVertices[i].normal.x;
			vertex.normal[1] = pSourceVertices[i].normal.y;
			vertex.normal[2] = pSourceVertices[i].normal.z;
			const uint32_t color = pSourceVertices[i].color;
			vertex.colorRGBA = ((color >> 16) & 0xff) | (color & 0xff00) |
				((color & 0xff) << 16) | (color & 0xff000000);
			vertex.uv[0] = pSourceVertices[i].tu;
			vertex.uv[1] = pSourceVertices[i].tv;
			vertex.tangent[0] = pSourceVertices[i].tangent.x;
			vertex.tangent[1] = pSourceVertices[i].tangent.y;
			vertex.tangent[2] = pSourceVertices[i].tangent.z;
		}
		pMesh->UnlockVertexBuffer();
		return true;
	}
}

EngineRendererMesh::EngineRendererMesh()
	: m_pRenderer(NULL)
	, m_ulBoundSubsetIndex((std::numeric_limits<uint32_t>::max)())
	, m_ulVertexCount(0)
{
	std::memset(&m_xVertexBuffer, 0, sizeof(m_xVertexBuffer));
	std::memset(&m_xIndexBuffer, 0, sizeof(m_xIndexBuffer));
}

EngineRendererMesh::~EngineRendererMesh()
{
	Shutdown();
}

bool EngineRendererMesh::Initialise(IRendererBackend* pRenderer, EngineMesh* pMesh)
{
	Shutdown();
	if (pRenderer == NULL || pMesh == NULL || pMesh->GetNumVertices() <= 0 || pMesh->GetNumFaces() <= 0) return false;

	const uint32_t vertexCount = static_cast<uint32_t>(pMesh->GetNumVertices());
	const uint32_t faceCount = static_cast<uint32_t>(pMesh->GetNumFaces());
	if (vertexCount > (std::numeric_limits<size_t>::max)() / sizeof(RendererEngineVertex) ||
		faceCount > (std::numeric_limits<size_t>::max)() / (3 * sizeof(uint32_t))) return false;
	std::vector<RendererEngineVertex> vertices;
	if (!ReadEngineVertices(pMesh, &vertices)) return false;
	std::vector<uint32_t> sourceIndices(static_cast<size_t>(faceCount) * 3);
	std::map<uint32_t, std::vector<uint32_t> > subsetIndices;

	unsigned char* pIndexData = NULL;
	pMesh->LockIndexBuffer(kLock_ReadOnly, &pIndexData);
	if (pIndexData == NULL) return false;
	if (pMesh->Is32BitIndexBuffer())
	{
		const uint32_t* pSourceIndices = reinterpret_cast<const uint32_t*>(pIndexData);
		for (size_t i = 0; i < sourceIndices.size(); ++i) sourceIndices[i] = pSourceIndices[i];
	}
	else
	{
		const uint16_t* pSourceIndices = reinterpret_cast<const uint16_t*>(pIndexData);
		for (size_t i = 0; i < sourceIndices.size(); ++i) sourceIndices[i] = pSourceIndices[i];
	}
	pMesh->UnlockIndexBuffer();
	for (size_t i = 0; i < sourceIndices.size(); ++i)
		if (sourceIndices[i] >= vertexCount) return false;

	unsigned char* pAttributeData = NULL;
	pMesh->LockAttributeBuffer(kLock_ReadOnly, &pAttributeData);
	if (pAttributeData == NULL) return false;
	const uint32_t* pSourceAttributes = reinterpret_cast<const uint32_t*>(pAttributeData);
	for (uint32_t face = 0; face < faceCount; ++face)
	{
		std::vector<uint32_t>& indices = subsetIndices[pSourceAttributes[face]];
		indices.push_back(sourceIndices[face * 3]);
		indices.push_back(sourceIndices[face * 3 + 1]);
		indices.push_back(sourceIndices[face * 3 + 2]);
	}
	pMesh->UnlockAttributeBuffer();

	std::vector<uint32_t> indices;
	indices.reserve(static_cast<size_t>(faceCount) * 3);
	std::vector<Subset> subsets;
	for (std::map<uint32_t, std::vector<uint32_t> >::const_iterator it = subsetIndices.begin();
		it != subsetIndices.end(); ++it)
	{
		if (indices.size() > (std::numeric_limits<uint32_t>::max)() - it->second.size()) return false;
		Subset subset = {};
		subset.ulMaterialId = it->first;
		subset.ulFirstIndex = static_cast<uint32_t>(indices.size());
		subset.ulIndexCount = static_cast<uint32_t>(it->second.size());
		float minimum[3] = { (std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)() };
		float maximum[3] = { -(std::numeric_limits<float>::max)(), -(std::numeric_limits<float>::max)(), -(std::numeric_limits<float>::max)() };
		for (size_t index = 0; index < it->second.size(); ++index)
		{
			const float* position = vertices[it->second[index]].position;
			for (int axis = 0; axis < 3; ++axis)
			{
				if (position[axis] < minimum[axis]) minimum[axis] = position[axis];
				if (position[axis] > maximum[axis]) maximum[axis] = position[axis];
			}
		}
		for (int axis = 0; axis < 3; ++axis) subset.afCenter[axis] = (minimum[axis] + maximum[axis]) * 0.5f;
		indices.insert(indices.end(), it->second.begin(), it->second.end());
		subsets.push_back(subset);
	}
	if (indices.empty() || subsets.empty()) return false;

	RendererBufferCreateInfo bufferInfo = {};
	bufferInfo.ullSizeBytes = static_cast<uint64_t>(vertices.size()) * sizeof(RendererEngineVertex);
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_DYNAMIC;
	bufferInfo.ullInitialDataSizeBytes = bufferInfo.ullSizeBytes;
	bufferInfo.pInitialData = &vertices[0];
	if (!pRenderer->CreateBuffer(bufferInfo, &m_xVertexBuffer)) return false;
	bufferInfo.ullSizeBytes = static_cast<uint64_t>(indices.size()) * sizeof(uint32_t);
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_INDEX;
	bufferInfo.ullInitialDataSizeBytes = bufferInfo.ullSizeBytes;
	bufferInfo.pInitialData = &indices[0];
	if (!pRenderer->CreateBuffer(bufferInfo, &m_xIndexBuffer))
	{
		pRenderer->DestroyBuffer(m_xVertexBuffer);
		std::memset(&m_xVertexBuffer, 0, sizeof(m_xVertexBuffer));
		return false;
	}
	m_pRenderer = pRenderer;
	m_xSubsets.swap(subsets);
	m_ulVertexCount = vertexCount;
	return true;
}

void EngineRendererMesh::Shutdown()
{
	if (m_pRenderer != NULL)
	{
		if (m_xIndexBuffer.ulGeneration != 0) m_pRenderer->DestroyBuffer(m_xIndexBuffer);
		if (m_xVertexBuffer.ulGeneration != 0) m_pRenderer->DestroyBuffer(m_xVertexBuffer);
	}
	m_pRenderer = NULL;
	m_ulBoundSubsetIndex = (std::numeric_limits<uint32_t>::max)();
	m_ulVertexCount = 0;
	std::memset(&m_xVertexBuffer, 0, sizeof(m_xVertexBuffer));
	std::memset(&m_xIndexBuffer, 0, sizeof(m_xIndexBuffer));
	m_xSubsets.clear();
}

uint32_t EngineRendererMesh::GetSubsetCount() const
{
	return static_cast<uint32_t>(m_xSubsets.size());
}

uint32_t EngineRendererMesh::GetSubsetMaterialId(uint32_t ulSubsetIndex) const
{
	return ulSubsetIndex < m_xSubsets.size() ? m_xSubsets[ulSubsetIndex].ulMaterialId :
		(std::numeric_limits<uint32_t>::max)();
}

bool EngineRendererMesh::GetSubsetCenter(uint32_t ulSubsetIndex, float afCenter[3]) const
{
	if (ulSubsetIndex >= m_xSubsets.size() || afCenter == NULL) return false;
	std::memcpy(afCenter, m_xSubsets[ulSubsetIndex].afCenter, sizeof(m_xSubsets[ulSubsetIndex].afCenter));
	return true;
}

bool EngineRendererMesh::UpdateVertices(EngineMesh* pMesh)
{
	if (m_pRenderer == NULL || pMesh == NULL || pMesh->GetNumVertices() != static_cast<int>(m_ulVertexCount)) return false;
	std::vector<RendererEngineVertex> vertices;
	if (!ReadEngineVertices(pMesh, &vertices)) return false;
	return m_pRenderer->UpdateBuffer(m_xVertexBuffer, 0, &vertices[0],
		static_cast<uint64_t>(vertices.size()) * sizeof(RendererEngineVertex));
}

uint32_t EngineRendererMesh::GetVertexStrideBytes()
{
	return sizeof(RendererEngineVertex);
}

void EngineRendererMesh::GetVertexAttributes(RendererVertexAttribute* pAttributes, uint32_t ulAttributeCount)
{
	if (pAttributes == NULL || ulAttributeCount < 5) return;
	pAttributes[0] = { 0, static_cast<uint32_t>(offsetof(RendererEngineVertex, position)), RENDERER_VERTEX_FLOAT3, "POSITION", 0 };
	pAttributes[1] = { 1, static_cast<uint32_t>(offsetof(RendererEngineVertex, normal)), RENDERER_VERTEX_FLOAT3, "NORMAL", 0 };
	pAttributes[2] = { 2, static_cast<uint32_t>(offsetof(RendererEngineVertex, colorRGBA)), RENDERER_VERTEX_UNORM8X4, "COLOR", 0 };
	pAttributes[3] = { 3, static_cast<uint32_t>(offsetof(RendererEngineVertex, uv)), RENDERER_VERTEX_FLOAT2, "TEXCOORD", 0 };
	pAttributes[4] = { 4, static_cast<uint32_t>(offsetof(RendererEngineVertex, tangent)), RENDERER_VERTEX_FLOAT3, "TEXCOORD", 1 };
}

bool EngineRendererMesh::BindSubset(RendererPipelineHandle xPipeline, uint32_t ulSubsetIndex)
{
	m_ulBoundSubsetIndex = (std::numeric_limits<uint32_t>::max)();
	if (m_pRenderer == NULL || ulSubsetIndex >= m_xSubsets.size() ||
		!m_pRenderer->SetGraphicsPipeline(xPipeline) || !m_pRenderer->SetVertexBuffer(m_xVertexBuffer, 0) ||
		!m_pRenderer->SetIndexBuffer(m_xIndexBuffer, RENDERER_INDEX_UINT32, 0)) return false;
	m_ulBoundSubsetIndex = ulSubsetIndex;
	return true;
}

bool EngineRendererMesh::DrawSubset(uint32_t ulSubsetIndex)
{
	if (m_pRenderer == NULL || ulSubsetIndex >= m_xSubsets.size() || m_ulBoundSubsetIndex != ulSubsetIndex) return false;
	const Subset& subset = m_xSubsets[ulSubsetIndex];
	m_ulBoundSubsetIndex = (std::numeric_limits<uint32_t>::max)();
	return m_pRenderer->DrawIndexed(subset.ulIndexCount, subset.ulFirstIndex, 0);
}
