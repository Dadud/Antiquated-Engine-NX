#ifdef _WIN32

#include "DX12Device.h"

#include <cstring>
#include <limits>

DX12Device::DX12Device()
	: m_hWindow(NULL)
	, m_width(0)
	, m_height(0)
	, m_frameIndex(0)
	, m_frameOpen(false)
	, m_fenceEvent(NULL)
	, m_fenceValue(0)
{
	ZeroMemory(&m_viewport, sizeof(m_viewport));
	ZeroMemory(&m_scissorRect, sizeof(m_scissorRect));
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
		// Capabilities report implemented renderer operations, not raw device limits.
		// Texture creation, pipelines, depth targets and compute dispatch are not exposed yet.
	}
	return capabilities;
}

bool DX12Device::CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle)
{
	if (pHandle == NULL) return false;
	pHandle->ulIndex = static_cast<uint32_t>(-1);
	pHandle->ulGeneration = 0;
	pHandle->eBackend = RENDERER_BACKEND_NONE;
	const uint32_t validFlags = RENDERER_BUFFER_USAGE_VERTEX | RENDERER_BUFFER_USAGE_INDEX | RENDERER_BUFFER_USAGE_UNIFORM;
	if (!m_device || createInfo.ullSizeBytes == 0 || createInfo.ulUsageFlags == 0 ||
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
	if (m_commandQueue && m_fence && FAILED(WaitForFrame())) return NULL;
	D3D12_RANGE readRange = { 0, 0 };
	void* pMappedData = NULL;
	if (FAILED(m_buffers[index].pResource->Map(0, &readRange, &pMappedData))) return NULL;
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
	m_buffers[index].pResource->Unmap(0, &writtenRange);
	m_buffers[index].pMappedData = NULL;
	m_buffers[index].ullMappedOffsetBytes = 0;
	m_buffers[index].ullMappedSizeBytes = 0;
	return true;
}

void DX12Device::DestroyBuffer(RendererBufferHandle handle)
{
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
	buffer.ullSizeBytes = 0;
	buffer.ulUsageFlags = 0;
	++buffer.ulGeneration;
	if (buffer.ulGeneration == 0) buffer.ulGeneration = 1;
}

int DX12Device::FindBuffer(RendererBufferHandle handle) const
{
	if (handle.eBackend != RENDERER_BACKEND_DX12 || handle.ulIndex >= m_buffers.size() ||
		handle.ulIndex > static_cast<uint32_t>(std::numeric_limits<int>::max())) return -1;
	const BufferResource& buffer = m_buffers[handle.ulIndex];
	if (!buffer.pResource || buffer.ulGeneration != handle.ulGeneration) return -1;
	return static_cast<int>(handle.ulIndex);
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
	rtvHeapDesc.NumDescriptors = kFrameCount;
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
	ReleaseBuffers();
	ReleaseRenderTargets();
	m_commandList.Reset();
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		m_commandAllocator[i].Reset();
	}
	m_rtvHeap.Reset();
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
	m_frameIndex = 0;
	m_frameOpen = false;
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
	m_commandList->OMSetRenderTargets(1, &rtv, FALSE, NULL);
	const float clearColour[] = { red, green, blue, alpha };
	m_commandList->ClearRenderTargetView(rtv, clearColour, 0, NULL);
	m_frameOpen = true;
	return S_OK;
}

HRESULT DX12Device::EndFrame()
{
	if (!m_commandList || !m_commandQueue || !m_swapChain || !m_frameOpen) return E_UNEXPECTED;

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = m_renderTargets[m_frameIndex].Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
	m_commandList->ResourceBarrier(1, &barrier);
	HRESULT hr = m_commandList->Close();
	if (FAILED(hr))
	{
		m_frameOpen = false;
		return hr;
	}
	ID3D12CommandList* commandLists[] = { m_commandList.Get() };
	m_commandQueue->ExecuteCommandLists(1, commandLists);
	hr = m_swapChain->Present(1, 0);
	if (FAILED(hr))
	{
		m_frameOpen = false;
		return hr;
	}
	m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
	m_frameOpen = false;
	return WaitForFrame();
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
	D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
	const UINT increment = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	for (unsigned int i = 0; i < kFrameCount; ++i)
	{
		HRESULT hr = m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_renderTargets[i]));
		if (FAILED(hr)) return hr;
		m_device->CreateRenderTargetView(m_renderTargets[i].Get(), NULL, rtv);
		rtv.ptr += increment;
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
			m_buffers[i].pResource->Unmap(0, &writtenRange);
			m_buffers[i].pMappedData = NULL;
		}
		m_buffers[i].pResource.Reset();
		m_buffers[i].ullSizeBytes = 0;
		m_buffers[i].ulUsageFlags = 0;
		++m_buffers[i].ulGeneration;
		if (m_buffers[i].ulGeneration == 0) m_buffers[i].ulGeneration = 1;
	}
}

#endif // _WIN32
