#ifndef RENDERER_SAMPLE_BASE_MESH_H
#define RENDERER_SAMPLE_BASE_MESH_H

#include <StandardDef.h>
#include "../Pub/LibCode/Engine/BaseMesh.h"

#include <Rendering.h>

#include <cstdint>
#include <vector>

class RendererSampleBaseMesh : public BaseMesh
{
public:
	RendererSampleBaseMesh();
	void Create(int nNumFaces, int nNumVertices, int nFlags);
	void Release();
	int GetNumVertices();
	int GetNumFaces();
	int LockVertexBuffer(int flags, unsigned char** ppVertices);
	int UnlockVertexBuffer();
	int LockIndexBuffer(int flags, unsigned char** ppIndices);
	int UnlockIndexBuffer();
	int LockAttributeBuffer(int flags, unsigned char** ppAttributes);
	void UnlockAttributeBuffer();
	void DrawSubset(int materialNum);
	void RayTest(const VECT* pRayPos, const VECT* pRayDir, BOOL* pbHit, uint32* pFaceIndex, float* pU,
		float* pV, float* pfDist, void* pIntersectBuffer, uint32* pulHitCount);
	void ReorderByMaterial(fnVertexRemapCallback callback, void* pParam);
	BOOL Is32BitIndexBuffer();

private:
	std::vector<CUSTOMVERTEX> m_xVertices;
	std::vector<std::uint16_t> m_xIndices;
	std::vector<std::uint32_t> m_xAttributes;
};

#endif
