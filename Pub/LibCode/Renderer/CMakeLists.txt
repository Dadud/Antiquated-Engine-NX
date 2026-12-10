if(NOT WIN32)
	message(FATAL_ERROR "The renderer prototype currently uses the engine's Win32 window host and requires Windows.")
endif()

option(ANTIQUE_ENABLE_VULKAN "Build the Win32 Vulkan renderer backend" ON)
option(ANTIQUE_ENABLE_DX12 "Build the Win32 Direct3D 12 renderer backend" ON)
option(ANTIQUE_BUILD_RENDERER_SAMPLE "Build the standalone ATM renderer sample" ON)

find_program(DXC_EXECUTABLE NAMES dxc REQUIRED)

if(ANTIQUE_BUILD_RENDERER_SAMPLE)
	find_package(ZLIB REQUIRED)
endif()

if(ANTIQUE_ENABLE_VULKAN)
	find_package(Vulkan REQUIRED)
endif()
if(ANTIQUE_ENABLE_DX12 AND NOT WIN32)
	message(FATAL_ERROR "ANTIQUE_ENABLE_DX12 requires a Windows target.")
endif()
if(NOT ANTIQUE_ENABLE_VULKAN AND NOT ANTIQUE_ENABLE_DX12)
	message(FATAL_ERROR "Enable at least one renderer backend.")
endif()

set(RENDERER_SAMPLE_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/renderer_sample_shaders")
file(MAKE_DIRECTORY "${RENDERER_SAMPLE_SHADER_DIR}")
set(RENDERER_SAMPLE_SHADER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples/RendererBackendSample.hlsl")
set(RENDERER_2D_SHADER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples/Renderer2DBatch.hlsl")
set(ENGINE_MODEL_BASIC_SHADER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../Engine/Renderer/EngineModelBasic.hlsl")
set(RENDERER_SAMPLE_SHADOW_SHADER_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples/RendererShadowSampling.hlsli")

set(RENDERER_SAMPLE_BACKENDS)
if(ANTIQUE_ENABLE_DX12)
	list(APPEND RENDERER_SAMPLE_BACKENDS dxil)
endif()
if(ANTIQUE_ENABLE_VULKAN)
	list(APPEND RENDERER_SAMPLE_BACKENDS spirv)
endif()

foreach(SHADER_BACKEND IN LISTS RENDERER_SAMPLE_BACKENDS)
	if(SHADER_BACKEND STREQUAL "dxil")
		set(SHADER_ARGS -DRENDERER_DX12=1)
	else()
		set(SHADER_ARGS -DRENDERER_VULKAN=1 -spirv -fspv-target-env=vulkan1.0 -fspv-entrypoint-name=main)
	endif()
	foreach(SHADER_STAGE IN ITEMS VS PS SHADOW_PS)
		if(SHADER_STAGE STREQUAL "VS")
			set(ENTRY_POINT "VSMain")
			set(STAGE_PROFILE "vs_6_0")
		elseif(SHADER_STAGE STREQUAL "SHADOW_PS")
			set(ENTRY_POINT "ShadowDepthPS")
			set(STAGE_PROFILE "ps_6_0")
		else()
			set(ENTRY_POINT "PSMain")
			set(STAGE_PROFILE "ps_6_0")
		endif()
		set(SHADER_OUTPUT "${RENDERER_SAMPLE_SHADER_DIR}/${SHADER_BACKEND}_${SHADER_STAGE}.bin")
		add_custom_command(OUTPUT "${SHADER_OUTPUT}"
			COMMAND "${DXC_EXECUTABLE}" -T ${STAGE_PROFILE} -E ${ENTRY_POINT} ${SHADER_ARGS}
				-I "${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples" -Fo "${SHADER_OUTPUT}" "${RENDERER_SAMPLE_SHADER_SOURCE}"
			DEPENDS "${RENDERER_SAMPLE_SHADER_SOURCE}" "${RENDERER_SAMPLE_SHADOW_SHADER_INCLUDE}"
			VERBATIM)
		list(APPEND RENDERER_SAMPLE_SHADERS "${SHADER_OUTPUT}")
	endforeach()
endforeach()
foreach(SHADER_BACKEND IN LISTS RENDERER_SAMPLE_BACKENDS)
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
		set(SHADER_OUTPUT "${RENDERER_SAMPLE_SHADER_DIR}/${SHADER_BACKEND}_2D_${SHADER_STAGE}.bin")
		add_custom_command(OUTPUT "${SHADER_OUTPUT}"
			COMMAND "${DXC_EXECUTABLE}" -T ${STAGE_PROFILE} -E ${ENTRY_POINT} ${SHADER_ARGS}
				-Fo "${SHADER_OUTPUT}" "${RENDERER_2D_SHADER_SOURCE}"
			DEPENDS "${RENDERER_2D_SHADER_SOURCE}"
			VERBATIM)
		list(APPEND RENDERER_SAMPLE_SHADERS "${SHADER_OUTPUT}")
	endforeach()
endforeach()
foreach(SHADER_BACKEND IN LISTS RENDERER_SAMPLE_BACKENDS)
	if(SHADER_BACKEND STREQUAL "dxil")
		set(SHADER_ARGS -DRENDERER_DX12=1)
	else()
		set(SHADER_ARGS -DRENDERER_VULKAN=1 -spirv -fspv-target-env=vulkan1.0 -fspv-entrypoint-name=main)
	endif()
	foreach(SHADER_STAGE IN ITEMS VS PS SHADOW_VS SHADOW_PS)
		if(SHADER_STAGE STREQUAL "VS")
			set(ENTRY_POINT "VSMain")
			set(STAGE_PROFILE "vs_6_0")
		elseif(SHADER_STAGE STREQUAL "SHADOW_VS")
			set(ENTRY_POINT "ShadowVS")
			set(STAGE_PROFILE "vs_6_0")
		elseif(SHADER_STAGE STREQUAL "SHADOW_PS")
			set(ENTRY_POINT "ShadowPS")
			set(STAGE_PROFILE "ps_6_0")
		else()
			set(ENTRY_POINT "PSMain")
			set(STAGE_PROFILE "ps_6_0")
		endif()
		set(SHADER_OUTPUT "${RENDERER_SAMPLE_SHADER_DIR}/${SHADER_BACKEND}_ENGINE_MODEL_BASIC_${SHADER_STAGE}.bin")
		add_custom_command(OUTPUT "${SHADER_OUTPUT}"
			COMMAND "${DXC_EXECUTABLE}" -T ${STAGE_PROFILE} -E ${ENTRY_POINT} ${SHADER_ARGS}
				-I "${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples" -Fo "${SHADER_OUTPUT}" "${ENGINE_MODEL_BASIC_SHADER_SOURCE}"
			DEPENDS "${ENGINE_MODEL_BASIC_SHADER_SOURCE}" "${RENDERER_SAMPLE_SHADOW_SHADER_INCLUDE}"
			VERBATIM)
		list(APPEND ENGINE_MODEL_BASIC_SHADERS "${SHADER_OUTPUT}")
	endforeach()
endforeach()
add_custom_target(RendererBackendSampleShaders DEPENDS ${RENDERER_SAMPLE_SHADERS})
add_custom_target(EngineModelBasicShaders DEPENDS ${ENGINE_MODEL_BASIC_SHADERS})

add_library(AntiquatedRendererBackend STATIC
	RendererBackendFactory.cpp
	Renderer2DBatch.cpp
)

if(ANTIQUE_ENABLE_VULKAN)
	target_sources(AntiquatedRendererBackend PRIVATE
		../Interface/Vulkan/VulkanDevice.cpp
	)
	target_compile_definitions(AntiquatedRendererBackend PUBLIC ENABLE_VULKAN_RENDERER VK_USE_PLATFORM_WIN32_KHR
		WIN32_LEAN_AND_MEAN NOMINMAX)
	target_link_libraries(AntiquatedRendererBackend PUBLIC Vulkan::Vulkan)
endif()

if(ANTIQUE_ENABLE_DX12)
	target_sources(AntiquatedRendererBackend PRIVATE
		../Interface/DirectX/DX12Device/DX12Device.cpp
	)
	target_link_libraries(AntiquatedRendererBackend PRIVATE d3d12 dxgi)
else()
	target_compile_definitions(AntiquatedRendererBackend PRIVATE RENDERER_DISABLE_DX12)
endif()

target_compile_features(AntiquatedRendererBackend PUBLIC cxx_std_14)
target_include_directories(AntiquatedRendererBackend PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}
)
if(ANTIQUE_BUILD_RENDERER_SAMPLE)
	add_executable(RendererBackendSample
		../../../Samples/RendererBackendSample.cpp
		../../../Samples/RendererSampleATMModel.cpp
		../../../Samples/RendererSampleMaterialData.cpp
		../../../Samples/RendererSampleBaseMesh.cpp
		../Engine/EngineMesh.cpp
		../Engine/Renderer/EngineRendererMesh.cpp
		../Engine/Renderer/EngineRendererModel.cpp
		../Engine/Renderer/EngineRendererWICImageDecoder.cpp
	)
	target_link_libraries(RendererBackendSample PRIVATE AntiquatedRendererBackend ZLIB::ZLIB windowscodecs ole32 user32 gdi32)
	add_dependencies(RendererBackendSample RendererBackendSampleShaders EngineModelBasicShaders)
	target_compile_definitions(RendererBackendSample PRIVATE ANTIQUE_RENDERER_SAMPLE NOMINMAX
		WIN32_LEAN_AND_MEAN RENDERER_SAMPLE_SHADER_DIR="${RENDERER_SAMPLE_SHADER_DIR}"
		RENDERER_SAMPLE_TEXTURE_ATM_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../../../Exe/Data/Samples/caveman1.atm"
		RENDERER_SAMPLE_ATM_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../../../Tools/TreeSpriteGen/Exe/Data/TreeModel1.atm"
		RENDERER_SAMPLE_TEXTURED_ATM_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../../../Exe/Data/Samples/caveman1.atm"
		RENDERER_SAMPLE_MULTIMATERIAL_ATM_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../../../Exe/Data/Samples/Universal/atTractor.atm"
		RENDERER_SAMPLE_ATM_V1_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../../../Exe/Data/ball1.atm")
	target_include_directories(RendererBackendSample PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/../../Include
		${CMAKE_CURRENT_SOURCE_DIR}/../Engine
		${CMAKE_CURRENT_SOURCE_DIR}/../../../Samples
	)
	if(ANTIQUE_ENABLE_VULKAN)
		target_compile_definitions(RendererBackendSample PRIVATE RENDERER_SAMPLE_HAS_VULKAN)
	endif()
	if(ANTIQUE_ENABLE_DX12)
		target_compile_definitions(RendererBackendSample PRIVATE RENDERER_SAMPLE_HAS_DX12)
	endif()
endif()
