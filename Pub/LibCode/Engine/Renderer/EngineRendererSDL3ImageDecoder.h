#ifndef ENGINE_RENDERER_SDL3_IMAGE_DECODER_H
#define ENGINE_RENDERER_SDL3_IMAGE_DECODER_H

#include "EngineRendererModel.h"

// CPU image decoder for the opt-in SDL3 renderer path. Existing DX9 projects compile the
// stub implementation and do not link SDL3_image.
class EngineRendererSDL3ImageDecoder : public EngineRendererImageDecoder
{
public:
	typedef bool (*FileReadCallback)(void* pContext, const char* szFilename, std::vector<unsigned char>* pFileData);

	EngineRendererSDL3ImageDecoder();
	void SetFileReadCallback(FileReadCallback pCallback, void* pContext);
	bool DecodeRGBA8(const byte* pbEncodedData, uint32_t ulEncodedSize, const char* szFilename,
		uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels);

private:
	FileReadCallback m_pFileReadCallback;
	void* m_pFileReadContext;
};

#endif // ENGINE_RENDERER_SDL3_IMAGE_DECODER_H
