#include "IRendererBackend.h"

#include <new>

#ifdef _WIN32
#include "../Interface/DirectX/DX12Device/DX12Device.h"
#endif

#if defined(ENABLE_VULKAN_RENDERER)
#include "../Interface/Vulkan/VulkanDevice.h"
#endif

IRendererBackend* RendererBackendCreate(RendererBackendType eBackend)
{
	switch (eBackend)
	{
	case RENDERER_BACKEND_DX12:
#ifdef _WIN32
		return new (std::nothrow) DX12Device();
#else
		return NULL;
#endif
	case RENDERER_BACKEND_VULKAN:
#if defined(ENABLE_VULKAN_RENDERER)
		return new (std::nothrow) VulkanDevice();
#else
		return NULL;
#endif
	default:
		return NULL;
	}
}

void RendererBackendDestroy(IRendererBackend* pBackend)
{
	delete pBackend;
}
