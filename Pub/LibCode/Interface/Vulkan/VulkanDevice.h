#ifndef INTERFACE_VULKANDEVICE_H
#define INTERFACE_VULKANDEVICE_H

#if defined(ENABLE_VULKAN_RENDERER)

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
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
	bool ResizeRenderSurface(uint32_t width, uint32_t height) override;
	RendererCapabilities GetCapabilities() const override;
	bool CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle) override;
	bool UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes) override;
	void* MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes) override;
	bool UnmapBuffer(RendererBufferHandle handle, bool bWasWritten) override;
	void DestroyBuffer(RendererBufferHandle handle) override;

private:
	static const unsigned int kFrameCount = 2;

	bool SelectPhysicalDevice();
	bool CreateLogicalDevice();
	bool CreateSwapChain();
	bool CreateFrameResources();
	void DestroySwapChain();
	void DestroyFrameResources();
	void DestroyBuffers();
	bool RecreateSwapChain();
	int FindBuffer(RendererBufferHandle handle) const;
	bool FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags requiredFlags,
		VkMemoryPropertyFlags preferredFlags, uint32_t* pMemoryType, VkMemoryPropertyFlags* pSelectedFlags) const;

	struct BufferResource
	{
		VkBuffer buffer;
		VkDeviceMemory memory;
		VkDeviceSize size;
		VkMemoryPropertyFlags memoryFlags;
		uint32_t usageFlags;
		uint32_t generation;
		void* mappedData;
		uint64_t mappedOffset;
		uint64_t mappedSize;
	};

	SDL_Window* m_pWindow;
	uint32_t m_width;
	uint32_t m_height;
	unsigned int m_frameIndex;
	uint32_t m_swapChainImageIndex;
	bool m_frameOpen;
	bool m_swapChainDirty;
	bool m_computeSupported;
	bool m_commandBuffersAllocated;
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
	VkExtent2D m_swapChainExtent;
	VkRenderPass m_renderPass;
	VkCommandPool m_commandPool;
	std::vector<VkImage> m_swapChainImages;
	std::vector<VkImageView> m_swapChainImageViews;
	std::vector<VkFramebuffer> m_framebuffers;
	VkCommandBuffer m_commandBuffers[kFrameCount];
	VkSemaphore m_imageAvailable[kFrameCount];
	std::vector<VkSemaphore> m_renderFinished;
	std::vector<VkFence> m_imagesInFlight;
	VkFence m_inFlight[kFrameCount];
	std::vector<BufferResource> m_buffers;
	VkPhysicalDeviceProperties m_physicalDeviceProperties;
	VkPhysicalDeviceMemoryProperties m_memoryProperties;
};

#endif // ENABLE_VULKAN_RENDERER

#endif // INTERFACE_VULKANDEVICE_H
