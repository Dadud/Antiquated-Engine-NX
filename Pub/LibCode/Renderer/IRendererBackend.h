#ifndef PUB_RENDERER_IRENDERERBACKEND_H
#define PUB_RENDERER_IRENDERERBACKEND_H

#include <stdint.h>
#include <vector>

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
	RENDERER_CAPABILITY_SAMPLEABLE_DEPTH = 1 << 5,
	RENDERER_CAPABILITY_R32_FLOAT_TARGET = 1 << 6,
};

enum RendererNativeWindowType
{
	RENDERER_NATIVE_WINDOW_NONE = 0,
	RENDERER_NATIVE_WINDOW_WIN32_HWND = 2,
};

struct RendererDeviceCreateInfo
{
	RendererNativeWindowType eNativeWindowType;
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
	char szDeviceName[128];
};

enum RendererBufferUsageFlag
{
	RENDERER_BUFFER_USAGE_VERTEX = 1 << 0,
	RENDERER_BUFFER_USAGE_INDEX = 1 << 1,
	RENDERER_BUFFER_USAGE_UNIFORM = 1 << 2,
	RENDERER_BUFFER_USAGE_DYNAMIC = 1 << 3,
};

enum RendererVertexFormat
{
	RENDERER_VERTEX_FLOAT2 = 1,
	RENDERER_VERTEX_FLOAT3 = 2,
	RENDERER_VERTEX_FLOAT4 = 3,
	RENDERER_VERTEX_UNORM8X4 = 4,
};

enum RendererPrimitiveTopology
{
	RENDERER_TOPOLOGY_TRIANGLE_LIST = 1,
	RENDERER_TOPOLOGY_LINE_LIST = 2,
	RENDERER_TOPOLOGY_POINT_LIST = 3,
};

enum RendererIndexFormat
{
	RENDERER_INDEX_UINT16 = 1,
	RENDERER_INDEX_UINT32 = 2,
};

enum RendererDepthFlag
{
	RENDERER_DEPTH_TEST = 1 << 0,
	RENDERER_DEPTH_WRITE = 1 << 1,
};

enum RendererCullMode
{
	RENDERER_CULL_NONE = 0,
	RENDERER_CULL_BACK = 1,
	RENDERER_CULL_FRONT = 2,
};

enum RendererBlendMode
{
	RENDERER_BLEND_OPAQUE = 0,
	RENDERER_BLEND_ALPHA = 1,
	RENDERER_BLEND_ADDITIVE = 2,
	RENDERER_BLEND_SUBTRACTIVE_ALPHA = 3,
	RENDERER_BLEND_COLOR = 4,
	RENDERER_BLEND_ADDITIVE_COLOR = 5,
	RENDERER_BLEND_SUBTRACTIVE_COLOR = 6,
};

enum RendererRenderTargetFormat
{
	RENDERER_RENDER_TARGET_FORMAT_SURFACE = 0,
	RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT = 1,
};

enum RendererDepthCompare
{
	RENDERER_DEPTH_LESS = 0,
	RENDERER_DEPTH_LESS_EQUAL = 1,
	RENDERER_DEPTH_GREATER = 2,
	RENDERER_DEPTH_GREATER_EQUAL = 3,
	RENDERER_DEPTH_ALWAYS = 4,
};

enum RendererStencilCompare
{
	RENDERER_STENCIL_NEVER = 0,
	RENDERER_STENCIL_LESS = 1,
	RENDERER_STENCIL_EQUAL = 2,
	RENDERER_STENCIL_LESS_EQUAL = 3,
	RENDERER_STENCIL_GREATER = 4,
	RENDERER_STENCIL_NOT_EQUAL = 5,
	RENDERER_STENCIL_GREATER_EQUAL = 6,
	RENDERER_STENCIL_ALWAYS = 7,
};

enum RendererStencilOperation
{
	RENDERER_STENCIL_KEEP = 0,
	RENDERER_STENCIL_ZERO = 1,
	RENDERER_STENCIL_REPLACE = 2,
	RENDERER_STENCIL_INCREMENT_SATURATE = 3,
	RENDERER_STENCIL_DECREMENT_SATURATE = 4,
	RENDERER_STENCIL_INVERT = 5,
	RENDERER_STENCIL_INCREMENT_WRAP = 6,
	RENDERER_STENCIL_DECREMENT_WRAP = 7,
};

struct RendererStencilFaceState
{
	RendererStencilCompare eCompare;
	RendererStencilOperation eFail;
	RendererStencilOperation eDepthFail;
	RendererStencilOperation ePass;
};

struct RendererVertexAttribute
{
	uint32_t ulLocation;
	uint32_t ulOffsetBytes;
	RendererVertexFormat eFormat;
	const char* pSemanticName;
	uint32_t ulSemanticIndex;
};

struct RendererGraphicsPipelineCreateInfo
{
	const void* pVertexShader;
	uint64_t ullVertexShaderSizeBytes;
	const void* pPixelShader;
	uint64_t ullPixelShaderSizeBytes;
	const RendererVertexAttribute* pVertexAttributes;
	uint32_t ulVertexAttributeCount;
	uint32_t ulVertexStrideBytes;
	RendererPrimitiveTopology eTopology;
	uint32_t ulDepthFlags;
	// Depth-only pipelines may include a pixel shader with no color outputs (for example, alpha-tested shadows).
	uint32_t bDepthOnly;
	uint32_t ulPushConstantSizeBytes;
	RendererCullMode eCullMode;
	RendererBlendMode eBlendMode;
	RendererDepthCompare eDepthCompare;
	// Must match the active color target. Ignored for depth-only pipelines.
	RendererRenderTargetFormat eRenderTargetFormat;
	uint32_t bStencilTest;
	uint32_t ulStencilReadMask;
	uint32_t ulStencilWriteMask;
	uint32_t ulStencilReference;
	RendererStencilFaceState xFrontStencil;
	RendererStencilFaceState xBackStencil;
};

struct RendererPipelineHandle
{
	uint32_t ulIndex;
	uint32_t ulGeneration;
	RendererBackendType eBackend;
};

struct RendererBufferHandle
{
	uint32_t ulIndex;
	uint32_t ulGeneration;
	RendererBackendType eBackend;
};

struct RendererTextureHandle
{
	uint32_t ulIndex;
	uint32_t ulGeneration;
	RendererBackendType eBackend;
};

struct RendererScissorRect
{
	int32_t lX;
	int32_t lY;
	uint32_t ulWidth;
	uint32_t ulHeight;
};

struct RendererViewport
{
	uint32_t ulX;
	uint32_t ulY;
	uint32_t ulWidth;
	uint32_t ulHeight;
};

enum
{
	RENDERER_TEXTURE_SLOT_COUNT = 7,
};

enum RendererTextureFilter
{
	RENDERER_TEXTURE_FILTER_POINT = 0,
	RENDERER_TEXTURE_FILTER_LINEAR = 1,
};

enum RendererTextureAddressMode
{
	RENDERER_TEXTURE_ADDRESS_WRAP = 0,
	RENDERER_TEXTURE_ADDRESS_CLAMP = 1,
};

// Initial pixels are tightly packed row-major RGBA8 UNORM and copied before return.
struct RendererTextureCreateInfo
{
	uint32_t ulWidth;
	uint32_t ulHeight;
	uint64_t ullInitialDataSizeBytes;
	const void* pInitialData;
	// Zero selects one mip for compatibility; larger values build that many RGBA8 levels from the base image.
	uint32_t ulMipLevels;
};

// Render targets use the surface-compatible color format and a backend-owned depth attachment by default.
// R32_FLOAT can be requested for scalar color output when supported. Set bDepthOnly to create a depth-only target with no color image.
// Target selection clears color and depth (depth to 1.0).
struct RendererRenderTargetCreateInfo
{
	uint32_t ulWidth;
	uint32_t ulHeight;
	uint32_t bDepthOnly;
	RendererRenderTargetFormat eColorFormat;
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
	// Request a one-shot copy of the default surface at frame end, then retrieve it after EndRenderFrame.
	virtual bool RequestFrameReadback() { return false; }
	virtual bool GetFrameReadback(std::vector<uint8_t>* pRGBA, uint32_t* pWidth, uint32_t* pHeight)
	{
		(void)pRGBA; (void)pWidth; (void)pHeight; return false;
	}
	virtual bool ResizeRenderSurface(uint32_t width, uint32_t height) = 0;
	// Sets a target-local viewport. The rectangle must be non-empty and fit inside the active surface or target.
	virtual bool SetViewport(const RendererViewport& viewport) = 0;
	// Clips the rectangle to the active render surface or target. Call during an open frame.
	virtual bool SetScissorRect(const RendererScissorRect& rect) = 0;
	virtual RendererCapabilities GetCapabilities() const = 0;
	virtual bool CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle) = 0;
	// Static buffers update outside frames and may wait for GPU work. Dynamic buffers keep one copy per frame;
	// frame-local updates/maps select the active copy, while outside-frame updates refresh every copy. Initial data fills every copy.
	virtual bool UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes) = 0;
	virtual void* MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes) = 0;
	virtual bool UnmapBuffer(RendererBufferHandle handle, bool bWasWritten) = 0;
	virtual void DestroyBuffer(RendererBufferHandle handle) = 0;
	// Shader bytes are backend-native: DXIL for DX12, SPIR-V for Vulkan. A sampled
	// RGBA8 texture slot N maps to tN/sN on DX12 and set 0/binding N on Vulkan.
	// One uniform-buffer range (up to 64 KiB) maps to b1 on DX12 or set 0/binding 7 on Vulkan. The backing buffer may
	// contain multiple aligned per-draw ranges. Sampling supports
	// point/linear filtering and wrap/clamp addressing per slot; textures may have an opt-in mip chain. Push constants map to b0 or a Vulkan
	// push-constant range. Pipelines use one color target and the backend depth target by default. Depth-only pipelines may omit the pixel shader or use one that writes no color.
	virtual bool CreateGraphicsPipeline(const RendererGraphicsPipelineCreateInfo& createInfo, RendererPipelineHandle* pHandle) = 0;
	virtual void DestroyGraphicsPipeline(RendererPipelineHandle handle) = 0;
	virtual bool SetGraphicsPipeline(RendererPipelineHandle handle) = 0;
	// Updates the reference used by stencil-enabled pipelines for subsequent draws in this frame.
	virtual bool SetStencilReference(uint32_t ulReference) = 0;
	virtual bool SetVertexBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes) = 0;
	virtual bool SetIndexBuffer(RendererBufferHandle handle, RendererIndexFormat eFormat, uint64_t ullOffsetBytes) = 0;
	// Resource bindings start empty each frame. Select these again after changing pipelines.
	virtual uint64_t GetUniformBufferOffsetAlignment() const { return 256; }
	virtual bool SetUniformBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes = 0, uint64_t ullRangeBytes = 0) = 0;
	virtual bool SetPushConstants(const void* pData, uint32_t ulSizeBytes) = 0;
	virtual bool CreateTexture(const RendererTextureCreateInfo& createInfo, RendererTextureHandle* pHandle) = 0;
	virtual bool CreateRenderTarget(const RendererRenderTargetCreateInfo& createInfo, RendererTextureHandle* pHandle) { (void)createInfo; (void)pHandle; return false; }
	// Call only during an open frame. The target is cleared when selected. Restoring the default surface preserves its frame-start contents.
	virtual bool SetRenderTarget(RendererTextureHandle handle, float red, float green, float blue, float alpha) { (void)handle; (void)red; (void)green; (void)blue; (void)alpha; return false; }
	// Clears color (when present) and depth in a target-local rectangle without changing the active render target.
	virtual bool ClearRenderTargetRegion(RendererTextureHandle handle, const RendererScissorRect& rect,
		float red, float green, float blue, float alpha, float depth) { (void)handle; (void)rect; (void)red; (void)green; (void)blue; (void)alpha; (void)depth; return false; }
	// Switches back to the default surface without clearing it.
	virtual bool SetDefaultRenderTarget() { return false; }
	// Selects an initialized target's depth attachment as a sampled texture in this slot.
	virtual bool SetRenderTargetDepthTexture(RendererTextureHandle handle, uint32_t ulSlot,
		RendererTextureFilter eFilter = RENDERER_TEXTURE_FILTER_POINT,
		RendererTextureAddressMode eAddressMode = RENDERER_TEXTURE_ADDRESS_CLAMP)
	{
		(void)handle; (void)ulSlot; (void)eFilter; (void)eAddressMode; return false;
	}
	// Replaces a texture's full RGBA8 image outside a render frame. Dimensions stay unchanged; updates may wait for GPU work.
	virtual bool UpdateTexture(RendererTextureHandle handle, const void* pData, uint64_t ullDataSizeBytes) = 0;
	virtual void DestroyTexture(RendererTextureHandle handle) = 0;
	// Selects a texture and sampler for this slot on subsequent draws. The default is linear filtering with wrap addressing.
	// A render target must have been rendered and left active first. Sampled RGBA8 textures expose all requested mip levels.
	virtual bool SetTexture(RendererTextureHandle handle, uint32_t ulSlot,
		RendererTextureFilter eFilter = RENDERER_TEXTURE_FILTER_LINEAR,
		RendererTextureAddressMode eAddressMode = RENDERER_TEXTURE_ADDRESS_WRAP) = 0;
	virtual bool Draw(uint32_t ulVertexCount, uint32_t ulFirstVertex) = 0;
	virtual bool DrawIndexed(uint32_t ulIndexCount, uint32_t ulFirstIndex, int32_t lBaseVertex) = 0;
};

// Returns a new backend instance when that backend was compiled for the target.
// pNativeWindow must be a Win32 HWND for the Windows renderer backends. Vulkan also reads pNativeDisplay as HINSTANCE.
IRendererBackend* RendererBackendCreate(RendererBackendType eBackend);
void RendererBackendDestroy(IRendererBackend* pBackend);

#endif // PUB_RENDERER_IRENDERERBACKEND_H
