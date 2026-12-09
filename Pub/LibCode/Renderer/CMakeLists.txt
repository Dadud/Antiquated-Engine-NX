find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_program(DXC_EXECUTABLE NAMES dxc REQUIRED)

set(RENDERER_SAMPLE_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/renderer_sample_shaders")
file(MAKE_DIRECTORY "${RENDERER_SAMPLE_SHADER_DIR}")
set(RENDERER_SAMPLE_SHADER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples/RendererBackendSample.hlsl")

foreach(SHADER_BACKEND IN ITEMS dxil spirv)
	if(SHADER_BACKEND STREQUAL "dxil")
		set(SHADER_ARGS -DRENDERER_DX12=1)
	else()
		set(SHADER_ARGS -DRENDERER_VULKAN=1 -spirv -fspv-target-env=vulkan1.0 -fspv-entrypoint-name=main)
	endif()
	foreach(SHADER_STAGE IN ITEMS VS PS)
		if(SHADER_STAGE STREQUAL "VS")
			set(ENTRY_POINT "VSMain")
			set(STAGE_PROFILE "vs_6_0")
		else()
			set(ENTRY_POINT "PSMain")
			set(STAGE_PROFILE "ps_6_0")
		endif()
		set(SHADER_OUTPUT "${RENDERER_SAMPLE_SHADER_DIR}/${SHADER_BACKEND}_${SHADER_STAGE}.bin")
		add_custom_command(OUTPUT "${SHADER_OUTPUT}"
			COMMAND "${DXC_EXECUTABLE}" -T ${STAGE_PROFILE} -E ${ENTRY_POINT} ${SHADER_ARGS} -Fo "${SHADER_OUTPUT}" "${RENDERER_SAMPLE_SHADER_SOURCE}"
			DEPENDS "${RENDERER_SAMPLE_SHADER_SOURCE}"
			VERBATIM)
		list(APPEND RENDERER_SAMPLE_SHADERS "${SHADER_OUTPUT}")
	endforeach()
endforeach()
add_custom_target(RendererBackendSampleShaders DEPENDS ${RENDERER_SAMPLE_SHADERS})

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
add_dependencies(RendererBackendSample RendererBackendSampleShaders)
target_compile_definitions(RendererBackendSample PRIVATE RENDERER_SAMPLE_SHADER_DIR="${RENDERER_SAMPLE_SHADER_DIR}")
