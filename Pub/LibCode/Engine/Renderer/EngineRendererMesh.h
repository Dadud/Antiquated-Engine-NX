#ifndef ENGINE_RENDERER_MESH_H
#define ENGINE_RENDERER_MESH_H

#include <StandardDef.h>

#include "../EngineMesh.h"
#include "../../Renderer/IRendererBackend.h"

#include <vector>

// Immutable renderer-buffer snapshot of an EngineMesh. The renderer must outlive this object.
// The caller binds material state after BindSubset and before DrawSubset. Recreate after mesh edits.
class EngineRendererMesh
{
public:
	EngineRendererMesh();
	~EngineRendererMesh();

	bool Initialise(IRendererBackend* pRenderer, EngineMesh* pMesh);
	void Shutdown();

	uint32_t GetSubsetCount() const;
	uint32_t GetSubsetMaterialId(uint32_t ulSubsetIndex) const;
	static uint32_t GetVertexStrideBytes();
	static void GetVertexAttributes(RendererVertexAttribute* pAttributes, uint32_t ulAttributeCount);
	bool BindSubset(RendererPipelineHandle xPipeline, uint32_t ulSubsetIndex);
	bool DrawSubset(uint32_t ulSubsetIndex);

private:
	struct Subset
	{
		uint32_t ulMaterialId;
		uint32_t ulFirstIndex;
		uint32_t ulIndexCount;
	};

	IRendererBackend* m_pRenderer;
	RendererBufferHandle m_xVertexBuffer;
	RendererBufferHandle m_xIndexBuffer;
	std::vector<Subset> m_xSubsets;
	uint32_t m_ulBoundSubsetIndex;
};

#endif // ENGINE_RENDERER_MESH_H
