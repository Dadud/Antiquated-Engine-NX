#ifndef INTERFACE_VULKANDEVICE_H
#define INTERFACE_VULKANDEVICE_H

#if defined(ENABLE_VULKAN_RENDERER)

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <windows.h>
#include <vulkan/vulkan.h>

#include <vector>

#include "../../Renderer/IRendererBackend.h"

class VulkanDevice : public IRendererBackend
{
public:
	VulkanDevice();
	~VulkanDevice();

	RendererBackendType GetBackendType() const override;
	bool Initialise(const RendererDeviceCreateInfo& createInfo) override;
	void Shutdown() override;
	bool BeginRenderFrame(float red, float green, float blue, float alpha) override;
	bool EndRenderFrame() override;
	bool RequestFrameReadback() override;
	bool GetFrameReadback(std::vector<uint8_t>* pRGBA, uint32_t* pWidth, uint32_t* pHeight) override;
	bool ResizeRenderSurface(uint32_t width, uint32_t height) override;
	bool SetViewport(const RendererViewport& viewport) override;
	bool SetScissorRect(const RendererScissorRect& rect) override;
	RendererCapabilities GetCapabilities() const override;
	bool CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle) override;
	bool UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes) override;
	void* MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes) override;
	bool UnmapBuffer(RendererBufferHandle handle, bool bWasWritten) override;
	void DestroyBuffer(RendererBufferHandle handle) override;
	bool CreateGraphicsPipeline(const RendererGraphicsPipelineCreateInfo& createInfo, RendererPipelineHandle* pHandle) override;
	void DestroyGraphicsPipeline(RendererPipelineHandle handle) override;
	bool SetGraphicsPipeline(RendererPipelineHandle handle) override;
	bool SetStencilReference(uint32_t ulReference) override;
	bool SetVertexBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes) override;
	bool SetIndexBuffer(RendererBufferHandle handle, RendererIndexFormat eFormat, uint64_t ullOffsetBytes) override;
	uint64_t GetUniformBufferOffsetAlignment() const override;
	bool SetUniformBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes = 0, uint64_t ullRangeBytes = 0) override;
	bool SetPushConstants(const void* pData, uint32_t ulSizeBytes) override;
	bool Draw(uint32_t ulVertexCount, uint32_t ulFirstVertex) override;
	bool DrawIndexed(uint32_t ulIndexCount, uint32_t ulFirstIndex, int32_t lBaseVertex) override;
	bool CreateTexture(const RendererTextureCreateInfo& createInfo, RendererTextureHandle* pHandle) override;
	bool CreateRenderTarget(const RendererRenderTargetCreateInfo& createInfo, RendererTextureHandle* pHandle) override;
	bool SetRenderTarget(RendererTextureHandle handle, float red, float green, float blue, float alpha) override;
	bool ClearRenderTargetRegion(RendererTextureHandle handle, const RendererScissorRect& rect,
		float red, float green, float blue, float alpha, float depth) override;
	bool SetDefaultRenderTarget() override;
	bool SetRenderTargetDepthTexture(RendererTextureHandle handle, uint32_t ulSlot,
		RendererTextureFilter eFilter, RendererTextureAddressMode eAddressMode) override;
	bool UpdateTexture(RendererTextureHandle handle, const void* pData, uint64_t ullDataSizeBytes) override;
	void DestroyTexture(RendererTextureHandle handle) override;
	bool SetTexture(RendererTextureHandle handle, uint32_t ulSlot, RendererTextureFilter eFilter,
		RendererTextureAddressMode eAddressMode) override;

private:
	static const unsigned int kFrameCount = 2;
	static const unsigned int kTextureCount = 129;
	static const unsigned int kDrawDescriptorSetsPerPool = 256;
	struct BufferResource;

	bool SelectPhysicalDevice();
	bool CreateLogicalDevice();
	bool CreateSwapChain();
	bool CreateFrameResources();
	bool CreateTextureBindingResources();
	bool AllocateDrawDescriptorSet(VkDescriptorSet* pSet);
	bool BindDrawResources();
	bool ResetDrawDescriptorPools();
	bool BeginSurfaceRenderPass(bool clear, float red, float green, float blue, float alpha);
	bool BeginTargetRenderPass(int textureIndex, float red, float green, float blue, float alpha);
	void DestroySwapChain();
	void DestroyFrameResources();
	void DestroyBuffers();
	void DestroyPipelines();
	void DestroyTextures();
	void DestroyTextureBindingResources();
	void DestroyFrameCapture();
	bool RecreateSwapChain();
	int FindBuffer(RendererBufferHandle handle) const;
	VkBuffer GetBufferResource(const BufferResource& buffer) const;
	VkDeviceMemory GetBufferMemory(const BufferResource& buffer) const;
	VkMemoryPropertyFlags GetBufferMemoryFlags(const BufferResource& buffer) const;
	int FindPipeline(RendererPipelineHandle handle) const;
	int FindTexture(RendererTextureHandle handle) const;
	bool FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags requiredFlags,
		VkMemoryPropertyFlags preferredFlags, uint32_t* pMemoryType, VkMemoryPropertyFlags* pSelectedFlags) const;

	struct BufferResource
	{
		VkBuffer buffer;
	VkBuffer secondFrameBuffer;
		VkDeviceMemory memory;
	VkDeviceMemory secondFrameMemory;
		VkDeviceSize size;
		VkMemoryPropertyFlags memoryFlags;
		VkMemoryPropertyFlags secondFrameMemoryFlags;
		uint32_t usageFlags;
		uint32_t generation;
		void* mappedData;
		uint64_t mappedOffset;
		uint64_t mappedSize;
	};

	struct PipelineResource
	{
		VkPipelineLayout layout;
		VkPipeline pipeline;
		VkPrimitiveTopology topology;
		uint32_t vertexStride;
		uint32_t pushConstantSize;
	uint32_t stencilReference;
		uint32_t generation;
		VkFormat colorFormat;
		bool depthOnly;
	bool stencilTest;
	};

	struct TextureResource
	{
		VkImage image;
		VkDeviceMemory memory;
		VkImageView view;
		VkImage depthImage;
		VkDeviceMemory depthMemory;
		VkImageView depthView;
		VkImageView depthSampleView;
		VkFramebuffer framebuffer;
		VkFormat format;
		uint32_t width;
		uint32_t height;
		uint32_t mipLevels;
		uint32_t generation;
		VkFormat colorFormat;
		bool renderTarget;
		bool initialized;
		bool depthOnly;
	};

	HWND m_hWindow;
	HINSTANCE m_hInstance;
	uint32_t m_width;
	uint32_t m_height;
	unsigned int m_frameIndex;
	uint32_t m_swapChainImageIndex;
	bool m_frameOpen;
	bool m_renderPassOpen;
	bool m_swapChainDirty;
	bool m_surfaceReadbackSupported;
	bool m_captureRequested;
	bool m_captureReady;
	bool m_captureMemoryCoherent;
	uint32_t m_captureWidth;
	uint32_t m_captureHeight;
	VkDeviceSize m_captureAllocationSize;
	VkBuffer m_captureBuffer;
	VkDeviceMemory m_captureMemory;
	std::vector<uint8_t> m_capturePixels;
	bool m_computeSupported;
	bool m_commandBuffersAllocated;
	int m_boundPipeline;
	int m_activeRenderTarget;
	bool m_vertexBufferBound;
	bool m_indexBufferBound;
	uint64_t m_boundVertexCount;
	uint64_t m_boundIndexCount;
	VkInstance m_instance;
	VkSurfaceKHR m_surface;
	VkPhysicalDevice m_physicalDevice;
	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_presentQueue;
	uint32_t m_graphicsQueueFamily;
	uint32_t m_presentQueueFamily;
	VkSwapchainKHR m_swapChain;
	VkFormat m_swapChainFormat;
	VkFormat m_depthFormat;
	VkExtent2D m_swapChainExtent;
	VkRenderPass m_renderPass;
	VkRenderPass m_loadRenderPass;
	VkRenderPass m_targetRenderPass;
	VkRenderPass m_floatTargetRenderPass;
	VkRenderPass m_depthTargetRenderPass;
	VkCommandPool m_commandPool;
	VkDescriptorSetLayout m_resourceSetLayout;
	std::vector<VkDescriptorPool> m_drawDescriptorPools[kFrameCount];
	uint32_t m_drawDescriptorPoolIndex[kFrameCount];
	int m_boundTextures[RENDERER_TEXTURE_SLOT_COUNT];
	bool m_boundDepthTextures[RENDERER_TEXTURE_SLOT_COUNT];
	uint32_t m_boundSamplers[RENDERER_TEXTURE_SLOT_COUNT];
	int m_boundUniformBuffer;
	VkDeviceSize m_boundUniformBufferOffset;
	VkDeviceSize m_boundUniformBufferRange;
	RendererTextureHandle m_fallbackTexture;
	VkSampler m_textureSamplers[4];
	std::vector<VkImage> m_swapChainImages;
	std::vector<VkImageView> m_swapChainImageViews;
	std::vector<VkImage> m_depthImages;
	std::vector<VkDeviceMemory> m_depthMemories;
	std::vector<VkImageView> m_depthImageViews;
	std::vector<VkFramebuffer> m_framebuffers;
	VkCommandBuffer m_commandBuffers[kFrameCount];
	VkSemaphore m_imageAvailable[kFrameCount];
	std::vector<VkSemaphore> m_renderFinished;
	std::vector<VkFence> m_imagesInFlight;
	VkFence m_inFlight[kFrameCount];
	std::vector<BufferResource> m_buffers;
	std::vector<PipelineResource> m_pipelines;
	std::vector<TextureResource> m_textures;
	VkPhysicalDeviceProperties m_physicalDeviceProperties;
	VkPhysicalDeviceMemoryProperties m_memoryProperties;
};

#endif // ENABLE_VULKAN_RENDERER

#endif // INTERFACE_VULKANDEVICE_H
