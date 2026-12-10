#ifndef INTERFACE_DX12DEVICE_H
#define INTERFACE_DX12DEVICE_H

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <vector>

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
	bool RequestFrameReadback() override;
	bool GetFrameReadback(std::vector<uint8_t>* pRGBA, uint32_t* pWidth, uint32_t* pHeight) override;
	bool ResizeRenderSurface(uint32_t width, uint32_t height) override;
	bool SetViewport(const RendererViewport& viewport) override;
	bool SetScissorRect(const RendererScissorRect& rect) override;
	RendererCapabilities GetCapabilities() const override;
	bool CreateBuffer(const RendererBufferCreateInfo& createInfo, RendererBufferHandle* pHandle) override;
	bool UpdateBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, const void* pData, uint64_t ullSizeBytes) override;
	void* MapBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes, uint64_t ullSizeBytes) override;
	bool UnmapBuffer(RendererBufferHandle handle, bool bWasWritten) override;
	void DestroyBuffer(RendererBufferHandle handle) override;
	bool CreateGraphicsPipeline(const RendererGraphicsPipelineCreateInfo& createInfo, RendererPipelineHandle* pHandle) override;
	void DestroyGraphicsPipeline(RendererPipelineHandle handle) override;
	bool SetGraphicsPipeline(RendererPipelineHandle handle) override;
	bool SetStencilReference(uint32_t ulReference) override;
	bool SetVertexBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes) override;
	bool SetIndexBuffer(RendererBufferHandle handle, RendererIndexFormat eFormat, uint64_t ullOffsetBytes) override;
	uint64_t GetUniformBufferOffsetAlignment() const override;
	bool SetUniformBuffer(RendererBufferHandle handle, uint64_t ullOffsetBytes = 0, uint64_t ullRangeBytes = 0) override;
	bool SetPushConstants(const void* pData, uint32_t ulSizeBytes) override;
	bool Draw(uint32_t ulVertexCount, uint32_t ulFirstVertex) override;
	bool DrawIndexed(uint32_t ulIndexCount, uint32_t ulFirstIndex, int32_t lBaseVertex) override;
	bool CreateTexture(const RendererTextureCreateInfo& createInfo, RendererTextureHandle* pHandle) override;
	bool CreateRenderTarget(const RendererRenderTargetCreateInfo& createInfo, RendererTextureHandle* pHandle) override;
	bool SetRenderTarget(RendererTextureHandle handle, float red, float green, float blue, float alpha) override;
	bool ClearRenderTargetRegion(RendererTextureHandle handle, const RendererScissorRect& rect,
		float red, float green, float blue, float alpha, float depth) override;
	bool SetDefaultRenderTarget() override;
	bool SetRenderTargetDepthTexture(RendererTextureHandle handle, uint32_t ulSlot,
		RendererTextureFilter eFilter, RendererTextureAddressMode eAddressMode) override;
	bool UpdateTexture(RendererTextureHandle handle, const void* pData, uint64_t ullDataSizeBytes) override;
	void DestroyTexture(RendererTextureHandle handle) override;
	bool SetTexture(RendererTextureHandle handle, uint32_t ulSlot, RendererTextureFilter eFilter,
		RendererTextureAddressMode eAddressMode) override;

	ID3D12Device* GetDevice() const;
	ID3D12GraphicsCommandList* GetCommandList() const;

private:
	static const unsigned int kFrameCount = 2;
	static const unsigned int kTextureCount = 128;
	struct BufferResource;

	HRESULT CreateRenderTargets();
	HRESULT WaitForFrame();
	void ReleaseRenderTargets();
	void ReleaseBuffers();
	void ReleasePipelines();
	void ReleaseTextures();
	int FindBuffer(RendererBufferHandle handle) const;
	ID3D12Resource* GetBufferResource(const BufferResource& buffer) const;
	int FindPipeline(RendererPipelineHandle handle) const;
	int FindTexture(RendererTextureHandle handle) const;

	struct BufferResource
	{
		Microsoft::WRL::ComPtr<ID3D12Resource> pResource;
		Microsoft::WRL::ComPtr<ID3D12Resource> pSecondFrameResource;
		uint64_t ullSizeBytes;
		uint32_t ulUsageFlags;
		uint32_t ulGeneration;
		void* pMappedData;
		uint64_t ullMappedOffsetBytes;
		uint64_t ullMappedSizeBytes;
	};

	struct PipelineResource
	{
		Microsoft::WRL::ComPtr<ID3D12RootSignature> pRootSignature;
		Microsoft::WRL::ComPtr<ID3D12PipelineState> pPipelineState;
		D3D12_PRIMITIVE_TOPOLOGY_TYPE topologyType;
		uint32_t ulVertexStrideBytes;
		uint32_t ulPushConstantSizeBytes;
	uint32_t ulStencilReference;
		uint32_t ulGeneration;
		RendererRenderTargetFormat eRenderTargetFormat;
		bool bDepthOnly;
		bool bStencilTest;
	};

	struct TextureResource
	{
		Microsoft::WRL::ComPtr<ID3D12Resource> pResource;
		Microsoft::WRL::ComPtr<ID3D12Resource> pDepthStencil;
		uint32_t ulWidth;
		uint32_t ulHeight;
		uint32_t ulMipLevels;
		uint32_t ulGeneration;
		RendererRenderTargetFormat eColorFormat;
		D3D12_RESOURCE_STATES eState;
		D3D12_RESOURCE_STATES eDepthState;
		bool bRenderTarget;
		bool bInitialized;
		bool bDepthOnly;
	};

	HWND m_hWindow;
	unsigned int m_width;
	unsigned int m_height;
	char m_deviceName[128];
	unsigned int m_frameIndex;
	bool m_frameOpen;
	bool m_captureRequested;
	bool m_captureReady;
	uint32_t m_captureWidth;
	uint32_t m_captureHeight;
	uint32_t m_captureRowPitch;
	uint64_t m_captureTotalBytes;
	int m_activeRenderTarget;
	int m_boundPipeline;
	bool m_vertexBufferBound;
	bool m_indexBufferBound;
	uint64_t m_boundVertexCount;
	uint64_t m_boundIndexCount;
	D3D12_INDEX_BUFFER_VIEW m_indexBufferView;
	HANDLE m_fenceEvent;
	UINT64 m_fenceValue;
	D3D12_VIEWPORT m_viewport;
	D3D12_RECT m_scissorRect;
	int m_boundTextures[RENDERER_TEXTURE_SLOT_COUNT];
	Microsoft::WRL::ComPtr<IDXGIFactory4> m_factory;
	Microsoft::WRL::ComPtr<ID3D12Device> m_device;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_commandQueue;
	Microsoft::WRL::ComPtr<IDXGISwapChain3> m_swapChain;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_dsvHeap;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_srvHeap;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_samplerHeap;
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> m_commandAllocator[kFrameCount];
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_commandList;
	Microsoft::WRL::ComPtr<ID3D12Resource> m_renderTargets[kFrameCount];
	Microsoft::WRL::ComPtr<ID3D12Resource> m_depthStencil[kFrameCount];
	Microsoft::WRL::ComPtr<ID3D12Resource> m_captureReadback;
	std::vector<uint8_t> m_capturePixels;
	Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
	std::vector<BufferResource> m_buffers;
	std::vector<PipelineResource> m_pipelines;
	std::vector<TextureResource> m_textures;
};

#endif // _WIN32

#endif // INTERFACE_DX12DEVICE_H
