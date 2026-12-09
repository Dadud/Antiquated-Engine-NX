#ifndef PUB_RENDERER_IRENDERERBACKEND_H
#define PUB_RENDERER_IRENDERERBACKEND_H

#include <stdint.h>

enum RendererBackendType
{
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
};

#endif // PUB_RENDERER_IRENDERERBACKEND_H
