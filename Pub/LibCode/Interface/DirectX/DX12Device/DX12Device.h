#ifndef INTERFACE_DX12DEVICE_H
#define INTERFACE_DX12DEVICE_H

#ifdef _WIN32

#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include "../../../Renderer/IRendererBackend.h"

class DX12Device : public IRendererBackend
{
public:
	DX12Device();
	~DX12Device();

	HRESULT Initialise(HWND hWindow, unsigned int width, unsigned int height);
	void Shutdown();
	HRESULT BeginFrame(float red, float green, float blue, float alpha);
	HRESULT EndFrame();
	HRESULT Resize(unsigned int width, unsigned int height);

	RendererBackendType GetBackendType() const override;
	bool Initialise(const RendererDeviceCreateInfo& createInfo) override;
	bool BeginRenderFrame(float red, float green, float blue, float alpha) override;
	bool EndRenderFrame() override;
	bool ResizeRenderSurface(uint32_t width, uint32_t height) override;
	RendererCapabilities GetCapabilities() const override;

	ID3D12Device* GetDevice() const;
	ID3D12GraphicsCommandList* GetCommandList() const;

private:
	static const unsigned int kFrameCount = 2;

	HRESULT CreateRenderTargets();
	HRESULT WaitForFrame();
	void ReleaseRenderTargets();

	HWND m_hWindow;
	unsigned int m_width;
	unsigned int m_height;
	unsigned int m_frameIndex;
	HANDLE m_fenceEvent;
	UINT64 m_fenceValue;
	D3D12_VIEWPORT m_viewport;
	D3D12_RECT m_scissorRect;
	Microsoft::WRL::ComPtr<IDXGIFactory4> m_factory;
	Microsoft::WRL::ComPtr<ID3D12Device> m_device;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_commandQueue;
	Microsoft::WRL::ComPtr<IDXGISwapChain3> m_swapChain;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> m_commandAllocator[kFrameCount];
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_commandList;
	Microsoft::WRL::ComPtr<ID3D12Resource> m_renderTargets[kFrameCount];
	Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
};

#endif // _WIN32

#endif // INTERFACE_DX12DEVICE_H
