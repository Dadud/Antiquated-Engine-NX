#ifndef RENDERER_SAMPLE_WIC_IMAGE_DECODER_H
#define RENDERER_SAMPLE_WIC_IMAGE_DECODER_H

#include "../Pub/LibCode/Engine/Renderer/EngineRendererModel.h"

class RendererSampleWICImageDecoder : public EngineRendererImageDecoder
{
public:
	typedef bool (*FileReadCallback)(void* pContext, const char* szFilename, std::vector<unsigned char>* pFileData);

	RendererSampleWICImageDecoder();
	void SetFileReadCallback(FileReadCallback pCallback, void* pContext);
	bool DecodeRGBA8(const byte* pbEncodedData, uint32_t ulEncodedSize, const char* szFilename,
		uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels);

private:
	FileReadCallback m_pFileReadCallback;
	void* m_pFileReadContext;
};

#endif // RENDERER_SAMPLE_WIC_IMAGE_DECODER_H
