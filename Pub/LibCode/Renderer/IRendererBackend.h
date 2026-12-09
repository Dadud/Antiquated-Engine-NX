#ifndef PUB_RENDERER_IRENDERERBACKEND_H
#define PUB_RENDERER_IRENDERERBACKEND_H

#include <stdint.h>

enum RendererBackendType
{
	RENDERER_BACKEND_NONE = 0,
	RENDERER_BACKEND_DX12 = 1,
	RENDERER_BACKEND_VULKAN = 2,
};

enum RendererCapabilityFlag
{
	RENDERER_CAPABILITY_TEXTURES = 1 << 0,
	RENDERER_CAPABILITY_RENDER_TARGETS = 1 << 1,
	RENDERER_CAPABILITY_SHADERS = 1 << 2,
	RENDERER_CAPABILITY_DEPTH_STENCIL = 1 << 3,
	RENDERER_CAPABILITY_COMPUTE = 1 << 4,
};

struct RendererDeviceCreateInfo
{
	void* pNativeWindow;
	void* pNativeDisplay;
	uint32_t ulWidth;
	uint32_t ulHeight;
};

struct RendererCapabilities
{
	uint32_t ulMaxTextureDimension;
	uint32_t ulMaxRenderTargets;
	uint32_t ulFeatureFlags;
};

enum RendererBufferUsageFlag
{
	RENDERER_BUFFER_USAGE_VERTEX = 1 << 0,
	RENDERER_BUFFER_USAGE_INDEX = 1 << 1,
	RENDERER_BUFFER_USAGE_UNIFORM = 1 << 2,
};

struct RendererBufferHandle
{
	uint32_t ulIndex;
	uint32_t ulGeneration;
	RendererBackendType eBackend;
};

// Initial data is copied before CreateBuffer returns. Handles are backend-owned and become stale on destroy or shutdown.
struct RendererBufferCreateInfo
{
	uint64_t ullSizeBytes;
	uint32_t ulUsageFlags;
	uint64_t ullInitialDataSizeBytes;
	const void* pInitialData;
};

class IRendererBackend
{
public:
	virtual ~IRendererBackend() {}
	virtual RendererBackendType GetBackendType() const = 0;
	virtual bool Initialise(const RendererDeviceCreateInfo& createInfo) = 0;
	virtual void Shutdown() = 0;
	virtual bool BeginRenderFrame(float red, float green, float blue, float alpha) = 0;
	virtual bool EndRenderFrame() = 0;
	virtual bool ResizeRenderSurface(uint32_t width, uint32_t height) = 0;
	virtual RendererCapabilities GetCapabilities() const = 0;
	virtual bool CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle) = 0;
	// Buffer updates may wait for submitted GPU work before writing host-visible memory.
	virtual bool UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes) = 0;
	virtual void* MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes) = 0;
	virtual bool UnmapBuffer(RendererBufferHandle handle, bool bWasWritten) = 0;
	virtual void DestroyBuffer(RendererBufferHandle handle) = 0;
};

#endif // PUB_RENDERER_IRENDERERBACKEND_H
