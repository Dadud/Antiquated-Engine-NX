#include "RendererSampleBaseMesh.h"

RendererSampleBaseMesh::RendererSampleBaseMesh()
{
}

void RendererSampleBaseMesh::Create(int nNumFaces, int nNumVertices, int nFlags)
{
	(void)nFlags;
	if (nNumFaces < 0 || nNumVertices < 0)
	{
		Release();
		return;
	}
	m_xVertices.resize(static_cast<size_t>(nNumVertices));
	m_xIndices.resize(static_cast<size_t>(nNumFaces) * 3);
	m_xAttributes.resize(static_cast<size_t>(nNumFaces));
}

void RendererSampleBaseMesh::Release()
{
	m_xVertices.clear();
	m_xIndices.clear();
	m_xAttributes.clear();
}

int RendererSampleBaseMesh::GetNumVertices()
{
	return static_cast<int>(m_xVertices.size());
}

int RendererSampleBaseMesh::GetNumFaces()
{
	return static_cast<int>(m_xIndices.size() / 3);
}

int RendererSampleBaseMesh::LockVertexBuffer(int flags, unsigned char** ppVertices)
{
	(void)flags;
	if (ppVertices == NULL) return -1;
	*ppVertices = NULL;
	if (m_xVertices.empty()) return -1;
	*ppVertices = reinterpret_cast<unsigned char*>(m_xVertices.data());
	return 0;
}

int RendererSampleBaseMesh::UnlockVertexBuffer()
{
	return 0;
}

int RendererSampleBaseMesh::LockIndexBuffer(int flags, unsigned char** ppIndices)
{
	(void)flags;
	if (ppIndices == NULL) return -1;
	*ppIndices = NULL;
	if (m_xIndices.empty()) return -1;
	*ppIndices = reinterpret_cast<unsigned char*>(m_xIndices.data());
	return 0;
}

int RendererSampleBaseMesh::UnlockIndexBuffer()
{
	return 0;
}

int RendererSampleBaseMesh::LockAttributeBuffer(int flags, unsigned char** ppAttributes)
{
	(void)flags;
	if (ppAttributes == NULL) return -1;
	*ppAttributes = NULL;
	if (m_xAttributes.empty()) return -1;
	*ppAttributes = reinterpret_cast<unsigned char*>(m_xAttributes.data());
	return 0;
}

void RendererSampleBaseMesh::UnlockAttributeBuffer()
{
}

void RendererSampleBaseMesh::DrawSubset(int materialNum)
{
	(void)materialNum;
}

void RendererSampleBaseMesh::RayTest(const VECT* pRayPos, const VECT* pRayDir, BOOL* pbHit, uint32* pFaceIndex,
	float* pU, float* pV, float* pfDist, void* pIntersectBuffer, uint32* pulHitCount)
{
	(void)pRayPos;
	(void)pRayDir;
	if (pbHit != NULL) *pbHit = FALSE;
	if (pFaceIndex != NULL) *pFaceIndex = 0;
	if (pU != NULL) *pU = 0.0f;
	if (pV != NULL) *pV = 0.0f;
	if (pfDist != NULL) *pfDist = 0.0f;
	(void)pIntersectBuffer;
	if (pulHitCount != NULL) *pulHitCount = 0;
}

void RendererSampleBaseMesh::ReorderByMaterial(fnVertexRemapCallback callback, void* pParam)
{
	(void)callback;
	(void)pParam;
}

BOOL RendererSampleBaseMesh::Is32BitIndexBuffer()
{
	return FALSE;
}
