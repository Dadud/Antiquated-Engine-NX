find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)

add_library(AntiquatedRendererBackend STATIC
	RendererBackendFactory.cpp
	../Interface/Vulkan/VulkanDevice.cpp
)

if(WIN32)
	target_sources(AntiquatedRendererBackend PRIVATE
		../Interface/DirectX/DX12Device/DX12Device.cpp
	)
	target_link_libraries(AntiquatedRendererBackend PRIVATE d3d12 dxgi)
endif()

target_compile_features(AntiquatedRendererBackend PUBLIC cxx_std_14)
target_compile_definitions(AntiquatedRendererBackend PUBLIC ENABLE_VULKAN_RENDERER)
target_include_directories(AntiquatedRendererBackend PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(AntiquatedRendererBackend PUBLIC SDL3::SDL3 Vulkan::Vulkan)

add_executable(RendererBackendSample ../../../Samples/RendererBackendSample.cpp)
target_link_libraries(RendererBackendSample PRIVATE AntiquatedRendererBackend)
