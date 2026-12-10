#if defined(ENABLE_VULKAN_RENDERER)

#include "VulkanDevice.h"

#include "../../Renderer/RendererTextureMips.h"

#include <algorithm>
#include <cstring>
#include <limits>

VulkanDevice::VulkanDevice()
	: m_hWindow(NULL)
	, m_hInstance(NULL)
	, m_width(0)
	, m_height(0)
	, m_frameIndex(0)
	, m_swapChainImageIndex(0)
	, m_frameOpen(false)
	, m_renderPassOpen(false)
	, m_swapChainDirty(false)
	, m_surfaceReadbackSupported(false)
	, m_captureRequested(false)
	, m_captureReady(false)
	, m_captureMemoryCoherent(false)
	, m_captureWidth(0)
	, m_captureHeight(0)
	, m_captureAllocationSize(0)
	, m_captureBuffer(VK_NULL_HANDLE)
	, m_captureMemory(VK_NULL_HANDLE)
	, m_computeSupported(false)
	, m_commandBuffersAllocated(false)
	, m_boundPipeline(-1)
	, m_activeRenderTarget(-1)
	, m_vertexBufferBound(false)
	, m_indexBufferBound(false)
	, m_boundVertexCount(0)
	, m_boundIndexCount(0)
	, m_instance(VK_NULL_HANDLE)
	, m_surface(VK_NULL_HANDLE)
	, m_physicalDevice(VK_NULL_HANDLE)
	, m_device(VK_NULL_HANDLE)
	, m_graphicsQueue(VK_NULL_HANDLE)
	, m_presentQueue(VK_NULL_HANDLE)
	, m_graphicsQueueFamily(0)
	, m_presentQueueFamily(0)
	, m_swapChain(VK_NULL_HANDLE)
	, m_swapChainFormat(VK_FORMAT_UNDEFINED)
	, m_depthFormat(VK_FORMAT_UNDEFINED)
	, m_swapChainExtent({ 0, 0 })
	, m_renderPass(VK_NULL_HANDLE)
	, m_loadRenderPass(VK_NULL_HANDLE)
	, m_targetRenderPass(VK_NULL_HANDLE)
	, m_floatTargetRenderPass(VK_NULL_HANDLE)
	, m_depthTargetRenderPass(VK_NULL_HANDLE)
	, m_commandPool(VK_NULL_HANDLE)
	, m_resourceSetLayout(VK_NULL_HANDLE)
	, m_boundUniformBuffer(-1)
	, m_boundUniformBufferOffset(0)
	, m_boundUniformBufferRange(0)
{
	std::memset(m_textureSamplers, 0, sizeof(m_textureSamplers));
	std::memset(m_commandBuffers, 0, sizeof(m_commandBuffers));
	std::memset(m_imageAvailable, 0, sizeof(m_imageAvailable));
	std::memset(m_inFlight, 0, sizeof(m_inFlight));
	std::memset(m_drawDescriptorPoolIndex, 0, sizeof(m_drawDescriptorPoolIndex));
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		m_boundTextures[i] = -1;
		m_boundSamplers[i] = 2;
		m_boundDepthTextures[i] = false;
	}
	m_fallbackTexture.ulIndex = static_cast<uint32_t>(-1);
	m_fallbackTexture.ulGeneration = 0;
	m_fallbackTexture.eBackend = RENDERER_BACKEND_NONE;
	std::memset(&m_physicalDeviceProperties, 0, sizeof(m_physicalDeviceProperties));
	std::memset(&m_memoryProperties, 0, sizeof(m_memoryProperties));
}

VulkanDevice::~VulkanDevice()
{
	Shutdown();
}

RendererBackendType VulkanDevice::GetBackendType() const
{
	return RENDERER_BACKEND_VULKAN;
}

bool VulkanDevice::Initialise(const RendererDeviceCreateInfo& createInfo)
{
	Shutdown();
	if (createInfo.eNativeWindowType != RENDERER_NATIVE_WINDOW_WIN32_HWND)
	{
		return false;
	}
	m_hWindow = static_cast<HWND>(createInfo.pNativeWindow);
	m_hInstance = createInfo.pNativeDisplay != NULL ? static_cast<HINSTANCE>(createInfo.pNativeDisplay) : GetModuleHandle(NULL);
	m_width = createInfo.ulWidth;
	m_height = createInfo.ulHeight;
	if (m_hWindow == NULL || m_hInstance == NULL || m_width == 0 || m_height == 0)
	{
		Shutdown();
		return false;
	}
	const char* extensions[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME };

	VkApplicationInfo applicationInfo = {};
	applicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	applicationInfo.pApplicationName = "Antiquated Engine";
	applicationInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
	applicationInfo.pEngineName = "Antiquated Engine";
	applicationInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
	applicationInfo.apiVersion = VK_API_VERSION_1_0;

	VkInstanceCreateInfo instanceInfo = {};
	instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	instanceInfo.pApplicationInfo = &applicationInfo;
	instanceInfo.enabledExtensionCount = static_cast<uint32_t>(sizeof(extensions) / sizeof(extensions[0]));
	instanceInfo.ppEnabledExtensionNames = extensions;
	if (vkCreateInstance(&instanceInfo, NULL, &m_instance) != VK_SUCCESS)
	{
		Shutdown();
		return false;
	}

	VkWin32SurfaceCreateInfoKHR surfaceInfo = {};
	surfaceInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
	surfaceInfo.hinstance = m_hInstance;
	surfaceInfo.hwnd = m_hWindow;
	if (vkCreateWin32SurfaceKHR(m_instance, &surfaceInfo, NULL, &m_surface) != VK_SUCCESS ||
		!SelectPhysicalDevice() ||
		!CreateLogicalDevice())
	{
		Shutdown();
		return false;
	}

	VkCommandPoolCreateInfo commandPoolInfo = {};
	commandPoolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	commandPoolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	commandPoolInfo.queueFamilyIndex = m_graphicsQueueFamily;
	if (vkCreateCommandPool(m_device, &commandPoolInfo, NULL, &m_commandPool) != VK_SUCCESS ||
		!CreateTextureBindingResources() || !CreateSwapChain() || !CreateFrameResources())
	{
		Shutdown();
		return false;
	}
	const unsigned char fallbackPixels[4] = { 255, 255, 255, 255 };
	RendererTextureCreateInfo fallbackInfo = {};
	fallbackInfo.ulWidth = 1;
	fallbackInfo.ulHeight = 1;
	fallbackInfo.ullInitialDataSizeBytes = sizeof(fallbackPixels);
	fallbackInfo.pInitialData = fallbackPixels;
	if (!CreateTexture(fallbackInfo, &m_fallbackTexture))
	{
		Shutdown();
		return false;
	}

	m_frameIndex = 0;
	m_frameOpen = false;
	m_swapChainDirty = false;
	return true;
}

void VulkanDevice::Shutdown()
{
	if (m_device != VK_NULL_HANDLE)
	{
		vkDeviceWaitIdle(m_device);
		ResetDrawDescriptorPools();
		DestroyFrameCapture();
		DestroyPipelines();
		DestroyFrameResources();
		DestroyTextures();
		DestroySwapChain();
		if (m_commandPool != VK_NULL_HANDLE)
		{
			vkDestroyCommandPool(m_device, m_commandPool, NULL);
			m_commandPool = VK_NULL_HANDLE;
		}
		DestroyTextureBindingResources();
		DestroyBuffers();
		vkDestroyDevice(m_device, NULL);
		m_device = VK_NULL_HANDLE;
	}
	if (m_surface != VK_NULL_HANDLE && m_instance != VK_NULL_HANDLE)
	{
		vkDestroySurfaceKHR(m_instance, m_surface, NULL);
		m_surface = VK_NULL_HANDLE;
	}
	if (m_instance != VK_NULL_HANDLE)
	{
		vkDestroyInstance(m_instance, NULL);
		m_instance = VK_NULL_HANDLE;
	}
	m_hWindow = NULL;
	m_hInstance = NULL;
	m_width = 0;
	m_height = 0;
	m_frameIndex = 0;
	m_swapChainImageIndex = 0;
	m_frameOpen = false;
	m_renderPassOpen = false;
	m_activeRenderTarget = -1;
	m_swapChainDirty = false;
	m_surfaceReadbackSupported = false;
	m_captureRequested = false;
	m_captureReady = false;
	m_captureMemoryCoherent = false;
	m_captureWidth = 0;
	m_captureHeight = 0;
	m_captureAllocationSize = 0;
	m_computeSupported = false;
	m_commandBuffersAllocated = false;
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
	m_boundUniformBuffer = -1;
	m_boundUniformBufferOffset = 0;
	m_boundUniformBufferRange = 0;
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		m_boundTextures[i] = -1;
		m_boundSamplers[i] = 2;
		m_boundDepthTextures[i] = false;
	}
	m_fallbackTexture.ulIndex = static_cast<uint32_t>(-1);
	m_fallbackTexture.ulGeneration = 0;
	m_fallbackTexture.eBackend = RENDERER_BACKEND_NONE;
	m_physicalDevice = VK_NULL_HANDLE;
	m_graphicsQueue = VK_NULL_HANDLE;
	m_presentQueue = VK_NULL_HANDLE;
	m_swapChainFormat = VK_FORMAT_UNDEFINED;
	m_swapChainExtent = { 0, 0 };
}

bool VulkanDevice::BeginRenderFrame(float red, float green, float blue, float alpha)
{
	if (m_device == VK_NULL_HANDLE || m_frameOpen) return false;
	if (m_swapChainDirty && !RecreateSwapChain()) return false;
	if (vkWaitForFences(m_device, 1, &m_inFlight[m_frameIndex], VK_TRUE, UINT64_MAX) != VK_SUCCESS)
	{
		return false;
	}
	for (size_t i = 0; i < m_drawDescriptorPools[m_frameIndex].size(); ++i)
	{
		if (vkResetDescriptorPool(m_device, m_drawDescriptorPools[m_frameIndex][i], 0) != VK_SUCCESS) return false;
	}
	m_drawDescriptorPoolIndex[m_frameIndex] = 0;

	VkResult acquireResult = VK_ERROR_OUT_OF_DATE_KHR;
	for (unsigned int attempt = 0; attempt < 2 && acquireResult == VK_ERROR_OUT_OF_DATE_KHR; ++attempt)
	{
		if (attempt > 0 || m_swapChainDirty)
		{
			m_swapChainDirty = true;
			if (!RecreateSwapChain()) return false;
		}
		acquireResult = vkAcquireNextImageKHR(m_device, m_swapChain, UINT64_MAX,
			m_imageAvailable[m_frameIndex], VK_NULL_HANDLE, &m_swapChainImageIndex);
	}
	if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) m_swapChainDirty = true;
	if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) return false;
	if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) return false;
	if (acquireResult == VK_SUBOPTIMAL_KHR) m_swapChainDirty = true;
	if (m_imagesInFlight[m_swapChainImageIndex] != VK_NULL_HANDLE &&
		vkWaitForFences(m_device, 1, &m_imagesInFlight[m_swapChainImageIndex], VK_TRUE, UINT64_MAX) != VK_SUCCESS)
	{
		m_swapChainDirty = true;
		RecreateSwapChain();
		return false;
	}

	VkCommandBuffer commandBuffer = m_commandBuffers[m_frameIndex];
	if (vkResetCommandBuffer(commandBuffer, 0) != VK_SUCCESS)
	{
		m_swapChainDirty = true;
		RecreateSwapChain();
		return false;
	}
	VkCommandBufferBeginInfo beginInfo = {};
	beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS)
	{
		m_swapChainDirty = true;
		RecreateSwapChain();
		return false;
	}

	if (!BeginSurfaceRenderPass(true, red, green, blue, alpha)) return false;
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundUniformBuffer = -1;
	m_boundUniformBufferOffset = 0;
	m_boundUniformBufferRange = 0;
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		m_boundTextures[i] = -1;
		m_boundSamplers[i] = 2;
		m_boundDepthTextures[i] = false;
	}
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
	m_frameOpen = true;
	m_activeRenderTarget = -1;
	return true;
}

bool VulkanDevice::EndRenderFrame()
{
	if (m_device == VK_NULL_HANDLE || !m_frameOpen) return false;
	for (size_t i = 0; i < m_buffers.size(); ++i)
	{
		if ((m_buffers[i].usageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && m_buffers[i].mappedData != NULL)
			return false;
	}
	if (m_activeRenderTarget >= 0 && !SetDefaultRenderTarget()) return false;
	VkCommandBuffer commandBuffer = m_commandBuffers[m_frameIndex];
	if (!m_renderPassOpen) return false;
	vkCmdEndRenderPass(commandBuffer);
	m_renderPassOpen = false;
	const uint32_t submittedFrameIndex = m_frameIndex;
	if (m_captureRequested)
	{
		VkImageMemoryBarrier toTransfer = {};
		toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		toTransfer.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
		toTransfer.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		toTransfer.image = m_swapChainImages[m_swapChainImageIndex];
		toTransfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		toTransfer.subresourceRange.levelCount = 1;
		toTransfer.subresourceRange.layerCount = 1;
		vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
			VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &toTransfer);
		VkBufferImageCopy copyRegion = {};
		copyRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		copyRegion.imageSubresource.layerCount = 1;
		copyRegion.imageExtent.width = m_captureWidth;
		copyRegion.imageExtent.height = m_captureHeight;
		copyRegion.imageExtent.depth = 1;
		vkCmdCopyImageToBuffer(commandBuffer, m_swapChainImages[m_swapChainImageIndex],
			VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_captureBuffer, 1, &copyRegion);
		VkImageMemoryBarrier toPresent = toTransfer;
		toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
		toPresent.dstAccessMask = 0;
		toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
			VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &toPresent);
	}
	if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
	{
		m_frameOpen = false;
		m_swapChainDirty = true;
		RecreateSwapChain();
		return false;
	}
	if (vkResetFences(m_device, 1, &m_inFlight[m_frameIndex]) != VK_SUCCESS)
	{
		m_frameOpen = false;
		m_swapChainDirty = true;
		RecreateSwapChain();
		return false;
	}

	const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo submitInfo = {};
	submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submitInfo.waitSemaphoreCount = 1;
	submitInfo.pWaitSemaphores = &m_imageAvailable[m_frameIndex];
	submitInfo.pWaitDstStageMask = &waitStage;
	submitInfo.commandBufferCount = 1;
	submitInfo.pCommandBuffers = &commandBuffer;
	submitInfo.signalSemaphoreCount = 1;
	submitInfo.pSignalSemaphores = &m_renderFinished[m_swapChainImageIndex];
	m_imagesInFlight[m_swapChainImageIndex] = m_inFlight[m_frameIndex];
	if (vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, m_inFlight[m_frameIndex]) != VK_SUCCESS)
	{
		m_frameOpen = false;
		m_swapChainDirty = true;
		RecreateSwapChain();
		return false;
	}

	VkPresentInfoKHR presentInfo = {};
	presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	presentInfo.waitSemaphoreCount = 1;
	presentInfo.pWaitSemaphores = &m_renderFinished[m_swapChainImageIndex];
	presentInfo.swapchainCount = 1;
	presentInfo.pSwapchains = &m_swapChain;
	presentInfo.pImageIndices = &m_swapChainImageIndex;
	VkResult presentResult = vkQueuePresentKHR(m_presentQueue, &presentInfo);
	if (m_captureRequested && vkWaitForFences(m_device, 1, &m_inFlight[submittedFrameIndex],
		VK_TRUE, UINT64_MAX) == VK_SUCCESS)
	{
		void* pMapped = NULL;
		if (vkMapMemory(m_device, m_captureMemory, 0, VK_WHOLE_SIZE, 0, &pMapped) == VK_SUCCESS)
		{
			bool captureValid = true;
			if (!m_captureMemoryCoherent)
			{
				VkMappedMemoryRange range = {};
				range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
				range.memory = m_captureMemory;
				range.size = VK_WHOLE_SIZE;
				captureValid = vkInvalidateMappedMemoryRanges(m_device, 1, &range) == VK_SUCCESS;
			}
			try
			{
				if (captureValid)
				{
					const size_t byteCount = static_cast<size_t>(m_captureWidth) * m_captureHeight * 4;
					m_capturePixels.resize(byteCount);
					const uint8_t* source = static_cast<const uint8_t*>(pMapped);
					const bool bgra = m_swapChainFormat == VK_FORMAT_B8G8R8A8_UNORM ||
						m_swapChainFormat == VK_FORMAT_B8G8R8A8_SRGB;
					for (size_t i = 0; i < byteCount; i += 4)
					{
						m_capturePixels[i] = source[i + (bgra ? 2 : 0)];
						m_capturePixels[i + 1] = source[i + 1];
						m_capturePixels[i + 2] = source[i + (bgra ? 0 : 2)];
						m_capturePixels[i + 3] = source[i + 3];
					}
					m_captureReady = true;
				}
			}
			catch (...)
			{
				m_capturePixels.clear();
				m_captureReady = false;
			}
			vkUnmapMemory(m_device, m_captureMemory);
		}
	}
	m_captureRequested = false;
	m_frameOpen = false;
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
	m_frameIndex = (m_frameIndex + 1) % kFrameCount;
	if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR)
	{
		m_swapChainDirty = true;
		return RecreateSwapChain();
	}
	if (presentResult != VK_SUCCESS) return false;
	return true;
}

bool VulkanDevice::RequestFrameReadback()
{
	if (m_device == VK_NULL_HANDLE || !m_frameOpen || m_activeRenderTarget >= 0 ||
		!m_surfaceReadbackSupported ||
		(m_swapChainFormat != VK_FORMAT_B8G8R8A8_UNORM && m_swapChainFormat != VK_FORMAT_B8G8R8A8_SRGB &&
		 m_swapChainFormat != VK_FORMAT_R8G8B8A8_UNORM && m_swapChainFormat != VK_FORMAT_R8G8B8A8_SRGB))
		return false;
	DestroyFrameCapture();
	if (m_swapChainExtent.width == 0 || m_swapChainExtent.height == 0 ||
		static_cast<uint64_t>(m_swapChainExtent.width) * m_swapChainExtent.height > UINT64_MAX / 4) return false;
	m_captureWidth = m_swapChainExtent.width;
	m_captureHeight = m_swapChainExtent.height;
	VkBufferCreateInfo bufferInfo = {};
	bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bufferInfo.size = static_cast<VkDeviceSize>(m_captureWidth) * m_captureHeight * 4;
	bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(m_device, &bufferInfo, NULL, &m_captureBuffer) != VK_SUCCESS) return false;
	VkMemoryRequirements requirements = {};
	vkGetBufferMemoryRequirements(m_device, m_captureBuffer, &requirements);
	uint32_t memoryType = 0;
	VkMemoryPropertyFlags selectedFlags = 0;
	if (!FindMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &memoryType, &selectedFlags))
	{
		DestroyFrameCapture();
		return false;
	}
	VkMemoryAllocateInfo allocation = {};
	allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	allocation.allocationSize = requirements.size;
	allocation.memoryTypeIndex = memoryType;
	if (vkAllocateMemory(m_device, &allocation, NULL, &m_captureMemory) != VK_SUCCESS ||
		vkBindBufferMemory(m_device, m_captureBuffer, m_captureMemory, 0) != VK_SUCCESS)
	{
		DestroyFrameCapture();
		return false;
	}
	m_captureAllocationSize = requirements.size;
	m_captureMemoryCoherent = (selectedFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
	m_captureReady = false;
	m_captureRequested = true;
	return true;
}

bool VulkanDevice::GetFrameReadback(std::vector<uint8_t>* pRGBA, uint32_t* pWidth, uint32_t* pHeight)
{
	if (m_frameOpen || !m_captureReady || pRGBA == NULL || pWidth == NULL || pHeight == NULL) return false;
	*pWidth = m_captureWidth;
	*pHeight = m_captureHeight;
	pRGBA->swap(m_capturePixels);
	m_captureReady = false;
	return true;
}

void VulkanDevice::DestroyFrameCapture()
{
	if (m_device != VK_NULL_HANDLE)
	{
		if (m_captureBuffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, m_captureBuffer, NULL);
		if (m_captureMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, m_captureMemory, NULL);
	}
	m_captureBuffer = VK_NULL_HANDLE;
	m_captureMemory = VK_NULL_HANDLE;
	m_captureAllocationSize = 0;
	m_captureRequested = false;
	m_captureReady = false;
}

bool VulkanDevice::ResizeRenderSurface(uint32_t width, uint32_t height)
{
	if (m_device == VK_NULL_HANDLE || width == 0 || height == 0 || m_frameOpen) return false;
	m_width = width;
	m_height = height;
	m_swapChainDirty = true;
	return RecreateSwapChain();
}

bool VulkanDevice::SetScissorRect(const RendererScissorRect& rect)
{
	if (!m_frameOpen || m_commandBuffers[m_frameIndex] == VK_NULL_HANDLE) return false;
	const uint32_t targetWidth = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].width : m_swapChainExtent.width;
	const uint32_t targetHeight = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].height : m_swapChainExtent.height;
	const int64_t right = static_cast<int64_t>(rect.lX) + rect.ulWidth;
	const int64_t bottom = static_cast<int64_t>(rect.lY) + rect.ulHeight;
	const int64_t leftClipped = rect.lX < 0 ? 0 : (rect.lX > static_cast<int64_t>(targetWidth) ? targetWidth : rect.lX);
	const int64_t topClipped = rect.lY < 0 ? 0 : (rect.lY > static_cast<int64_t>(targetHeight) ? targetHeight : rect.lY);
	int64_t rightClipped = right < 0 ? 0 : (right > static_cast<int64_t>(targetWidth) ? targetWidth : right);
	int64_t bottomClipped = bottom < 0 ? 0 : (bottom > static_cast<int64_t>(targetHeight) ? targetHeight : bottom);
	if (rightClipped < leftClipped) rightClipped = leftClipped;
	if (bottomClipped < topClipped) bottomClipped = topClipped;
	VkRect2D scissor = {};
	scissor.offset.x = static_cast<int32_t>(leftClipped);
	scissor.offset.y = static_cast<int32_t>(topClipped);
	scissor.extent.width = static_cast<uint32_t>(rightClipped - leftClipped);
	scissor.extent.height = static_cast<uint32_t>(bottomClipped - topClipped);
	vkCmdSetScissor(m_commandBuffers[m_frameIndex], 0, 1, &scissor);
	return true;
}

bool VulkanDevice::SetViewport(const RendererViewport& viewport)
{
	if (!m_frameOpen || m_commandBuffers[m_frameIndex] == VK_NULL_HANDLE || viewport.ulWidth == 0 || viewport.ulHeight == 0) return false;
	const uint32_t targetWidth = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].width : m_swapChainExtent.width;
	const uint32_t targetHeight = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].height : m_swapChainExtent.height;
	if (viewport.ulX > targetWidth || viewport.ulY > targetHeight ||
		viewport.ulWidth > targetWidth - viewport.ulX || viewport.ulHeight > targetHeight - viewport.ulY) return false;
	VkViewport nativeViewport = {};
	nativeViewport.x = static_cast<float>(viewport.ulX);
	nativeViewport.y = static_cast<float>(viewport.ulY);
	nativeViewport.width = static_cast<float>(viewport.ulWidth);
	nativeViewport.height = static_cast<float>(viewport.ulHeight);
	nativeViewport.minDepth = 0.0f;
	nativeViewport.maxDepth = 1.0f;
	vkCmdSetViewport(m_commandBuffers[m_frameIndex], 0, 1, &nativeViewport);
	return true;
}

RendererCapabilities VulkanDevice::GetCapabilities() const
{
	RendererCapabilities capabilities = {};
	if (m_physicalDevice != VK_NULL_HANDLE)
	{
		capabilities.ulMaxTextureDimension = m_physicalDeviceProperties.limits.maxImageDimension2D;
		capabilities.ulMaxRenderTargets = 1;
		capabilities.ulFeatureFlags = RENDERER_CAPABILITY_TEXTURES | RENDERER_CAPABILITY_SHADERS |
			(m_depthFormat == VK_FORMAT_D24_UNORM_S8_UINT || m_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT ?
			RENDERER_CAPABILITY_DEPTH_STENCIL : 0) | (m_targetRenderPass != VK_NULL_HANDLE ?
			(RENDERER_CAPABILITY_RENDER_TARGETS | RENDERER_CAPABILITY_SAMPLEABLE_DEPTH) : 0);
		std::strncpy(capabilities.szDeviceName, m_physicalDeviceProperties.deviceName,
			sizeof(capabilities.szDeviceName) - 1);
		if (m_floatTargetRenderPass != VK_NULL_HANDLE)
			capabilities.ulFeatureFlags |= RENDERER_CAPABILITY_R32_FLOAT_TARGET;
	}
	return capabilities;
}

uint64_t VulkanDevice::GetUniformBufferOffsetAlignment() const
{
	const VkDeviceSize alignment = m_physicalDeviceProperties.limits.minUniformBufferOffsetAlignment;
	return alignment == 0 ? 1 : static_cast<uint64_t>(alignment);
}

bool VulkanDevice::CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	const uint32_t validFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_INDEX |
		RENDERER_BUFFER_USAGE_UNIFORM | RENDERER_BUFFER_USAGE_DYNAMIC;
	const uint32_t resourceFlags = createInfo.ulUsageFlags & ~RENDERER_BUFFER_USAGE_DYNAMIC;
	if (m_device == VK_NULL_HANDLE || m_frameOpen || createInfo.ullSizeBytes == 0 || resourceFlags == 0 ||
		(createInfo.ulUsageFlags & ~validFlags) != 0 ||
		createInfo.ullInitialDataSizeBytes > createInfo.ullSizeBytes ||
		(createInfo.ullInitialDataSizeBytes > 0 && createInfo.pInitialData == NULL) ||
		createInfo.ullSizeBytes > static_cast<uint64_t>(std::numeric_limits<size_t>::max()))
	{
		return false;
	}

	VkBufferUsageFlags usage = 0;
	if (createInfo.ulUsageFlags & RENDERER_BUFFER_USAGE_VERTEX) usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
	if (createInfo.ulUsageFlags & RENDERER_BUFFER_USAGE_INDEX) usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
	if (createInfo.ulUsageFlags & RENDERER_BUFFER_USAGE_UNIFORM) usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
	VkBufferCreateInfo bufferInfo = {};
	bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bufferInfo.size = createInfo.ullSizeBytes;
	bufferInfo.usage = usage;
	bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	VkBuffer buffer = VK_NULL_HANDLE;
	if (vkCreateBuffer(m_device, &bufferInfo, NULL, &buffer) != VK_SUCCESS) return false;

	VkMemoryRequirements memoryRequirements = {};
	vkGetBufferMemoryRequirements(m_device, buffer, &memoryRequirements);
	uint32_t memoryType = 0;
	VkMemoryPropertyFlags memoryFlags = 0;
	if (!FindMemoryType(memoryRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &memoryType, &memoryFlags))
	{
		vkDestroyBuffer(m_device, buffer, NULL);
		return false;
	}
	VkMemoryAllocateInfo allocationInfo = {};
	allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	allocationInfo.allocationSize = memoryRequirements.size;
	allocationInfo.memoryTypeIndex = memoryType;
	VkDeviceMemory memory = VK_NULL_HANDLE;
	if (vkAllocateMemory(m_device, &allocationInfo, NULL, &memory) != VK_SUCCESS)
	{
		vkDestroyBuffer(m_device, buffer, NULL);
		return false;
	}
	if (vkBindBufferMemory(m_device, buffer, memory, 0) != VK_SUCCESS)
	{
		vkFreeMemory(m_device, memory, NULL);
		vkDestroyBuffer(m_device, buffer, NULL);
		return false;
	}
	VkBuffer secondFrameBuffer = VK_NULL_HANDLE;
	VkDeviceMemory secondFrameMemory = VK_NULL_HANDLE;
	VkMemoryPropertyFlags secondFrameMemoryFlags = 0;
	if ((createInfo.ulUsageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0)
	{
		VkMemoryRequirements secondRequirements = {};
		uint32_t secondMemoryType = 0;
		if (vkCreateBuffer(m_device, &bufferInfo, NULL, &secondFrameBuffer) != VK_SUCCESS)
		{
			vkFreeMemory(m_device, memory, NULL);
			vkDestroyBuffer(m_device, buffer, NULL);
			return false;
		}
		vkGetBufferMemoryRequirements(m_device, secondFrameBuffer, &secondRequirements);
		if (!FindMemoryType(secondRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
			VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &secondMemoryType, &secondFrameMemoryFlags))
		{
			vkDestroyBuffer(m_device, secondFrameBuffer, NULL);
			vkDestroyBuffer(m_device, buffer, NULL);
			vkFreeMemory(m_device, memory, NULL);
			return false;
		}
		VkMemoryAllocateInfo secondAllocation = {};
		secondAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		secondAllocation.allocationSize = secondRequirements.size;
		secondAllocation.memoryTypeIndex = secondMemoryType;
		if (vkAllocateMemory(m_device, &secondAllocation, NULL, &secondFrameMemory) != VK_SUCCESS ||
			vkBindBufferMemory(m_device, secondFrameBuffer, secondFrameMemory, 0) != VK_SUCCESS)
		{
			if (secondFrameMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, secondFrameMemory, NULL);
			vkDestroyBuffer(m_device, secondFrameBuffer, NULL);
			vkFreeMemory(m_device, memory, NULL);
			vkDestroyBuffer(m_device, buffer, NULL);
			return false;
		}
	}

	if (m_buffers.size() >= std::numeric_limits<uint32_t>::max())
	{
		if (secondFrameBuffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, secondFrameBuffer, NULL);
		if (secondFrameMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, secondFrameMemory, NULL);
		vkDestroyBuffer(m_device, buffer, NULL);
		vkFreeMemory(m_device, memory, NULL);
		return false;
	}
	uint32_t index = 0;
	for (; index < m_buffers.size(); ++index)
	{
		if (m_buffers[index].buffer == VK_NULL_HANDLE) break;
	}
	if (index == m_buffers.size())
	{
		BufferResource newBuffer = {};
		newBuffer.generation = 1;
		m_buffers.push_back(newBuffer);
	}
	BufferResource& slot = m_buffers[index];
	slot.buffer = buffer;
	slot.secondFrameBuffer = secondFrameBuffer;
	slot.memory = memory;
	slot.secondFrameMemory = secondFrameMemory;
	slot.size = createInfo.ullSizeBytes;
	slot.memoryFlags = memoryFlags;
	slot.secondFrameMemoryFlags = secondFrameMemoryFlags;
	slot.usageFlags = createInfo.ulUsageFlags;
	pHandle->ulIndex = index;
	pHandle->ulGeneration = slot.generation;
	pHandle->eBackend = RENDERER_BACKEND_VULKAN;
	if (createInfo.ullInitialDataSizeBytes > 0 &&
		!UpdateBuffer(*pHandle, 0, createInfo.pInitialData, createInfo.ullInitialDataSizeBytes))
	{
		DestroyBuffer(*pHandle);
		pHandle->ulIndex = static_cast<uint32_t>(-1);
		pHandle->ulGeneration = 0;
		pHandle->eBackend = RENDERER_BACKEND_NONE;
		return false;
	}
	return true;
}

bool VulkanDevice::UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes)
{
	if (pData == NULL || ullSizeBytes == 0) return false;
	const int index = FindBuffer(handle);
	if (index < 0) return false;
	BufferResource& buffer = m_buffers[index];
	if ((buffer.usageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && !m_frameOpen)
	{
		if (ullOffsetBytes > buffer.size || ullSizeBytes > buffer.size - ullOffsetBytes ||
			vkDeviceWaitIdle(m_device) != VK_SUCCESS) return false;
		VkDeviceMemory memories[kFrameCount] = { buffer.memory, buffer.secondFrameMemory };
		VkMemoryPropertyFlags flags[kFrameCount] = { buffer.memoryFlags, buffer.secondFrameMemoryFlags };
		for (unsigned int frame = 0; frame < kFrameCount; ++frame)
		{
			void* mapped = NULL;
			if (vkMapMemory(m_device, memories[frame], 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS) return false;
			std::memcpy(static_cast<unsigned char*>(mapped) + static_cast<size_t>(ullOffsetBytes),
				pData, static_cast<size_t>(ullSizeBytes));
			bool flushed = true;
			if ((flags[frame] & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0)
			{
				VkMappedMemoryRange range = {};
				range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
				range.memory = memories[frame];
				range.size = VK_WHOLE_SIZE;
				flushed = vkFlushMappedMemoryRanges(m_device, 1, &range) == VK_SUCCESS;
			}
			vkUnmapMemory(m_device, memories[frame]);
			if (!flushed) return false;
		}
		return true;
	}
	void* pMapped = MapBuffer(handle, ullOffsetBytes, ullSizeBytes);
	if (pMapped == NULL) return false;
	std::memcpy(pMapped, pData, static_cast<size_t>(ullSizeBytes));
	return UnmapBuffer(handle, true);
}

void* VulkanDevice::MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes)
{
	const int index = FindBuffer(handle);
	if (index < 0 || ullSizeBytes == 0 || m_buffers[index].mappedData != NULL ||
		ullOffsetBytes > m_buffers[index].size || ullSizeBytes > m_buffers[index].size - ullOffsetBytes)
	{
		return NULL;
	}
	BufferResource& buffer = m_buffers[index];
	const bool dynamic = (buffer.usageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0;
	if ((dynamic && !m_frameOpen) || (!dynamic && m_frameOpen)) return NULL;
	if (!dynamic && vkDeviceWaitIdle(m_device) != VK_SUCCESS) return NULL;
	const VkDeviceMemory memory = GetBufferMemory(buffer);
	if (memory == VK_NULL_HANDLE || vkMapMemory(m_device, memory, 0, VK_WHOLE_SIZE, 0, &buffer.mappedData) != VK_SUCCESS) return NULL;
	buffer.mappedOffset = ullOffsetBytes;
	buffer.mappedSize = ullSizeBytes;
	return static_cast<unsigned char*>(buffer.mappedData) + static_cast<size_t>(ullOffsetBytes);
}

bool VulkanDevice::UnmapBuffer(RendererBufferHandle handle, bool bWasWritten)
{
	const int index = FindBuffer(handle);
	if (index < 0 || m_buffers[index].mappedData == NULL) return false;
	BufferResource& buffer = m_buffers[index];
	const VkDeviceMemory memory = GetBufferMemory(buffer);
	const VkMemoryPropertyFlags memoryFlags = GetBufferMemoryFlags(buffer);
	if (memory == VK_NULL_HANDLE) return false;
	bool flushed = true;
	if (bWasWritten && (memoryFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0)
	{
		VkMappedMemoryRange range = {};
		range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
		range.memory = memory;
		range.offset = 0;
		range.size = VK_WHOLE_SIZE;
		flushed = vkFlushMappedMemoryRanges(m_device, 1, &range) == VK_SUCCESS;
	}
	vkUnmapMemory(m_device, memory);
	buffer.mappedData = NULL;
	buffer.mappedOffset = 0;
	buffer.mappedSize = 0;
	return flushed;
}

void VulkanDevice::DestroyBuffer(RendererBufferHandle handle)
{
	if (m_frameOpen) return;
	const int index = FindBuffer(handle);
	if (index < 0) return;
	BufferResource& buffer = m_buffers[index];
	if (buffer.mappedData != NULL) UnmapBuffer(handle, false);
	if (vkDeviceWaitIdle(m_device) != VK_SUCCESS || !ResetDrawDescriptorPools()) return;
	if (m_boundUniformBuffer == index) m_boundUniformBuffer = -1;
	if (buffer.buffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, buffer.buffer, NULL);
	if (buffer.secondFrameBuffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, buffer.secondFrameBuffer, NULL);
	if (buffer.memory != VK_NULL_HANDLE) vkFreeMemory(m_device, buffer.memory, NULL);
	if (buffer.secondFrameMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, buffer.secondFrameMemory, NULL);
	buffer.buffer = VK_NULL_HANDLE;
	buffer.secondFrameBuffer = VK_NULL_HANDLE;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	buffer.memory = VK_NULL_HANDLE;
	buffer.secondFrameMemory = VK_NULL_HANDLE;
	buffer.size = 0;
	buffer.memoryFlags = 0;
	buffer.secondFrameMemoryFlags = 0;
	buffer.usageFlags = 0;
	++buffer.generation;
	if (buffer.generation == 0) buffer.generation = 1;
}

bool VulkanDevice::CreateGraphicsPipeline(const RendererGraphicsPipelineCreateInfo& createInfo, RendererPipelineHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	if (m_device == VK_NULL_HANDLE || createInfo.pVertexShader == NULL || createInfo.ullVertexShaderSizeBytes == 0 ||
		(!createInfo.bDepthOnly && createInfo.pPixelShader == NULL) ||
		((createInfo.pPixelShader == NULL) != (createInfo.ullPixelShaderSizeBytes == 0)) ||
		createInfo.bDepthOnly > 1 ||
		createInfo.ullVertexShaderSizeBytes > std::numeric_limits<size_t>::max() ||
		(createInfo.pPixelShader != NULL && createInfo.ullPixelShaderSizeBytes > std::numeric_limits<size_t>::max()) ||
		(createInfo.ullVertexShaderSizeBytes & 3) != 0 ||
		(createInfo.pPixelShader != NULL && (createInfo.ullPixelShaderSizeBytes & 3) != 0) ||
		createInfo.ulVertexStrideBytes == 0 || createInfo.pVertexAttributes == NULL || createInfo.ulVertexAttributeCount == 0 ||
		createInfo.ulPushConstantSizeBytes > 128 || (createInfo.ulPushConstantSizeBytes & 3) != 0 ||
		static_cast<uint32_t>(createInfo.eCullMode) > RENDERER_CULL_FRONT ||
		static_cast<uint32_t>(createInfo.eBlendMode) > RENDERER_BLEND_SUBTRACTIVE_COLOR ||
		static_cast<uint32_t>(createInfo.eDepthCompare) > RENDERER_DEPTH_ALWAYS ||
		createInfo.bStencilTest > 1 || createInfo.ulStencilReadMask > 0xff || createInfo.ulStencilWriteMask > 0xff ||
		createInfo.ulStencilReference > 0xff ||
		static_cast<uint32_t>(createInfo.eRenderTargetFormat) > RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ||
		(createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT &&
		createInfo.eBlendMode != RENDERER_BLEND_OPAQUE) ||
		(createInfo.bDepthOnly && (createInfo.ulDepthFlags & (RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE)) !=
		(RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE)) ||
		(!createInfo.bDepthOnly && (createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		m_floatTargetRenderPass == VK_NULL_HANDLE : m_renderPass == VK_NULL_HANDLE)) ||
		(createInfo.bDepthOnly && m_depthTargetRenderPass == VK_NULL_HANDLE))
	{
		return false;
	}
	if (createInfo.bStencilTest && m_depthFormat != VK_FORMAT_D24_UNORM_S8_UINT &&
		m_depthFormat != VK_FORMAT_D32_SFLOAT_S8_UINT) return false;

	std::vector<VkVertexInputAttributeDescription> attributes;
	attributes.reserve(createInfo.ulVertexAttributeCount);
	for (uint32_t i = 0; i < createInfo.ulVertexAttributeCount; ++i)
	{
		const RendererVertexAttribute& attribute = createInfo.pVertexAttributes[i];
		VkFormat format = VK_FORMAT_UNDEFINED;
		uint32_t attributeSize = 0;
		switch (attribute.eFormat)
		{
		case RENDERER_VERTEX_FLOAT2: format = VK_FORMAT_R32G32_SFLOAT; attributeSize = 8; break;
		case RENDERER_VERTEX_FLOAT3: format = VK_FORMAT_R32G32B32_SFLOAT; attributeSize = 12; break;
		case RENDERER_VERTEX_FLOAT4: format = VK_FORMAT_R32G32B32A32_SFLOAT; attributeSize = 16; break;
		case RENDERER_VERTEX_UNORM8X4: format = VK_FORMAT_R8G8B8A8_UNORM; attributeSize = 4; break;
		default: return false;
		}
		if (attribute.ulOffsetBytes > createInfo.ulVertexStrideBytes ||
			attributeSize > createInfo.ulVertexStrideBytes - attribute.ulOffsetBytes) return false;
		VkVertexInputAttributeDescription description = {};
		description.location = attribute.ulLocation;
		description.binding = 0;
		description.format = format;
		description.offset = attribute.ulOffsetBytes;
		attributes.push_back(description);
	}

	VkShaderModuleCreateInfo vertexModuleInfo = {};
	vertexModuleInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	vertexModuleInfo.codeSize = static_cast<size_t>(createInfo.ullVertexShaderSizeBytes);
	vertexModuleInfo.pCode = static_cast<const uint32_t*>(createInfo.pVertexShader);
	VkShaderModule vertexModule = VK_NULL_HANDLE;
	if (vkCreateShaderModule(m_device, &vertexModuleInfo, NULL, &vertexModule) != VK_SUCCESS) return false;
	VkShaderModuleCreateInfo pixelModuleInfo = {};
	pixelModuleInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	pixelModuleInfo.codeSize = static_cast<size_t>(createInfo.ullPixelShaderSizeBytes);
	pixelModuleInfo.pCode = static_cast<const uint32_t*>(createInfo.pPixelShader);
	VkShaderModule pixelModule = VK_NULL_HANDLE;
	if (createInfo.pPixelShader != NULL && vkCreateShaderModule(m_device, &pixelModuleInfo, NULL, &pixelModule) != VK_SUCCESS)
	{
		vkDestroyShaderModule(m_device, vertexModule, NULL);
		return false;
	}

	VkPipelineShaderStageCreateInfo stages[2] = {};
	stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertexModule;
	stages[0].pName = "main";
	if (pixelModule != VK_NULL_HANDLE)
	{
		stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		stages[1].module = pixelModule;
		stages[1].pName = "main";
	}
	VkVertexInputBindingDescription binding = {};
	binding.binding = 0;
	binding.stride = createInfo.ulVertexStrideBytes;
	binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	VkPipelineVertexInputStateCreateInfo vertexInput = {};
	vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	vertexInput.vertexBindingDescriptionCount = 1;
	vertexInput.pVertexBindingDescriptions = &binding;
	vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
	vertexInput.pVertexAttributeDescriptions = attributes.data();
	VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	switch (createInfo.eTopology)
	{
	case RENDERER_TOPOLOGY_TRIANGLE_LIST: topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
	case RENDERER_TOPOLOGY_LINE_LIST: topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
	case RENDERER_TOPOLOGY_POINT_LIST: topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
	default:
		if (pixelModule != VK_NULL_HANDLE) vkDestroyShaderModule(m_device, pixelModule, NULL);
		vkDestroyShaderModule(m_device, vertexModule, NULL);
		return false;
	}
	VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
	inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	inputAssembly.topology = topology;
	VkPipelineViewportStateCreateInfo viewportState = {};
	viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewportState.viewportCount = 1;
	viewportState.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rasterization = {};
	rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	rasterization.polygonMode = VK_POLYGON_MODE_FILL;
	rasterization.cullMode = createInfo.eCullMode == RENDERER_CULL_BACK ? VK_CULL_MODE_BACK_BIT :
		(createInfo.eCullMode == RENDERER_CULL_FRONT ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE);
	// The Vulkan HLSL variants flip clip-space Y to match the DX12 top-left viewport convention.
	rasterization.frontFace = VK_FRONT_FACE_CLOCKWISE;
	rasterization.lineWidth = 1.0f;
	if ((createInfo.ulDepthFlags & ~(RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE)) != 0 ||
		((createInfo.ulDepthFlags & RENDERER_DEPTH_WRITE) != 0 && (createInfo.ulDepthFlags & RENDERER_DEPTH_TEST) == 0))
	{
		if (pixelModule != VK_NULL_HANDLE) vkDestroyShaderModule(m_device, pixelModule, NULL);
		vkDestroyShaderModule(m_device, vertexModule, NULL);
		return false;
	}
	VkPipelineDepthStencilStateCreateInfo depthStencil = {};
	depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depthStencil.stencilTestEnable = createInfo.bStencilTest ? VK_TRUE : VK_FALSE;
	depthStencil.front.compareMask = createInfo.ulStencilReadMask;
	depthStencil.front.writeMask = createInfo.ulStencilWriteMask;
	depthStencil.front.reference = createInfo.ulStencilReference;
	depthStencil.back = depthStencil.front;
	auto mapStencilCompare = [](RendererStencilCompare compare, VkCompareOp* pResult) -> bool
	{
		switch (compare)
		{
		case RENDERER_STENCIL_NEVER: *pResult = VK_COMPARE_OP_NEVER; return true;
		case RENDERER_STENCIL_LESS: *pResult = VK_COMPARE_OP_LESS; return true;
		case RENDERER_STENCIL_EQUAL: *pResult = VK_COMPARE_OP_EQUAL; return true;
		case RENDERER_STENCIL_LESS_EQUAL: *pResult = VK_COMPARE_OP_LESS_OR_EQUAL; return true;
		case RENDERER_STENCIL_GREATER: *pResult = VK_COMPARE_OP_GREATER; return true;
		case RENDERER_STENCIL_NOT_EQUAL: *pResult = VK_COMPARE_OP_NOT_EQUAL; return true;
		case RENDERER_STENCIL_GREATER_EQUAL: *pResult = VK_COMPARE_OP_GREATER_OR_EQUAL; return true;
		case RENDERER_STENCIL_ALWAYS: *pResult = VK_COMPARE_OP_ALWAYS; return true;
		default: return false;
		}
	};
	auto mapStencilOperation = [](RendererStencilOperation operation, VkStencilOp* pResult) -> bool
	{
		switch (operation)
		{
		case RENDERER_STENCIL_KEEP: *pResult = VK_STENCIL_OP_KEEP; return true;
		case RENDERER_STENCIL_ZERO: *pResult = VK_STENCIL_OP_ZERO; return true;
		case RENDERER_STENCIL_REPLACE: *pResult = VK_STENCIL_OP_REPLACE; return true;
		case RENDERER_STENCIL_INCREMENT_SATURATE: *pResult = VK_STENCIL_OP_INCREMENT_AND_CLAMP; return true;
		case RENDERER_STENCIL_DECREMENT_SATURATE: *pResult = VK_STENCIL_OP_DECREMENT_AND_CLAMP; return true;
		case RENDERER_STENCIL_INVERT: *pResult = VK_STENCIL_OP_INVERT; return true;
		case RENDERER_STENCIL_INCREMENT_WRAP: *pResult = VK_STENCIL_OP_INCREMENT_AND_WRAP; return true;
		case RENDERER_STENCIL_DECREMENT_WRAP: *pResult = VK_STENCIL_OP_DECREMENT_AND_WRAP; return true;
		default: return false;
		}
	};
	auto mapStencilFace = [&](const RendererStencilFaceState& source, VkStencilOpState* pResult) -> bool
	{
		return mapStencilCompare(source.eCompare, &pResult->compareOp) &&
			mapStencilOperation(source.eFail, &pResult->failOp) &&
			mapStencilOperation(source.eDepthFail, &pResult->depthFailOp) &&
			mapStencilOperation(source.ePass, &pResult->passOp);
	};
	if (!mapStencilFace(createInfo.xFrontStencil, &depthStencil.front) ||
		!mapStencilFace(createInfo.xBackStencil, &depthStencil.back))
	{
		if (pixelModule != VK_NULL_HANDLE) vkDestroyShaderModule(m_device, pixelModule, NULL);
		vkDestroyShaderModule(m_device, vertexModule, NULL);
		return false;
	}
	depthStencil.depthTestEnable = (createInfo.ulDepthFlags & RENDERER_DEPTH_TEST) != 0 ? VK_TRUE : VK_FALSE;
	depthStencil.depthWriteEnable = (createInfo.ulDepthFlags & RENDERER_DEPTH_WRITE) != 0 ? VK_TRUE : VK_FALSE;
	switch (createInfo.eDepthCompare)
	{
	case RENDERER_DEPTH_LESS: depthStencil.depthCompareOp = VK_COMPARE_OP_LESS; break;
	case RENDERER_DEPTH_LESS_EQUAL: depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; break;
	case RENDERER_DEPTH_GREATER: depthStencil.depthCompareOp = VK_COMPARE_OP_GREATER; break;
	case RENDERER_DEPTH_GREATER_EQUAL: depthStencil.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; break;
	case RENDERER_DEPTH_ALWAYS: depthStencil.depthCompareOp = VK_COMPARE_OP_ALWAYS; break;
	default:
		if (pixelModule != VK_NULL_HANDLE) vkDestroyShaderModule(m_device, pixelModule, NULL);
		vkDestroyShaderModule(m_device, vertexModule, NULL);
		return false;
	}
	VkPipelineMultisampleStateCreateInfo multisample = {};
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineColorBlendAttachmentState colorBlendAttachment = {};
	colorBlendAttachment.blendEnable = createInfo.eBlendMode == RENDERER_BLEND_OPAQUE ? VK_FALSE : VK_TRUE;
	switch (createInfo.eBlendMode)
	{
	case RENDERER_BLEND_OPAQUE:
	case RENDERER_BLEND_ALPHA:
		colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		break;
	case RENDERER_BLEND_ADDITIVE:
		colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		break;
	case RENDERER_BLEND_SUBTRACTIVE_ALPHA:
		colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
		colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		break;
	case RENDERER_BLEND_COLOR:
		colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
		colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
		colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		break;
	case RENDERER_BLEND_ADDITIVE_COLOR:
		colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
		colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		break;
	case RENDERER_BLEND_SUBTRACTIVE_COLOR:
		colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
		colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
		colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		break;
	default:
		return false;
	}
	colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
	colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
	colorBlendAttachment.colorWriteMask = createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		VK_COLOR_COMPONENT_R_BIT : VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
		VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
	VkPipelineColorBlendStateCreateInfo colorBlend = {};
	colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	colorBlend.attachmentCount = createInfo.bDepthOnly ? 0 : 1;
	colorBlend.pAttachments = createInfo.bDepthOnly ? NULL : &colorBlendAttachment;
	VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_STENCIL_REFERENCE };
	VkPipelineDynamicStateCreateInfo dynamicState = {};
	dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamicState.dynamicStateCount = 3;
	dynamicState.pDynamicStates = dynamicStates;
	VkPipelineLayoutCreateInfo layoutInfo = {};
	layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	if (m_resourceSetLayout == VK_NULL_HANDLE)
	{
		if (pixelModule != VK_NULL_HANDLE) vkDestroyShaderModule(m_device, pixelModule, NULL);
		vkDestroyShaderModule(m_device, vertexModule, NULL);
		return false;
	}
	layoutInfo.setLayoutCount = 1;
	layoutInfo.pSetLayouts = &m_resourceSetLayout;
	VkPushConstantRange pushConstantRange = {};
	if (createInfo.ulPushConstantSizeBytes > 0)
	{
		pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
		pushConstantRange.offset = 0;
		pushConstantRange.size = createInfo.ulPushConstantSizeBytes;
		layoutInfo.pushConstantRangeCount = 1;
		layoutInfo.pPushConstantRanges = &pushConstantRange;
	}
	PipelineResource resource = {};
	VkResult result = vkCreatePipelineLayout(m_device, &layoutInfo, NULL, &resource.layout);
	if (result == VK_SUCCESS)
	{
		VkGraphicsPipelineCreateInfo pipelineInfo = {};
		pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
		pipelineInfo.stageCount = pixelModule != VK_NULL_HANDLE ? 2 : 1;
		pipelineInfo.pStages = stages;
		pipelineInfo.pVertexInputState = &vertexInput;
		pipelineInfo.pInputAssemblyState = &inputAssembly;
		pipelineInfo.pViewportState = &viewportState;
		pipelineInfo.pRasterizationState = &rasterization;
		pipelineInfo.pDepthStencilState = &depthStencil;
		pipelineInfo.pMultisampleState = &multisample;
		pipelineInfo.pColorBlendState = &colorBlend;
		pipelineInfo.pDynamicState = &dynamicState;
		pipelineInfo.layout = resource.layout;
		pipelineInfo.renderPass = createInfo.bDepthOnly ? m_depthTargetRenderPass :
			(createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ? m_floatTargetRenderPass : m_renderPass);
		pipelineInfo.subpass = 0;
		pipelineInfo.basePipelineIndex = -1;
		result = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipelineInfo, NULL, &resource.pipeline);
	}
	if (pixelModule != VK_NULL_HANDLE) vkDestroyShaderModule(m_device, pixelModule, NULL);
	vkDestroyShaderModule(m_device, vertexModule, NULL);
	if (result != VK_SUCCESS)
	{
		if (resource.pipeline != VK_NULL_HANDLE) vkDestroyPipeline(m_device, resource.pipeline, NULL);
		if (resource.layout != VK_NULL_HANDLE) vkDestroyPipelineLayout(m_device, resource.layout, NULL);
		return false;
	}
	resource.topology = topology;
	resource.vertexStride = createInfo.ulVertexStrideBytes;
	resource.pushConstantSize = createInfo.ulPushConstantSizeBytes;
	resource.colorFormat = createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		VK_FORMAT_R32_SFLOAT : m_swapChainFormat;
	resource.depthOnly = createInfo.bDepthOnly != 0;
	resource.stencilReference = createInfo.ulStencilReference;
	resource.stencilTest = createInfo.bStencilTest != 0;
	if (m_pipelines.size() >= std::numeric_limits<uint32_t>::max())
	{
		vkDestroyPipeline(m_device, resource.pipeline, NULL);
		vkDestroyPipelineLayout(m_device, resource.layout, NULL);
		return false;
	}
	uint32_t index = 0;
	for (; index < m_pipelines.size(); ++index)
	{
		if (m_pipelines[index].pipeline == VK_NULL_HANDLE) break;
	}
	if (index == m_pipelines.size())
	{
		resource.generation = 1;
		m_pipelines.push_back(resource);
	}
	else
	{
		resource.generation = m_pipelines[index].generation;
		m_pipelines[index] = resource;
	}
	pHandle->ulIndex = index;
	pHandle->ulGeneration = m_pipelines[index].generation;
	pHandle->eBackend = RENDERER_BACKEND_VULKAN;
	return true;
}

int VulkanDevice::FindPipeline(RendererPipelineHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_VULKAN || handle.ulIndex >= m_pipelines.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const PipelineResource& pipeline = m_pipelines[handle.ulIndex];
	if (pipeline.pipeline == VK_NULL_HANDLE || pipeline.generation != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
}

void VulkanDevice::DestroyGraphicsPipeline(RendererPipelineHandle handle)
{
	if (m_frameOpen) return;
	const int index = FindPipeline(handle);
	if (index < 0 || vkDeviceWaitIdle(m_device) != VK_SUCCESS) return;
	PipelineResource& pipeline = m_pipelines[index];
	if (m_boundPipeline == index) m_boundPipeline = -1;
	vkDestroyPipeline(m_device, pipeline.pipeline, NULL);
	vkDestroyPipelineLayout(m_device, pipeline.layout, NULL);
	pipeline.pipeline = VK_NULL_HANDLE;
	pipeline.layout = VK_NULL_HANDLE;
	++pipeline.generation;
	if (pipeline.generation == 0) pipeline.generation = 1;
}

bool VulkanDevice::SetGraphicsPipeline(RendererPipelineHandle handle)
{
	const int index = FindPipeline(handle);
	if (!m_frameOpen || index < 0) return false;
	if (m_activeRenderTarget >= 0 && !m_textures[m_activeRenderTarget].depthOnly && !m_pipelines[index].depthOnly &&
		m_pipelines[index].colorFormat != m_textures[m_activeRenderTarget].colorFormat) return false;
	vkCmdBindPipeline(m_commandBuffers[m_frameIndex], VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelines[index].pipeline);
	vkCmdSetStencilReference(m_commandBuffers[m_frameIndex], VK_STENCIL_FACE_FRONT_AND_BACK,
		m_pipelines[index].stencilReference);
	m_boundPipeline = index;
	m_vertexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundUniformBuffer = -1;
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		m_boundTextures[i] = -1;
		m_boundSamplers[i] = 2;
		m_boundDepthTextures[i] = false;
	}
	return true;
}

bool VulkanDevice::SetStencilReference(uint32_t ulReference)
{
	if (!m_frameOpen || m_boundPipeline < 0 || !m_pipelines[m_boundPipeline].stencilTest || ulReference > 0xff) return false;
	vkCmdSetStencilReference(m_commandBuffers[m_frameIndex], VK_STENCIL_FACE_FRONT_AND_BACK, ulReference);
	return true;
}

bool VulkanDevice::SetVertexBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes)
{
	const int index = FindBuffer(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 ||
		(m_buffers[index].usageFlags & RENDERER_BUFFER_USAGE_VERTEX) == 0 ||
		ullOffsetBytes >= m_buffers[index].size || m_buffers[index].mappedData != NULL) return false;
	VkDeviceSize offset = ullOffsetBytes;
	const VkBuffer buffer = GetBufferResource(m_buffers[index]);
	if (buffer == VK_NULL_HANDLE) return false;
	vkCmdBindVertexBuffers(m_commandBuffers[m_frameIndex], 0, 1, &buffer, &offset);
	m_vertexBufferBound = true;
	m_boundVertexCount = (m_buffers[index].size - ullOffsetBytes) / m_pipelines[m_boundPipeline].vertexStride;
	return true;
}

bool VulkanDevice::SetIndexBuffer(RendererBufferHandle handle, RendererIndexFormat eFormat, uint64_t ullOffsetBytes)
{
	const int index = FindBuffer(handle);
	if (!m_frameOpen || index < 0 || (m_buffers[index].usageFlags & RENDERER_BUFFER_USAGE_INDEX) == 0 ||
		ullOffsetBytes >= m_buffers[index].size || m_buffers[index].mappedData != NULL) return false;
	VkIndexType type = VK_INDEX_TYPE_UINT16;
	uint32_t stride = 2;
	if (eFormat == RENDERER_INDEX_UINT32)
	{
		type = VK_INDEX_TYPE_UINT32;
		stride = 4;
	}
	else if (eFormat != RENDERER_INDEX_UINT16) return false;
	if (ullOffsetBytes % stride != 0) return false;
	const VkBuffer buffer = GetBufferResource(m_buffers[index]);
	if (buffer == VK_NULL_HANDLE) return false;
	vkCmdBindIndexBuffer(m_commandBuffers[m_frameIndex], buffer, ullOffsetBytes, type);
	m_indexBufferBound = true;
	m_boundIndexCount = (m_buffers[index].size - ullOffsetBytes) / stride;
	return true;
}

bool VulkanDevice::SetPushConstants(const void* pData, uint32_t ulSizeBytes)
{
	if (!m_frameOpen || m_boundPipeline < 0 || pData == NULL || ulSizeBytes == 0 || (ulSizeBytes & 3) != 0 ||
		ulSizeBytes != m_pipelines[m_boundPipeline].pushConstantSize) return false;
	vkCmdPushConstants(m_commandBuffers[m_frameIndex], m_pipelines[m_boundPipeline].layout,
		VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, ulSizeBytes, pData);
	return true;
}

bool VulkanDevice::SetTexture(RendererTextureHandle handle, uint32_t ulSlot, RendererTextureFilter eFilter,
	RendererTextureAddressMode eAddressMode)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 || ulSlot >= RENDERER_TEXTURE_SLOT_COUNT ||
		(m_textures[index].renderTarget && m_textures[index].depthOnly) ||
		(eFilter != RENDERER_TEXTURE_FILTER_POINT && eFilter != RENDERER_TEXTURE_FILTER_LINEAR) ||
		(eAddressMode != RENDERER_TEXTURE_ADDRESS_WRAP && eAddressMode != RENDERER_TEXTURE_ADDRESS_CLAMP) ||
		(m_textures[index].renderTarget && !m_textures[index].initialized)) return false;
	if (index == m_activeRenderTarget) return false;
	if (eFilter == RENDERER_TEXTURE_FILTER_LINEAR && m_textures[index].renderTarget &&
		m_textures[index].colorFormat == VK_FORMAT_R32_SFLOAT)
	{
		VkFormatProperties properties = {};
		vkGetPhysicalDeviceFormatProperties(m_physicalDevice, VK_FORMAT_R32_SFLOAT, &properties);
		if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) == 0) return false;
	}
	m_boundTextures[ulSlot] = index;
	m_boundSamplers[ulSlot] = static_cast<uint32_t>(eFilter) * 2 + static_cast<uint32_t>(eAddressMode);
	m_boundDepthTextures[ulSlot] = false;
	return true;
}

bool VulkanDevice::SetRenderTargetDepthTexture(RendererTextureHandle handle, uint32_t ulSlot,
	RendererTextureFilter eFilter, RendererTextureAddressMode eAddressMode)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 || ulSlot >= RENDERER_TEXTURE_SLOT_COUNT ||
		!m_textures[index].renderTarget || !m_textures[index].initialized || index == m_activeRenderTarget ||
		m_textures[index].depthSampleView == VK_NULL_HANDLE ||
		(eFilter != RENDERER_TEXTURE_FILTER_POINT && eFilter != RENDERER_TEXTURE_FILTER_LINEAR) ||
		(eAddressMode != RENDERER_TEXTURE_ADDRESS_WRAP && eAddressMode != RENDERER_TEXTURE_ADDRESS_CLAMP)) return false;
	if (eFilter == RENDERER_TEXTURE_FILTER_LINEAR)
	{
		VkFormatProperties properties = {};
		vkGetPhysicalDeviceFormatProperties(m_physicalDevice, m_depthFormat, &properties);
		if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) == 0) return false;
	}
	m_boundTextures[ulSlot] = index;
	m_boundSamplers[ulSlot] = static_cast<uint32_t>(eFilter) * 2 + static_cast<uint32_t>(eAddressMode);
	m_boundDepthTextures[ulSlot] = true;
	return true;
}

bool VulkanDevice::SetUniformBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullRangeBytes)
{
	const int index = FindBuffer(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 ||
		(m_buffers[index].usageFlags & RENDERER_BUFFER_USAGE_UNIFORM) == 0 ||
		m_buffers[index].mappedData != NULL || ullOffsetBytes > m_buffers[index].size)
	{
		return false;
	}
	const uint64_t range = ullRangeBytes == 0 ? m_buffers[index].size - ullOffsetBytes : ullRangeBytes;
	if (range == 0 || range > 65536 || range > m_physicalDeviceProperties.limits.maxUniformBufferRange ||
		range > m_buffers[index].size - ullOffsetBytes ||
		ullOffsetBytes % GetUniformBufferOffsetAlignment() != 0) return false;
	m_boundUniformBuffer = index;
	m_boundUniformBufferOffset = static_cast<VkDeviceSize>(ullOffsetBytes);
	m_boundUniformBufferRange = static_cast<VkDeviceSize>(range);
	return true;
}

bool VulkanDevice::BindDrawResources()
{
	if (!m_frameOpen || m_boundPipeline < 0) return false;
	VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
	if (!AllocateDrawDescriptorSet(&descriptorSet)) return false;
	std::vector<VkDescriptorImageInfo> imageInfos;
	std::vector<VkDescriptorBufferInfo> bufferInfos;
	std::vector<VkWriteDescriptorSet> writes;
	imageInfos.reserve(RENDERER_TEXTURE_SLOT_COUNT);
	bufferInfos.reserve(1);
	writes.reserve(RENDERER_TEXTURE_SLOT_COUNT + 1);
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
	{
		VkDescriptorImageInfo imageInfo = {};
		imageInfo.sampler = m_textureSamplers[m_boundSamplers[slot]];
		const int textureIndex = m_boundTextures[slot] >= 0 ? m_boundTextures[slot] :
			static_cast<int>(m_fallbackTexture.ulIndex);
		imageInfo.imageView = m_boundDepthTextures[slot] ?
			m_textures[textureIndex].depthSampleView : m_textures[textureIndex].view;
		imageInfo.imageLayout = m_boundDepthTextures[slot] ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL :
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		imageInfos.push_back(imageInfo);
		VkWriteDescriptorSet write = {};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = descriptorSet;
		write.dstBinding = slot;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		write.pImageInfo = &imageInfos.back();
		writes.push_back(write);
	}
	if (m_boundUniformBuffer >= 0)
	{
		const BufferResource& buffer = m_buffers[m_boundUniformBuffer];
		VkDescriptorBufferInfo bufferInfo = {};
		bufferInfo.buffer = GetBufferResource(buffer);
		bufferInfo.offset = m_boundUniformBufferOffset;
		bufferInfo.range = m_boundUniformBufferRange;
		bufferInfos.push_back(bufferInfo);
		VkWriteDescriptorSet write = {};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = descriptorSet;
		write.dstBinding = RENDERER_TEXTURE_SLOT_COUNT;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		write.pBufferInfo = &bufferInfos.back();
		writes.push_back(write);
	}
	if (!writes.empty()) vkUpdateDescriptorSets(m_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, NULL);
	vkCmdBindDescriptorSets(m_commandBuffers[m_frameIndex], VK_PIPELINE_BIND_POINT_GRAPHICS,
		m_pipelines[m_boundPipeline].layout, 0, 1, &descriptorSet, 0, NULL);
	return true;
}

bool VulkanDevice::Draw(uint32_t ulVertexCount, uint32_t ulFirstVertex)
{
	if (!m_frameOpen || m_boundPipeline < 0 || !m_vertexBufferBound || ulVertexCount == 0 ||
		m_pipelines[m_boundPipeline].depthOnly != (m_activeRenderTarget >= 0 && m_textures[m_activeRenderTarget].depthOnly) ||
		(!m_pipelines[m_boundPipeline].depthOnly && m_pipelines[m_boundPipeline].colorFormat !=
		(m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].colorFormat : m_swapChainFormat)) ||
		ulFirstVertex > m_boundVertexCount || ulVertexCount > m_boundVertexCount - ulFirstVertex ||
		!BindDrawResources()) return false;
	vkCmdDraw(m_commandBuffers[m_frameIndex], ulVertexCount, 1, ulFirstVertex, 0);
	return true;
}

bool VulkanDevice::DrawIndexed(uint32_t ulIndexCount, uint32_t ulFirstIndex, int32_t lBaseVertex)
{
	if (!m_frameOpen || m_boundPipeline < 0 || !m_vertexBufferBound || !m_indexBufferBound || ulIndexCount == 0 ||
		m_pipelines[m_boundPipeline].depthOnly != (m_activeRenderTarget >= 0 && m_textures[m_activeRenderTarget].depthOnly) ||
		(!m_pipelines[m_boundPipeline].depthOnly && m_pipelines[m_boundPipeline].colorFormat !=
		(m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].colorFormat : m_swapChainFormat)) ||
		ulFirstIndex > m_boundIndexCount || ulIndexCount > m_boundIndexCount - ulFirstIndex ||
		!BindDrawResources()) return false;
	vkCmdDrawIndexed(m_commandBuffers[m_frameIndex], ulIndexCount, 1, ulFirstIndex, lBaseVertex, 0);
	return true;
}

bool VulkanDevice::CreateTexture(const RendererTextureCreateInfo& createInfo, RendererTextureHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	if (m_device == VK_NULL_HANDLE || m_commandPool == VK_NULL_HANDLE || m_textureSamplers[2] == VK_NULL_HANDLE ||
		m_frameOpen || createInfo.ulWidth == 0 || createInfo.ulHeight == 0 || createInfo.pInitialData == NULL ||
		createInfo.ulWidth > m_physicalDeviceProperties.limits.maxImageDimension2D ||
		createInfo.ulHeight > m_physicalDeviceProperties.limits.maxImageDimension2D ||
		static_cast<uint64_t>(createInfo.ulWidth) > std::numeric_limits<uint64_t>::max() / createInfo.ulHeight / 4)
	{
		return false;
	}
	const uint64_t sourceSize = static_cast<uint64_t>(createInfo.ulWidth) * createInfo.ulHeight * 4;
	if (createInfo.ullInitialDataSizeBytes < sourceSize || sourceSize > std::numeric_limits<size_t>::max()) return false;
	const uint32_t mipLevels = createInfo.ulMipLevels == 0 ? 1 : createInfo.ulMipLevels;
	std::vector<std::vector<unsigned char> > mipData;
	if (!RendererBuildRgba8MipChain(createInfo.pInitialData, createInfo.ulWidth, createInfo.ulHeight, mipLevels, &mipData)) return false;
	std::vector<VkDeviceSize> mipOffsets(mipLevels);
	VkDeviceSize stagingSize = 0;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		mipOffsets[mip] = stagingSize;
		if (mipData[mip].size() > std::numeric_limits<VkDeviceSize>::max() - stagingSize) return false;
		stagingSize += mipData[mip].size();
	}
	uint32_t index = 0;
	for (; index < kTextureCount; ++index)
	{
		if (index >= m_textures.size() ||
			(m_textures[index].image == VK_NULL_HANDLE && m_textures[index].depthImage == VK_NULL_HANDLE)) break;
	}
	if (index == kTextureCount) return false;
	if (index >= m_textures.size()) m_textures.resize(index + 1);

	VkBuffer stagingBuffer = VK_NULL_HANDLE;
	VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
	void* mappedData = NULL;
	bool stagingMapped = false;
	VkImage image = VK_NULL_HANDLE;
	VkDeviceMemory imageMemory = VK_NULL_HANDLE;
	VkImageView imageView = VK_NULL_HANDLE;
	VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
	auto cleanup = [&]()
	{
		if (commandBuffer != VK_NULL_HANDLE) vkFreeCommandBuffers(m_device, m_commandPool, 1, &commandBuffer);
		if (imageView != VK_NULL_HANDLE) vkDestroyImageView(m_device, imageView, NULL);
		if (image != VK_NULL_HANDLE) vkDestroyImage(m_device, image, NULL);
		if (imageMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, imageMemory, NULL);
		if (stagingMapped) vkUnmapMemory(m_device, stagingMemory);
		if (stagingBuffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, stagingBuffer, NULL);
		if (stagingMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, stagingMemory, NULL);
	};

	VkBufferCreateInfo stagingInfo = {};
	stagingInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	stagingInfo.size = stagingSize;
	stagingInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	stagingInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(m_device, &stagingInfo, NULL, &stagingBuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkMemoryRequirements stagingRequirements = {};
	vkGetBufferMemoryRequirements(m_device, stagingBuffer, &stagingRequirements);
	uint32_t memoryType = 0;
	VkMemoryPropertyFlags stagingFlags = 0;
	if (!FindMemoryType(stagingRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &memoryType, &stagingFlags))
	{
		cleanup();
		return false;
	}
	VkMemoryAllocateInfo stagingAllocation = {};
	stagingAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	stagingAllocation.allocationSize = stagingRequirements.size;
	stagingAllocation.memoryTypeIndex = memoryType;
	if (vkAllocateMemory(m_device, &stagingAllocation, NULL, &stagingMemory) != VK_SUCCESS ||
		vkBindBufferMemory(m_device, stagingBuffer, stagingMemory, 0) != VK_SUCCESS ||
		vkMapMemory(m_device, stagingMemory, 0, VK_WHOLE_SIZE, 0, &mappedData) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	stagingMapped = true;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
		std::memcpy(static_cast<unsigned char*>(mappedData) + mipOffsets[mip], &mipData[mip][0], mipData[mip].size());
	if ((stagingFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0)
	{
		VkMappedMemoryRange range = {};
		range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
		range.memory = stagingMemory;
		range.offset = 0;
		range.size = VK_WHOLE_SIZE;
		if (vkFlushMappedMemoryRanges(m_device, 1, &range) != VK_SUCCESS)
		{
			cleanup();
			return false;
		}
	}
	vkUnmapMemory(m_device, stagingMemory);
	stagingMapped = false;
	mappedData = NULL;

	VkImageCreateInfo imageInfo = {};
	imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	imageInfo.imageType = VK_IMAGE_TYPE_2D;
	imageInfo.extent.width = createInfo.ulWidth;
	imageInfo.extent.height = createInfo.ulHeight;
	imageInfo.extent.depth = 1;
	imageInfo.mipLevels = mipLevels;
	imageInfo.arrayLayers = 1;
	imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
	imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
	imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
	imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	VkFormatProperties textureProperties = {};
	vkGetPhysicalDeviceFormatProperties(m_physicalDevice, VK_FORMAT_R8G8B8A8_UNORM, &textureProperties);
	const VkFormatFeatureFlags textureFeatures = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
		VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
	if ((textureProperties.optimalTilingFeatures & textureFeatures) != textureFeatures)
	{
		cleanup();
		return false;
	}
	if (vkCreateImage(m_device, &imageInfo, NULL, &image) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkMemoryRequirements imageRequirements = {};
	vkGetImageMemoryRequirements(m_device, image, &imageRequirements);
	VkMemoryPropertyFlags imageFlags = 0;
	if (!FindMemoryType(imageRequirements.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
		&memoryType, &imageFlags))
	{
		cleanup();
		return false;
	}
	VkMemoryAllocateInfo imageAllocation = {};
	imageAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	imageAllocation.allocationSize = imageRequirements.size;
	imageAllocation.memoryTypeIndex = memoryType;
	if (vkAllocateMemory(m_device, &imageAllocation, NULL, &imageMemory) != VK_SUCCESS ||
		vkBindImageMemory(m_device, image, imageMemory, 0) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}

	VkCommandBufferAllocateInfo commandAllocation = {};
	commandAllocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	commandAllocation.commandPool = m_commandPool;
	commandAllocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	commandAllocation.commandBufferCount = 1;
	if (vkAllocateCommandBuffers(m_device, &commandAllocation, &commandBuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkCommandBufferBeginInfo commandBegin = {};
	commandBegin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	commandBegin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(commandBuffer, &commandBegin) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkImageMemoryBarrier toTransfer = {};
	toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	toTransfer.image = image;
	toTransfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	toTransfer.subresourceRange.levelCount = mipLevels;
	toTransfer.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, NULL, 0, NULL, 1, &toTransfer);
	std::vector<VkBufferImageCopy> copyRegions(mipLevels);
	uint32_t mipWidth = createInfo.ulWidth;
	uint32_t mipHeight = createInfo.ulHeight;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		copyRegions[mip].bufferOffset = mipOffsets[mip];
		copyRegions[mip].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		copyRegions[mip].imageSubresource.mipLevel = mip;
		copyRegions[mip].imageSubresource.layerCount = 1;
		copyRegions[mip].imageExtent.width = mipWidth;
		copyRegions[mip].imageExtent.height = mipHeight;
		copyRegions[mip].imageExtent.depth = 1;
		mipWidth = mipWidth > 1 ? mipWidth / 2 : 1;
		mipHeight = mipHeight > 1 ? mipHeight / 2 : 1;
	}
	vkCmdCopyBufferToImage(commandBuffer, stagingBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		mipLevels, &copyRegions[0]);
	VkImageMemoryBarrier toShader = {};
	toShader.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	toShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	toShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	toShader.image = image;
	toShader.subresourceRange = toTransfer.subresourceRange;
	vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0, 0, NULL, 0, NULL, 1, &toShader);
	if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkSubmitInfo submit = {};
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &commandBuffer;
	if (vkQueueSubmit(m_graphicsQueue, 1, &submit, VK_NULL_HANDLE) != VK_SUCCESS ||
		vkQueueWaitIdle(m_graphicsQueue) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	vkFreeCommandBuffers(m_device, m_commandPool, 1, &commandBuffer);
	commandBuffer = VK_NULL_HANDLE;

	VkImageViewCreateInfo viewInfo = {};
	viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	viewInfo.image = image;
	viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
	viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	viewInfo.subresourceRange.levelCount = mipLevels;
	viewInfo.subresourceRange.layerCount = 1;
	if (vkCreateImageView(m_device, &viewInfo, NULL, &imageView) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	TextureResource& slot = m_textures[index];
	if (slot.generation == 0) slot.generation = 1;
	slot.image = image;
	slot.memory = imageMemory;
	slot.view = imageView;
	slot.depthImage = VK_NULL_HANDLE;
	slot.depthMemory = VK_NULL_HANDLE;
	slot.depthView = VK_NULL_HANDLE;
	slot.depthSampleView = VK_NULL_HANDLE;
	slot.framebuffer = VK_NULL_HANDLE;
	slot.width = createInfo.ulWidth;
	slot.height = createInfo.ulHeight;
	slot.mipLevels = mipLevels;
	slot.format = VK_FORMAT_R8G8B8A8_UNORM;
	slot.colorFormat = VK_FORMAT_R8G8B8A8_UNORM;
	slot.renderTarget = false;
	slot.initialized = true;
	slot.depthOnly = false;
	image = VK_NULL_HANDLE;
	imageMemory = VK_NULL_HANDLE;
	imageView = VK_NULL_HANDLE;
	cleanup();
	pHandle->ulIndex = index;
	pHandle->ulGeneration = slot.generation;
	pHandle->eBackend = RENDERER_BACKEND_VULKAN;
	return true;
}

bool VulkanDevice::CreateRenderTarget(const RendererRenderTargetCreateInfo& createInfo, RendererTextureHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	if (m_device == VK_NULL_HANDLE || m_frameOpen ||
		(createInfo.bDepthOnly ? m_depthTargetRenderPass == VK_NULL_HANDLE :
		(createInfo.eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		m_floatTargetRenderPass == VK_NULL_HANDLE : m_targetRenderPass == VK_NULL_HANDLE)) ||
		createInfo.bDepthOnly > 1 ||
		static_cast<uint32_t>(createInfo.eColorFormat) > RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ||
		createInfo.ulWidth == 0 || createInfo.ulHeight == 0 ||
		createInfo.ulWidth > m_physicalDeviceProperties.limits.maxImageDimension2D ||
		createInfo.ulHeight > m_physicalDeviceProperties.limits.maxImageDimension2D ||
		createInfo.ulWidth > m_physicalDeviceProperties.limits.maxFramebufferWidth ||
		createInfo.ulHeight > m_physicalDeviceProperties.limits.maxFramebufferHeight) return false;
	uint32_t index = 0;
	for (; index < kTextureCount; ++index)
	{
		if (index >= m_textures.size() || (m_textures[index].image == VK_NULL_HANDLE && m_textures[index].depthImage == VK_NULL_HANDLE)) break;
	}
	if (index == kTextureCount) return false;
	if (index >= m_textures.size()) m_textures.resize(index + 1);
	if (!createInfo.bDepthOnly)
	{
		const VkFormat colorFormat = createInfo.eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
			VK_FORMAT_R32_SFLOAT : m_swapChainFormat;
		VkFormatProperties colorProperties = {};
		vkGetPhysicalDeviceFormatProperties(m_physicalDevice, colorFormat, &colorProperties);
		VkFormatFeatureFlags colorFeatures = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
		if (colorFormat != VK_FORMAT_R32_SFLOAT) colorFeatures |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
		if ((colorProperties.optimalTilingFeatures & colorFeatures) != colorFeatures) return false;
	}
	VkImage image = VK_NULL_HANDLE;
	VkDeviceMemory memory = VK_NULL_HANDLE;
	VkImageView view = VK_NULL_HANDLE;
	VkImage depthImage = VK_NULL_HANDLE;
	VkDeviceMemory depthMemory = VK_NULL_HANDLE;
	VkImageView depthView = VK_NULL_HANDLE;
	VkImageView depthSampleView = VK_NULL_HANDLE;
	VkFramebuffer framebuffer = VK_NULL_HANDLE;
	auto cleanup = [&]()
	{
		if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(m_device, framebuffer, NULL);
		if (depthView != VK_NULL_HANDLE) vkDestroyImageView(m_device, depthView, NULL);
		if (depthSampleView != VK_NULL_HANDLE) vkDestroyImageView(m_device, depthSampleView, NULL);
		if (depthImage != VK_NULL_HANDLE) vkDestroyImage(m_device, depthImage, NULL);
		if (depthMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, depthMemory, NULL);
		if (view != VK_NULL_HANDLE) vkDestroyImageView(m_device, view, NULL);
		if (image != VK_NULL_HANDLE) vkDestroyImage(m_device, image, NULL);
		if (memory != VK_NULL_HANDLE) vkFreeMemory(m_device, memory, NULL);
	};
	auto createImage = [&](VkFormat format, VkImageUsageFlags usage, VkImage* pImage, VkDeviceMemory* pMemory) -> bool
	{
		VkImageCreateInfo imageInfo = {};
		imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		imageInfo.imageType = VK_IMAGE_TYPE_2D;
		imageInfo.extent.width = createInfo.ulWidth;
		imageInfo.extent.height = createInfo.ulHeight;
		imageInfo.extent.depth = 1;
		imageInfo.mipLevels = 1;
		imageInfo.arrayLayers = 1;
		imageInfo.format = format;
		imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
		imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		imageInfo.usage = usage;
		imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
		imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateImage(m_device, &imageInfo, NULL, pImage) != VK_SUCCESS) return false;
		VkMemoryRequirements requirements = {};
		vkGetImageMemoryRequirements(m_device, *pImage, &requirements);
		uint32_t memoryType = 0;
		VkMemoryPropertyFlags memoryFlags = 0;
		if (!FindMemoryType(requirements.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
			&memoryType, &memoryFlags)) return false;
		VkMemoryAllocateInfo allocation = {};
		allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation.allocationSize = requirements.size;
		allocation.memoryTypeIndex = memoryType;
		return vkAllocateMemory(m_device, &allocation, NULL, pMemory) == VK_SUCCESS &&
			vkBindImageMemory(m_device, *pImage, *pMemory, 0) == VK_SUCCESS;
	};
	const VkFormat targetColorFormat = createInfo.eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		VK_FORMAT_R32_SFLOAT : m_swapChainFormat;
	if (!createInfo.bDepthOnly &&
		!createImage(targetColorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, &image, &memory))
	{
		cleanup();
		return false;
	}
	VkFormatProperties depthProperties = {};
	vkGetPhysicalDeviceFormatProperties(m_physicalDevice, m_depthFormat, &depthProperties);
	if ((depthProperties.optimalTilingFeatures & (VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) !=
		(VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) ||
		!createImage(m_depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, &depthImage, &depthMemory))
	{
		cleanup();
		return false;
	}
	VkImageViewCreateInfo viewInfo = {};
	viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	viewInfo.format = targetColorFormat;
	viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	viewInfo.subresourceRange.levelCount = 1;
	viewInfo.subresourceRange.layerCount = 1;
	viewInfo.image = image;
	if (!createInfo.bDepthOnly && vkCreateImageView(m_device, &viewInfo, NULL, &view) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkImageViewCreateInfo depthInfo = {};
	depthInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	depthInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	depthInfo.format = m_depthFormat;
	depthInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
	if (m_depthFormat == VK_FORMAT_D24_UNORM_S8_UINT || m_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT)
		depthInfo.subresourceRange.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
	depthInfo.subresourceRange.levelCount = 1;
	depthInfo.subresourceRange.layerCount = 1;
	depthInfo.image = depthImage;
	if (vkCreateImageView(m_device, &depthInfo, NULL, &depthView) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	depthInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
	if (vkCreateImageView(m_device, &depthInfo, NULL, &depthSampleView) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkFramebufferCreateInfo framebufferInfo = {};
	framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	framebufferInfo.renderPass = createInfo.bDepthOnly ? m_depthTargetRenderPass :
		(createInfo.eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ? m_floatTargetRenderPass : m_targetRenderPass);
	VkImageView attachments[] = { view, depthView };
	framebufferInfo.attachmentCount = createInfo.bDepthOnly ? 1 : 2;
	framebufferInfo.pAttachments = createInfo.bDepthOnly ? &depthView : attachments;
	framebufferInfo.width = createInfo.ulWidth;
	framebufferInfo.height = createInfo.ulHeight;
	framebufferInfo.layers = 1;
	if (vkCreateFramebuffer(m_device, &framebufferInfo, NULL, &framebuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	TextureResource& texture = m_textures[index];
	if (texture.generation == 0) texture.generation = 1;
	texture.image = image;
	texture.memory = memory;
	texture.view = view;
	texture.depthImage = depthImage;
	texture.depthMemory = depthMemory;
	texture.depthView = depthView;
	texture.depthSampleView = depthSampleView;
	texture.framebuffer = framebuffer;
	texture.width = createInfo.ulWidth;
	texture.height = createInfo.ulHeight;
	texture.mipLevels = 1;
	texture.format = m_swapChainFormat;
	texture.colorFormat = targetColorFormat;
	texture.renderTarget = true;
	texture.depthOnly = createInfo.bDepthOnly != 0;
	texture.initialized = false;
	pHandle->ulIndex = index;
	pHandle->ulGeneration = texture.generation;
	pHandle->eBackend = RENDERER_BACKEND_VULKAN;
	return true;
}

bool VulkanDevice::BeginSurfaceRenderPass(bool clear, float red, float green, float blue, float alpha)
{
	if (m_commandBuffers[m_frameIndex] == VK_NULL_HANDLE || m_swapChainImageIndex >= m_framebuffers.size() ||
		(clear ? m_renderPass == VK_NULL_HANDLE : m_loadRenderPass == VK_NULL_HANDLE)) return false;
	VkClearValue clearValues[2] = {};
	clearValues[0].color.float32[0] = red;
	clearValues[0].color.float32[1] = green;
	clearValues[0].color.float32[2] = blue;
	clearValues[0].color.float32[3] = alpha;
	clearValues[1].depthStencil.depth = 1.0f;
	VkRenderPassBeginInfo passInfo = {};
	passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	passInfo.renderPass = clear ? m_renderPass : m_loadRenderPass;
	passInfo.framebuffer = m_framebuffers[m_swapChainImageIndex];
	passInfo.renderArea.extent = m_swapChainExtent;
	passInfo.clearValueCount = 2;
	passInfo.pClearValues = clearValues;
	vkCmdBeginRenderPass(m_commandBuffers[m_frameIndex], &passInfo, VK_SUBPASS_CONTENTS_INLINE);
	VkViewport viewport = {};
	viewport.width = static_cast<float>(m_swapChainExtent.width);
	viewport.height = static_cast<float>(m_swapChainExtent.height);
	viewport.minDepth = 0.0f;
	viewport.maxDepth = 1.0f;
	VkRect2D scissor = {};
	scissor.extent = m_swapChainExtent;
	vkCmdSetViewport(m_commandBuffers[m_frameIndex], 0, 1, &viewport);
	vkCmdSetScissor(m_commandBuffers[m_frameIndex], 0, 1, &scissor);
	m_renderPassOpen = true;
	return true;
}

bool VulkanDevice::BeginTargetRenderPass(int textureIndex, float red, float green, float blue, float alpha)
{
	if (textureIndex < 0 || static_cast<size_t>(textureIndex) >= m_textures.size()) return false;
	TextureResource& texture = m_textures[textureIndex];
	if (!texture.renderTarget || texture.framebuffer == VK_NULL_HANDLE) return false;
	VkClearValue clearValues[2] = {};
	clearValues[0].color.float32[0] = red;
	clearValues[0].color.float32[1] = green;
	clearValues[0].color.float32[2] = blue;
	clearValues[0].color.float32[3] = alpha;
	clearValues[1].depthStencil.depth = 1.0f;
	VkClearValue depthClear = {};
	depthClear.depthStencil.depth = 1.0f;
	VkRenderPassBeginInfo passInfo = {};
	passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	passInfo.renderPass = texture.depthOnly ? m_depthTargetRenderPass :
		(texture.colorFormat == VK_FORMAT_R32_SFLOAT ? m_floatTargetRenderPass : m_targetRenderPass);
	passInfo.framebuffer = texture.framebuffer;
	passInfo.renderArea.extent.width = texture.width;
	passInfo.renderArea.extent.height = texture.height;
	passInfo.clearValueCount = texture.depthOnly ? 1 : 2;
	passInfo.pClearValues = texture.depthOnly ? &depthClear : clearValues;
	vkCmdBeginRenderPass(m_commandBuffers[m_frameIndex], &passInfo, VK_SUBPASS_CONTENTS_INLINE);
	VkViewport viewport = {};
	viewport.width = static_cast<float>(texture.width);
	viewport.height = static_cast<float>(texture.height);
	viewport.minDepth = 0.0f;
	viewport.maxDepth = 1.0f;
	VkRect2D scissor = {};
	scissor.extent = passInfo.renderArea.extent;
	vkCmdSetViewport(m_commandBuffers[m_frameIndex], 0, 1, &viewport);
	vkCmdSetScissor(m_commandBuffers[m_frameIndex], 0, 1, &scissor);
	m_renderPassOpen = true;
	return true;
}

bool VulkanDevice::SetRenderTarget(RendererTextureHandle handle, float red, float green, float blue, float alpha)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || !m_renderPassOpen || index < 0 || !m_textures[index].renderTarget || index == m_activeRenderTarget)
		return false;
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
		if (m_boundTextures[slot] == index) return false;
	vkCmdEndRenderPass(m_commandBuffers[m_frameIndex]);
	m_renderPassOpen = false;
	if (m_activeRenderTarget >= 0) m_textures[m_activeRenderTarget].initialized = true;
	if (!BeginTargetRenderPass(index, red, green, blue, alpha)) return false;
	m_activeRenderTarget = index;
	return true;
}

bool VulkanDevice::SetDefaultRenderTarget()
{
	if (!m_frameOpen || !m_renderPassOpen) return false;
	if (m_activeRenderTarget < 0) return true;
	vkCmdEndRenderPass(m_commandBuffers[m_frameIndex]);
	m_renderPassOpen = false;
	m_textures[m_activeRenderTarget].initialized = true;
	m_activeRenderTarget = -1;
	return BeginSurfaceRenderPass(false, 0.0f, 0.0f, 0.0f, 1.0f);
}

bool VulkanDevice::ClearRenderTargetRegion(RendererTextureHandle handle, const RendererScissorRect& rect,
	float red, float green, float blue, float alpha, float depth)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || !m_renderPassOpen || m_commandBuffers[m_frameIndex] == VK_NULL_HANDLE ||
		index < 0 || index != m_activeRenderTarget || !m_textures[index].renderTarget || depth != depth || depth < 0.0f || depth > 1.0f) return false;
	const TextureResource& target = m_textures[index];
	const int64_t right = static_cast<int64_t>(rect.lX) + rect.ulWidth;
	const int64_t bottom = static_cast<int64_t>(rect.lY) + rect.ulHeight;
	const int64_t leftClipped = rect.lX < 0 ? 0 : (rect.lX > static_cast<int64_t>(target.width) ? target.width : rect.lX);
	const int64_t topClipped = rect.lY < 0 ? 0 : (rect.lY > static_cast<int64_t>(target.height) ? target.height : rect.lY);
	int64_t rightClipped = right < 0 ? 0 : (right > static_cast<int64_t>(target.width) ? target.width : right);
	int64_t bottomClipped = bottom < 0 ? 0 : (bottom > static_cast<int64_t>(target.height) ? target.height : bottom);
	if (rightClipped < leftClipped) rightClipped = leftClipped;
	if (bottomClipped < topClipped) bottomClipped = topClipped;
	if (rightClipped == leftClipped || bottomClipped == topClipped) return true;
	VkClearAttachment attachments[2] = {};
	uint32_t attachmentCount = 0;
	if (!target.depthOnly)
	{
		attachments[attachmentCount].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		attachments[attachmentCount].colorAttachment = 0;
		attachments[attachmentCount].clearValue.color.float32[0] = red;
		attachments[attachmentCount].clearValue.color.float32[1] = green;
		attachments[attachmentCount].clearValue.color.float32[2] = blue;
		attachments[attachmentCount].clearValue.color.float32[3] = alpha;
		++attachmentCount;
	}
	attachments[attachmentCount].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
	if (m_depthFormat == VK_FORMAT_D24_UNORM_S8_UINT || m_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT)
		attachments[attachmentCount].aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
	attachments[attachmentCount].clearValue.depthStencil.depth = depth;
	++attachmentCount;
	VkClearRect clearRect = {};
	clearRect.rect.offset.x = static_cast<int32_t>(leftClipped);
	clearRect.rect.offset.y = static_cast<int32_t>(topClipped);
	clearRect.rect.extent.width = static_cast<uint32_t>(rightClipped - leftClipped);
	clearRect.rect.extent.height = static_cast<uint32_t>(bottomClipped - topClipped);
	clearRect.baseArrayLayer = 0;
	clearRect.layerCount = 1;
	vkCmdClearAttachments(m_commandBuffers[m_frameIndex], attachmentCount, attachments, 1, &clearRect);
	return true;
}

bool VulkanDevice::UpdateTexture(RendererTextureHandle handle, const void* pData, uint64_t ullDataSizeBytes)
{
	const int index = FindTexture(handle);
	if (index < 0 || m_textures[index].renderTarget || pData == NULL || m_frameOpen || m_commandPool == VK_NULL_HANDLE) return false;
	TextureResource& texture = m_textures[index];
	const uint64_t sourceSize = static_cast<uint64_t>(texture.width) * texture.height * 4;
	if (ullDataSizeBytes < sourceSize || sourceSize > std::numeric_limits<size_t>::max() ||
		vkQueueWaitIdle(m_graphicsQueue) != VK_SUCCESS) return false;
	std::vector<std::vector<unsigned char> > mipData;
	if (!RendererBuildRgba8MipChain(pData, texture.width, texture.height, texture.mipLevels, &mipData)) return false;
	std::vector<VkDeviceSize> mipOffsets(texture.mipLevels);
	VkDeviceSize stagingSize = 0;
	for (uint32_t mip = 0; mip < texture.mipLevels; ++mip)
	{
		mipOffsets[mip] = stagingSize;
		if (mipData[mip].size() > std::numeric_limits<VkDeviceSize>::max() - stagingSize) return false;
		stagingSize += mipData[mip].size();
	}

	VkBuffer stagingBuffer = VK_NULL_HANDLE;
	VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
	VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
	void* mappedData = NULL;
	bool memoryMapped = false;
	auto cleanup = [&]()
	{
		if (memoryMapped) vkUnmapMemory(m_device, stagingMemory);
		if (commandBuffer != VK_NULL_HANDLE) vkFreeCommandBuffers(m_device, m_commandPool, 1, &commandBuffer);
		if (stagingBuffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, stagingBuffer, NULL);
		if (stagingMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, stagingMemory, NULL);
	};
	VkBufferCreateInfo stagingInfo = {};
	stagingInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	stagingInfo.size = stagingSize;
	stagingInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	stagingInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(m_device, &stagingInfo, NULL, &stagingBuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkMemoryRequirements stagingRequirements = {};
	vkGetBufferMemoryRequirements(m_device, stagingBuffer, &stagingRequirements);
	uint32_t memoryType = 0;
	VkMemoryPropertyFlags stagingFlags = 0;
	if (!FindMemoryType(stagingRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &memoryType, &stagingFlags))
	{
		cleanup();
		return false;
	}
	VkMemoryAllocateInfo allocation = {};
	allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	allocation.allocationSize = stagingRequirements.size;
	allocation.memoryTypeIndex = memoryType;
	if (vkAllocateMemory(m_device, &allocation, NULL, &stagingMemory) != VK_SUCCESS ||
		vkBindBufferMemory(m_device, stagingBuffer, stagingMemory, 0) != VK_SUCCESS ||
		vkMapMemory(m_device, stagingMemory, 0, VK_WHOLE_SIZE, 0, &mappedData) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	memoryMapped = true;
	for (uint32_t mip = 0; mip < texture.mipLevels; ++mip)
		std::memcpy(static_cast<unsigned char*>(mappedData) + mipOffsets[mip], &mipData[mip][0], mipData[mip].size());
	if ((stagingFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0)
	{
		VkMappedMemoryRange range = {};
		range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
		range.memory = stagingMemory;
		range.size = VK_WHOLE_SIZE;
		if (vkFlushMappedMemoryRanges(m_device, 1, &range) != VK_SUCCESS)
		{
			cleanup();
			return false;
		}
	}
	vkUnmapMemory(m_device, stagingMemory);
	memoryMapped = false;

	VkCommandBufferAllocateInfo commandAllocation = {};
	commandAllocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	commandAllocation.commandPool = m_commandPool;
	commandAllocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	commandAllocation.commandBufferCount = 1;
	if (vkAllocateCommandBuffers(m_device, &commandAllocation, &commandBuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkCommandBufferBeginInfo beginInfo = {};
	beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkImageMemoryBarrier toTransfer = {};
	toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	toTransfer.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
	toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	toTransfer.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	toTransfer.image = texture.image;
	toTransfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	toTransfer.subresourceRange.levelCount = texture.mipLevels;
	toTransfer.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, NULL, 0, NULL, 1, &toTransfer);
	std::vector<VkBufferImageCopy> copyRegions(texture.mipLevels);
	uint32_t mipWidth = texture.width;
	uint32_t mipHeight = texture.height;
	for (uint32_t mip = 0; mip < texture.mipLevels; ++mip)
	{
		copyRegions[mip].bufferOffset = mipOffsets[mip];
		copyRegions[mip].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		copyRegions[mip].imageSubresource.mipLevel = mip;
		copyRegions[mip].imageSubresource.layerCount = 1;
		copyRegions[mip].imageExtent.width = mipWidth;
		copyRegions[mip].imageExtent.height = mipHeight;
		copyRegions[mip].imageExtent.depth = 1;
		mipWidth = mipWidth > 1 ? mipWidth / 2 : 1;
		mipHeight = mipHeight > 1 ? mipHeight / 2 : 1;
	}
	vkCmdCopyBufferToImage(commandBuffer, stagingBuffer, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		texture.mipLevels, &copyRegions[0]);
	VkImageMemoryBarrier toShader = toTransfer;
	toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0, 0, NULL, 0, NULL, 1, &toShader);
	if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
	{
		cleanup();
		return false;
	}
	VkSubmitInfo submit = {};
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &commandBuffer;
	const bool submitted = vkQueueSubmit(m_graphicsQueue, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS;
	const bool completed = submitted && vkQueueWaitIdle(m_graphicsQueue) == VK_SUCCESS;
	cleanup();
	return completed;
}

int VulkanDevice::FindTexture(RendererTextureHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_VULKAN || handle.ulIndex >= m_textures.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const TextureResource& texture = m_textures[handle.ulIndex];
	if ((texture.image == VK_NULL_HANDLE && texture.depthImage == VK_NULL_HANDLE) || texture.generation != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
}

void VulkanDevice::DestroyTexture(RendererTextureHandle handle)
{
	if (m_frameOpen) return;
	const int index = FindTexture(handle);
	if (index < 0 || vkDeviceWaitIdle(m_device) != VK_SUCCESS || !ResetDrawDescriptorPools()) return;
	TextureResource& texture = m_textures[index];
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
	{
		if (m_boundTextures[slot] == index) m_boundTextures[slot] = -1;
	}
	if (texture.view != VK_NULL_HANDLE) vkDestroyImageView(m_device, texture.view, NULL);
	if (texture.framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(m_device, texture.framebuffer, NULL);
	if (texture.depthView != VK_NULL_HANDLE) vkDestroyImageView(m_device, texture.depthView, NULL);
	if (texture.depthSampleView != VK_NULL_HANDLE) vkDestroyImageView(m_device, texture.depthSampleView, NULL);
	if (texture.depthImage != VK_NULL_HANDLE) vkDestroyImage(m_device, texture.depthImage, NULL);
	if (texture.depthMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, texture.depthMemory, NULL);
	if (texture.image != VK_NULL_HANDLE) vkDestroyImage(m_device, texture.image, NULL);
	if (texture.memory != VK_NULL_HANDLE) vkFreeMemory(m_device, texture.memory, NULL);
	texture.view = VK_NULL_HANDLE;
	texture.image = VK_NULL_HANDLE;
	texture.memory = VK_NULL_HANDLE;
	texture.depthImage = VK_NULL_HANDLE;
	texture.depthMemory = VK_NULL_HANDLE;
	texture.depthView = VK_NULL_HANDLE;
	texture.depthSampleView = VK_NULL_HANDLE;
	texture.framebuffer = VK_NULL_HANDLE;
	texture.renderTarget = false;
	texture.initialized = false;
	texture.depthOnly = false;
	texture.width = 0;
	texture.height = 0;
	texture.mipLevels = 0;
	texture.colorFormat = VK_FORMAT_UNDEFINED;
	texture.format = VK_FORMAT_UNDEFINED;
	++texture.generation;
	if (texture.generation == 0) texture.generation = 1;
}

int VulkanDevice::FindBuffer(RendererBufferHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_VULKAN || handle.ulIndex >= m_buffers.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const BufferResource& buffer = m_buffers[handle.ulIndex];
	if (buffer.buffer == VK_NULL_HANDLE || buffer.generation != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
}

VkBuffer VulkanDevice::GetBufferResource(const BufferResource& buffer) const
{
	if ((buffer.usageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && m_frameIndex != 0)
		return buffer.secondFrameBuffer;
	return buffer.buffer;
}

VkDeviceMemory VulkanDevice::GetBufferMemory(const BufferResource& buffer) const
{
	if ((buffer.usageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && m_frameIndex != 0)
		return buffer.secondFrameMemory;
	return buffer.memory;
}

VkMemoryPropertyFlags VulkanDevice::GetBufferMemoryFlags(const BufferResource& buffer) const
{
	if ((buffer.usageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && m_frameIndex != 0)
		return buffer.secondFrameMemoryFlags;
	return buffer.memoryFlags;
}

bool VulkanDevice::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags requiredFlags,
	VkMemoryPropertyFlags preferredFlags, uint32_t* pMemoryType, VkMemoryPropertyFlags* pSelectedFlags) const
{
	if (pMemoryType == NULL || pSelectedFlags == NULL) return false;
	int fallback = -1;
	for (uint32_t i = 0; i < m_memoryProperties.memoryTypeCount; ++i)
	{
		if ((typeFilter & (static_cast<uint32_t>(1) << i)) == 0) continue;
		const VkMemoryPropertyFlags flags = m_memoryProperties.memoryTypes[i].propertyFlags;
		if ((flags & requiredFlags) != requiredFlags) continue;
		if ((flags & preferredFlags) == preferredFlags)
		{
			*pMemoryType = i;
			*pSelectedFlags = flags;
			return true;
		}
		if (fallback < 0) fallback = static_cast<int>(i);
	}
	if (fallback < 0) return false;
	*pMemoryType = static_cast<uint32_t>(fallback);
	*pSelectedFlags = m_memoryProperties.memoryTypes[fallback].propertyFlags;
	return true;
}

bool VulkanDevice::SelectPhysicalDevice()
{
	uint32_t deviceCount = 0;
	if (vkEnumeratePhysicalDevices(m_instance, &deviceCount, NULL) != VK_SUCCESS || deviceCount == 0) return false;
	std::vector<VkPhysicalDevice> devices(deviceCount);
	if (vkEnumeratePhysicalDevices(m_instance, &deviceCount, devices.data()) != VK_SUCCESS) return false;

	const char* requiredExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
	for (size_t deviceIndex = 0; deviceIndex < devices.size(); ++deviceIndex)
	{
		uint32_t extensionCount = 0;
		if (vkEnumerateDeviceExtensionProperties(devices[deviceIndex], NULL, &extensionCount, NULL) != VK_SUCCESS) continue;
		std::vector<VkExtensionProperties> extensions(extensionCount);
		if (vkEnumerateDeviceExtensionProperties(devices[deviceIndex], NULL, &extensionCount, extensions.data()) != VK_SUCCESS) continue;
		bool hasSwapChain = false;
		for (size_t extensionIndex = 0; extensionIndex < extensions.size(); ++extensionIndex)
		{
			if (std::strcmp(extensions[extensionIndex].extensionName, requiredExtension) == 0)
			{
				hasSwapChain = true;
				break;
			}
		}
		if (!hasSwapChain) continue;

		uint32_t queueCount = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(devices[deviceIndex], &queueCount, NULL);
		std::vector<VkQueueFamilyProperties> queues(queueCount);
		vkGetPhysicalDeviceQueueFamilyProperties(devices[deviceIndex], &queueCount, queues.data());
		uint32_t graphicsFamily = UINT32_MAX;
		uint32_t presentFamily = UINT32_MAX;
		for (uint32_t queueIndex = 0; queueIndex < queueCount; ++queueIndex)
		{
			VkBool32 canPresent = VK_FALSE;
			if (vkGetPhysicalDeviceSurfaceSupportKHR(devices[deviceIndex], queueIndex, m_surface, &canPresent) != VK_SUCCESS) continue;
			if (queues[queueIndex].queueCount > 0 && (queues[queueIndex].queueFlags & VK_QUEUE_GRAPHICS_BIT)) graphicsFamily = queueIndex;
			if (queues[queueIndex].queueCount > 0 && canPresent) presentFamily = queueIndex;
		}
		if (graphicsFamily == UINT32_MAX || presentFamily == UINT32_MAX) continue;

		uint32_t formatCount = 0;
		uint32_t presentModeCount = 0;
		if (vkGetPhysicalDeviceSurfaceFormatsKHR(devices[deviceIndex], m_surface, &formatCount, NULL) != VK_SUCCESS || formatCount == 0) continue;
		if (vkGetPhysicalDeviceSurfacePresentModesKHR(devices[deviceIndex], m_surface, &presentModeCount, NULL) != VK_SUCCESS || presentModeCount == 0) continue;

		VkPhysicalDeviceProperties deviceProperties = {};
		vkGetPhysicalDeviceProperties(devices[deviceIndex], &deviceProperties);

		m_physicalDevice = devices[deviceIndex];
		m_graphicsQueueFamily = graphicsFamily;
		m_presentQueueFamily = presentFamily;
		m_computeSupported = (queues[graphicsFamily].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
		m_physicalDeviceProperties = deviceProperties;
		vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &m_memoryProperties);
		return true;
	}
	return false;
}

bool VulkanDevice::CreateLogicalDevice()
{
	const float queuePriority = 1.0f;
	std::vector<uint32_t> families;
	families.push_back(m_graphicsQueueFamily);
	if (m_presentQueueFamily != m_graphicsQueueFamily) families.push_back(m_presentQueueFamily);
	std::vector<VkDeviceQueueCreateInfo> queues(families.size());
	for (size_t i = 0; i < families.size(); ++i)
	{
		queues[i] = {};
		queues[i].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
		queues[i].queueFamilyIndex = families[i];
		queues[i].queueCount = 1;
		queues[i].pQueuePriorities = &queuePriority;
	}
	VkPhysicalDeviceFeatures features = {};
	VkDeviceCreateInfo deviceInfo = {};
	deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	deviceInfo.queueCreateInfoCount = static_cast<uint32_t>(queues.size());
	deviceInfo.pQueueCreateInfos = queues.data();
	deviceInfo.pEnabledFeatures = &features;
	const char* extensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
	deviceInfo.enabledExtensionCount = 1;
	deviceInfo.ppEnabledExtensionNames = extensions;
	if (vkCreateDevice(m_physicalDevice, &deviceInfo, NULL, &m_device) != VK_SUCCESS) return false;
	vkGetDeviceQueue(m_device, m_graphicsQueueFamily, 0, &m_graphicsQueue);
	vkGetDeviceQueue(m_device, m_presentQueueFamily, 0, &m_presentQueue);
	return true;
}

bool VulkanDevice::CreateTextureBindingResources()
{
	VkDescriptorSetLayoutBinding bindings[RENDERER_TEXTURE_SLOT_COUNT + 1] = {};
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		bindings[i].binding = i;
		bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[i].descriptorCount = 1;
		bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	}
	VkDescriptorSetLayoutBinding& uniformBinding = bindings[RENDERER_TEXTURE_SLOT_COUNT];
	uniformBinding.binding = RENDERER_TEXTURE_SLOT_COUNT;
	uniformBinding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	uniformBinding.descriptorCount = 1;
	uniformBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutCreateInfo layoutInfo = {};
	layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	layoutInfo.bindingCount = RENDERER_TEXTURE_SLOT_COUNT + 1;
	layoutInfo.pBindings = bindings;
	if (vkCreateDescriptorSetLayout(m_device, &layoutInfo, NULL, &m_resourceSetLayout) != VK_SUCCESS) return false;
	for (uint32_t filter = 0; filter < 2; ++filter)
	{
		for (uint32_t address = 0; address < 2; ++address)
		{
			VkSamplerCreateInfo samplerInfo = {};
			samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
			samplerInfo.magFilter = filter == RENDERER_TEXTURE_FILTER_POINT ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
			samplerInfo.minFilter = filter == RENDERER_TEXTURE_FILTER_POINT ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
			samplerInfo.mipmapMode = filter == RENDERER_TEXTURE_FILTER_POINT ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
			const VkSamplerAddressMode addressMode = address == RENDERER_TEXTURE_ADDRESS_WRAP ?
				VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
			samplerInfo.addressModeU = addressMode;
			samplerInfo.addressModeV = addressMode;
			samplerInfo.addressModeW = addressMode;
			samplerInfo.maxAnisotropy = 1.0f;
			samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
			samplerInfo.minLod = 0.0f;
			samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
			samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_WHITE;
			const uint32_t samplerIndex = filter * 2 + address;
			if (vkCreateSampler(m_device, &samplerInfo, NULL, &m_textureSamplers[samplerIndex]) != VK_SUCCESS) return false;
		}
	}
	return true;
}

bool VulkanDevice::AllocateDrawDescriptorSet(VkDescriptorSet* pSet)
{
	if (pSet == NULL || !m_frameOpen || m_frameIndex >= kFrameCount || m_resourceSetLayout == VK_NULL_HANDLE) return false;
	std::vector<VkDescriptorPool>& pools = m_drawDescriptorPools[m_frameIndex];
	for (;;)
	{
		if (m_drawDescriptorPoolIndex[m_frameIndex] >= pools.size())
		{
			VkDescriptorPoolSize sizes[2] = {};
			sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			sizes[0].descriptorCount = RENDERER_TEXTURE_SLOT_COUNT * kDrawDescriptorSetsPerPool;
			sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			sizes[1].descriptorCount = kDrawDescriptorSetsPerPool;
			VkDescriptorPoolCreateInfo poolInfo = {};
			poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
			poolInfo.maxSets = kDrawDescriptorSetsPerPool;
			poolInfo.poolSizeCount = 2;
			poolInfo.pPoolSizes = sizes;
			VkDescriptorPool pool = VK_NULL_HANDLE;
			if (vkCreateDescriptorPool(m_device, &poolInfo, NULL, &pool) != VK_SUCCESS) return false;
			pools.push_back(pool);
		}
		VkDescriptorSetAllocateInfo allocation = {};
		allocation.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		allocation.descriptorPool = pools[m_drawDescriptorPoolIndex[m_frameIndex]];
		allocation.descriptorSetCount = 1;
		allocation.pSetLayouts = &m_resourceSetLayout;
		const VkResult result = vkAllocateDescriptorSets(m_device, &allocation, pSet);
		if (result == VK_SUCCESS) return true;
		if (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL) return false;
		++m_drawDescriptorPoolIndex[m_frameIndex];
	}
}

bool VulkanDevice::ResetDrawDescriptorPools()
{
	for (unsigned int frame = 0; frame < kFrameCount; ++frame)
	{
		for (size_t i = 0; i < m_drawDescriptorPools[frame].size(); ++i)
		{
			if (vkResetDescriptorPool(m_device, m_drawDescriptorPools[frame][i], 0) != VK_SUCCESS) return false;
		}
		m_drawDescriptorPoolIndex[frame] = 0;
	}
	return true;
}

bool VulkanDevice::CreateSwapChain()
{
	VkSurfaceCapabilitiesKHR surfaceCapabilities = {};
	if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &surfaceCapabilities) != VK_SUCCESS) return false;
	if ((surfaceCapabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) return false;
	m_surfaceReadbackSupported = (surfaceCapabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
	uint32_t formatCount = 0;
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &formatCount, NULL) != VK_SUCCESS || formatCount == 0) return false;
	std::vector<VkSurfaceFormatKHR> formats(formatCount);
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &formatCount, formats.data()) != VK_SUCCESS) return false;
	VkSurfaceFormatKHR selectedFormat = formats[0];
	if (formats.size() == 1 && formats[0].format == VK_FORMAT_UNDEFINED)
	{
		selectedFormat.format = m_swapChainFormat != VK_FORMAT_UNDEFINED ? m_swapChainFormat : VK_FORMAT_B8G8R8A8_UNORM;
		selectedFormat.colorSpace = formats[0].colorSpace;
	}
	else
	{
		bool foundPrevious = false;
		if (m_swapChainFormat != VK_FORMAT_UNDEFINED)
		{
			for (size_t i = 0; i < formats.size(); ++i)
			{
				if (formats[i].format == m_swapChainFormat)
				{
					selectedFormat = formats[i];
					foundPrevious = true;
					break;
				}
			}
		}
		if (!foundPrevious)
		{
			for (size_t i = 0; i < formats.size(); ++i)
			{
				if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM && formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
				{
					selectedFormat = formats[i];
					break;
				}
			}
		}
	}

	VkExtent2D extent = surfaceCapabilities.currentExtent;
	if (extent.width == UINT32_MAX)
	{
		if (m_width == 0 || m_height == 0) return false;
		extent.width = std::max(surfaceCapabilities.minImageExtent.width,
			std::min(surfaceCapabilities.maxImageExtent.width, m_width));
		extent.height = std::max(surfaceCapabilities.minImageExtent.height,
			std::min(surfaceCapabilities.maxImageExtent.height, m_height));
	}
	if (extent.width == 0 || extent.height == 0) return false;
	uint32_t imageCount = surfaceCapabilities.minImageCount + 1;
	if (surfaceCapabilities.maxImageCount > 0 && imageCount > surfaceCapabilities.maxImageCount) imageCount = surfaceCapabilities.maxImageCount;
	VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
	bool hasCompositeAlpha = false;
	const VkCompositeAlphaFlagBitsKHR alphaOptions[] = {
		VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
		VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
		VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
		VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
	};
	for (size_t i = 0; i < sizeof(alphaOptions) / sizeof(alphaOptions[0]); ++i)
	{
		if (surfaceCapabilities.supportedCompositeAlpha & alphaOptions[i])
		{
			compositeAlpha = alphaOptions[i];
			hasCompositeAlpha = true;
			break;
		}
	}
	if (!hasCompositeAlpha) return false;
	const uint32_t queueFamilies[] = { m_graphicsQueueFamily, m_presentQueueFamily };
	VkSwapchainCreateInfoKHR swapChainInfo = {};
	swapChainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
	swapChainInfo.surface = m_surface;
	swapChainInfo.minImageCount = imageCount;
	swapChainInfo.imageFormat = selectedFormat.format;
	swapChainInfo.imageColorSpace = selectedFormat.colorSpace;
	swapChainInfo.imageExtent = extent;
	swapChainInfo.imageArrayLayers = 1;
	swapChainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
		(m_surfaceReadbackSupported ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
	if (m_graphicsQueueFamily != m_presentQueueFamily)
	{
		swapChainInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
		swapChainInfo.queueFamilyIndexCount = 2;
		swapChainInfo.pQueueFamilyIndices = queueFamilies;
	}
	else
	{
		swapChainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
	}
	swapChainInfo.preTransform = surfaceCapabilities.currentTransform;
	swapChainInfo.compositeAlpha = compositeAlpha;
	swapChainInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
	swapChainInfo.clipped = VK_TRUE;
	if (vkCreateSwapchainKHR(m_device, &swapChainInfo, NULL, &m_swapChain) != VK_SUCCESS) return false;
	m_swapChainFormat = selectedFormat.format;
	m_swapChainExtent = extent;
	if (vkGetSwapchainImagesKHR(m_device, m_swapChain, &imageCount, NULL) != VK_SUCCESS || imageCount == 0) return false;
	m_swapChainImages.resize(imageCount);
	if (vkGetSwapchainImagesKHR(m_device, m_swapChain, &imageCount, m_swapChainImages.data()) != VK_SUCCESS) return false;
	m_swapChainImageViews.resize(imageCount, VK_NULL_HANDLE);
	for (uint32_t i = 0; i < imageCount; ++i)
	{
		VkImageViewCreateInfo viewInfo = {};
		viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		viewInfo.image = m_swapChainImages[i];
		viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		viewInfo.format = m_swapChainFormat;
		viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
		viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
		viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
		viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
		viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		viewInfo.subresourceRange.baseMipLevel = 0;
		viewInfo.subresourceRange.levelCount = 1;
		viewInfo.subresourceRange.baseArrayLayer = 0;
		viewInfo.subresourceRange.layerCount = 1;
		if (vkCreateImageView(m_device, &viewInfo, NULL, &m_swapChainImageViews[i]) != VK_SUCCESS) return false;
	}

	const VkFormat depthCandidates[] = { VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT,
		VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM };
	m_depthFormat = VK_FORMAT_UNDEFINED;
	for (size_t i = 0; i < sizeof(depthCandidates) / sizeof(depthCandidates[0]); ++i)
	{
		VkFormatProperties properties = {};
		vkGetPhysicalDeviceFormatProperties(m_physicalDevice, depthCandidates[i], &properties);
		const VkFormatFeatureFlags requiredDepthFeatures = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
			VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
		if ((properties.optimalTilingFeatures & requiredDepthFeatures) == requiredDepthFeatures)
		{
			m_depthFormat = depthCandidates[i];
			break;
		}
	}
	if (m_depthFormat == VK_FORMAT_UNDEFINED) return false;
	m_depthImages.resize(imageCount, VK_NULL_HANDLE);
	m_depthMemories.resize(imageCount, VK_NULL_HANDLE);
	m_depthImageViews.resize(imageCount, VK_NULL_HANDLE);
	for (uint32_t i = 0; i < imageCount; ++i)
	{
		VkImageCreateInfo imageInfo = {};
		imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		imageInfo.imageType = VK_IMAGE_TYPE_2D;
		imageInfo.extent.width = m_swapChainExtent.width;
		imageInfo.extent.height = m_swapChainExtent.height;
		imageInfo.extent.depth = 1;
		imageInfo.mipLevels = 1;
		imageInfo.arrayLayers = 1;
		imageInfo.format = m_depthFormat;
		imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
		imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
		imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateImage(m_device, &imageInfo, NULL, &m_depthImages[i]) != VK_SUCCESS) return false;
		VkMemoryRequirements memoryRequirements = {};
		vkGetImageMemoryRequirements(m_device, m_depthImages[i], &memoryRequirements);
		uint32_t memoryType = 0;
		VkMemoryPropertyFlags memoryFlags = 0;
		if (!FindMemoryType(memoryRequirements.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
			&memoryType, &memoryFlags)) return false;
		VkMemoryAllocateInfo allocationInfo = {};
		allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocationInfo.allocationSize = memoryRequirements.size;
		allocationInfo.memoryTypeIndex = memoryType;
		if (vkAllocateMemory(m_device, &allocationInfo, NULL, &m_depthMemories[i]) != VK_SUCCESS ||
			vkBindImageMemory(m_device, m_depthImages[i], m_depthMemories[i], 0) != VK_SUCCESS) return false;
		VkImageViewCreateInfo depthViewInfo = {};
		depthViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		depthViewInfo.image = m_depthImages[i];
		depthViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		depthViewInfo.format = m_depthFormat;
		depthViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
		if (m_depthFormat == VK_FORMAT_D24_UNORM_S8_UINT || m_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT)
			depthViewInfo.subresourceRange.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
		depthViewInfo.subresourceRange.levelCount = 1;
		depthViewInfo.subresourceRange.layerCount = 1;
		if (vkCreateImageView(m_device, &depthViewInfo, NULL, &m_depthImageViews[i]) != VK_SUCCESS) return false;
	}

	VkAttachmentDescription attachments[2] = {};
	attachments[0].format = m_swapChainFormat;
	attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
	attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	attachments[1].format = m_depthFormat;
	attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
	attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkAttachmentReference colorReference = {};
	colorReference.attachment = 0;
	colorReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	VkAttachmentReference depthReference = {};
	depthReference.attachment = 1;
	depthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkSubpassDescription subpass = {};
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &colorReference;
	subpass.pDepthStencilAttachment = &depthReference;
	VkSubpassDependency dependency = {};
	dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
	dependency.dstSubpass = 0;
	dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
	dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
		VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	VkRenderPassCreateInfo renderPassInfo = {};
	renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	renderPassInfo.attachmentCount = 2;
	renderPassInfo.pAttachments = attachments;
	renderPassInfo.subpassCount = 1;
	renderPassInfo.pSubpasses = &subpass;
	renderPassInfo.dependencyCount = 1;
	renderPassInfo.pDependencies = &dependency;
	if (vkCreateRenderPass(m_device, &renderPassInfo, NULL, &m_renderPass) != VK_SUCCESS) return false;
	VkAttachmentDescription loadAttachments[2] = { attachments[0], attachments[1] };
	loadAttachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	loadAttachments[0].initialLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	loadAttachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	loadAttachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	loadAttachments[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	loadAttachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkRenderPassCreateInfo loadPassInfo = renderPassInfo;
	loadPassInfo.pAttachments = loadAttachments;
	VkSubpassDependency loadDependency = dependency;
	loadDependency.srcStageMask |= VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	loadDependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	loadDependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
		VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	loadPassInfo.pDependencies = &loadDependency;
	if (vkCreateRenderPass(m_device, &loadPassInfo, NULL, &m_loadRenderPass) != VK_SUCCESS) return false;
	VkAttachmentDescription targetAttachments[2] = { attachments[0], attachments[1] };
	targetAttachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	targetAttachments[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	targetAttachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	targetAttachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	VkRenderPassCreateInfo targetPassInfo = renderPassInfo;
	targetPassInfo.pAttachments = targetAttachments;
	VkSubpassDependency targetDependencies[2] = {};
	targetDependencies[0] = dependency;
	targetDependencies[0].srcStageMask |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	targetDependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
		VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	targetDependencies[0].dstAccessMask |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
	targetDependencies[1].srcSubpass = 0;
	targetDependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	targetDependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
		VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	targetDependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	targetDependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	targetDependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	targetPassInfo.dependencyCount = 2;
	targetPassInfo.pDependencies = targetDependencies;
	if (vkCreateRenderPass(m_device, &targetPassInfo, NULL, &m_targetRenderPass) != VK_SUCCESS) return false;
	VkAttachmentDescription floatTargetAttachments[2] = { targetAttachments[0], targetAttachments[1] };
	floatTargetAttachments[0].format = VK_FORMAT_R32_SFLOAT;
	VkRenderPassCreateInfo floatTargetPassInfo = targetPassInfo;
	floatTargetPassInfo.pAttachments = floatTargetAttachments;
	VkFormatProperties floatTargetProperties = {};
	vkGetPhysicalDeviceFormatProperties(m_physicalDevice, VK_FORMAT_R32_SFLOAT, &floatTargetProperties);
	const VkFormatFeatureFlags floatTargetFeatures = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
		VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
	if ((floatTargetProperties.optimalTilingFeatures & floatTargetFeatures) == floatTargetFeatures &&
		vkCreateRenderPass(m_device, &floatTargetPassInfo, NULL, &m_floatTargetRenderPass) != VK_SUCCESS) return false;
	VkAttachmentDescription depthTargetAttachment = targetAttachments[1];
	VkAttachmentReference depthTargetReference = {};
	depthTargetReference.attachment = 0;
	depthTargetReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkSubpassDescription depthTargetSubpass = {};
	depthTargetSubpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	depthTargetSubpass.pDepthStencilAttachment = &depthTargetReference;
	VkSubpassDependency depthTargetDependencies[2] = {};
	depthTargetDependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
	depthTargetDependencies[0].dstSubpass = 0;
	depthTargetDependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	depthTargetDependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	depthTargetDependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	depthTargetDependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	depthTargetDependencies[1].srcSubpass = 0;
	depthTargetDependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	depthTargetDependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	depthTargetDependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	depthTargetDependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	depthTargetDependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	VkRenderPassCreateInfo depthTargetPassInfo = {};
	depthTargetPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	depthTargetPassInfo.attachmentCount = 1;
	depthTargetPassInfo.pAttachments = &depthTargetAttachment;
	depthTargetPassInfo.subpassCount = 1;
	depthTargetPassInfo.pSubpasses = &depthTargetSubpass;
	depthTargetPassInfo.dependencyCount = 2;
	depthTargetPassInfo.pDependencies = depthTargetDependencies;
	if (vkCreateRenderPass(m_device, &depthTargetPassInfo, NULL, &m_depthTargetRenderPass) != VK_SUCCESS) return false;
	m_framebuffers.resize(imageCount, VK_NULL_HANDLE);
	for (uint32_t i = 0; i < imageCount; ++i)
	{
		VkFramebufferCreateInfo framebufferInfo = {};
		framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		framebufferInfo.renderPass = m_renderPass;
		VkImageView framebufferAttachments[] = { m_swapChainImageViews[i], m_depthImageViews[i] };
		framebufferInfo.attachmentCount = 2;
		framebufferInfo.pAttachments = framebufferAttachments;
		framebufferInfo.width = m_swapChainExtent.width;
		framebufferInfo.height = m_swapChainExtent.height;
		framebufferInfo.layers = 1;
		if (vkCreateFramebuffer(m_device, &framebufferInfo, NULL, &m_framebuffers[i]) != VK_SUCCESS) return false;
	}
	for (size_t i = 0; i < m_textures.size(); ++i)
	{
		TextureResource& texture = m_textures[i];
		if (!texture.renderTarget || texture.depthImage == VK_NULL_HANDLE) continue;
		if (!texture.depthOnly && texture.colorFormat != VK_FORMAT_R32_SFLOAT && texture.colorFormat != m_swapChainFormat) return false;
		VkFramebufferCreateInfo framebufferInfo = {};
		framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		framebufferInfo.renderPass = texture.depthOnly ? m_depthTargetRenderPass :
			(texture.colorFormat == VK_FORMAT_R32_SFLOAT ? m_floatTargetRenderPass : m_targetRenderPass);
		VkImageView framebufferAttachments[] = { texture.view, texture.depthView };
		framebufferInfo.attachmentCount = texture.depthOnly ? 1 : 2;
		framebufferInfo.pAttachments = texture.depthOnly ? &texture.depthView : framebufferAttachments;
		framebufferInfo.width = texture.width;
		framebufferInfo.height = texture.height;
		framebufferInfo.layers = 1;
		if (vkCreateFramebuffer(m_device, &framebufferInfo, NULL, &texture.framebuffer) != VK_SUCCESS) return false;
	}
	return true;
}

bool VulkanDevice::CreateFrameResources()
{
	VkCommandBufferAllocateInfo commandBufferInfo = {};
	commandBufferInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	commandBufferInfo.commandPool = m_commandPool;
	commandBufferInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	commandBufferInfo.commandBufferCount = kFrameCount;
	if (vkAllocateCommandBuffers(m_device, &commandBufferInfo, m_commandBuffers) != VK_SUCCESS) return false;
	m_commandBuffersAllocated = true;
	m_renderFinished.resize(m_swapChainImages.size(), VK_NULL_HANDLE);
	m_imagesInFlight.resize(m_swapChainImages.size(), VK_NULL_HANDLE);
	VkSemaphoreCreateInfo semaphoreInfo = {};
	semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
	VkFenceCreateInfo fenceInfo = {};
	fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		if (vkCreateSemaphore(m_device, &semaphoreInfo, NULL, &m_imageAvailable[i]) != VK_SUCCESS ||
			vkCreateFence(m_device, &fenceInfo, NULL, &m_inFlight[i]) != VK_SUCCESS)
		{
			return false;
		}
	}
	for (size_t i = 0; i < m_renderFinished.size(); ++i)
	{
		if (vkCreateSemaphore(m_device, &semaphoreInfo, NULL, &m_renderFinished[i]) != VK_SUCCESS) return false;
	}
	return true;
}

void VulkanDevice::DestroySwapChain()
{
	if (m_device == VK_NULL_HANDLE) return;
	for (size_t i = 0; i < m_textures.size(); ++i)
	{
		if (m_textures[i].framebuffer != VK_NULL_HANDLE)
		{
			vkDestroyFramebuffer(m_device, m_textures[i].framebuffer, NULL);
			m_textures[i].framebuffer = VK_NULL_HANDLE;
		}
	}
	for (size_t i = 0; i < m_framebuffers.size(); ++i)
	{
		if (m_framebuffers[i] != VK_NULL_HANDLE) vkDestroyFramebuffer(m_device, m_framebuffers[i], NULL);
	}
	m_framebuffers.clear();
	if (m_renderPass != VK_NULL_HANDLE)
	{
		vkDestroyRenderPass(m_device, m_renderPass, NULL);
		m_renderPass = VK_NULL_HANDLE;
	}
	if (m_loadRenderPass != VK_NULL_HANDLE)
	{
		vkDestroyRenderPass(m_device, m_loadRenderPass, NULL);
		m_loadRenderPass = VK_NULL_HANDLE;
	}
	if (m_targetRenderPass != VK_NULL_HANDLE)
	{
		vkDestroyRenderPass(m_device, m_targetRenderPass, NULL);
		m_targetRenderPass = VK_NULL_HANDLE;
	}
	if (m_floatTargetRenderPass != VK_NULL_HANDLE)
	{
		vkDestroyRenderPass(m_device, m_floatTargetRenderPass, NULL);
		m_floatTargetRenderPass = VK_NULL_HANDLE;
	}
	if (m_depthTargetRenderPass != VK_NULL_HANDLE)
	{
		vkDestroyRenderPass(m_device, m_depthTargetRenderPass, NULL);
		m_depthTargetRenderPass = VK_NULL_HANDLE;
	}
	for (size_t i = 0; i < m_depthImageViews.size(); ++i)
	{
		if (m_depthImageViews[i] != VK_NULL_HANDLE) vkDestroyImageView(m_device, m_depthImageViews[i], NULL);
	}
	for (size_t i = 0; i < m_depthImages.size(); ++i)
	{
		if (m_depthImages[i] != VK_NULL_HANDLE) vkDestroyImage(m_device, m_depthImages[i], NULL);
		if (i < m_depthMemories.size() && m_depthMemories[i] != VK_NULL_HANDLE) vkFreeMemory(m_device, m_depthMemories[i], NULL);
	}
	m_depthImageViews.clear();
	m_depthImages.clear();
	m_depthMemories.clear();
	m_depthFormat = VK_FORMAT_UNDEFINED;
	for (size_t i = 0; i < m_swapChainImageViews.size(); ++i)
	{
		if (m_swapChainImageViews[i] != VK_NULL_HANDLE) vkDestroyImageView(m_device, m_swapChainImageViews[i], NULL);
	}
	m_swapChainImageViews.clear();
	m_swapChainImages.clear();
	if (m_swapChain != VK_NULL_HANDLE)
	{
		vkDestroySwapchainKHR(m_device, m_swapChain, NULL);
		m_swapChain = VK_NULL_HANDLE;
	}
}

void VulkanDevice::DestroyBuffers()
{
	if (m_device == VK_NULL_HANDLE) return;
	for (size_t i = 0; i < m_buffers.size(); ++i)
	{
		if (m_buffers[i].mappedData != NULL)
		{
			vkUnmapMemory(m_device, GetBufferMemory(m_buffers[i]));
			m_buffers[i].mappedData = NULL;
		}
		if (m_buffers[i].buffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, m_buffers[i].buffer, NULL);
		if (m_buffers[i].secondFrameBuffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, m_buffers[i].secondFrameBuffer, NULL);
		if (m_buffers[i].memory != VK_NULL_HANDLE) vkFreeMemory(m_device, m_buffers[i].memory, NULL);
		if (m_buffers[i].secondFrameMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, m_buffers[i].secondFrameMemory, NULL);
		m_buffers[i].buffer = VK_NULL_HANDLE;
		m_buffers[i].secondFrameBuffer = VK_NULL_HANDLE;
		m_buffers[i].memory = VK_NULL_HANDLE;
		m_buffers[i].secondFrameMemory = VK_NULL_HANDLE;
		m_buffers[i].size = 0;
		m_buffers[i].memoryFlags = 0;
		m_buffers[i].secondFrameMemoryFlags = 0;
		m_buffers[i].usageFlags = 0;
		++m_buffers[i].generation;
		if (m_buffers[i].generation == 0) m_buffers[i].generation = 1;
	}
}

void VulkanDevice::DestroyPipelines()
{
	if (m_device == VK_NULL_HANDLE) return;
	for (size_t i = 0; i < m_pipelines.size(); ++i)
	{
		if (m_pipelines[i].pipeline != VK_NULL_HANDLE) vkDestroyPipeline(m_device, m_pipelines[i].pipeline, NULL);
		if (m_pipelines[i].layout != VK_NULL_HANDLE) vkDestroyPipelineLayout(m_device, m_pipelines[i].layout, NULL);
		m_pipelines[i].pipeline = VK_NULL_HANDLE;
		m_pipelines[i].layout = VK_NULL_HANDLE;
		++m_pipelines[i].generation;
		if (m_pipelines[i].generation == 0) m_pipelines[i].generation = 1;
	}
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
}

void VulkanDevice::DestroyTextures()
{
	if (m_device == VK_NULL_HANDLE) return;
	for (size_t i = 0; i < m_textures.size(); ++i)
	{
		TextureResource& texture = m_textures[i];
		if (texture.framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(m_device, texture.framebuffer, NULL);
		if (texture.view != VK_NULL_HANDLE) vkDestroyImageView(m_device, texture.view, NULL);
		if (texture.depthView != VK_NULL_HANDLE) vkDestroyImageView(m_device, texture.depthView, NULL);
		if (texture.depthSampleView != VK_NULL_HANDLE) vkDestroyImageView(m_device, texture.depthSampleView, NULL);
		if (texture.depthImage != VK_NULL_HANDLE) vkDestroyImage(m_device, texture.depthImage, NULL);
		if (texture.depthMemory != VK_NULL_HANDLE) vkFreeMemory(m_device, texture.depthMemory, NULL);
		if (texture.image != VK_NULL_HANDLE) vkDestroyImage(m_device, texture.image, NULL);
		if (texture.memory != VK_NULL_HANDLE) vkFreeMemory(m_device, texture.memory, NULL);
		texture.view = VK_NULL_HANDLE;
		texture.image = VK_NULL_HANDLE;
		texture.memory = VK_NULL_HANDLE;
		texture.depthImage = VK_NULL_HANDLE;
		texture.depthMemory = VK_NULL_HANDLE;
		texture.depthView = VK_NULL_HANDLE;
		texture.depthSampleView = VK_NULL_HANDLE;
		texture.framebuffer = VK_NULL_HANDLE;
		texture.renderTarget = false;
		texture.initialized = false;
		texture.depthOnly = false;
		texture.width = 0;
		texture.height = 0;
		texture.mipLevels = 0;
		texture.colorFormat = VK_FORMAT_UNDEFINED;
		texture.format = VK_FORMAT_UNDEFINED;
		++texture.generation;
		if (texture.generation == 0) texture.generation = 1;
	}
}

void VulkanDevice::DestroyTextureBindingResources()
{
	if (m_device == VK_NULL_HANDLE) return;
	for (unsigned int frame = 0; frame < kFrameCount; ++frame)
	{
		for (size_t i = 0; i < m_drawDescriptorPools[frame].size(); ++i)
		{
			vkDestroyDescriptorPool(m_device, m_drawDescriptorPools[frame][i], NULL);
		}
		m_drawDescriptorPools[frame].clear();
		m_drawDescriptorPoolIndex[frame] = 0;
	}
	for (uint32_t i = 0; i < 4; ++i)
		if (m_textureSamplers[i] != VK_NULL_HANDLE) vkDestroySampler(m_device, m_textureSamplers[i], NULL);
	if (m_resourceSetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(m_device, m_resourceSetLayout, NULL);
	std::memset(m_textureSamplers, 0, sizeof(m_textureSamplers));
	m_resourceSetLayout = VK_NULL_HANDLE;
}

void VulkanDevice::DestroyFrameResources()
{
	if (m_device == VK_NULL_HANDLE) return;
	if (m_commandPool != VK_NULL_HANDLE && m_commandBuffersAllocated)
	{
		vkFreeCommandBuffers(m_device, m_commandPool, kFrameCount, m_commandBuffers);
		m_commandBuffersAllocated = false;
	}
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		if (m_imageAvailable[i] != VK_NULL_HANDLE) vkDestroySemaphore(m_device, m_imageAvailable[i], NULL);
		if (m_inFlight[i] != VK_NULL_HANDLE) vkDestroyFence(m_device, m_inFlight[i], NULL);
		m_commandBuffers[i] = VK_NULL_HANDLE;
		m_imageAvailable[i] = VK_NULL_HANDLE;
		m_inFlight[i] = VK_NULL_HANDLE;
	}
	for (size_t i = 0; i < m_renderFinished.size(); ++i)
	{
		if (m_renderFinished[i] != VK_NULL_HANDLE) vkDestroySemaphore(m_device, m_renderFinished[i], NULL);
	}
	m_renderFinished.clear();
	m_imagesInFlight.clear();
}

bool VulkanDevice::RecreateSwapChain()
{
	if (m_device == VK_NULL_HANDLE) return false;
	if (vkDeviceWaitIdle(m_device) != VK_SUCCESS) return false;
	const VkFormat previousFormat = m_swapChainFormat;
	DestroyFrameResources();
	DestroySwapChain();
	if (!CreateSwapChain()) return false;
	if (previousFormat != VK_FORMAT_UNDEFINED && previousFormat != m_swapChainFormat) DestroyPipelines();
	if (!CreateFrameResources()) return false;
	m_swapChainDirty = false;
	m_frameIndex = 0;
	return true;
}

#else
	typedef int VulkanBackendDisabledForLegacyProjectConfigurations;
#endif // ENABLE_VULKAN_RENDERER
