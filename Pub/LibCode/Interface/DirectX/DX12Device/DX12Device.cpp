#ifdef _WIN32

#include "DX12Device.h"

#include "../../../Renderer/RendererTextureMips.h"

#include <cstring>
#include <limits>

static bool DX12SupportsSampledRenderTarget(ID3D12Device* pDevice, DXGI_FORMAT format)
{
	if (pDevice == NULL) return false;
	D3D12_FEATURE_DATA_FORMAT_SUPPORT support = {};
	support.Format = format;
	const D3D12_FORMAT_SUPPORT1 required = static_cast<D3D12_FORMAT_SUPPORT1>(
		D3D12_FORMAT_SUPPORT1_TEXTURE2D | D3D12_FORMAT_SUPPORT1_RENDER_TARGET);
	return SUCCEEDED(pDevice->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) &&
		(support.Support1 & required) == required;
}

static bool DX12SupportsLinearSample(ID3D12Device* pDevice, DXGI_FORMAT format)
{
	if (pDevice == NULL) return false;
	D3D12_FEATURE_DATA_FORMAT_SUPPORT support = {};
	support.Format = format;
	return SUCCEEDED(pDevice->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) &&
		(support.Support1 & D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE) != 0;
}

DX12Device::DX12Device()
	: m_hWindow(NULL)
	, m_width(0)
	, m_height(0)
	, m_frameIndex(0)
	, m_frameOpen(false)
	, m_captureRequested(false)
	, m_captureReady(false)
	, m_captureWidth(0)
	, m_captureHeight(0)
	, m_captureRowPitch(0)
	, m_captureTotalBytes(0)
	, m_activeRenderTarget(-1)
	, m_boundPipeline(-1)
	, m_vertexBufferBound(false)
	, m_indexBufferBound(false)
	, m_boundVertexCount(0)
	, m_boundIndexCount(0)
	, m_fenceEvent(NULL)
	, m_fenceValue(0)
{
	m_deviceName[0] = 0;
	ZeroMemory(&m_viewport, sizeof(m_viewport));
	ZeroMemory(&m_scissorRect, sizeof(m_scissorRect));
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) m_boundTextures[i] = -1;
}

DX12Device::~DX12Device()
{
	Shutdown();
}

RendererBackendType DX12Device::GetBackendType() const
{
	return RENDERER_BACKEND_DX12;
}

bool DX12Device::Initialise(const RendererDeviceCreateInfo& createInfo)
{
	if (createInfo.eNativeWindowType != RENDERER_NATIVE_WINDOW_WIN32_HWND)
	{
		Shutdown();
		return false;
	}
	return SUCCEEDED(Initialise(static_cast<HWND>(createInfo.pNativeWindow), createInfo.ulWidth, createInfo.ulHeight));
}

bool DX12Device::BeginRenderFrame(float red, float green, float blue, float alpha)
{
	return SUCCEEDED(BeginFrame(red, green, blue, alpha));
}

bool DX12Device::EndRenderFrame()
{
	return SUCCEEDED(EndFrame());
}

bool DX12Device::ResizeRenderSurface(uint32_t width, uint32_t height)
{
	return SUCCEEDED(Resize(width, height));
}

RendererCapabilities DX12Device::GetCapabilities() const
{
	RendererCapabilities capabilities = {};
	if (m_device)
	{
		capabilities.ulMaxTextureDimension = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
		capabilities.ulMaxRenderTargets = 1;
		capabilities.ulFeatureFlags = RENDERER_CAPABILITY_TEXTURES | RENDERER_CAPABILITY_SHADERS |
			RENDERER_CAPABILITY_DEPTH_STENCIL | RENDERER_CAPABILITY_RENDER_TARGETS |
			RENDERER_CAPABILITY_SAMPLEABLE_DEPTH;
		std::strncpy(capabilities.szDeviceName, m_deviceName, sizeof(capabilities.szDeviceName) - 1);
		if (capabilities.szDeviceName[0] == 0) std::strcpy(capabilities.szDeviceName, "Direct3D 12 device");
		if (DX12SupportsSampledRenderTarget(m_device.Get(), DXGI_FORMAT_R32_FLOAT))
			capabilities.ulFeatureFlags |= RENDERER_CAPABILITY_R32_FLOAT_TARGET;
	}
	return capabilities;
}

bool DX12Device::CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	const uint32_t validFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_INDEX |
		RENDERER_BUFFER_USAGE_UNIFORM | RENDERER_BUFFER_USAGE_DYNAMIC;
	const uint32_t resourceFlags = createInfo.ulUsageFlags & ~RENDERER_BUFFER_USAGE_DYNAMIC;
	if (!m_device || m_frameOpen || createInfo.ullSizeBytes == 0 || resourceFlags == 0 ||
		(createInfo.ulUsageFlags & ~validFlags) != 0 ||
		createInfo.ullInitialDataSizeBytes > createInfo.ullSizeBytes ||
		(createInfo.ullInitialDataSizeBytes > 0 && createInfo.pInitialData == NULL) ||
		createInfo.ullSizeBytes > static_cast<uint64_t>(std::numeric_limits<SIZE_T>::max()))
	{
		return false;
	}

	uint64_t allocationSize = createInfo.ullSizeBytes;
	if (createInfo.ulUsageFlags & RENDERER_BUFFER_USAGE_UNIFORM)
	{
		if (allocationSize > UINT64_MAX - 255) return false;
		allocationSize = (allocationSize + 255) & ~static_cast<uint64_t>(255);
	}
	if (allocationSize > static_cast<uint64_t>(std::numeric_limits<SIZE_T>::max())) return false;
	D3D12_HEAP_PROPERTIES heapProperties = {};
	heapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;
	heapProperties.CreationNodeMask = 1;
	heapProperties.VisibleNodeMask = 1;
	D3D12_RESOURCE_DESC resourceDesc = {};
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	resourceDesc.Width = allocationSize;
	resourceDesc.Height = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = m_device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &resourceDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&resource));
	if (FAILED(hr)) return false;
	Microsoft::WRL::ComPtr<ID3D12Resource> secondFrameResource;
	if ((createInfo.ulUsageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0)
	{
		hr = m_device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &resourceDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&secondFrameResource));
		if (FAILED(hr)) return false;
	}

	if (m_buffers.size() >= std::numeric_limits<uint32_t>::max()) return false;
	uint32_t index = 0;
	for (; index < m_buffers.size(); ++index)
	{
		if (!m_buffers[index].pResource) break;
	}
	if (index == m_buffers.size())
	{
		BufferResource newBuffer = {};
		newBuffer.ulGeneration = 1;
		m_buffers.push_back(newBuffer);
	}
	BufferResource& buffer = m_buffers[index];
	buffer.pResource = resource;
	buffer.pSecondFrameResource = secondFrameResource;
	buffer.ullSizeBytes = createInfo.ullSizeBytes;
	buffer.ulUsageFlags = createInfo.ulUsageFlags;
	pHandle->ulIndex = index;
	pHandle->ulGeneration = buffer.ulGeneration;
	pHandle->eBackend = RENDERER_BACKEND_DX12;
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

bool DX12Device::UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes)
{
	if (pData == NULL || ullSizeBytes == 0) return false;
	const int index = FindBuffer(handle);
	if (index < 0) return false;
	BufferResource& buffer = m_buffers[index];
	if ((buffer.ulUsageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && !m_frameOpen)
	{
		if (ullOffsetBytes > buffer.ullSizeBytes || ullSizeBytes > buffer.ullSizeBytes - ullOffsetBytes ||
			ullSizeBytes > static_cast<uint64_t>(std::numeric_limits<SIZE_T>::max()) ||
			FAILED(WaitForFrame())) return false;
		ID3D12Resource* frameResources[] = { buffer.pResource.Get(), buffer.pSecondFrameResource.Get() };
		for (unsigned int frame = 0; frame < kFrameCount; ++frame)
		{
			if (frameResources[frame] == NULL) return false;
			D3D12_RANGE readRange = { 0, 0 };
			void* pMappedData = NULL;
			if (FAILED(frameResources[frame]->Map(0, &readRange, &pMappedData))) return false;
			std::memcpy(static_cast<unsigned char*>(pMappedData) + static_cast<SIZE_T>(ullOffsetBytes),
				pData, static_cast<SIZE_T>(ullSizeBytes));
			D3D12_RANGE writtenRange = { static_cast<SIZE_T>(ullOffsetBytes),
				static_cast<SIZE_T>(ullOffsetBytes + ullSizeBytes) };
			frameResources[frame]->Unmap(0, &writtenRange);
		}
		return true;
	}
	void* pMappedData = MapBuffer(handle, ullOffsetBytes, ullSizeBytes);
	if (pMappedData == NULL) return false;
	std::memcpy(pMappedData, pData, static_cast<SIZE_T>(ullSizeBytes));
	return UnmapBuffer(handle, true);
}

void* DX12Device::MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes)
{
	const int index = FindBuffer(handle);
	if (index < 0 || ullSizeBytes == 0 || m_buffers[index].pMappedData != NULL ||
		ullOffsetBytes > m_buffers[index].ullSizeBytes || ullSizeBytes > m_buffers[index].ullSizeBytes - ullOffsetBytes)
	{
		return NULL;
	}
	const bool dynamic = (m_buffers[index].ulUsageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0;
	if ((dynamic && !m_frameOpen) || (!dynamic && m_frameOpen)) return NULL;
	if (!dynamic && m_commandQueue && m_fence && FAILED(WaitForFrame())) return NULL;
	D3D12_RANGE readRange = { 0, 0 };
	void* pMappedData = NULL;
	ID3D12Resource* pResource = GetBufferResource(m_buffers[index]);
	if (pResource == NULL || FAILED(pResource->Map(0, &readRange, &pMappedData))) return NULL;
	m_buffers[index].pMappedData = pMappedData;
	m_buffers[index].ullMappedOffsetBytes = ullOffsetBytes;
	m_buffers[index].ullMappedSizeBytes = ullSizeBytes;
	return static_cast<unsigned char*>(pMappedData) + static_cast<SIZE_T>(ullOffsetBytes);
}

bool DX12Device::UnmapBuffer(RendererBufferHandle handle, bool bWasWritten)
{
	const int index = FindBuffer(handle);
	if (index < 0 || m_buffers[index].pMappedData == NULL) return false;
	D3D12_RANGE writtenRange = { 0, 0 };
	if (bWasWritten)
	{
		writtenRange.Begin = static_cast<SIZE_T>(m_buffers[index].ullMappedOffsetBytes);
		writtenRange.End = static_cast<SIZE_T>(m_buffers[index].ullMappedOffsetBytes + m_buffers[index].ullMappedSizeBytes);
	}
	ID3D12Resource* pResource = GetBufferResource(m_buffers[index]);
	if (pResource == NULL) return false;
	pResource->Unmap(0, &writtenRange);
	m_buffers[index].pMappedData = NULL;
	m_buffers[index].ullMappedOffsetBytes = 0;
	m_buffers[index].ullMappedSizeBytes = 0;
	return true;
}

void DX12Device::DestroyBuffer(RendererBufferHandle handle)
{
	if (m_frameOpen) return;
	const int index = FindBuffer(handle);
	if (index < 0) return;
	BufferResource& buffer = m_buffers[index];
	if (buffer.pMappedData != NULL)
	{
		UnmapBuffer(handle, true);
	}
	else if (m_commandQueue && m_fence)
	{
		WaitForFrame();
	}
	buffer.pResource.Reset();
	buffer.pSecondFrameResource.Reset();
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
	buffer.ullSizeBytes = 0;
	buffer.ulUsageFlags = 0;
	++buffer.ulGeneration;
	if (buffer.ulGeneration == 0) buffer.ulGeneration = 1;
}

bool DX12Device::CreateGraphicsPipeline(const RendererGraphicsPipelineCreateInfo& createInfo, RendererPipelineHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	if (!m_device || createInfo.pVertexShader == NULL || createInfo.ullVertexShaderSizeBytes == 0 ||
		(!createInfo.bDepthOnly && createInfo.pPixelShader == NULL) ||
		((createInfo.pPixelShader == NULL) != (createInfo.ullPixelShaderSizeBytes == 0)) ||
		createInfo.bDepthOnly > 1 ||
		createInfo.ullVertexShaderSizeBytes > std::numeric_limits<SIZE_T>::max() ||
		(createInfo.pPixelShader != NULL && createInfo.ullPixelShaderSizeBytes > std::numeric_limits<SIZE_T>::max()) ||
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
		(RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE)))
	{
		return false;
	}
	if (!createInfo.bDepthOnly && createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT &&
		!DX12SupportsSampledRenderTarget(m_device.Get(), DXGI_FORMAT_R32_FLOAT)) return false;

	std::vector<D3D12_INPUT_ELEMENT_DESC> inputElements;
	inputElements.reserve(createInfo.ulVertexAttributeCount);
	for (uint32_t i = 0; i < createInfo.ulVertexAttributeCount; ++i)
	{
		const RendererVertexAttribute& attribute = createInfo.pVertexAttributes[i];
		DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
		switch (attribute.eFormat)
		{
		case RENDERER_VERTEX_FLOAT2: format = DXGI_FORMAT_R32G32_FLOAT; break;
		case RENDERER_VERTEX_FLOAT3: format = DXGI_FORMAT_R32G32B32_FLOAT; break;
		case RENDERER_VERTEX_FLOAT4: format = DXGI_FORMAT_R32G32B32A32_FLOAT; break;
		case RENDERER_VERTEX_UNORM8X4: format = DXGI_FORMAT_R8G8B8A8_UNORM; break;
		default: return false;
		}
		const uint32_t attributeSize = attribute.eFormat == RENDERER_VERTEX_FLOAT2 ? 8 :
			(attribute.eFormat == RENDERER_VERTEX_FLOAT3 ? 12 :
			(attribute.eFormat == RENDERER_VERTEX_FLOAT4 ? 16 : 4));
		if (attribute.ulOffsetBytes > createInfo.ulVertexStrideBytes ||
			attributeSize > createInfo.ulVertexStrideBytes - attribute.ulOffsetBytes) return false;
		D3D12_INPUT_ELEMENT_DESC element = {};
		element.SemanticName = attribute.pSemanticName != NULL ? attribute.pSemanticName : "ATTRIBUTE";
		element.SemanticIndex = attribute.ulSemanticIndex;
		element.Format = format;
		element.InputSlot = 0;
		element.AlignedByteOffset = attribute.ulOffsetBytes;
		element.InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
		inputElements.push_back(element);
	}

	D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
	D3D12_DESCRIPTOR_RANGE textureRanges[RENDERER_TEXTURE_SLOT_COUNT] = {};
	D3D12_DESCRIPTOR_RANGE samplerRanges[RENDERER_TEXTURE_SLOT_COUNT] = {};
	D3D12_ROOT_PARAMETER rootParameters[RENDERER_TEXTURE_SLOT_COUNT * 2 + 2] = {};
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i)
	{
		textureRanges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		textureRanges[i].NumDescriptors = 1;
		textureRanges[i].BaseShaderRegister = i;
		textureRanges[i].RegisterSpace = 0;
		textureRanges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
		rootParameters[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		rootParameters[i].DescriptorTable.NumDescriptorRanges = 1;
		rootParameters[i].DescriptorTable.pDescriptorRanges = &textureRanges[i];
		rootParameters[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
		samplerRanges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
		samplerRanges[i].NumDescriptors = 1;
		samplerRanges[i].BaseShaderRegister = i;
		samplerRanges[i].RegisterSpace = 0;
		samplerRanges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
		D3D12_ROOT_PARAMETER& samplerRootParameter = rootParameters[RENDERER_TEXTURE_SLOT_COUNT + i];
		samplerRootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		samplerRootParameter.DescriptorTable.NumDescriptorRanges = 1;
		samplerRootParameter.DescriptorTable.pDescriptorRanges = &samplerRanges[i];
		samplerRootParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}
	const uint32_t uniformRootParameterIndex = RENDERER_TEXTURE_SLOT_COUNT * 2;
	rootParameters[uniformRootParameterIndex].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[uniformRootParameterIndex].Descriptor.ShaderRegister = 1;
	rootParameters[uniformRootParameterIndex].Descriptor.RegisterSpace = 0;
	rootParameters[uniformRootParameterIndex].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
	rootSignatureDesc.NumParameters = RENDERER_TEXTURE_SLOT_COUNT * 2 + 1;
	rootSignatureDesc.pParameters = rootParameters;
	if (createInfo.ulPushConstantSizeBytes > 0)
	{
		const uint32_t pushConstantRootParameterIndex = RENDERER_TEXTURE_SLOT_COUNT * 2 + 1;
		rootParameters[pushConstantRootParameterIndex].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
		rootParameters[pushConstantRootParameterIndex].Constants.ShaderRegister = 0;
		rootParameters[pushConstantRootParameterIndex].Constants.RegisterSpace = 0;
		rootParameters[pushConstantRootParameterIndex].Constants.Num32BitValues = createInfo.ulPushConstantSizeBytes / 4;
		rootParameters[pushConstantRootParameterIndex].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
		rootSignatureDesc.NumParameters = RENDERER_TEXTURE_SLOT_COUNT * 2 + 2;
	}
	rootSignatureDesc.NumStaticSamplers = 0;
	rootSignatureDesc.pStaticSamplers = NULL;
	rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
	Microsoft::WRL::ComPtr<ID3DBlob> serializedRootSignature;
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1,
		&serializedRootSignature, &errorBlob);
	if (FAILED(hr)) return false;

	PipelineResource resource = {};
	hr = m_device->CreateRootSignature(0, serializedRootSignature->GetBufferPointer(),
		serializedRootSignature->GetBufferSize(), IID_PPV_ARGS(&resource.pRootSignature));
	if (FAILED(hr)) return false;
	D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc = {};
	pipelineDesc.pRootSignature = resource.pRootSignature.Get();
	pipelineDesc.VS.pShaderBytecode = createInfo.pVertexShader;
	pipelineDesc.VS.BytecodeLength = static_cast<SIZE_T>(createInfo.ullVertexShaderSizeBytes);
	pipelineDesc.PS.pShaderBytecode = createInfo.pPixelShader;
	pipelineDesc.PS.BytecodeLength = static_cast<SIZE_T>(createInfo.ullPixelShaderSizeBytes);
	D3D12_RENDER_TARGET_BLEND_DESC& blend = pipelineDesc.BlendState.RenderTarget[0];
	blend.BlendEnable = FALSE;
	blend.LogicOpEnable = FALSE;
	blend.SrcBlend = D3D12_BLEND_ONE;
	blend.DestBlend = D3D12_BLEND_ZERO;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	blend.SrcBlendAlpha = D3D12_BLEND_ONE;
	blend.DestBlendAlpha = D3D12_BLEND_ZERO;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	blend.LogicOp = D3D12_LOGIC_OP_NOOP;
	blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	if (!createInfo.bDepthOnly && createInfo.eBlendMode != RENDERER_BLEND_OPAQUE)
	{
		blend.BlendEnable = TRUE;
		switch (createInfo.eBlendMode)
		{
		case RENDERER_BLEND_ALPHA:
			blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
			blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
			blend.SrcBlendAlpha = D3D12_BLEND_ONE;
			blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
			break;
		case RENDERER_BLEND_ADDITIVE:
			blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
			blend.DestBlend = D3D12_BLEND_ONE;
			blend.SrcBlendAlpha = D3D12_BLEND_ONE;
			blend.DestBlendAlpha = D3D12_BLEND_ONE;
			break;
		case RENDERER_BLEND_SUBTRACTIVE_ALPHA:
			blend.SrcBlend = D3D12_BLEND_ZERO;
			blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
			blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
			blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
			break;
		case RENDERER_BLEND_COLOR:
			blend.SrcBlend = D3D12_BLEND_SRC_COLOR;
			blend.DestBlend = D3D12_BLEND_INV_SRC_COLOR;
			blend.SrcBlendAlpha = D3D12_BLEND_SRC_ALPHA;
			blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
			break;
		case RENDERER_BLEND_ADDITIVE_COLOR:
			blend.SrcBlend = D3D12_BLEND_SRC_COLOR;
			blend.DestBlend = D3D12_BLEND_ONE;
			blend.SrcBlendAlpha = D3D12_BLEND_SRC_ALPHA;
			blend.DestBlendAlpha = D3D12_BLEND_ONE;
			break;
		case RENDERER_BLEND_SUBTRACTIVE_COLOR:
			blend.SrcBlend = D3D12_BLEND_ZERO;
			blend.DestBlend = D3D12_BLEND_INV_SRC_COLOR;
			blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
			blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
			break;
		default:
			return false;
		}
	}
	pipelineDesc.SampleMask = UINT_MAX;
	pipelineDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	pipelineDesc.RasterizerState.CullMode = createInfo.eCullMode == RENDERER_CULL_BACK ? D3D12_CULL_MODE_BACK :
		(createInfo.eCullMode == RENDERER_CULL_FRONT ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE);
	pipelineDesc.RasterizerState.DepthClipEnable = TRUE;
	pipelineDesc.DepthStencilState.DepthEnable = FALSE;
	if ((createInfo.ulDepthFlags & ~(RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE)) != 0 ||
		((createInfo.ulDepthFlags & RENDERER_DEPTH_WRITE) != 0 && (createInfo.ulDepthFlags & RENDERER_DEPTH_TEST) == 0))
	{
		return false;
	}
	const bool depthEnabled = (createInfo.ulDepthFlags & RENDERER_DEPTH_TEST) != 0;
	pipelineDesc.DepthStencilState.DepthEnable = depthEnabled ? TRUE : FALSE;
	pipelineDesc.DepthStencilState.DepthWriteMask = (createInfo.ulDepthFlags & RENDERER_DEPTH_WRITE) != 0 ?
		D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
	switch (createInfo.eDepthCompare)
	{
	case RENDERER_DEPTH_LESS: pipelineDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS; break;
	case RENDERER_DEPTH_LESS_EQUAL: pipelineDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; break;
	case RENDERER_DEPTH_GREATER: pipelineDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER; break;
	case RENDERER_DEPTH_GREATER_EQUAL: pipelineDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL; break;
	case RENDERER_DEPTH_ALWAYS: pipelineDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS; break;
	default: return false;
	}
	pipelineDesc.DepthStencilState.StencilEnable = createInfo.bStencilTest ? TRUE : FALSE;
	pipelineDesc.DepthStencilState.StencilReadMask = static_cast<UINT8>(createInfo.ulStencilReadMask);
	pipelineDesc.DepthStencilState.StencilWriteMask = static_cast<UINT8>(createInfo.ulStencilWriteMask);
	auto mapStencilCompare = [](RendererStencilCompare compare, D3D12_COMPARISON_FUNC* pResult) -> bool
	{
		switch (compare)
		{
		case RENDERER_STENCIL_NEVER: *pResult = D3D12_COMPARISON_FUNC_NEVER; return true;
		case RENDERER_STENCIL_LESS: *pResult = D3D12_COMPARISON_FUNC_LESS; return true;
		case RENDERER_STENCIL_EQUAL: *pResult = D3D12_COMPARISON_FUNC_EQUAL; return true;
		case RENDERER_STENCIL_LESS_EQUAL: *pResult = D3D12_COMPARISON_FUNC_LESS_EQUAL; return true;
		case RENDERER_STENCIL_GREATER: *pResult = D3D12_COMPARISON_FUNC_GREATER; return true;
		case RENDERER_STENCIL_NOT_EQUAL: *pResult = D3D12_COMPARISON_FUNC_NOT_EQUAL; return true;
		case RENDERER_STENCIL_GREATER_EQUAL: *pResult = D3D12_COMPARISON_FUNC_GREATER_EQUAL; return true;
		case RENDERER_STENCIL_ALWAYS: *pResult = D3D12_COMPARISON_FUNC_ALWAYS; return true;
		default: return false;
		}
	};
	auto mapStencilOperation = [](RendererStencilOperation operation, D3D12_STENCIL_OP* pResult) -> bool
	{
		switch (operation)
		{
		case RENDERER_STENCIL_KEEP: *pResult = D3D12_STENCIL_OP_KEEP; return true;
		case RENDERER_STENCIL_ZERO: *pResult = D3D12_STENCIL_OP_ZERO; return true;
		case RENDERER_STENCIL_REPLACE: *pResult = D3D12_STENCIL_OP_REPLACE; return true;
		case RENDERER_STENCIL_INCREMENT_SATURATE: *pResult = D3D12_STENCIL_OP_INCR_SAT; return true;
		case RENDERER_STENCIL_DECREMENT_SATURATE: *pResult = D3D12_STENCIL_OP_DECR_SAT; return true;
		case RENDERER_STENCIL_INVERT: *pResult = D3D12_STENCIL_OP_INVERT; return true;
		case RENDERER_STENCIL_INCREMENT_WRAP: *pResult = D3D12_STENCIL_OP_INCR; return true;
		case RENDERER_STENCIL_DECREMENT_WRAP: *pResult = D3D12_STENCIL_OP_DECR; return true;
		default: return false;
		}
	};
	auto mapStencilFace = [&](const RendererStencilFaceState& source, D3D12_DEPTH_STENCILOP_DESC* pResult) -> bool
	{
		return mapStencilCompare(source.eCompare, &pResult->StencilFunc) &&
			mapStencilOperation(source.eFail, &pResult->StencilFailOp) &&
			mapStencilOperation(source.eDepthFail, &pResult->StencilDepthFailOp) &&
			mapStencilOperation(source.ePass, &pResult->StencilPassOp);
	};
	if (!mapStencilFace(createInfo.xFrontStencil, &pipelineDesc.DepthStencilState.FrontFace) ||
		!mapStencilFace(createInfo.xBackStencil, &pipelineDesc.DepthStencilState.BackFace)) return false;
	pipelineDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	pipelineDesc.InputLayout.pInputElementDescs = inputElements.data();
	pipelineDesc.InputLayout.NumElements = static_cast<UINT>(inputElements.size());
	pipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	switch (createInfo.eTopology)
	{
	case RENDERER_TOPOLOGY_TRIANGLE_LIST: pipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; break;
	case RENDERER_TOPOLOGY_LINE_LIST: pipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; break;
	case RENDERER_TOPOLOGY_POINT_LIST: pipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT; break;
	default: return false;
	}
	pipelineDesc.NumRenderTargets = createInfo.bDepthOnly ? 0 : 1;
	if (!createInfo.bDepthOnly) pipelineDesc.RTVFormats[0] = createInfo.eRenderTargetFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
	pipelineDesc.SampleDesc.Count = 1;
	hr = m_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&resource.pPipelineState));
	if (FAILED(hr)) return false;
	resource.topologyType = pipelineDesc.PrimitiveTopologyType;
	resource.ulVertexStrideBytes = createInfo.ulVertexStrideBytes;
	resource.ulPushConstantSizeBytes = createInfo.ulPushConstantSizeBytes;
	resource.eRenderTargetFormat = createInfo.eRenderTargetFormat;
	resource.bDepthOnly = createInfo.bDepthOnly != 0;
	resource.ulStencilReference = createInfo.ulStencilReference;
	resource.bStencilTest = createInfo.bStencilTest != 0;
	if (m_pipelines.size() >= std::numeric_limits<uint32_t>::max()) return false;
	uint32_t index = 0;
	for (; index < m_pipelines.size(); ++index)
	{
		if (!m_pipelines[index].pPipelineState) break;
	}
	if (index == m_pipelines.size())
	{
		resource.ulGeneration = 1;
		m_pipelines.push_back(resource);
	}
	else
	{
		resource.ulGeneration = m_pipelines[index].ulGeneration;
		m_pipelines[index] = resource;
	}
	pHandle->ulIndex = index;
	pHandle->ulGeneration = m_pipelines[index].ulGeneration;
	pHandle->eBackend = RENDERER_BACKEND_DX12;
	return true;
}

void DX12Device::DestroyGraphicsPipeline(RendererPipelineHandle handle)
{
	if (m_frameOpen) return;
	const int index = FindPipeline(handle);
	if (index < 0) return;
	if (m_commandQueue && m_fence) WaitForFrame();
	PipelineResource& pipeline = m_pipelines[index];
	if (m_boundPipeline == index) m_boundPipeline = -1;
	pipeline.pPipelineState.Reset();
	pipeline.pRootSignature.Reset();
	++pipeline.ulGeneration;
	if (pipeline.ulGeneration == 0) pipeline.ulGeneration = 1;
}

int DX12Device::FindPipeline(RendererPipelineHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_DX12 || handle.ulIndex >= m_pipelines.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const PipelineResource& pipeline = m_pipelines[handle.ulIndex];
	if (!pipeline.pPipelineState || pipeline.ulGeneration != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
}

bool DX12Device::SetGraphicsPipeline(RendererPipelineHandle handle)
{
	const int index = FindPipeline(handle);
	if (!m_frameOpen || index < 0) return false;
	PipelineResource& pipeline = m_pipelines[index];
	if (m_activeRenderTarget >= 0 && !m_textures[m_activeRenderTarget].bDepthOnly && !pipeline.bDepthOnly &&
		pipeline.eRenderTargetFormat != m_textures[m_activeRenderTarget].eColorFormat) return false;
	m_commandList->SetGraphicsRootSignature(pipeline.pRootSignature.Get());
	m_commandList->SetPipelineState(pipeline.pPipelineState.Get());
	m_commandList->OMSetStencilRef(pipeline.ulStencilReference);
	ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get(), m_samplerHeap.Get() };
	m_commandList->SetDescriptorHeaps(2, heaps);
	D3D12_GPU_DESCRIPTOR_HANDLE defaultSampler = m_samplerHeap->GetGPUDescriptorHandleForHeapStart();
	defaultSampler.ptr += static_cast<UINT64>(2) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
	{
		m_commandList->SetGraphicsRootDescriptorTable(RENDERER_TEXTURE_SLOT_COUNT + slot, defaultSampler);
	}
	switch (pipeline.topologyType)
	{
	case D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE: m_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); break;
	case D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE: m_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST); break;
	case D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT: m_commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_POINTLIST); break;
	default: return false;
	}
	m_boundPipeline = index;
	m_vertexBufferBound = false;
	m_boundVertexCount = 0;
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot) m_boundTextures[slot] = -1;
	return true;
}

bool DX12Device::SetStencilReference(uint32_t ulReference)
{
	if (!m_frameOpen || !m_commandList || m_boundPipeline < 0 || !m_pipelines[m_boundPipeline].bStencilTest || ulReference > 0xff)
		return false;
	m_commandList->OMSetStencilRef(ulReference);
	return true;
}

bool DX12Device::SetVertexBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes)
{
	const int index = FindBuffer(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 || (m_buffers[index].ulUsageFlags & RENDERER_BUFFER_USAGE_VERTEX) == 0 ||
		ullOffsetBytes >= m_buffers[index].ullSizeBytes || m_buffers[index].pMappedData != NULL) return false;
	const uint64_t size = m_buffers[index].ullSizeBytes - ullOffsetBytes;
	if (size > UINT_MAX) return false;
	D3D12_VERTEX_BUFFER_VIEW view = {};
	ID3D12Resource* pResource = GetBufferResource(m_buffers[index]);
	if (pResource == NULL) return false;
	view.BufferLocation = pResource->GetGPUVirtualAddress() + ullOffsetBytes;
	view.SizeInBytes = static_cast<UINT>(size);
	view.StrideInBytes = m_pipelines[m_boundPipeline].ulVertexStrideBytes;
	m_commandList->IASetVertexBuffers(0, 1, &view);
	m_vertexBufferBound = true;
	m_boundVertexCount = size / view.StrideInBytes;
	return true;
}

bool DX12Device::SetIndexBuffer(RendererBufferHandle handle, RendererIndexFormat eFormat, uint64_t ullOffsetBytes)
{
	const int index = FindBuffer(handle);
	if (!m_frameOpen || index < 0 || (m_buffers[index].ulUsageFlags & RENDERER_BUFFER_USAGE_INDEX) == 0 ||
		ullOffsetBytes >= m_buffers[index].ullSizeBytes || m_buffers[index].pMappedData != NULL) return false;
	const UINT stride = eFormat == RENDERER_INDEX_UINT16 ? 2 : (eFormat == RENDERER_INDEX_UINT32 ? 4 : 0);
	if (stride == 0 || ullOffsetBytes % stride != 0 || m_buffers[index].ullSizeBytes - ullOffsetBytes > UINT_MAX) return false;
	ID3D12Resource* pResource = GetBufferResource(m_buffers[index]);
	if (pResource == NULL) return false;
	m_indexBufferView.BufferLocation = pResource->GetGPUVirtualAddress() + ullOffsetBytes;
	m_indexBufferView.SizeInBytes = static_cast<UINT>(m_buffers[index].ullSizeBytes - ullOffsetBytes);
	m_indexBufferView.Format = stride == 2 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT;
	m_commandList->IASetIndexBuffer(&m_indexBufferView);
	m_indexBufferBound = true;
	m_boundIndexCount = m_indexBufferView.SizeInBytes / stride;
	return true;
}

bool DX12Device::SetPushConstants(const void* pData, uint32_t ulSizeBytes)
{
	if (!m_frameOpen || m_boundPipeline < 0 || pData == NULL || ulSizeBytes == 0 || (ulSizeBytes & 3) != 0 ||
		ulSizeBytes != m_pipelines[m_boundPipeline].ulPushConstantSizeBytes) return false;
	m_commandList->SetGraphicsRoot32BitConstants(RENDERER_TEXTURE_SLOT_COUNT * 2 + 1, ulSizeBytes / 4, pData, 0);
	return true;
}

uint64_t DX12Device::GetUniformBufferOffsetAlignment() const
{
	return 256;
}

bool DX12Device::SetUniformBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullRangeBytes)
{
	const int index = FindBuffer(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 ||
		(m_buffers[index].ulUsageFlags & RENDERER_BUFFER_USAGE_UNIFORM) == 0 || m_buffers[index].pMappedData != NULL ||
		ullOffsetBytes > m_buffers[index].ullSizeBytes || ullOffsetBytes % 256 != 0)
	{
		return false;
	}
	const uint64_t range = ullRangeBytes == 0 ? m_buffers[index].ullSizeBytes - ullOffsetBytes : ullRangeBytes;
	if (range == 0 || range > 65536 || range > m_buffers[index].ullSizeBytes - ullOffsetBytes) return false;
	ID3D12Resource* pResource = GetBufferResource(m_buffers[index]);
	if (pResource == NULL) return false;
	m_commandList->SetGraphicsRootConstantBufferView(RENDERER_TEXTURE_SLOT_COUNT * 2,
		pResource->GetGPUVirtualAddress() + ullOffsetBytes);
	return true;
}

bool DX12Device::Draw(uint32_t ulVertexCount, uint32_t ulFirstVertex)
{
	if (!m_frameOpen || m_boundPipeline < 0 || !m_vertexBufferBound || ulVertexCount == 0 ||
		m_pipelines[m_boundPipeline].bDepthOnly != (m_activeRenderTarget >= 0 && m_textures[m_activeRenderTarget].bDepthOnly) ||
		(!m_pipelines[m_boundPipeline].bDepthOnly && m_pipelines[m_boundPipeline].eRenderTargetFormat !=
		(m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].eColorFormat : RENDERER_RENDER_TARGET_FORMAT_SURFACE)) ||
		ulFirstVertex > m_boundVertexCount || ulVertexCount > m_boundVertexCount - ulFirstVertex) return false;
	m_commandList->DrawInstanced(ulVertexCount, 1, ulFirstVertex, 0);
	return true;
}

bool DX12Device::DrawIndexed(uint32_t ulIndexCount, uint32_t ulFirstIndex, int32_t lBaseVertex)
{
	if (!m_frameOpen || m_boundPipeline < 0 || !m_vertexBufferBound || !m_indexBufferBound || ulIndexCount == 0 ||
		m_pipelines[m_boundPipeline].bDepthOnly != (m_activeRenderTarget >= 0 && m_textures[m_activeRenderTarget].bDepthOnly) ||
		(!m_pipelines[m_boundPipeline].bDepthOnly && m_pipelines[m_boundPipeline].eRenderTargetFormat !=
		(m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].eColorFormat : RENDERER_RENDER_TARGET_FORMAT_SURFACE)) ||
		ulFirstIndex > m_boundIndexCount || ulIndexCount > m_boundIndexCount - ulFirstIndex) return false;
	m_commandList->DrawIndexedInstanced(ulIndexCount, 1, ulFirstIndex, lBaseVertex, 0);
	return true;
}

bool DX12Device::CreateTexture(const RendererTextureCreateInfo& createInfo, RendererTextureHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	if (!m_device || !m_commandQueue || !m_commandList || !m_commandAllocator[0] || !m_fence ||
		!m_srvHeap || m_frameOpen || createInfo.ulWidth == 0 || createInfo.ulHeight == 0 ||
		createInfo.pInitialData == NULL || createInfo.ulWidth > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
		createInfo.ulHeight > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
		static_cast<uint64_t>(createInfo.ulWidth) > std::numeric_limits<uint64_t>::max() / createInfo.ulHeight / 4)
	{
		return false;
	}
	const uint64_t sourceRowPitch = static_cast<uint64_t>(createInfo.ulWidth) * 4;
	const uint64_t sourceSize = sourceRowPitch * createInfo.ulHeight;
	if (createInfo.ullInitialDataSizeBytes < sourceSize || sourceSize > std::numeric_limits<SIZE_T>::max()) return false;
	const uint32_t mipLevels = createInfo.ulMipLevels == 0 ? 1 : createInfo.ulMipLevels;
	std::vector<std::vector<unsigned char> > mipData;
	if (!RendererBuildRgba8MipChain(createInfo.pInitialData, createInfo.ulWidth, createInfo.ulHeight, mipLevels, &mipData)) return false;

	uint32_t index = 0;
	for (; index < kTextureCount; ++index)
	{
		if (index >= m_textures.size() || (!m_textures[index].pResource && !m_textures[index].pDepthStencil)) break;
	}
	if (index == kTextureCount) return false;
	if (index >= m_textures.size()) m_textures.resize(index + 1);

	D3D12_RESOURCE_DESC textureDesc = {};
	textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	textureDesc.Width = createInfo.ulWidth;
	textureDesc.Height = createInfo.ulHeight;
	textureDesc.DepthOrArraySize = 1;
	textureDesc.MipLevels = static_cast<UINT16>(mipLevels);
	textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	textureDesc.SampleDesc.Count = 1;
	textureDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	D3D12_HEAP_PROPERTIES defaultHeap = {};
	defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
	defaultHeap.CreationNodeMask = 1;
	defaultHeap.VisibleNodeMask = 1;
	Microsoft::WRL::ComPtr<ID3D12Resource> texture;
	HRESULT hr = m_device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST, NULL, IID_PPV_ARGS(&texture));
	if (FAILED(hr)) return false;

	std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(mipLevels);
	std::vector<UINT> rowCounts(mipLevels);
	std::vector<UINT64> rowSizes(mipLevels);
	UINT64 uploadSize = 0;
	m_device->GetCopyableFootprints(&textureDesc, 0, mipLevels, 0, &footprints[0], &rowCounts[0], &rowSizes[0], &uploadSize);
	if (uploadSize > std::numeric_limits<SIZE_T>::max()) return false;
	uint32_t mipWidth = createInfo.ulWidth;
	uint32_t mipHeight = createInfo.ulHeight;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		if (rowCounts[mip] != mipHeight || rowSizes[mip] != static_cast<UINT64>(mipWidth) * 4) return false;
		mipWidth = mipWidth > 1 ? mipWidth / 2 : 1;
		mipHeight = mipHeight > 1 ? mipHeight / 2 : 1;
	}
	D3D12_RESOURCE_DESC uploadDesc = {};
	uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	uploadDesc.Width = uploadSize;
	uploadDesc.Height = 1;
	uploadDesc.DepthOrArraySize = 1;
	uploadDesc.MipLevels = 1;
	uploadDesc.SampleDesc.Count = 1;
	uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
	D3D12_HEAP_PROPERTIES uploadHeap = {};
	uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
	uploadHeap.CreationNodeMask = 1;
	uploadHeap.VisibleNodeMask = 1;
	Microsoft::WRL::ComPtr<ID3D12Resource> upload;
	hr = m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&upload));
	if (FAILED(hr)) return false;
	D3D12_RANGE readRange = { 0, 0 };
	void* pUploadData = NULL;
	hr = upload->Map(0, &readRange, &pUploadData);
	if (FAILED(hr)) return false;
	mipWidth = createInfo.ulWidth;
	mipHeight = createInfo.ulHeight;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		const uint64_t rowPitch = static_cast<uint64_t>(mipWidth) * 4;
		for (uint32_t row = 0; row < rowCounts[mip]; ++row)
		{
			unsigned char* pDestination = static_cast<unsigned char*>(pUploadData) + footprints[mip].Offset +
				static_cast<uint64_t>(row) * footprints[mip].Footprint.RowPitch;
			const unsigned char* pSource = &mipData[mip][static_cast<size_t>(row) * rowPitch];
			std::memcpy(pDestination, pSource, static_cast<size_t>(rowPitch));
		}
		mipWidth = mipWidth > 1 ? mipWidth / 2 : 1;
		mipHeight = mipHeight > 1 ? mipHeight / 2 : 1;
	}
	D3D12_RANGE writtenRange = { 0, static_cast<SIZE_T>(uploadSize) };
	upload->Unmap(0, &writtenRange);
	if (FAILED(WaitForFrame())) return false;
	hr = m_commandAllocator[m_frameIndex]->Reset();
	if (FAILED(hr)) return false;
	hr = m_commandList->Reset(m_commandAllocator[m_frameIndex].Get(), NULL);
	if (FAILED(hr)) return false;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		D3D12_TEXTURE_COPY_LOCATION destination = {};
		destination.pResource = texture.Get();
		destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
		destination.SubresourceIndex = mip;
		D3D12_TEXTURE_COPY_LOCATION source = {};
		source.pResource = upload.Get();
		source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
		source.PlacedFootprint = footprints[mip];
		m_commandList->CopyTextureRegion(&destination, 0, 0, 0, &source, NULL);
	}
	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = texture.Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	m_commandList->ResourceBarrier(1, &barrier);
	hr = m_commandList->Close();
	if (FAILED(hr)) return false;
	ID3D12CommandList* commandLists[] = { m_commandList.Get() };
	m_commandQueue->ExecuteCommandLists(1, commandLists);
	hr = WaitForFrame();
	if (FAILED(hr)) return false;

	TextureResource& slot = m_textures[index];
	if (slot.ulGeneration == 0) slot.ulGeneration = 1;
	slot.pResource = texture;
	slot.pDepthStencil.Reset();
	slot.ulWidth = createInfo.ulWidth;
	slot.ulHeight = createInfo.ulHeight;
	slot.ulMipLevels = mipLevels;
	slot.eColorFormat = RENDERER_RENDER_TARGET_FORMAT_SURFACE;
	slot.eState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	slot.bRenderTarget = false;
	slot.bInitialized = true;
	slot.bDepthOnly = false;
	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = mipLevels;
	D3D12_CPU_DESCRIPTOR_HANDLE descriptor = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
	descriptor.ptr += static_cast<SIZE_T>(index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	m_device->CreateShaderResourceView(texture.Get(), &srvDesc, descriptor);
	pHandle->ulIndex = index;
	pHandle->ulGeneration = slot.ulGeneration;
	pHandle->eBackend = RENDERER_BACKEND_DX12;
	return true;
}

bool DX12Device::CreateRenderTarget(const RendererRenderTargetCreateInfo& createInfo, RendererTextureHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	if (!m_device || m_frameOpen || createInfo.bDepthOnly > 1 ||
		static_cast<uint32_t>(createInfo.eColorFormat) > RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ||
		createInfo.ulWidth == 0 || createInfo.ulHeight == 0 ||
		createInfo.ulWidth > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
		createInfo.ulHeight > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION) return false;
	if (!createInfo.bDepthOnly && createInfo.eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT &&
		!DX12SupportsSampledRenderTarget(m_device.Get(), DXGI_FORMAT_R32_FLOAT)) return false;
	uint32_t index = 0;
	for (; index < kTextureCount; ++index)
	{
		if (index >= m_textures.size() || (!m_textures[index].pResource && !m_textures[index].pDepthStencil)) break;
	}
	if (index == kTextureCount) return false;
	if (index >= m_textures.size()) m_textures.resize(index + 1);
	D3D12_HEAP_PROPERTIES heap = {};
	heap.Type = D3D12_HEAP_TYPE_DEFAULT;
	heap.CreationNodeMask = 1;
	heap.VisibleNodeMask = 1;
	D3D12_RESOURCE_DESC colorDesc = {};
	colorDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	colorDesc.Width = createInfo.ulWidth;
	colorDesc.Height = createInfo.ulHeight;
	colorDesc.DepthOrArraySize = 1;
	colorDesc.MipLevels = 1;
	colorDesc.Format = createInfo.eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT ?
		DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
	colorDesc.SampleDesc.Count = 1;
	colorDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	colorDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
	D3D12_CLEAR_VALUE colorClear = {};
	colorClear.Format = colorDesc.Format;
	Microsoft::WRL::ComPtr<ID3D12Resource> color;
	HRESULT hr = S_OK;
	if (!createInfo.bDepthOnly)
	{
		hr = m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &colorDesc,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &colorClear, IID_PPV_ARGS(&color));
		if (FAILED(hr)) return false;
	}
	D3D12_RESOURCE_DESC depthDesc = colorDesc;
	depthDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
	D3D12_CLEAR_VALUE depthClear = {};
	depthClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depthClear.DepthStencil.Depth = 1.0f;
	Microsoft::WRL::ComPtr<ID3D12Resource> depth;
	hr = m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &depthDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear, IID_PPV_ARGS(&depth));
	if (FAILED(hr)) return false;
	TextureResource& texture = m_textures[index];
	if (texture.ulGeneration == 0) texture.ulGeneration = 1;
	texture.pResource = color;
	texture.pDepthStencil = depth;
	texture.ulWidth = createInfo.ulWidth;
	texture.ulHeight = createInfo.ulHeight;
	texture.ulMipLevels = 1;
	texture.eColorFormat = createInfo.eColorFormat;
	texture.eState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	texture.bRenderTarget = true;
	texture.bInitialized = false;
	texture.bDepthOnly = createInfo.bDepthOnly != 0;
	texture.eDepthState = D3D12_RESOURCE_STATE_DEPTH_WRITE;
	D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
	srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srv.Format = colorDesc.Format;
	srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srv.Texture2D.MipLevels = 1;
	D3D12_CPU_DESCRIPTOR_HANDLE descriptor = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
	descriptor.ptr += static_cast<SIZE_T>(index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	if (color.Get() != NULL) m_device->CreateShaderResourceView(color.Get(), &srv, descriptor);
	D3D12_SHADER_RESOURCE_VIEW_DESC depthSrv = {};
	depthSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	depthSrv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	depthSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	depthSrv.Texture2D.MipLevels = 1;
	D3D12_CPU_DESCRIPTOR_HANDLE depthDescriptor = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
	depthDescriptor.ptr += static_cast<SIZE_T>(kTextureCount + index) *
		m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	m_device->CreateShaderResourceView(depth.Get(), &depthSrv, depthDescriptor);
	D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
	rtv.ptr += static_cast<SIZE_T>(kFrameCount + index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	if (color.Get() != NULL) m_device->CreateRenderTargetView(color.Get(), NULL, rtv);
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
	dsv.ptr += static_cast<SIZE_T>(kFrameCount + index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	m_device->CreateDepthStencilView(depth.Get(), &dsvDesc, dsv);
	pHandle->ulIndex = index;
	pHandle->ulGeneration = texture.ulGeneration;
	pHandle->eBackend = RENDERER_BACKEND_DX12;
	return true;
}

bool DX12Device::SetRenderTarget(RendererTextureHandle handle, float red, float green, float blue, float alpha)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || !m_commandList || index < 0 || !m_textures[index].bRenderTarget || index == m_activeRenderTarget)
		return false;
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
		if (m_boundTextures[slot] == index) return false;
	if (m_activeRenderTarget >= 0 && !SetDefaultRenderTarget()) return false;
	TextureResource& target = m_textures[index];
	D3D12_RESOURCE_BARRIER barrier = {};
	if (!target.bDepthOnly)
	{
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = target.pResource.Get();
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = target.eState;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		m_commandList->ResourceBarrier(1, &barrier);
		target.eState = D3D12_RESOURCE_STATE_RENDER_TARGET;
	}
	if (target.eDepthState != D3D12_RESOURCE_STATE_DEPTH_WRITE)
	{
		barrier.Transition.pResource = target.pDepthStencil.Get();
		barrier.Transition.StateBefore = target.eDepthState;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
		m_commandList->ResourceBarrier(1, &barrier);
		target.eDepthState = D3D12_RESOURCE_STATE_DEPTH_WRITE;
	}
	D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
	rtv.ptr += static_cast<SIZE_T>(kFrameCount + index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
	dsv.ptr += static_cast<SIZE_T>(kFrameCount + index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	m_commandList->OMSetRenderTargets(target.bDepthOnly ? 0 : 1, target.bDepthOnly ? NULL : &rtv, FALSE, &dsv);
	m_viewport.Width = static_cast<float>(target.ulWidth);
	m_viewport.Height = static_cast<float>(target.ulHeight);
	m_scissorRect.right = static_cast<LONG>(target.ulWidth);
	m_scissorRect.bottom = static_cast<LONG>(target.ulHeight);
	m_commandList->RSSetViewports(1, &m_viewport);
	m_commandList->RSSetScissorRects(1, &m_scissorRect);
	const float clear[] = { red, green, blue, alpha };
	if (!target.bDepthOnly) m_commandList->ClearRenderTargetView(rtv, clear, 0, NULL);
	m_commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, NULL);
	m_activeRenderTarget = index;
	return true;
}

bool DX12Device::SetDefaultRenderTarget()
{
	if (!m_frameOpen || !m_commandList) return false;
	if (m_activeRenderTarget >= 0)
	{
		TextureResource& target = m_textures[m_activeRenderTarget];
		D3D12_RESOURCE_BARRIER barrier = {};
		if (!target.bDepthOnly)
		{
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = target.pResource.Get();
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			m_commandList->ResourceBarrier(1, &barrier);
			target.eState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		}
		D3D12_RESOURCE_BARRIER depthBarrier = {};
		depthBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		depthBarrier.Transition.pResource = target.pDepthStencil.Get();
		depthBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		depthBarrier.Transition.StateBefore = target.eDepthState;
		depthBarrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		m_commandList->ResourceBarrier(1, &depthBarrier);
		target.eDepthState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		target.bInitialized = true;
		m_activeRenderTarget = -1;
	}
	D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
	rtv.ptr += static_cast<SIZE_T>(m_frameIndex) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
	dsv.ptr += static_cast<SIZE_T>(m_frameIndex) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	m_commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
	m_viewport.Width = static_cast<float>(m_width);
	m_viewport.Height = static_cast<float>(m_height);
	m_scissorRect.right = static_cast<LONG>(m_width);
	m_scissorRect.bottom = static_cast<LONG>(m_height);
	m_commandList->RSSetViewports(1, &m_viewport);
	m_commandList->RSSetScissorRects(1, &m_scissorRect);
	return true;
}

bool DX12Device::ClearRenderTargetRegion(RendererTextureHandle handle, const RendererScissorRect& rect,
	float red, float green, float blue, float alpha, float depth)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || !m_commandList || index < 0 || index != m_activeRenderTarget || !m_textures[index].bRenderTarget ||
		depth != depth || depth < 0.0f || depth > 1.0f) return false;
	const TextureResource& target = m_textures[index];
	const int64_t right = static_cast<int64_t>(rect.lX) + rect.ulWidth;
	const int64_t bottom = static_cast<int64_t>(rect.lY) + rect.ulHeight;
	const int64_t leftClipped = rect.lX < 0 ? 0 : (rect.lX > target.ulWidth ? target.ulWidth : rect.lX);
	const int64_t topClipped = rect.lY < 0 ? 0 : (rect.lY > target.ulHeight ? target.ulHeight : rect.lY);
	int64_t rightClipped = right < 0 ? 0 : (right > target.ulWidth ? target.ulWidth : right);
	int64_t bottomClipped = bottom < 0 ? 0 : (bottom > target.ulHeight ? target.ulHeight : bottom);
	if (rightClipped < leftClipped) rightClipped = leftClipped;
	if (bottomClipped < topClipped) bottomClipped = topClipped;
	if (rightClipped == leftClipped || bottomClipped == topClipped) return true;
	D3D12_RECT clearRect = {};
	clearRect.left = static_cast<LONG>(leftClipped);
	clearRect.top = static_cast<LONG>(topClipped);
	clearRect.right = static_cast<LONG>(rightClipped);
	clearRect.bottom = static_cast<LONG>(bottomClipped);
	if (!target.bDepthOnly)
	{
		D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
		rtv.ptr += static_cast<SIZE_T>(kFrameCount + index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		const float clearColour[] = { red, green, blue, alpha };
		m_commandList->ClearRenderTargetView(rtv, clearColour, 1, &clearRect);
	}
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
	dsv.ptr += static_cast<SIZE_T>(kFrameCount + index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	m_commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, depth, 0, 1, &clearRect);
	return true;
}

bool DX12Device::SetRenderTargetDepthTexture(RendererTextureHandle handle, uint32_t ulSlot,
	RendererTextureFilter eFilter, RendererTextureAddressMode eAddressMode)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 || ulSlot >= RENDERER_TEXTURE_SLOT_COUNT ||
		!m_textures[index].bRenderTarget || !m_textures[index].bInitialized || index == m_activeRenderTarget ||
		(eFilter != RENDERER_TEXTURE_FILTER_POINT && eFilter != RENDERER_TEXTURE_FILTER_LINEAR) ||
		(eAddressMode != RENDERER_TEXTURE_ADDRESS_WRAP && eAddressMode != RENDERER_TEXTURE_ADDRESS_CLAMP)) return false;
	ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get(), m_samplerHeap.Get() };
	m_commandList->SetDescriptorHeaps(2, heaps);
	D3D12_GPU_DESCRIPTOR_HANDLE descriptor = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
	descriptor.ptr += static_cast<UINT64>(kTextureCount + index) *
		m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	m_commandList->SetGraphicsRootDescriptorTable(ulSlot, descriptor);
	const uint32_t samplerIndex = static_cast<uint32_t>(eFilter) * 2 + static_cast<uint32_t>(eAddressMode);
	D3D12_GPU_DESCRIPTOR_HANDLE sampler = m_samplerHeap->GetGPUDescriptorHandleForHeapStart();
	sampler.ptr += static_cast<UINT64>(samplerIndex) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
	m_commandList->SetGraphicsRootDescriptorTable(RENDERER_TEXTURE_SLOT_COUNT + ulSlot, sampler);
	m_boundTextures[ulSlot] = index;
	return true;
}

bool DX12Device::UpdateTexture(RendererTextureHandle handle, const void* pData, uint64_t ullDataSizeBytes)
{
	const int index = FindTexture(handle);
	if (index < 0 || m_textures[index].bRenderTarget || pData == NULL || m_frameOpen || !m_commandQueue || !m_commandList ||
		!m_commandAllocator[m_frameIndex] || !m_fence) return false;
	const uint64_t sourceRowPitch = static_cast<uint64_t>(m_textures[index].ulWidth) * 4;
	const uint64_t sourceSize = sourceRowPitch * m_textures[index].ulHeight;
	if (ullDataSizeBytes < sourceSize || sourceSize > std::numeric_limits<SIZE_T>::max()) return false;
	std::vector<std::vector<unsigned char> > mipData;
	if (!RendererBuildRgba8MipChain(pData, m_textures[index].ulWidth, m_textures[index].ulHeight,
		m_textures[index].ulMipLevels, &mipData)) return false;
	if (FAILED(WaitForFrame())) return false;

	const D3D12_RESOURCE_DESC textureDesc = m_textures[index].pResource->GetDesc();
	const uint32_t mipLevels = m_textures[index].ulMipLevels;
	std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(mipLevels);
	std::vector<UINT> rowCounts(mipLevels);
	std::vector<UINT64> rowSizes(mipLevels);
	UINT64 uploadSize = 0;
	m_device->GetCopyableFootprints(&textureDesc, 0, mipLevels, 0, &footprints[0], &rowCounts[0], &rowSizes[0], &uploadSize);
	if (uploadSize > std::numeric_limits<SIZE_T>::max()) return false;
	uint32_t mipWidth = m_textures[index].ulWidth;
	uint32_t mipHeight = m_textures[index].ulHeight;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		if (rowCounts[mip] != mipHeight || rowSizes[mip] != static_cast<UINT64>(mipWidth) * 4) return false;
		mipWidth = mipWidth > 1 ? mipWidth / 2 : 1;
		mipHeight = mipHeight > 1 ? mipHeight / 2 : 1;
	}
	D3D12_RESOURCE_DESC uploadDesc = {};
	uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	uploadDesc.Width = uploadSize;
	uploadDesc.Height = 1;
	uploadDesc.DepthOrArraySize = 1;
	uploadDesc.MipLevels = 1;
	uploadDesc.SampleDesc.Count = 1;
	uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
	D3D12_HEAP_PROPERTIES uploadHeap = {};
	uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
	uploadHeap.CreationNodeMask = 1;
	uploadHeap.VisibleNodeMask = 1;
	Microsoft::WRL::ComPtr<ID3D12Resource> upload;
	if (FAILED(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&upload)))) return false;
	D3D12_RANGE readRange = { 0, 0 };
	void* pUploadData = NULL;
	if (FAILED(upload->Map(0, &readRange, &pUploadData))) return false;
	mipWidth = m_textures[index].ulWidth;
	mipHeight = m_textures[index].ulHeight;
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		const uint64_t rowPitch = static_cast<uint64_t>(mipWidth) * 4;
		for (uint32_t row = 0; row < rowCounts[mip]; ++row)
		{
			unsigned char* pDestination = static_cast<unsigned char*>(pUploadData) + footprints[mip].Offset +
				static_cast<uint64_t>(row) * footprints[mip].Footprint.RowPitch;
			const unsigned char* pSource = &mipData[mip][static_cast<size_t>(row) * rowPitch];
			std::memcpy(pDestination, pSource, static_cast<size_t>(rowPitch));
		}
		mipWidth = mipWidth > 1 ? mipWidth / 2 : 1;
		mipHeight = mipHeight > 1 ? mipHeight / 2 : 1;
	}
	D3D12_RANGE writtenRange = { 0, static_cast<SIZE_T>(uploadSize) };
	upload->Unmap(0, &writtenRange);
	if (FAILED(m_commandAllocator[m_frameIndex]->Reset()) ||
		FAILED(m_commandList->Reset(m_commandAllocator[m_frameIndex].Get(), NULL))) return false;
	D3D12_RESOURCE_BARRIER toCopy = {};
	toCopy.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	toCopy.Transition.pResource = m_textures[index].pResource.Get();
	toCopy.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	toCopy.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	toCopy.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
	m_commandList->ResourceBarrier(1, &toCopy);
	for (uint32_t mip = 0; mip < mipLevels; ++mip)
	{
		D3D12_TEXTURE_COPY_LOCATION destination = {};
		destination.pResource = m_textures[index].pResource.Get();
		destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
		destination.SubresourceIndex = mip;
		D3D12_TEXTURE_COPY_LOCATION source = {};
		source.pResource = upload.Get();
		source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
		source.PlacedFootprint = footprints[mip];
		m_commandList->CopyTextureRegion(&destination, 0, 0, 0, &source, NULL);
	}
	D3D12_RESOURCE_BARRIER toShader = toCopy;
	toShader.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
	toShader.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	m_commandList->ResourceBarrier(1, &toShader);
	if (FAILED(m_commandList->Close())) return false;
	ID3D12CommandList* commandLists[] = { m_commandList.Get() };
	m_commandQueue->ExecuteCommandLists(1, commandLists);
	return SUCCEEDED(WaitForFrame());
}

int DX12Device::FindTexture(RendererTextureHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_DX12 || handle.ulIndex >= m_textures.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const TextureResource& texture = m_textures[handle.ulIndex];
	if ((!texture.pResource && !texture.pDepthStencil) || texture.ulGeneration != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
}

void DX12Device::DestroyTexture(RendererTextureHandle handle)
{
	if (m_frameOpen) return;
	const int index = FindTexture(handle);
	if (index < 0 || FAILED(WaitForFrame())) return;
	TextureResource& texture = m_textures[index];
	texture.pResource.Reset();
	texture.pDepthStencil.Reset();
	texture.ulWidth = 0;
	texture.ulHeight = 0;
	texture.ulMipLevels = 0;
	texture.eColorFormat = RENDERER_RENDER_TARGET_FORMAT_SURFACE;
	texture.bRenderTarget = false;
	texture.bInitialized = false;
	texture.bDepthOnly = false;
	++texture.ulGeneration;
	if (texture.ulGeneration == 0) texture.ulGeneration = 1;
}

bool DX12Device::SetTexture(RendererTextureHandle handle, uint32_t ulSlot, RendererTextureFilter eFilter,
	RendererTextureAddressMode eAddressMode)
{
	const int index = FindTexture(handle);
	if (!m_frameOpen || m_boundPipeline < 0 || index < 0 || ulSlot >= RENDERER_TEXTURE_SLOT_COUNT ||
		(m_textures[index].bRenderTarget && (!m_textures[index].bInitialized || m_textures[index].bDepthOnly)) ||
		(eFilter != RENDERER_TEXTURE_FILTER_POINT && eFilter != RENDERER_TEXTURE_FILTER_LINEAR) ||
		(eAddressMode != RENDERER_TEXTURE_ADDRESS_WRAP && eAddressMode != RENDERER_TEXTURE_ADDRESS_CLAMP)) return false;
	if (index == m_activeRenderTarget) return false;
	if (eFilter == RENDERER_TEXTURE_FILTER_LINEAR && m_textures[index].bRenderTarget &&
		m_textures[index].eColorFormat == RENDERER_RENDER_TARGET_FORMAT_R32_FLOAT &&
		!DX12SupportsLinearSample(m_device.Get(), DXGI_FORMAT_R32_FLOAT)) return false;
	ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get(), m_samplerHeap.Get() };
	m_commandList->SetDescriptorHeaps(2, heaps);
	D3D12_GPU_DESCRIPTOR_HANDLE descriptor = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
	descriptor.ptr += static_cast<UINT64>(index) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	m_commandList->SetGraphicsRootDescriptorTable(ulSlot, descriptor);
	const uint32_t samplerIndex = static_cast<uint32_t>(eFilter) * 2 + static_cast<uint32_t>(eAddressMode);
	D3D12_GPU_DESCRIPTOR_HANDLE sampler = m_samplerHeap->GetGPUDescriptorHandleForHeapStart();
	sampler.ptr += static_cast<UINT64>(samplerIndex) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
	m_commandList->SetGraphicsRootDescriptorTable(RENDERER_TEXTURE_SLOT_COUNT + ulSlot, sampler);
	m_boundTextures[ulSlot] = index;
	return true;
}

int DX12Device::FindBuffer(RendererBufferHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_DX12 || handle.ulIndex >= m_buffers.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const BufferResource& buffer = m_buffers[handle.ulIndex];
	if (!buffer.pResource || buffer.ulGeneration != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
}

ID3D12Resource* DX12Device::GetBufferResource(const BufferResource& buffer) const
{
	if ((buffer.ulUsageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0)
	{
		return m_frameIndex == 0 ? buffer.pResource.Get() : buffer.pSecondFrameResource.Get();
	}
	return buffer.pResource.Get();
}

HRESULT DX12Device::Initialise(HWND hWindow, unsigned int width, unsigned int height)
{
	if (hWindow == NULL || width == 0 || height == 0)
	{
		return E_INVALIDARG;
	}

	Shutdown();
	m_hWindow = hWindow;
	m_width = width;
	m_height = height;

	HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&m_factory));
	if (FAILED(hr)) return hr;

	hr = D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device));
	if (FAILED(hr)) return hr;
	if (m_factory)
	{
		const LUID deviceLuid = m_device->GetAdapterLuid();
		for (UINT adapterIndex = 0; ; ++adapterIndex)
		{
			Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
			const HRESULT adapterResult = m_factory->EnumAdapters1(adapterIndex, &adapter);
			if (adapterResult == DXGI_ERROR_NOT_FOUND || FAILED(adapterResult)) break;
			DXGI_ADAPTER_DESC1 description = {};
			if (FAILED(adapter->GetDesc1(&description)) || description.AdapterLuid.HighPart != deviceLuid.HighPart ||
				description.AdapterLuid.LowPart != deviceLuid.LowPart) continue;
			WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, m_deviceName,
				static_cast<int>(sizeof(m_deviceName)), NULL, NULL);
			break;
		}
	}
	if (m_deviceName[0] == 0) std::strcpy(m_deviceName, "Direct3D 12 device");
	D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
	srvHeapDesc.NumDescriptors = kTextureCount * 2;
	srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	hr = m_device->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&m_srvHeap));
	if (FAILED(hr)) return hr;
	D3D12_DESCRIPTOR_HEAP_DESC samplerHeapDesc = {};
	samplerHeapDesc.NumDescriptors = 4;
	samplerHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
	samplerHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	hr = m_device->CreateDescriptorHeap(&samplerHeapDesc, IID_PPV_ARGS(&m_samplerHeap));
	if (FAILED(hr)) return hr;
	D3D12_CPU_DESCRIPTOR_HANDLE samplerHandle = m_samplerHeap->GetCPUDescriptorHandleForHeapStart();
	const UINT samplerIncrement = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
	for (uint32_t filter = 0; filter < 2; ++filter)
	{
		for (uint32_t address = 0; address < 2; ++address)
		{
			D3D12_SAMPLER_DESC sampler = {};
			sampler.Filter = filter == RENDERER_TEXTURE_FILTER_POINT ? D3D12_FILTER_MIN_MAG_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR;
			const D3D12_TEXTURE_ADDRESS_MODE addressMode = address == RENDERER_TEXTURE_ADDRESS_WRAP ?
				D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
			sampler.AddressU = addressMode;
			sampler.AddressV = addressMode;
			sampler.AddressW = addressMode;
			sampler.MaxAnisotropy = 1;
			sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
			sampler.BorderColor[0] = sampler.BorderColor[1] = sampler.BorderColor[2] = sampler.BorderColor[3] = 1.0f;
			sampler.MinLOD = 0.0f;
			sampler.MaxLOD = D3D12_FLOAT32_MAX;
			m_device->CreateSampler(&sampler, samplerHandle);
			samplerHandle.ptr += samplerIncrement;
		}
	}

	D3D12_COMMAND_QUEUE_DESC queueDesc = {};
	queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	hr = m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_commandQueue));
	if (FAILED(hr)) return hr;

	DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
	swapChainDesc.Width = width;
	swapChainDesc.Height = height;
	swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc.SampleDesc.Count = 1;
	swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc.BufferCount = kFrameCount;
	swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	swapChainDesc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

	Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain;
	hr = m_factory->CreateSwapChainForHwnd(m_commandQueue.Get(), hWindow, &swapChainDesc, NULL, NULL, &swapChain);
	if (FAILED(hr)) return hr;
	hr = swapChain.As(&m_swapChain);
	if (FAILED(hr)) return hr;
	m_factory->MakeWindowAssociation(hWindow, DXGI_MWA_NO_ALT_ENTER);
	m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

	D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
	rtvHeapDesc.NumDescriptors = kFrameCount + kTextureCount;
	rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	hr = m_device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_rtvHeap));
	if (FAILED(hr)) return hr;
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		hr = m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_commandAllocator[i]));
		if (FAILED(hr)) return hr;
	}
	hr = m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_commandAllocator[0].Get(), NULL, IID_PPV_ARGS(&m_commandList));
	if (FAILED(hr)) return hr;
	hr = m_commandList->Close();
	if (FAILED(hr)) return hr;
	hr = m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence));
	if (FAILED(hr)) return hr;
	m_fenceEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
	if (m_fenceEvent == NULL) return HRESULT_FROM_WIN32(GetLastError());

	m_viewport.TopLeftX = 0.0f;
	m_viewport.TopLeftY = 0.0f;
	m_viewport.Width = static_cast<float>(width);
	m_viewport.Height = static_cast<float>(height);
	m_viewport.MinDepth = 0.0f;
	m_viewport.MaxDepth = 1.0f;
	m_scissorRect.left = 0;
	m_scissorRect.top = 0;
	m_scissorRect.right = static_cast<LONG>(width);
	m_scissorRect.bottom = static_cast<LONG>(height);

	return CreateRenderTargets();
}

void DX12Device::Shutdown()
{
	if (m_commandQueue && m_fence)
	{
		WaitForFrame();
	}
	ReleasePipelines();
	ReleaseTextures();
	ReleaseBuffers();
	ReleaseRenderTargets();
	m_captureReadback.Reset();
	m_capturePixels.clear();
	m_commandList.Reset();
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		m_commandAllocator[i].Reset();
	}
	m_rtvHeap.Reset();
	m_dsvHeap.Reset();
	m_srvHeap.Reset();
	m_samplerHeap.Reset();
	m_swapChain.Reset();
	m_commandQueue.Reset();
	m_fence.Reset();
	m_device.Reset();
	m_factory.Reset();
	if (m_fenceEvent != NULL)
	{
		CloseHandle(m_fenceEvent);
		m_fenceEvent = NULL;
	}
	m_hWindow = NULL;
	m_width = 0;
	m_height = 0;
	m_deviceName[0] = 0;
	m_frameIndex = 0;
	m_frameOpen = false;
	m_captureRequested = false;
	m_captureReady = false;
	m_captureWidth = 0;
	m_captureHeight = 0;
	m_captureRowPitch = 0;
	m_captureTotalBytes = 0;
	m_activeRenderTarget = -1;
	m_fenceValue = 0;
}

HRESULT DX12Device::BeginFrame(float red, float green, float blue, float alpha)
{
	if (!m_device || !m_swapChain || !m_commandList || m_frameOpen) return E_UNEXPECTED;

	HRESULT hr = m_commandAllocator[m_frameIndex]->Reset();
	if (FAILED(hr)) return hr;
	hr = m_commandList->Reset(m_commandAllocator[m_frameIndex].Get(), NULL);
	if (FAILED(hr)) return hr;
	m_commandList->RSSetViewports(1, &m_viewport);
	m_commandList->RSSetScissorRects(1, &m_scissorRect);

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = m_renderTargets[m_frameIndex].Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	m_commandList->ResourceBarrier(1, &barrier);

	D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
	rtv.ptr += static_cast<SIZE_T>(m_frameIndex) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
	dsv.ptr += static_cast<SIZE_T>(m_frameIndex) * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	m_commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
	const float clearColour[] = { red, green, blue, alpha };
	m_commandList->ClearRenderTargetView(rtv, clearColour, 0, NULL);
	m_commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, NULL);
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
	m_frameOpen = true;
	m_activeRenderTarget = -1;
	for (uint32_t i = 0; i < RENDERER_TEXTURE_SLOT_COUNT; ++i) m_boundTextures[i] = -1;
	return S_OK;
}

HRESULT DX12Device::EndFrame()
{
	if (!m_commandList || !m_commandQueue || !m_swapChain || !m_frameOpen) return E_UNEXPECTED;
	for (size_t i = 0; i < m_buffers.size(); ++i)
	{
		if ((m_buffers[i].ulUsageFlags & RENDERER_BUFFER_USAGE_DYNAMIC) != 0 && m_buffers[i].pMappedData != NULL)
			return E_UNEXPECTED;
	}
	if (m_activeRenderTarget >= 0 && !SetDefaultRenderTarget()) return E_UNEXPECTED;

	bool captureRecorded = false;
	if (m_captureRequested)
	{
		D3D12_RESOURCE_DESC sourceDesc = m_renderTargets[m_frameIndex]->GetDesc();
		D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = {};
		UINT rowCount = 0;
		UINT64 rowSize = 0;
		UINT64 totalBytes = 0;
		m_device->GetCopyableFootprints(&sourceDesc, 0, 1, 0, &footprint, &rowCount, &rowSize, &totalBytes);
		D3D12_HEAP_PROPERTIES heapProperties = {};
		heapProperties.Type = D3D12_HEAP_TYPE_READBACK;
		heapProperties.CreationNodeMask = 1;
		heapProperties.VisibleNodeMask = 1;
		D3D12_RESOURCE_DESC bufferDesc = {};
		bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		bufferDesc.Width = totalBytes;
		bufferDesc.Height = 1;
		bufferDesc.DepthOrArraySize = 1;
		bufferDesc.MipLevels = 1;
		bufferDesc.SampleDesc.Count = 1;
		bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		HRESULT captureResult = m_device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE,
			&bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST, NULL, IID_PPV_ARGS(&m_captureReadback));
		if (FAILED(captureResult))
		{
			m_captureRequested = false;
			m_captureReady = false;
		}
		else
		{
			D3D12_RESOURCE_BARRIER captureBarrier = {};
			captureBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			captureBarrier.Transition.pResource = m_renderTargets[m_frameIndex].Get();
			captureBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			captureBarrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			captureBarrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
			m_commandList->ResourceBarrier(1, &captureBarrier);
			D3D12_TEXTURE_COPY_LOCATION sourceLocation = {};
			sourceLocation.pResource = m_renderTargets[m_frameIndex].Get();
			sourceLocation.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			sourceLocation.SubresourceIndex = 0;
			D3D12_TEXTURE_COPY_LOCATION destinationLocation = {};
			destinationLocation.pResource = m_captureReadback.Get();
			destinationLocation.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			destinationLocation.PlacedFootprint = footprint;
			m_commandList->CopyTextureRegion(&destinationLocation, 0, 0, 0, &sourceLocation, NULL);
			captureBarrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
			captureBarrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
			m_commandList->ResourceBarrier(1, &captureBarrier);
			m_captureWidth = static_cast<uint32_t>(sourceDesc.Width);
			m_captureHeight = sourceDesc.Height;
			m_captureRowPitch = footprint.Footprint.RowPitch;
			m_captureTotalBytes = totalBytes;
			captureRecorded = true;
		}
	}
	if (!captureRecorded)
	{
		D3D12_RESOURCE_BARRIER barrier = {};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = m_renderTargets[m_frameIndex].Get();
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
		m_commandList->ResourceBarrier(1, &barrier);
	}
	HRESULT hr = m_commandList->Close();
	if (FAILED(hr))
	{
		m_frameOpen = false;
		return hr;
	}
	ID3D12CommandList* commandLists[] = { m_commandList.Get() };
	m_commandQueue->ExecuteCommandLists(1, commandLists);
	const HRESULT presentResult = m_swapChain->Present(1, 0);
	const HRESULT waitResult = WaitForFrame();
	if (captureRecorded && SUCCEEDED(waitResult))
	{
		D3D12_RANGE readRange = { 0, static_cast<SIZE_T>(m_captureTotalBytes) };
		void* pMapped = NULL;
		if (SUCCEEDED(m_captureReadback->Map(0, &readRange, &pMapped)))
		{
			const size_t rowBytes = static_cast<size_t>(m_captureWidth) * 4;
			try
			{
				m_capturePixels.resize(rowBytes * m_captureHeight);
				for (uint32_t y = 0; y < m_captureHeight; ++y)
					std::memcpy(&m_capturePixels[static_cast<size_t>(y) * rowBytes],
						static_cast<const uint8_t*>(pMapped) + static_cast<size_t>(y) * m_captureRowPitch, rowBytes);
				m_captureReady = true;
			}
			catch (...)
			{
				m_capturePixels.clear();
				m_captureReady = false;
			}
			m_captureReadback->Unmap(0, NULL);
		}
	}
	m_captureRequested = false;
	if (SUCCEEDED(presentResult)) m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
	m_frameOpen = false;
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
	if (FAILED(presentResult)) return presentResult;
	return waitResult;
}

bool DX12Device::RequestFrameReadback()
{
	if (!m_frameOpen || m_activeRenderTarget >= 0 || !m_device) return false;
	m_captureRequested = true;
	m_captureReady = false;
	return true;
}

bool DX12Device::GetFrameReadback(std::vector<uint8_t>* pRGBA, uint32_t* pWidth, uint32_t* pHeight)
{
	if (m_frameOpen || !m_captureReady || pRGBA == NULL || pWidth == NULL || pHeight == NULL) return false;
	*pWidth = m_captureWidth;
	*pHeight = m_captureHeight;
	pRGBA->swap(m_capturePixels);
	m_captureReady = false;
	return true;
}

HRESULT DX12Device::Resize(unsigned int width, unsigned int height)
{
	if (!m_swapChain || width == 0 || height == 0 || m_frameOpen) return E_INVALIDARG;
	HRESULT hr = WaitForFrame();
	if (FAILED(hr)) return hr;
	ReleaseRenderTargets();
	hr = m_swapChain->ResizeBuffers(kFrameCount, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 0);
	if (FAILED(hr)) return hr;
	m_width = width;
	m_height = height;
	m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
	m_viewport.Width = static_cast<float>(width);
	m_viewport.Height = static_cast<float>(height);
	m_scissorRect.right = static_cast<LONG>(width);
	m_scissorRect.bottom = static_cast<LONG>(height);
	return CreateRenderTargets();
}

bool DX12Device::SetScissorRect(const RendererScissorRect& rect)
{
	if (!m_frameOpen || !m_commandList) return false;
	const uint32_t targetWidth = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].ulWidth : m_width;
	const uint32_t targetHeight = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].ulHeight : m_height;
	const int64_t right = static_cast<int64_t>(rect.lX) + rect.ulWidth;
	const int64_t bottom = static_cast<int64_t>(rect.lY) + rect.ulHeight;
	int64_t leftClipped = rect.lX < 0 ? 0 : (rect.lX > targetWidth ? targetWidth : rect.lX);
	int64_t topClipped = rect.lY < 0 ? 0 : (rect.lY > targetHeight ? targetHeight : rect.lY);
	int64_t rightClipped = right < 0 ? 0 : (right > targetWidth ? targetWidth : right);
	int64_t bottomClipped = bottom < 0 ? 0 : (bottom > targetHeight ? targetHeight : bottom);
	if (rightClipped < leftClipped) rightClipped = leftClipped;
	if (bottomClipped < topClipped) bottomClipped = topClipped;
	D3D12_RECT scissor = {};
	scissor.left = static_cast<LONG>(leftClipped);
	scissor.top = static_cast<LONG>(topClipped);
	scissor.right = static_cast<LONG>(rightClipped);
	scissor.bottom = static_cast<LONG>(bottomClipped);
	m_commandList->RSSetScissorRects(1, &scissor);
	return true;
}

bool DX12Device::SetViewport(const RendererViewport& viewport)
{
	if (!m_frameOpen || !m_commandList || viewport.ulWidth == 0 || viewport.ulHeight == 0) return false;
	const uint32_t targetWidth = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].ulWidth : m_width;
	const uint32_t targetHeight = m_activeRenderTarget >= 0 ? m_textures[m_activeRenderTarget].ulHeight : m_height;
	if (viewport.ulX > targetWidth || viewport.ulY > targetHeight ||
		viewport.ulWidth > targetWidth - viewport.ulX || viewport.ulHeight > targetHeight - viewport.ulY) return false;
	D3D12_VIEWPORT nativeViewport = {};
	nativeViewport.TopLeftX = static_cast<float>(viewport.ulX);
	nativeViewport.TopLeftY = static_cast<float>(viewport.ulY);
	nativeViewport.Width = static_cast<float>(viewport.ulWidth);
	nativeViewport.Height = static_cast<float>(viewport.ulHeight);
	nativeViewport.MinDepth = 0.0f;
	nativeViewport.MaxDepth = 1.0f;
	m_commandList->RSSetViewports(1, &nativeViewport);
	return true;
}

ID3D12Device* DX12Device::GetDevice() const
{
	return m_device.Get();
}

ID3D12GraphicsCommandList* DX12Device::GetCommandList() const
{
	return m_commandList.Get();
}

HRESULT DX12Device::CreateRenderTargets()
{
	if (!m_device || !m_swapChain || !m_rtvHeap) return E_UNEXPECTED;
	if (!m_dsvHeap)
	{
		D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
		dsvHeapDesc.NumDescriptors = kFrameCount + kTextureCount;
		dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
		HRESULT hr = m_device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&m_dsvHeap));
		if (FAILED(hr)) return hr;
	}
	D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
	const UINT increment = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	const UINT dsvIncrement = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		HRESULT hr = m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_renderTargets[i]));
		if (FAILED(hr)) return hr;
		m_device->CreateRenderTargetView(m_renderTargets[i].Get(), NULL, rtv);
		D3D12_HEAP_PROPERTIES heapProperties = {};
		heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;
		heapProperties.CreationNodeMask = 1;
		heapProperties.VisibleNodeMask = 1;
		D3D12_RESOURCE_DESC depthDesc = {};
		depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		depthDesc.Width = m_width;
		depthDesc.Height = m_height;
		depthDesc.DepthOrArraySize = 1;
		depthDesc.MipLevels = 1;
		depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		depthDesc.SampleDesc.Count = 1;
		depthDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
		D3D12_CLEAR_VALUE clearValue = {};
		clearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		clearValue.DepthStencil.Depth = 1.0f;
		hr = m_device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &depthDesc,
			D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue, IID_PPV_ARGS(&m_depthStencil[i]));
		if (FAILED(hr)) return hr;
		D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
		dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
		m_device->CreateDepthStencilView(m_depthStencil[i].Get(), &dsvDesc, dsv);
		rtv.ptr += increment;
		dsv.ptr += dsvIncrement;
	}
	return S_OK;
}

HRESULT DX12Device::WaitForFrame()
{
	if (!m_commandQueue || !m_fence || m_fenceEvent == NULL) return E_UNEXPECTED;
	const UINT64 fenceToWait = ++m_fenceValue;
	HRESULT hr = m_commandQueue->Signal(m_fence.Get(), fenceToWait);
	if (FAILED(hr)) return hr;
	if (m_fence->GetCompletedValue() < fenceToWait)
	{
		hr = m_fence->SetEventOnCompletion(fenceToWait, m_fenceEvent);
		if (FAILED(hr)) return hr;
		WaitForSingleObject(m_fenceEvent, INFINITE);
	}
	return S_OK;
}

void DX12Device::ReleaseRenderTargets()
{
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		m_renderTargets[i].Reset();
		m_depthStencil[i].Reset();
	}
}

void DX12Device::ReleaseBuffers()
{
	for (size_t i = 0; i < m_buffers.size(); ++i)
	{
		if (m_buffers[i].pMappedData != NULL)
		{
			D3D12_RANGE writtenRange = { static_cast<SIZE_T>(m_buffers[i].ullMappedOffsetBytes),
				static_cast<SIZE_T>(m_buffers[i].ullMappedOffsetBytes + m_buffers[i].ullMappedSizeBytes) };
			ID3D12Resource* pResource = GetBufferResource(m_buffers[i]);
			if (pResource != NULL) pResource->Unmap(0, &writtenRange);
			m_buffers[i].pMappedData = NULL;
		}
		m_buffers[i].pResource.Reset();
		m_buffers[i].pSecondFrameResource.Reset();
		m_buffers[i].ullSizeBytes = 0;
		m_buffers[i].ulUsageFlags = 0;
		++m_buffers[i].ulGeneration;
		if (m_buffers[i].ulGeneration == 0) m_buffers[i].ulGeneration = 1;
	}
}

void DX12Device::ReleasePipelines()
{
	for (size_t i = 0; i < m_pipelines.size(); ++i)
	{
		m_pipelines[i].pPipelineState.Reset();
		m_pipelines[i].pRootSignature.Reset();
		++m_pipelines[i].ulGeneration;
		if (m_pipelines[i].ulGeneration == 0) m_pipelines[i].ulGeneration = 1;
	}
	m_boundPipeline = -1;
	m_vertexBufferBound = false;
	m_indexBufferBound = false;
	m_boundVertexCount = 0;
	m_boundIndexCount = 0;
}

void DX12Device::ReleaseTextures()
{
	for (size_t i = 0; i < m_textures.size(); ++i)
	{
		m_textures[i].pResource.Reset();
		m_textures[i].pDepthStencil.Reset();
		m_textures[i].ulWidth = 0;
		m_textures[i].ulHeight = 0;
		m_textures[i].ulMipLevels = 0;
		m_textures[i].eColorFormat = RENDERER_RENDER_TARGET_FORMAT_SURFACE;
		m_textures[i].bRenderTarget = false;
		m_textures[i].bInitialized = false;
		m_textures[i].bDepthOnly = false;
		m_textures[i].eDepthState = D3D12_RESOURCE_STATE_COMMON;
		++m_textures[i].ulGeneration;
		if (m_textures[i].ulGeneration == 0) m_textures[i].ulGeneration = 1;
	}
}

#endif // _WIN32
