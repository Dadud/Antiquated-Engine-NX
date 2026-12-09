#if defined(ENABLE_VULKAN_RENDERER)

#include "VulkanDevice.h"

#include <algorithm>
#include <cstring>
#include <limits>

VulkanDevice::VulkanDevice()
	: m_pWindow(NULL)
	, m_width(0)
	, m_height(0)
	, m_frameIndex(0)
	, m_swapChainImageIndex(0)
	, m_frameOpen(false)
	, m_swapChainDirty(false)
	, m_computeSupported(false)
	, m_commandBuffersAllocated(false)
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
	, m_swapChainExtent({ 0, 0 })
	, m_renderPass(VK_NULL_HANDLE)
	, m_commandPool(VK_NULL_HANDLE)
{
	std::memset(m_commandBuffers, 0, sizeof(m_commandBuffers));
	std::memset(m_imageAvailable, 0, sizeof(m_imageAvailable));
	std::memset(m_inFlight, 0, sizeof(m_inFlight));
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
	m_pWindow = static_cast<SDL_Window*>(createInfo.pNativeWindow);
	m_width = createInfo.ulWidth;
	m_height = createInfo.ulHeight;
	if (m_pWindow == NULL || m_width == 0 || m_height == 0)
	{
		Shutdown();
		return false;
	}

	uint32_t extensionCount = 0;
	const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&extensionCount);
	if (extensions == NULL || extensionCount == 0)
	{
		Shutdown();
		return false;
	}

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
	instanceInfo.enabledExtensionCount = extensionCount;
	instanceInfo.ppEnabledExtensionNames = extensions;
	if (vkCreateInstance(&instanceInfo, NULL, &m_instance) != VK_SUCCESS)
	{
		Shutdown();
		return false;
	}

	if (!SDL_Vulkan_CreateSurface(m_pWindow, m_instance, NULL, &m_surface) ||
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
		!CreateSwapChain() || !CreateFrameResources())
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
		DestroyBuffers();
		DestroyFrameResources();
		DestroySwapChain();
		if (m_commandPool != VK_NULL_HANDLE)
		{
			vkDestroyCommandPool(m_device, m_commandPool, NULL);
			m_commandPool = VK_NULL_HANDLE;
		}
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
	m_pWindow = NULL;
	m_width = 0;
	m_height = 0;
	m_frameIndex = 0;
	m_swapChainImageIndex = 0;
	m_frameOpen = false;
	m_swapChainDirty = false;
	m_computeSupported = false;
	m_commandBuffersAllocated = false;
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

	VkClearValue clearValue = {};
	clearValue.color.float32[0] = red;
	clearValue.color.float32[1] = green;
	clearValue.color.float32[2] = blue;
	clearValue.color.float32[3] = alpha;
	VkRenderPassBeginInfo renderPassInfo = {};
	renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	renderPassInfo.renderPass = m_renderPass;
	renderPassInfo.framebuffer = m_framebuffers[m_swapChainImageIndex];
	renderPassInfo.renderArea.extent = m_swapChainExtent;
	renderPassInfo.clearValueCount = 1;
	renderPassInfo.pClearValues = &clearValue;
	vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
	m_frameOpen = true;
	return true;
}

bool VulkanDevice::EndRenderFrame()
{
	if (m_device == VK_NULL_HANDLE || !m_frameOpen) return false;
	VkCommandBuffer commandBuffer = m_commandBuffers[m_frameIndex];
	vkCmdEndRenderPass(commandBuffer);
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
	m_frameOpen = false;
	m_frameIndex = (m_frameIndex + 1) % kFrameCount;
	if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR)
	{
		m_swapChainDirty = true;
		return RecreateSwapChain();
	}
	if (presentResult != VK_SUCCESS) return false;
	return true;
}

bool VulkanDevice::ResizeRenderSurface(uint32_t width, uint32_t height)
{
	if (m_device == VK_NULL_HANDLE || width == 0 || height == 0 || m_frameOpen) return false;
	m_width = width;
	m_height = height;
	m_swapChainDirty = true;
	return RecreateSwapChain();
}

RendererCapabilities VulkanDevice::GetCapabilities() const
{
	RendererCapabilities capabilities = {};
	if (m_physicalDevice != VK_NULL_HANDLE)
	{
		capabilities.ulMaxTextureDimension = m_physicalDeviceProperties.limits.maxImageDimension2D;
		// Only report operations implemented by this backend contract. Device-level
		// texture, render-target, shader, depth and compute limits are not exposed yet.
	}
	return capabilities;
}

bool VulkanDevice::CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	const uint32_t validFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_INDEX | RENDERER_BUFFER_USAGE_UNIFORM;
	if (m_device == VK_NULL_HANDLE || createInfo.ullSizeBytes == 0 || createInfo.ulUsageFlags == 0 ||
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

	if (m_buffers.size() >= std::numeric_limits<uint32_t>::max())
	{
		vkFreeMemory(m_device, memory, NULL);
		vkDestroyBuffer(m_device, buffer, NULL);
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
	slot.memory = memory;
	slot.size = createInfo.ullSizeBytes;
	slot.memoryFlags = memoryFlags;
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
	if (vkDeviceWaitIdle(m_device) != VK_SUCCESS) return NULL;
	BufferResource& buffer = m_buffers[index];
	if (vkMapMemory(m_device, buffer.memory, 0, VK_WHOLE_SIZE, 0, &buffer.mappedData) != VK_SUCCESS) return NULL;
	buffer.mappedOffset = ullOffsetBytes;
	buffer.mappedSize = ullSizeBytes;
	return static_cast<unsigned char*>(buffer.mappedData) + static_cast<size_t>(ullOffsetBytes);
}

bool VulkanDevice::UnmapBuffer(RendererBufferHandle handle, bool bWasWritten)
{
	const int index = FindBuffer(handle);
	if (index < 0 || m_buffers[index].mappedData == NULL) return false;
	BufferResource& buffer = m_buffers[index];
	bool flushed = true;
	if (bWasWritten && (buffer.memoryFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0)
	{
		VkMappedMemoryRange range = {};
		range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
		range.memory = buffer.memory;
		range.offset = 0;
		range.size = VK_WHOLE_SIZE;
		flushed = vkFlushMappedMemoryRanges(m_device, 1, &range) == VK_SUCCESS;
	}
	vkUnmapMemory(m_device, buffer.memory);
	buffer.mappedData = NULL;
	buffer.mappedOffset = 0;
	buffer.mappedSize = 0;
	return flushed;
}

void VulkanDevice::DestroyBuffer(RendererBufferHandle handle)
{
	const int index = FindBuffer(handle);
	if (index < 0) return;
	BufferResource& buffer = m_buffers[index];
	if (buffer.mappedData != NULL) UnmapBuffer(handle, false);
	if (vkDeviceWaitIdle(m_device) != VK_SUCCESS) return;
	if (buffer.buffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, buffer.buffer, NULL);
	if (buffer.memory != VK_NULL_HANDLE) vkFreeMemory(m_device, buffer.memory, NULL);
	buffer.buffer = VK_NULL_HANDLE;
	buffer.memory = VK_NULL_HANDLE;
	buffer.size = 0;
	buffer.memoryFlags = 0;
	buffer.usageFlags = 0;
	++buffer.generation;
	if (buffer.generation == 0) buffer.generation = 1;
}

int VulkanDevice::FindBuffer(RendererBufferHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_VULKAN || handle.ulIndex >= m_buffers.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const BufferResource& buffer = m_buffers[handle.ulIndex];
	if (buffer.buffer == VK_NULL_HANDLE || buffer.generation != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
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

		m_physicalDevice = devices[deviceIndex];
		m_graphicsQueueFamily = graphicsFamily;
		m_presentQueueFamily = presentFamily;
		m_computeSupported = (queues[graphicsFamily].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
		vkGetPhysicalDeviceProperties(m_physicalDevice, &m_physicalDeviceProperties);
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

bool VulkanDevice::CreateSwapChain()
{
	VkSurfaceCapabilitiesKHR surfaceCapabilities = {};
	if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_physicalDevice, m_surface, &surfaceCapabilities) != VK_SUCCESS) return false;
	if ((surfaceCapabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) return false;
	uint32_t formatCount = 0;
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &formatCount, NULL) != VK_SUCCESS || formatCount == 0) return false;
	std::vector<VkSurfaceFormatKHR> formats(formatCount);
	if (vkGetPhysicalDeviceSurfaceFormatsKHR(m_physicalDevice, m_surface, &formatCount, formats.data()) != VK_SUCCESS) return false;
	VkSurfaceFormatKHR selectedFormat = formats[0];
	if (formats.size() == 1 && formats[0].format == VK_FORMAT_UNDEFINED)
	{
		selectedFormat.format = VK_FORMAT_B8G8R8A8_UNORM;
		selectedFormat.colorSpace = formats[0].colorSpace;
	}
	else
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

	VkExtent2D extent = surfaceCapabilities.currentExtent;
	if (extent.width == UINT32_MAX)
	{
		int pixelWidth = 0;
		int pixelHeight = 0;
		SDL_GetWindowSizeInPixels(m_pWindow, &pixelWidth, &pixelHeight);
		if (pixelWidth <= 0 || pixelHeight <= 0) return false;
		extent.width = std::max(surfaceCapabilities.minImageExtent.width,
			std::min(surfaceCapabilities.maxImageExtent.width, static_cast<uint32_t>(pixelWidth)));
		extent.height = std::max(surfaceCapabilities.minImageExtent.height,
			std::min(surfaceCapabilities.maxImageExtent.height, static_cast<uint32_t>(pixelHeight)));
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
	swapChainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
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

	VkAttachmentDescription colorAttachment = {};
	colorAttachment.format = m_swapChainFormat;
	colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
	colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	VkAttachmentReference colorReference = {};
	colorReference.attachment = 0;
	colorReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	VkSubpassDescription subpass = {};
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &colorReference;
	VkSubpassDependency dependency = {};
	dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
	dependency.dstSubpass = 0;
	dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	VkRenderPassCreateInfo renderPassInfo = {};
	renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	renderPassInfo.attachmentCount = 1;
	renderPassInfo.pAttachments = &colorAttachment;
	renderPassInfo.subpassCount = 1;
	renderPassInfo.pSubpasses = &subpass;
	renderPassInfo.dependencyCount = 1;
	renderPassInfo.pDependencies = &dependency;
	if (vkCreateRenderPass(m_device, &renderPassInfo, NULL, &m_renderPass) != VK_SUCCESS) return false;
	m_framebuffers.resize(imageCount, VK_NULL_HANDLE);
	for (uint32_t i = 0; i < imageCount; ++i)
	{
		VkFramebufferCreateInfo framebufferInfo = {};
		framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		framebufferInfo.renderPass = m_renderPass;
		framebufferInfo.attachmentCount = 1;
		framebufferInfo.pAttachments = &m_swapChainImageViews[i];
		framebufferInfo.width = m_swapChainExtent.width;
		framebufferInfo.height = m_swapChainExtent.height;
		framebufferInfo.layers = 1;
		if (vkCreateFramebuffer(m_device, &framebufferInfo, NULL, &m_framebuffers[i]) != VK_SUCCESS) return false;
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
			vkUnmapMemory(m_device, m_buffers[i].memory);
			m_buffers[i].mappedData = NULL;
		}
		if (m_buffers[i].buffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, m_buffers[i].buffer, NULL);
		if (m_buffers[i].memory != VK_NULL_HANDLE) vkFreeMemory(m_device, m_buffers[i].memory, NULL);
		m_buffers[i].buffer = VK_NULL_HANDLE;
		m_buffers[i].memory = VK_NULL_HANDLE;
		m_buffers[i].size = 0;
		m_buffers[i].memoryFlags = 0;
		m_buffers[i].usageFlags = 0;
		++m_buffers[i].generation;
		if (m_buffers[i].generation == 0) m_buffers[i].generation = 1;
	}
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
	DestroyFrameResources();
	DestroySwapChain();
	if (!CreateSwapChain() || !CreateFrameResources()) return false;
	m_swapChainDirty = false;
	m_frameIndex = 0;
	return true;
}

#else
	typedef int VulkanBackendDisabledForLegacyProjectConfigurations;
#endif // ENABLE_VULKAN_RENDERER
