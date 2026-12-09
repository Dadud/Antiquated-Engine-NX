#include <windows.h>
#include <wincodec.h>

#include "RendererSampleWICImageDecoder.h"

#include <cstdio>
#include <limits>

template <typename T>
class RendererSampleWICComPtr
{
public:
	RendererSampleWICComPtr() : m_pObject(NULL) {}
	~RendererSampleWICComPtr() { if (m_pObject != NULL) m_pObject->Release(); }
	T** Address() { if (m_pObject != NULL) { m_pObject->Release(); m_pObject = NULL; } return &m_pObject; }
	T* Get() const { return m_pObject; }
	T* operator->() const { return m_pObject; }

private:
	RendererSampleWICComPtr(const RendererSampleWICComPtr&);
	RendererSampleWICComPtr& operator=(const RendererSampleWICComPtr&);
	T* m_pObject;
};

class RendererSampleWICCOMScope
{
public:
	RendererSampleWICCOMScope()
	{
		const HRESULT result = CoInitializeEx(NULL, COINIT_MULTITHREADED);
		m_ready = SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
		m_uninitialize = SUCCEEDED(result);
	}
	~RendererSampleWICCOMScope() { if (m_uninitialize) CoUninitialize(); }
	bool IsReady() const { return m_ready; }

private:
	bool m_ready;
	bool m_uninitialize;
};

static bool RendererSampleReadImageFile(const char* szFilename, std::vector<unsigned char>* pFileData)
{
	if (szFilename == NULL || szFilename[0] == 0 || pFileData == NULL) return false;
	FILE* pFile = std::fopen(szFilename, "rb");
	if (pFile == NULL) return false;
	if (std::fseek(pFile, 0, SEEK_END) != 0)
	{
		std::fclose(pFile);
		return false;
	}
	long size = std::ftell(pFile);
	if (size <= 0 || std::fseek(pFile, 0, SEEK_SET) != 0)
	{
		std::fclose(pFile);
		return false;
	}
	pFileData->resize(static_cast<size_t>(size));
	const bool success = std::fread(pFileData->data(), 1, pFileData->size(), pFile) == pFileData->size();
	std::fclose(pFile);
	return success;
}

RendererSampleWICImageDecoder::RendererSampleWICImageDecoder()
	: m_pFileReadCallback(NULL)
	, m_pFileReadContext(NULL)
{
}

void RendererSampleWICImageDecoder::SetFileReadCallback(FileReadCallback pCallback, void* pContext)
{
	m_pFileReadCallback = pCallback;
	m_pFileReadContext = pContext;
}

bool RendererSampleWICImageDecoder::DecodeRGBA8(const byte* pbEncodedData, uint32_t ulEncodedSize,
	const char* szFilename, uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels)
{
	if (pulWidth == NULL || pulHeight == NULL || pPixels == NULL) return false;
	std::vector<unsigned char> fileData;
	if (pbEncodedData == NULL)
	{
		const bool readSuccess = m_pFileReadCallback != NULL ?
			m_pFileReadCallback(m_pFileReadContext, szFilename, &fileData) : RendererSampleReadImageFile(szFilename, &fileData);
		if (!readSuccess || fileData.empty() || fileData.size() > (std::numeric_limits<UINT>::max)()) return false;
		pbEncodedData = fileData.data();
		ulEncodedSize = static_cast<uint32_t>(fileData.size());
	}
	if (pbEncodedData == NULL || ulEncodedSize == 0) return false;

	RendererSampleWICCOMScope comScope;
	if (!comScope.IsReady()) return false;
	bool success = false;
	RendererSampleWICComPtr<IWICImagingFactory> factory;
	RendererSampleWICComPtr<IWICStream> stream;
	RendererSampleWICComPtr<IWICBitmapDecoder> decoder;
	RendererSampleWICComPtr<IWICBitmapFrameDecode> frame;
	RendererSampleWICComPtr<IWICFormatConverter> converter;
	UINT width = 0;
	UINT height = 0;
	uint64_t stride = 0;
	uint64_t pixelBytes = 0;

	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(factory.Address()))) ||
		FAILED(factory->CreateStream(stream.Address())) ||
		FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(pbEncodedData), ulEncodedSize)) ||
		FAILED(factory->CreateDecoderFromStream(stream.Get(), NULL, WICDecodeMetadataCacheOnLoad, decoder.Address())) ||
		FAILED(decoder->GetFrame(0, frame.Address())) || FAILED(frame->GetSize(&width, &height)) ||
		width == 0 || height == 0 ||
		FAILED(factory->CreateFormatConverter(converter.Address())) ||
		FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
			NULL, 0.0, WICBitmapPaletteTypeCustom)))
	{
		return false;
	}
	stride = static_cast<uint64_t>(width) * 4;
	pixelBytes = stride * height;
	if (stride > (std::numeric_limits<UINT>::max)() || pixelBytes > (std::numeric_limits<UINT>::max)() ||
		pixelBytes > (std::numeric_limits<size_t>::max)())
	{
		return false;
	}
	pPixels->resize(static_cast<size_t>(pixelBytes));
	if (SUCCEEDED(converter->CopyPixels(NULL, static_cast<UINT>(stride), static_cast<UINT>(pixelBytes), pPixels->data())))
	{
		*pulWidth = width;
		*pulHeight = height;
		success = true;
	}
	return success;
}
